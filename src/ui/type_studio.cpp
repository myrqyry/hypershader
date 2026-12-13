// Type Studio: bounded asynchronous system-font layout and signed distance field.
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <util/platform.h>
#include <QGuiApplication>
#include <QFont>
#include <QPainter>
#include <QImage>
#include <QString>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {
constexpr int W=1024,H=256;
constexpr float Spread=48.f;
struct Layout {
    QString text,face,style;
    int size=100,flags=0;
    bool operator==(const Layout&b)const {
        return text==b.text&&face==b.face&&style==b.style&&size==b.size&&flags==b.flags;
    }
};
struct Result {
    uint64_t version=0;
    std::vector<uint8_t> pixels;
};
struct Studio {
    std::mutex mutex;
    std::condition_variable cv;
    bool stop=false,pending=false;
    Layout layout;
    std::unique_ptr<Result> ready;
    std::thread worker;
    std::atomic<uint64_t> requested{0},built{0},uploaded{0};
    std::atomic<int> material{0};
    std::atomic<float> weight{0},outline{0},glow{0},speed{0},scale{12};
    std::atomic<uint32_t> fill{0xffffffffu},accent{0xffffa66cu},edge{0xff32201bu};
    gs_effect_t* effect=nullptr;
    gs_texture_t* texture=nullptr;
    uint64_t started=os_gettime_ns();
};

// Lower envelope of parabolas: exact squared Euclidean distance on a
// one-dimensional grid, then apply along rows and columns. Finite
// sentinel avoids infinity-minus-infinity on empty scanlines.
void transform1D(const float* f,float* out,int n,int* sites,double* bounds){
    int k=0;sites[0]=0;bounds[0]=-std::numeric_limits<double>::infinity();
    bounds[1]=std::numeric_limits<double>::infinity();
    for(int q=1;q<n;++q){
        double s;
        do {
            const int p=sites[k];
            s=(double(f[q])-f[p]+double(q)*q-double(p)*p)/(2.*(q-p));
            if(s>bounds[k])break;
            --k;
        }while(k>=0);
        ++k;sites[k]=q;bounds[k]=s;bounds[k+1]=std::numeric_limits<double>::infinity();
    }
    k=0;
    for(int q=0;q<n;++q){
        while(bounds[k+1]<q)++k;
        const int d=q-sites[k];out[q]=float(d*d)+f[sites[k]];
    }
}
std::vector<float> distances(const std::vector<uint8_t>& mask,bool inside){
    std::vector<float> field(W*H);
    for(size_t i=0;i<field.size();++i)field[i]=(bool(mask[i])==inside)?0.f:1.e9f;
    std::vector<float> f(W),out(W);
    std::vector<int> sites(W);
    std::vector<double> bounds(W+1);
    for(int y=0;y<H;++y){
        auto*row=field.data()+y*W;
        transform1D(row,out.data(),W,sites.data(),bounds.data());
        std::copy_n(out.data(),W,row);
    }
    for(int x=0;x<W;++x){
        for(int y=0;y<H;++y)f[y]=field[y*W+x];
        transform1D(f.data(),out.data(),H,sites.data(),bounds.data());
        for(int y=0;y<H;++y)field[y*W+x]=out[y];
    }
    return field;
}
std::unique_ptr<Result> rasterize(const Layout& layout,uint64_t version){
    auto result=std::make_unique<Result>();
    result->version=version;result->pixels.resize(W*H);
    if(layout.text.trimmed().isEmpty())return result;
    QImage image(W,H,QImage::Format_ARGB32_Premultiplied);
    if(image.isNull())return nullptr;
    image.fill(Qt::transparent);
    {
        QFont font(layout.face);
        if(!layout.style.isEmpty())font.setStyleName(layout.style);
        font.setPixelSize(layout.size);
        font.setBold((layout.flags&OBS_FONT_BOLD)!=0);
        font.setItalic((layout.flags&OBS_FONT_ITALIC)!=0);
        font.setUnderline((layout.flags&OBS_FONT_UNDERLINE)!=0);
        font.setStrikeOut((layout.flags&OBS_FONT_STRIKEOUT)!=0);
        QPainter painter(&image);
        painter.setFont(font);painter.setPen(Qt::white);
        painter.setRenderHint(QPainter::TextAntialiasing);
        const QRect area(48,48,W-96,H-96);
        painter.setClipRect(area);
        painter.drawText(area,Qt::AlignCenter|Qt::TextWordWrap,layout.text);
    }
    std::vector<uint8_t> mask(W*H);
    for(int y=0;y<H;++y){
        const auto*row=reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for(int x=0;x<W;++x)mask[y*W+x]=uint8_t(qAlpha(row[x])>=128);
    }
    if(std::none_of(mask.begin(),mask.end(),[](uint8_t v){return v!=0;}))return result;
    auto toInside=distances(mask,true),toOutside=distances(mask,false);
    for(size_t i=0;i<mask.size();++i){
        const float d=mask[i]?std::sqrt(toOutside[i])-.5f:.5f-std::sqrt(toInside[i]);
        result->pixels[i]=uint8_t(std::lround(std::clamp(.5f+d/(2*Spread),0.f,1.f)*255.f));
    }
    return result;
}
void worker(Studio*s){
    for(;;){
        Layout layout;uint64_t version;
        {
            std::unique_lock<std::mutex> lock(s->mutex);
            s->cv.wait(lock,[&]{return s->stop||s->pending;});
            if(s->stop)return;
            layout=s->layout;version=s->requested.load();s->pending=false;
        }
        std::unique_ptr<Result> result;
        try{result=rasterize(layout,version);}
        catch(const std::exception&e){blog(LOG_WARNING,"[hypershader] Type Studio layout failed: %s",e.what());}
        if(!result)continue;
        std::lock_guard<std::mutex> lock(s->mutex);
        if(!s->stop&&version==s->requested.load()){
            s->ready=std::move(result);s->built.store(version);
        }
    }
}
float setting(obs_data_t*d,const char*key,float lo,float hi,float fallback){
    const double v=obs_data_get_double(d,key);
    return std::isfinite(v)?float(std::clamp(v,double(lo),double(hi))):fallback;
}
QString boundedString(obs_data_t*d,const char*key,int max){
    // OBS returns valid terminated UTF-8; bound decoding and layout work.
    const auto*value=obs_data_get_string(d,key);
    int n=0;while(n<max&&value[n])++n;
    return QString::fromUtf8(value,n);
}
void update(void*data,obs_data_t*d){
    auto*s=static_cast<Studio*>(data);
    s->material.store(int(std::clamp<int64_t>(obs_data_get_int(d,"material"),0,4)));
    s->weight.store(setting(d,"weight",-12,12,0));
    s->outline.store(setting(d,"outline",0,16,0));
    s->glow.store(setting(d,"glow",0,16,0));
    s->speed.store(setting(d,"speed",0,3,0));
    s->scale.store(setting(d,"pattern_scale",2,40,12));
    s->fill.store(uint32_t(obs_data_get_int(d,"fill")));
    s->accent.store(uint32_t(obs_data_get_int(d,"accent")));
    s->edge.store(uint32_t(obs_data_get_int(d,"edge")));
    Layout layout;layout.text=boundedString(d,"text",4096);
    if(auto*f=obs_data_get_obj(d,"font")){
        layout.face=boundedString(f,"face",256);layout.style=boundedString(f,"style",256);
        layout.size=int(std::clamp<int64_t>(obs_data_get_int(f,"size"),12,160));
        layout.flags=int(obs_data_get_int(f,"flags"));obs_data_release(f);
    }
    if(layout.face.isEmpty())layout.face=QStringLiteral("Sans Serif");
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        if(s->requested.load()&&layout==s->layout)return;
        s->layout=std::move(layout);s->requested.fetch_add(1);s->pending=true;
        s->ready.reset();
    }
    s->cv.notify_one();
}
void defaults(obs_data_t*d){
    obs_data_set_default_string(d,"text","Type Studio");
    auto*font=obs_data_create();
    obs_data_set_string(font,"face","Sans Serif");obs_data_set_int(font,"size",100);
    obs_data_set_int(font,"flags",OBS_FONT_BOLD);
    obs_data_set_default_obj(d,"font",font);obs_data_release(font);
    obs_data_set_default_int(d,"material",0);
    obs_data_set_default_double(d,"weight",0);obs_data_set_default_double(d,"outline",0);
    obs_data_set_default_double(d,"glow",0);obs_data_set_default_double(d,"speed",0);
    obs_data_set_default_double(d,"pattern_scale",12);
    obs_data_set_default_int(d,"fill",0xffffffffu);
    obs_data_set_default_int(d,"accent",0xffffa66cu);
    obs_data_set_default_int(d,"edge",0xff32201bu);
}
obs_properties_t* properties(void*){
    auto*p=obs_properties_create();
    obs_properties_add_text(p,"text","Text",OBS_TEXT_MULTILINE);
    obs_properties_add_font(p,"font","Font");
    auto*m=obs_properties_add_list(p,"material","Material",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(m,"Solid",0);obs_property_list_add_int(m,"Gradient",1);
    obs_property_list_add_int(m,"Brushed metal",2);obs_property_list_add_int(m,"Neon",3);
    obs_property_list_add_int(m,"Cell pattern",4);
    obs_properties_add_color(p,"fill","Fill");obs_properties_add_color(p,"accent","Accent");
    obs_properties_add_color(p,"edge","Outline color");
    obs_properties_add_float_slider(p,"weight","Weight (px)",-12,12,.25);
    obs_properties_add_float_slider(p,"outline","Outline (px)",0,16,.25);
    obs_properties_add_float_slider(p,"glow","Glow (px)",0,16,.25);
    obs_properties_add_float_slider(p,"speed","Material animation speed",0,3,.05);
    obs_properties_add_float_slider(p,"pattern_scale","Cell density",2,40,.5);
    obs_properties_add_text(p,"canvas_info","1024 × 256 text canvas; font size is in pixels. Long text may wrap or clip.",OBS_TEXT_INFO);
    return p;
}
void destroy(void*data){
    auto*s=static_cast<Studio*>(data);
    if(!s)return;
    {std::lock_guard<std::mutex> lock(s->mutex);s->stop=true;}
    s->cv.notify_one();if(s->worker.joinable())s->worker.join();
    obs_enter_graphics();
    if(s->texture)gs_texture_destroy(s->texture);
    if(s->effect)gs_effect_destroy(s->effect);
    obs_leave_graphics();delete s;
}
void* create(obs_data_t*d,obs_source_t*source){
    if(!qobject_cast<QGuiApplication*>(QCoreApplication::instance())){
        blog(LOG_WARNING,"[hypershader] Type Studio requires a Qt GUI application");
        return nullptr;
    }
    auto*s=new Studio;
    char*path=obs_module_file("effects/type_studio.effect"),*error=nullptr;
    obs_enter_graphics();
    if(path)s->effect=gs_effect_create_from_file(path,&error);
    obs_leave_graphics();bfree(path);
    if(!s->effect){blog(LOG_ERROR,"[hypershader] Type Studio effect: %s",error?error:"missing effect");bfree(error);delete s;return nullptr;}
    bfree(error);
    try{s->worker=std::thread(worker,s);update(s,d);}
    catch(const std::exception&e){blog(LOG_ERROR,"[hypershader] Type Studio startup: %s",e.what());destroy(s);return nullptr;}
    proc_handler_add(obs_source_get_proc_handler(source),
        "void type_studio_stats_v1(out int requested, out int built, out int uploaded)",
        [](void*ptr,calldata_t*cd){
            auto*st=static_cast<Studio*>(ptr);
            calldata_set_int(cd,"requested",st->requested.load());
            calldata_set_int(cd,"built",st->built.load());
            calldata_set_int(cd,"uploaded",st->uploaded.load());
        },s);
    return s;
}
void color(gs_effect_t*fx,const char*name,uint32_t c){
    vec4 v;
    vec4_set(&v,float(c&255)/255.f,float((c>>8)&255)/255.f,float((c>>16)&255)/255.f,1);
    gs_effect_set_vec4(gs_effect_get_param_by_name(fx,name),&v);
}
void render(void*data,gs_effect_t*){
    auto*s=static_cast<Studio*>(data);
    std::unique_ptr<Result> result;
    {
        std::unique_lock<std::mutex> lock(s->mutex,std::try_to_lock);
        if(lock.owns_lock())result=std::move(s->ready);
    }
    if(result&&result->version==s->requested.load()){
        const uint8_t*p=result->pixels.data();
        auto*tex=gs_texture_create(W,H,GS_R8,1,&p,0);
        if(tex){
            if(s->texture)gs_texture_destroy(s->texture);
            s->texture=tex;s->uploaded.store(result->version);
        }
    }
    if(!s->texture)return;
    auto*fx=s->effect;
    auto param=[&](const char*k){return gs_effect_get_param_by_name(fx,k);};
    gs_effect_set_texture(param("image"),s->texture);
    gs_effect_set_int(param("material"),s->material.load());
    gs_effect_set_float(param("weight"),s->weight.load());
    gs_effect_set_float(param("outline"),s->outline.load());
    gs_effect_set_float(param("glow"),s->glow.load());
    gs_effect_set_float(param("speed"),s->speed.load());
    gs_effect_set_float(param("pattern_scale"),s->scale.load());
    gs_effect_set_float(param("clock"),float((os_gettime_ns()-s->started)%600000000000ull)/1.e9f);
    color(fx,"fill_color",s->fill.load());color(fx,"accent_color",s->accent.load());color(fx,"edge_color",s->edge.load());
    gs_blend_state_push();
    gs_enable_blending(true);
    gs_blend_function_separate(GS_BLEND_SRCALPHA,GS_BLEND_INVSRCALPHA,GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
    while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(s->texture,0,W,H);
    gs_blend_state_pop();
}
}
extern "C" void hs_register_type_studio(void){
    obs_source_info info{};
    info.id="hypershader_type_studio";info.type=OBS_SOURCE_TYPE_INPUT;
    info.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_CUSTOM_DRAW;
    info.get_name=[](void*){return "HyperShader: Type Studio";};
    info.create=create;info.destroy=destroy;info.update=update;
    info.get_defaults=defaults;info.get_properties=properties;info.video_render=render;
    info.get_width=[](void*){return uint32_t(W);};info.get_height=[](void*){return uint32_t(H);};
    obs_register_source(&info);
}
