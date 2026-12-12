#pragma once

#include <QWidget>
#include <QLabel>
#include <QTimer>
#include <QElapsedTimer>
#include <QPlatformSurfaceEvent>
#include <QGuiApplication>
#include <QResizeEvent>
#include <QHideEvent>
#include <QShowEvent>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QUuid>
#include <obs-module.h>
#if defined(__linux__)
#include <obs-nix-platform.h>
#endif
#include <algorithm>
#include <cmath>

// Private preview source rendered directly into an OBS display. The source is
// held until its display callback has been removed and the display destroyed.
// All ownership changes occur on the Qt thread, never inside the draw callback.
class NativeGraphPreview final : public QWidget {
    QLabel *status;
    QTimer poll;
    QElapsedTimer elapsed;
    obs_source_t *source = nullptr;
    obs_source_t *previewFilter = nullptr;
    obs_display_t *display = nullptr;
    QString filePath, logicalPath;
    bool showing = false;
    bool compiled = false;

    static void draw(void *opaque, uint32_t cx, uint32_t cy) {
        auto *self = static_cast<NativeGraphPreview *>(opaque);
        // source remains immutable while this callback is registered.
        auto *s = self->source;
        if (!s || !cx || !cy) return;
        const auto w = obs_source_get_width(s), h = obs_source_get_height(s);
        if (!w || !h) return;
        const double scale = std::min(double(cx)/w,double(cy)/h);
        const int dw = std::max(1,int(w*scale)), dh = std::max(1,int(h*scale));
        gs_viewport_push();
        gs_projection_push();
        gs_matrix_push();
        gs_matrix_identity();
        gs_set_viewport((int(cx)-dw)/2,(int(cy)-dh)/2,dw,dh);
        gs_ortho(0,float(w),0,float(h),-100,100);
        obs_source_video_render(s);
        gs_matrix_pop();
        gs_projection_pop();
        gs_viewport_pop();
    }
    void destroyDisplay() {
        if (!display) return;
        obs_display_remove_draw_callback(display,draw,this);
        obs_display_destroy(display);
        display = nullptr;
    }
    bool createDisplay() {
        if (display) return true;
        if (!source || !compiled || !isVisible()) return false;
        gs_init_data info{};
#if defined(__linux__)
        if (obs_get_nix_platform()!=OBS_NIX_PLATFORM_X11_EGL ||
            QGuiApplication::platformName()!="xcb") return false;
        info.window.id=uint32_t(winId());
        info.window.display=obs_get_nix_platform_display();
#elif defined(_WIN32)
        info.window.hwnd=reinterpret_cast<void *>(winId());
#else
        return false;
#endif
        if (!width() || !height()) return false;
        info.cx=uint32_t(std::max(1,qRound(width()*devicePixelRatioF())));
        info.cy=uint32_t(std::max(1,qRound(height()*devicePixelRatioF())));
        info.format=GS_RGBA;info.zsformat=GS_ZS_NONE;info.num_backbuffers=1;
        display=obs_display_create(&info,0x202020);
        if(!display)return false;
        obs_display_add_draw_callback(display,draw,this);
        return true;
    }
    void retire() {
        poll.stop();
        destroyDisplay();
        compiled=false;
        if(source){
            if(showing)obs_source_dec_showing(source);
            showing=false;
            if(previewFilter){
                obs_source_filter_remove(source,previewFilter);
                obs_source_release(previewFilter);previewFilter=nullptr;
            }
            obs_source_release(source);source=nullptr;
        }
        if(!filePath.isEmpty())QFile::remove(filePath);
        filePath.clear();logicalPath.clear();
    }
    void fail(const QString &error) {
        retire();
        hide();
        status->setText(error);
    }
    void checkCompile() {
        if(!source){poll.stop();return;}
        auto *data=obs_source_get_private_settings(previewFilter?previewFilter:source);
        if(!data){fail("Preview compiler status unavailable");return;}
        const QString path=QString::fromUtf8(obs_data_get_string(data,"hypershader_builder_compile_path"));
        const QString state=QString::fromUtf8(obs_data_get_string(data,"hypershader_builder_compile_state"));
        const QString error=QString::fromUtf8(obs_data_get_string(data,"hypershader_builder_compile_error"));
        obs_data_release(data);
        if(path==logicalPath&&state=="failed"){fail("Preview compile failed: "+error.left(500));return;}
        if(path==logicalPath&&state=="succeeded"){
            poll.stop();compiled=true;
            obs_source_inc_showing(source);showing=true;
            show();
            if(!createDisplay()){fail("Native preview display unavailable on this platform");return;}
            status->setText("Preview running · private 320 × 180 snapshot");
        }else if(elapsed.elapsed()>15000)fail("Preview compilation timed out");
    }

public:
    static bool supported() {
#if defined(__linux__)
        return obs_get_nix_platform()==OBS_NIX_PLATFORM_X11_EGL && QGuiApplication::platformName()=="xcb";
#elif defined(_WIN32)
        return true;
#else
        return false;
#endif
    }
    static QString unavailableMessage() {
        return QStringLiteral("Live preview requires the X11 OBS display backend or Windows. Editing and native validation remain available.");
    }
    NativeGraphPreview(QLabel *label,QWidget *parent)
        : QWidget(parent),status(label) {
        setObjectName("hsGraphPreviewSurface");
        setAttribute(Qt::WA_NativeWindow);
        setAttribute(Qt::WA_DontCreateNativeAncestors);
        setAttribute(Qt::WA_PaintOnScreen);
        setAttribute(Qt::WA_NoSystemBackground);
        setMinimumHeight(90);setMaximumHeight(180);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        poll.setInterval(100);
        connect(&poll,&QTimer::timeout,this,[this]{checkCompile();});
        hide();
    }
    ~NativeGraphPreview() override {retire();}
    void stop() {
        const bool wasActive=source||display||poll.isActive();
        retire();hide();
        if(wasActive)status->setText("Preview stopped");
    }
    void submit(const QString &code,bool filterLane=false,const QString &spriteFile={}) {
        stop();
#if defined(__linux__)
        if(obs_get_nix_platform()!=OBS_NIX_PLATFORM_X11_EGL||QGuiApplication::platformName()!="xcb"){
            status->setText("Preview requires the X11 OBS display backend on Linux");return;
        }
#elif !defined(_WIN32)
        status->setText("Native preview display is not supported on this platform yet");return;
#endif
        if(code.trimmed().isEmpty()){status->setText("No preview shader");return;}
        char *dir=obs_module_get_config_path(obs_current_module(),"builder-applied");
        const QString folder=dir?QString::fromUtf8(dir):QString();bfree(dir);
        if(folder.isEmpty()||!QDir().mkpath(folder)){status->setText("Cannot create preview revision folder");return;}
        const QString name=QUuid::createUuid().toString(QUuid::WithoutBraces)+".effect";
        filePath=QDir(folder).filePath(name);
        logicalPath="managed/builder-applied/"+name;
        QSaveFile file(filePath);auto utf8=code.toUtf8();
        if(!file.open(QIODevice::WriteOnly)||file.write(utf8)!=utf8.size()||!file.commit()){
            fail("Cannot stage preview shader");return;
        }
        launch(filterLane,spriteFile,false);
    }

    // Native library files keep their original include/asset resolution.
    void submitLibrary(const QString &path,bool filterLane) {
        stop();
#if defined(__linux__)
        if(obs_get_nix_platform()!=OBS_NIX_PLATFORM_X11_EGL||QGuiApplication::platformName()!="xcb"){
            status->setText("Live preview unavailable on this display backend");return;
        }
#elif !defined(_WIN32)
        status->setText("Live preview unavailable on this platform");return;
#endif
        if(!path.startsWith("shaders/root/")||path.contains("/../"))return;
        logicalPath=path;
        launch(filterLane,{},true);
    }

private:
    void launch(bool filterLane,const QString &spriteFile,bool library) {
        // Mark the exact revision pending before submitting the asynchronous load.
        auto *initial=obs_data_create();
        obs_data_set_int(initial,"source_width",320);
        obs_data_set_int(initial,"source_height",180);
        obs_data_set_bool(initial,"enable_sound",false);
        if(library)obs_data_set_bool(initial,"hs_library_preview",true);
        if(filterLane){
            // Native built-in Color Source supplies a private opaque canvas.
            // The production filter graph runs on it; no live scene is captured.
            obs_data_set_int(initial,"width",320);
            obs_data_set_int(initial,"height",180);
            obs_data_set_int(initial,"color",library?0xffb0b0b0:0xff000000);
            source=obs_source_create_private("color_source_v3","Particle private canvas",initial);
        }else source=obs_source_create_private("hypershader_source","Graph private preview",initial);
        obs_data_release(initial);
        if(!source){fail("Cannot create private preview source");return;}
        if(filterLane){
            auto *filterInitial=obs_data_create();
            if(library){obs_data_set_bool(filterInitial,"hs_library_preview",true);obs_data_set_bool(filterInitial,"enable_sound",false);}
            previewFilter=obs_source_create_private("hypershader_filter","Private preview filter",filterInitial);
            obs_data_release(filterInitial);
            if(!previewFilter){fail("Cannot create private particle filter");return;}
            obs_source_filter_add(source,previewFilter);
        }
        auto *target=previewFilter?previewFilter:source;
        auto *settings=obs_source_get_settings(target);
        auto *data=obs_source_get_private_settings(target);
        if(!settings||!data){
            if(settings)obs_data_release(settings);
            if(data)obs_data_release(data);
            fail("Cannot initialize preview source");return;
        }
        obs_data_set_string(data,"hypershader_builder_compile_path",logicalPath.toUtf8().constData());
        obs_data_set_string(data,"hypershader_builder_compile_state","pending");
        obs_data_set_string(data,"hypershader_builder_compile_error","");
        obs_data_release(data);
        if(filterLane&&!spriteFile.isEmpty()){
            obs_data_set_int(settings,"channel0_type",1);
            obs_data_set_string(settings,"channel0_file",spriteFile.toUtf8().constData());
        }
        if(library){
            obs_data_set_bool(settings,"enable_sound",false);
            obs_data_set_int(settings,"input_mode",0);
            // No native tracking model or live tracking source selected.
            obs_data_set_bool(settings,"hs_library_preview",true);
            obs_data_set_bool(settings,"sight_use_tracking",false);
            obs_data_set_int(settings,"channel0_type",0);
        }
        obs_data_set_int(settings,"preset",1);
        obs_data_set_int(settings,"preset_schema",2);
        obs_data_set_string(settings,"shader_file",logicalPath.toUtf8().constData());
        obs_source_update(target,settings);
        obs_data_release(settings);
        status->setText("Compiling private preview…");
        elapsed.start();poll.start();
    }

protected:
    QPaintEngine *paintEngine() const override {return nullptr;}
    void paintEvent(QPaintEvent *) override {}
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        if(display)obs_display_resize(display,uint32_t(std::max(1,qRound(width()*devicePixelRatioF()))),
                                          uint32_t(std::max(1,qRound(height()*devicePixelRatioF()))));
    }
    void hideEvent(QHideEvent *e) override {
        destroyDisplay();
        QWidget::hideEvent(e);
    }
    bool event(QEvent *e) override {
        if(e->type()==QEvent::WinIdChange&&display){
            destroyDisplay();
            QTimer::singleShot(0,this,[this]{
                if(compiled&&source&&isVisible()&&!createDisplay())
                    fail("Native preview window changed; click Preview to restart");
            });
        }
        if(e->type()==QEvent::PlatformSurface&&
           static_cast<QPlatformSurfaceEvent *>(e)->surfaceEventType()==QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed){
            destroyDisplay();
        }
        if(e->type()==QEvent::PlatformSurface&&
           static_cast<QPlatformSurfaceEvent *>(e)->surfaceEventType()==QPlatformSurfaceEvent::SurfaceCreated){
            QTimer::singleShot(0,this,[this]{
                if(compiled&&source&&isVisible()&&!createDisplay())
                    fail("Native preview window changed; click Preview to restart");
            });
        }
        return QWidget::event(e);
    }
};
