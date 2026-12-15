// Type Studio: bounded asynchronous system-font layout and signed distance field.
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <graphics/vec2.h>
#include <util/bmem.h>
#include <util/platform.h>
#include <QGuiApplication>
#include <QFont>
#include <QPainter>
#include <QImage>
#include <QString>
#include <QTextLayout>
#include <QGlyphRun>
#include <QRawFont>
#include <QFontMetrics>
#include <QPainterPath>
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
constexpr int Atlas=2048, MaxGlyphs=128;
struct Layout {
    QString text,face,style;
    int size=100,flags=0,width=W,height=H,alignment=1,margin=48;
    bool fit=false,animated=false;
    double spacing=0;
    bool operator==(const Layout&b)const {
        return text==b.text&&face==b.face&&style==b.style&&size==b.size&&flags==b.flags&&width==b.width&&height==b.height&&alignment==b.alignment&&margin==b.margin&&fit==b.fit&&animated==b.animated&&spacing==b.spacing;
    }
};
struct Glyph { int x,y,w,h; float left,top; };
struct Result {
    uint64_t version=0;
    std::vector<uint8_t> pixels;
    int width=W,height=H,textureWidth=W,textureHeight=H;
    std::vector<Glyph> glyphs;
};
struct Studio {
    std::mutex mutex;
    std::condition_variable cv;
    bool stop=false,pending=false;
    Layout layout;
    std::unique_ptr<Result> ready;
    std::thread worker;
    std::atomic<uint64_t> requested{0},built{0},uploaded{0};
    std::atomic<int> material{0},animation{0};
    std::atomic<float> motionAmount{12},motionRate{1};
    std::atomic<uint64_t> dimensions{(uint64_t(W)<<32)|H};
    int textureWidth=W,textureHeight=H;
    std::vector<Glyph> glyphs;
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
std::vector<float> distances(const std::vector<uint8_t>& mask,bool inside,int width,int height){
    std::vector<float> field(width*height);
    for(size_t i=0;i<field.size();++i)field[i]=(bool(mask[i])==inside)?0.f:1.e9f;
    std::vector<float> f(std::max(width,height)),out(f.size());
    std::vector<int> sites(f.size());
    std::vector<double> bounds(f.size()+1);
    for(int y=0;y<height;++y){
        auto*row=field.data()+y*width;
        transform1D(row,out.data(),width,sites.data(),bounds.data());
        std::copy_n(out.data(),width,row);
    }
    for(int x=0;x<width;++x){
        for(int y=0;y<height;++y)f[y]=field[y*width+x];
        transform1D(f.data(),out.data(),height,sites.data(),bounds.data());
        for(int y=0;y<height;++y)field[y*width+x]=out[y];
    }
    return field;
}
std::vector<uint8_t> signedDistance(const QImage& image){
    const int w=image.width(),h=image.height();
    std::vector<uint8_t> mask(size_t(w)*h);
    for(int y=0;y<h;++y){
        const auto*row=reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for(int x=0;x<w;++x)mask[y*w+x]=uint8_t(qAlpha(row[x])>=128);
    }
    std::vector<uint8_t> pixels(mask.size());
    if(std::none_of(mask.begin(),mask.end(),[](uint8_t v){return v!=0;}))return pixels;
    auto toInside=distances(mask,true,w,h),toOutside=distances(mask,false,w,h);
    for(size_t i=0;i<mask.size();++i){
        const float d=mask[i]?std::sqrt(toOutside[i])-.5f:.5f-std::sqrt(toInside[i]);
        pixels[i]=uint8_t(std::lround(std::clamp(.5f+d/(2*Spread),0.f,1.f)*255.f));
    }
    return pixels;
}
QFont makeFont(const Layout& layout){
    QFont font(layout.face);
    if(!layout.style.isEmpty())font.setStyleName(layout.style);
    font.setPixelSize(layout.size);
    font.setBold((layout.flags&OBS_FONT_BOLD)!=0);
    font.setItalic((layout.flags&OBS_FONT_ITALIC)!=0);
    font.setUnderline((layout.flags&OBS_FONT_UNDERLINE)!=0);
    font.setStrikeOut((layout.flags&OBS_FONT_STRIKEOUT)!=0);
    font.setLetterSpacing(QFont::AbsoluteSpacing,layout.spacing);
    return font;
}
int alignFlags(const Layout& l){
    return (l.alignment==0?Qt::AlignLeft:l.alignment==2?Qt::AlignRight:Qt::AlignHCenter)|Qt::AlignVCenter|Qt::TextWordWrap;
}
bool glyphAtlas(Result& result,const Layout& layout,const QFont& font,const QRect& area){
    // QTextLayout supplies shaped glyph IDs and positions, including fallback
    // fonts, kerning and ligatures. Each visible glyph gets an independent SDF
    // tile with a full distance-field border. Bounded shelf packing; on overflow
    // the ordinary whole-text path remains available.
    if(font.underline()||font.strikeOut())return false;
    struct Path {QPainterPath shape;QRect bounds;};
    std::vector<Path> paths;
    qreal y=0;
    for(const auto& paragraph:layout.text.split(QLatin1Char('\n'))){
        QTextLayout lines(paragraph,font);
        QTextOption option;option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        option.setAlignment(layout.alignment==0?Qt::AlignLeft:layout.alignment==2?Qt::AlignRight:Qt::AlignHCenter);
        lines.setTextOption(option);lines.beginLayout();
        if(paragraph.isEmpty())y+=QFontMetricsF(font).height();
        for(;;){
            auto line=lines.createLine();if(!line.isValid())break;
            line.setLineWidth(area.width());line.setPosition(QPointF(0,y));y+=line.height();
            if(y>area.height()+1)return false;
        }
        lines.endLayout();
        for(const auto& run:lines.glyphRuns()){
            const auto raw=run.rawFont();const auto ids=run.glyphIndexes();const auto positions=run.positions();
            if(ids.size()!=positions.size())return false;
            for(qsizetype i=0;i<ids.size();++i){
                auto path=raw.pathForGlyph(ids[i]);
                if(path.isEmpty())continue;
                path.translate(positions[i]);
                const auto bounds=path.boundingRect().toAlignedRect().adjusted(-48,-48,48,48);
                if(paths.size()>=MaxGlyphs||bounds.width()>Atlas||bounds.height()>Atlas)return false;
                paths.push_back({std::move(path),bounds});
            }
        }
    }
    if(paths.empty())return false;
    std::vector<uint8_t> pixels(size_t(Atlas)*Atlas);
    std::vector<Glyph> glyphs;
    int x=0,top=0,row=0;
    for(auto& path:paths){
        const auto r=path.bounds;
        if(x+r.width()>Atlas){x=0;top+=row;row=0;}
        if(top+r.height()>Atlas)return false;
        QImage img(r.size(),QImage::Format_ARGB32_Premultiplied);
        if(img.isNull())return false;
        img.fill(Qt::transparent);
        {QPainter painter(&img);painter.setRenderHint(QPainter::Antialiasing);painter.translate(-r.topLeft());painter.fillPath(path.shape,Qt::white);}
        const auto field=signedDistance(img);
        for(int iy=0;iy<r.height();++iy)
            std::copy_n(field.data()+iy*r.width(),r.width(),pixels.data()+(top+iy)*Atlas+x);
        glyphs.push_back({x,top,r.width(),r.height(),float(area.x()+r.x()),float(area.y()+r.y()+(area.height()-y)*.5)});
        x+=r.width();row=std::max(row,r.height());
    }
    result.textureWidth=Atlas;result.textureHeight=top+row;
    pixels.resize(size_t(Atlas)*result.textureHeight);
    result.pixels=std::move(pixels);result.glyphs=std::move(glyphs);
    return true;
}
std::unique_ptr<Result> rasterize(const Layout& layout,uint64_t version){
    auto result=std::make_unique<Result>();
    result->version=version;result->width=result->textureWidth=layout.width;
    result->height=result->textureHeight=layout.height;
    result->pixels.resize(size_t(layout.width)*layout.height);
    if(layout.text.trimmed().isEmpty())return result;
    auto font=makeFont(layout);
    const int margin=std::min(layout.margin,(std::min(layout.width,layout.height)-16)/2);
    const QRect area(margin,margin,layout.width-2*margin,layout.height-2*margin);
    if(layout.fit){
        int lo=12,hi=layout.size;
        while(lo<hi){
            int mid=(lo+hi+1)/2;font.setPixelSize(mid);
            const auto rect=QFontMetrics(font).boundingRect(area,alignFlags(layout),layout.text);
            if(rect.width()<=area.width()&&rect.height()<=area.height())lo=mid;else hi=mid-1;
        }
        font.setPixelSize(lo);
    }
    if(layout.animated&&glyphAtlas(*result,layout,font,area))return result;
    QImage image(layout.width,layout.height,QImage::Format_ARGB32_Premultiplied);
    if(image.isNull())return nullptr;
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setFont(font);painter.setPen(Qt::white);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setClipRect(area);
        painter.drawText(area,alignFlags(layout),layout.text);
    }
    result->pixels=signedDistance(image);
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
    s->animation.store(int(std::clamp<int64_t>(obs_data_get_int(d,"animation"),0,3)));
    s->motionAmount.store(setting(d,"motion_amount",0,48,12));
    s->motionRate.store(setting(d,"motion_rate",0,5,1));
    Layout layout;layout.text=boundedString(d,"text",4096);
    layout.width=int(std::clamp<int64_t>(obs_data_get_int(d,"canvas_width"),128,2048));
    layout.height=int(std::clamp<int64_t>(obs_data_get_int(d,"canvas_height"),128,1024));
    layout.alignment=int(std::clamp<int64_t>(obs_data_get_int(d,"alignment"),0,2));
    layout.margin=int(std::clamp<int64_t>(obs_data_get_int(d,"margin"),0,96));
    layout.fit=obs_data_get_bool(d,"auto_fit");layout.animated=s->animation.load()!=0;
    layout.spacing=setting(d,"letter_spacing",-8,32,0);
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
    obs_data_set_default_int(d,"canvas_width",W);obs_data_set_default_int(d,"canvas_height",H);
    obs_data_set_default_int(d,"alignment",1);obs_data_set_default_int(d,"margin",48);
    obs_data_set_default_bool(d,"auto_fit",false);obs_data_set_default_double(d,"letter_spacing",0);
    obs_data_set_default_int(d,"animation",0);obs_data_set_default_double(d,"motion_amount",12);
    obs_data_set_default_double(d,"motion_rate",1);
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
    auto*layout=obs_properties_create();
    obs_properties_add_int(layout,"canvas_width","Canvas width",128,2048,1);
    obs_properties_add_int(layout,"canvas_height","Canvas height",128,1024,1);
    auto*a=obs_properties_add_list(layout,"alignment","Alignment",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(a,"Left",0);obs_property_list_add_int(a,"Center",1);obs_property_list_add_int(a,"Right",2);
    obs_properties_add_int(layout,"margin","Margin (px)",0,96,1);
    obs_properties_add_bool(layout,"auto_fit","Shrink to fit");
    obs_properties_add_float_slider(layout,"letter_spacing","Letter spacing (px)",-8,32,.25);
    obs_properties_add_group(p,"layout","Layout",OBS_GROUP_NORMAL,layout);
    auto*motion=obs_properties_create();
    auto*anim=obs_properties_add_list(motion,"animation","Per-glyph motion",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(anim,"Off",0);obs_property_list_add_int(anim,"Wave",1);
    obs_property_list_add_int(anim,"Bounce",2);obs_property_list_add_int(anim,"Pulse",3);
    obs_properties_add_float_slider(motion,"motion_amount","Motion amount",0,48,.25);
    obs_properties_add_float_slider(motion,"motion_rate","Motion rate",0,5,.05);
    obs_properties_add_group(p,"motion","Animation",OBS_GROUP_NORMAL,motion);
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
    obs_properties_add_text(p,"canvas_info","Font size is in pixels. Animation supports up to 128 visible outline glyphs; large or decorated text falls back to static rendering.",OBS_TEXT_INFO);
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
        auto*tex=gs_texture_create(result->textureWidth,result->textureHeight,GS_R8,1,&p,0);
        if(tex){
            if(s->texture)gs_texture_destroy(s->texture);
            s->texture=tex;s->textureWidth=result->textureWidth;s->textureHeight=result->textureHeight;
            s->glyphs=std::move(result->glyphs);
            s->dimensions.store((uint64_t(result->width)<<32)|uint32_t(result->height));
            s->uploaded.store(result->version);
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
    const auto dims=s->dimensions.load();
    const auto w=uint32_t(dims>>32),h=uint32_t(dims);
    vec2 texSize,canvasSize;vec2_set(&texSize,float(s->textureWidth),float(s->textureHeight));
    vec2_set(&canvasSize,float(w),float(h));
    auto draw=[&](const Glyph& g,float x,float y,float opacity,bool tile){
        vec4 rect;vec4_set(&rect,float(g.x),float(g.y),float(g.w),float(g.h));
        vec2 origin;vec2_set(&origin,x,y);
        gs_effect_set_vec2(param("texture_size"),&texSize);
        gs_effect_set_vec2(param("canvas_size"),&canvasSize);
        gs_effect_set_vec2(param("draw_origin"),&origin);
        gs_effect_set_vec4(param("tile_rect"),&rect);
        gs_effect_set_float(param("opacity"),opacity);
        gs_effect_set_texture(param("image"),s->texture);
        gs_matrix_push();gs_matrix_translate3f(x,y,0);
        while(gs_effect_loop(fx,"Draw")){
            if(tile)gs_draw_sprite_subregion(s->texture,0,g.x,g.y,g.w,g.h);
            else gs_draw_sprite(s->texture,0,w,h);
        }
        gs_matrix_pop();
    };
    if(s->glyphs.empty())draw({0,0,int(w),int(h),0,0},0,0,1,false);
    else{
        const float amount=s->motionAmount.load(),rate=s->motionRate.load();
        const float t=float((os_gettime_ns()-s->started)%600000000000ull)/1.e9f*rate*6.2831853f;
        const int mode=s->animation.load();
        // libobs clears parameters after each technique. Rebind all per glyph.
        for(size_t i=0;i<s->glyphs.size();++i){
            const auto&g=s->glyphs[i];float y=g.top,opacity=1;
            const float p=t+float(i)*.65f;
            if(mode==1)y+=amount*std::sin(p);
            if(mode==2)y-=amount*std::abs(std::sin(p));
            if(mode==3)opacity=1-std::min(amount/48.f,1.f)*(.5f+.5f*std::sin(p));
            gs_effect_set_int(param("material"),s->material.load());
            gs_effect_set_float(param("weight"),s->weight.load());
            gs_effect_set_float(param("outline"),s->outline.load());
            gs_effect_set_float(param("glow"),s->glow.load());
            gs_effect_set_float(param("speed"),s->speed.load());
            gs_effect_set_float(param("pattern_scale"),s->scale.load());
            gs_effect_set_float(param("clock"),float((os_gettime_ns()-s->started)%600000000000ull)/1.e9f);
            color(fx,"fill_color",s->fill.load());color(fx,"accent_color",s->accent.load());color(fx,"edge_color",s->edge.load());
            draw(g,g.left,y,opacity,true);
        }
    }
    gs_blend_state_pop();
}
}
extern "C" void hs_register_type_studio(void){
    obs_source_info info{};
    info.id="hypershader_type_studio";info.type=OBS_SOURCE_TYPE_INPUT;
    info.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_CUSTOM_DRAW;
    info.get_name=[](void*){return "hypershader: Type Studio";};
    info.create=create;info.destroy=destroy;info.update=update;
    info.get_defaults=defaults;info.get_properties=properties;info.video_render=render;
    info.get_width=[](void*p){return uint32_t(static_cast<Studio*>(p)->dimensions.load()>>32);};info.get_height=[](void*p){return uint32_t(static_cast<Studio*>(p)->dimensions.load());};
    obs_register_source(&info);
}
