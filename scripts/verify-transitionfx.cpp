#define main hs_shipped_catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <fstream>
#include <cstdlib>
#include <cmath>
static void* transitionFixture(obs_data_t* cfg,obs_source_t*){
 auto*f=new Fixture;Frame frame(W*H*4);bool b=obs_data_get_bool(cfg,"fixture_b");
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  size_t i=(y*W+x)*4;bool tile=(x/13+y/11)%2;
  frame[i]=b?25+x*70/W:130+x*120/W;
  frame[i+1]=b?100+y*150/H:20+y*65/H;
  frame[i+2]=b?(tile?240:110):(tile?65:15);frame[i+3]=255;
 }
 const uint8_t*p=frame.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
static size_t delta(const Frame&a,const Frame&b,int tolerance=5){
 if(a.size()!=W*H*4||b.size()!=a.size())return W*H;
 size_t n=0;for(size_t i=0;i<a.size();i+=4)n+=std::abs(int(a[i])-int(b[i]))>tolerance||std::abs(int(a[i+1])-int(b[i+1]))>tolerance||std::abs(int(a[i+2])-int(b[i+2]))>tolerance;return n;
}
static void preview(const std::string&name,const Frame&frame){
 const char*dir=std::getenv("HS_TFX_PREVIEW_DIR");if(!dir||frame.size()!=W*H*4)return;
 std::ofstream f(fs::path(dir)/(name+".ppm"),std::ios::binary);f<<"P6\n"<<W<<" "<<H<<"\n255\n";
 for(size_t i=0;i<frame.size();i+=4)f.write(reinterpret_cast<const char*>(frame.data()+i),3);
}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_plane9_transition_fixture";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;fixture.get_name=fixtureName;fixture.create=transitionFixture;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;obs_register_source(&fixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*opts=obs_data_create();auto*a=obs_source_create(fixture.id,"A",opts,nullptr);obs_data_set_bool(opts,"fixture_b",true);auto*b=obs_source_create(fixture.id,"B",opts,nullptr);obs_data_release(opts);
 obs_source_inc_showing(a);obs_source_inc_showing(b);
 Frame A=capture(a),B=capture(b),blend=A;for(size_t i=0;i<blend.size();i++)blend[i]=(int(A[i])+int(B[i]))/2;
 bool all=A.size()==W*H*4&&B.size()==A.size()&&delta(A,B)>W*H/2;std::vector<Frame> mids;size_t tested=0;
 const bool vfx=std::getenv("HS_VFX_LAB")!=nullptr;
 const std::vector<std::string> names=vfx?std::vector<std::string>{"portal","hyperspace","ember_dissolve","ember_particles","scan_reveal","fracture","spatial_gallery","voronoi_assembly"}:std::vector<std::string>{"fade","iris","flower_iris","diamond","diamond_band","box","linear_wipe","sliding_doors","corner_wipe","split","wavy_curtain","radial_wipe","fan","ripple_rings","orbit_rings","tiles","spiral_tiles","box_roll","polka_dots","blinds","slice","stripe_cascade","spiral","random_tiles","dissolve","wind","cross_wipe","tv_switch_off","hexagon","triangle","checkerboard","pixelate","texture_mask"};
 for(const std::string &name:names){
  if(const char* only=std::getenv("HS_TFX_ONLY");only&&name!=only)continue;
  std::string path=vfx?"shaders/root/vfx-lab/transition.vfx_"+name+".effect":"shaders/root/transitionfx/transition.tfx_"+name+".effect";
  opts=obs_data_create();obs_data_set_int(opts,"preset",-1);obs_data_set_int(opts,"preset_schema",2);obs_data_set_string(opts,"shader_category",vfx?"collection:vfx-lab":"collection:transitionfx");obs_data_set_double(opts,"speed",0);obs_data_set_string(opts,"shader_file","");
  auto*fx=obs_source_create("hypershader_transition",name.c_str(),opts,nullptr);obs_data_release(opts);if(!fx)return 5;
  obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);obs_source_inc_showing(fx);obs_set_output_source(0,fx);
  auto*priv=obs_source_get_private_settings(fx);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
  opts=obs_source_get_settings(fx);obs_data_set_string(opts,"shader_file",path.c_str());obs_source_update(fx,opts);obs_data_release(opts);
  for(int i=0;i<150;i++){drainUI();capture(fx);std::this_thread::sleep_for(20ms);auto* p=obs_source_get_private_settings(fx);std::string status=obs_data_get_string(p,"hypershader_builder_compile_state");obs_data_release(p);if(status=="succeeded"||status=="failed")break;}
  bool started=obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b);
  obs_transition_set_manual_torque(fx,0,0);
  bool clock=true;
  auto settle=[&](float t,int count){obs_transition_set_manual_time(fx,t);Frame f;for(int i=0;i<count;i++){drainUI();f=capture(fx);std::this_thread::sleep_for(25ms);}clock&=std::abs(obs_transition_get_time(fx)-t)<0.001;std::cout<<"TFX_TRANSITION_CLOCK "<<name<<" requested="<<t<<" actual="<<obs_transition_get_time(fx)<<" started="<<started<<std::endl;return f;};
  Frame first=settle(0.000001f,4);
  std::string state;priv=obs_source_get_private_settings(fx);state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
  Frame early=settle(.25,4),mid=settle(.5,4),late=settle(.75,4);
  auto* props=obs_source_properties(fx);bool control=props&&obs_properties_get(props,"param_strength")&&obs_properties_get(props,"param_curve");
  bool catalog=false;
  if(props){
    auto* picker=obs_properties_get(props,"preset");unsigned count=0;
    if(picker)for(size_t i=0;i<obs_property_list_item_count(picker);i++){
      std::string label=obs_property_list_item_name(picker,i);
      count+=label.find(vfx?"VFX:":"TFX:")!=std::string::npos;
    }
    catalog=count==(vfx?9:33);obs_properties_destroy(props);
  }
  opts=obs_source_get_settings(fx);double original=obs_data_get_double(opts,"param_strength");double curve=obs_data_get_double(opts,"param_curve");
  obs_data_set_double(opts,"param_strength",0.25);obs_source_update(fx,opts);obs_data_release(opts);
  Frame low=settle(.35,4);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_strength",1.75);obs_source_update(fx,opts);obs_data_release(opts);
  Frame high=settle(.35,4);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_strength",original);obs_data_set_double(opts,"param_curve",0.8);obs_source_update(fx,opts);obs_data_release(opts);
  Frame curved=settle(.5,4);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_curve",curve);obs_source_update(fx,opts);obs_data_release(opts);
  bool maskOK=true;
  if(name=="texture_mask"){
   const char* mask=std::getenv("HS_TFX_MASK");maskOK=mask!=nullptr;
   if(mask){
    opts=obs_source_get_settings(fx);obs_data_set_int(opts,"channel2_type",1);
    obs_data_set_string(opts,"channel2_file",mask);obs_source_update(fx,opts);obs_data_release(opts);
    Frame masked;
    for(int i=0;i<20;i++){masked=settle(.5,4);if(delta(masked,mid)>W*H/3)break;}
    // Grayscale mask has white left half / black right half; B must occupy right half.
    auto pixelEqual=[&](const Frame& f,const Frame& ref,unsigned x,unsigned y){
      size_t n=(y*W+x)*4;return f.size()==ref.size()&&f.size()>n+3&&std::abs(int(f[n])-int(ref[n]))<=1&&std::abs(int(f[n+1])-int(ref[n+1]))<=1&&std::abs(int(f[n+2])-int(ref[n+2]))<=1;
    };
    maskOK=maskOK&&delta(masked,mid)>W*H/3&&pixelEqual(masked,A,W/4,H/2)&&pixelEqual(masked,B,3*W/4,H/2);
    opts=obs_source_get_settings(fx);obs_data_set_int(opts,"channel2_type",0);obs_data_set_string(opts,"channel2_file","");obs_source_update(fx,opts);obs_data_release(opts);
    Frame fallback=settle(.5,8);maskOK=maskOK&&delta(fallback,mid)==0;
    std::cout<<"TFX_MASK input_and_fallback PASS="<<maskOK<<std::endl;
   }
  }
  bool behavior=true;
  if(name=="slice"){
    const auto nearStart=settle(.00002f,5);
    const auto changed=delta(nearStart,A,3);
    behavior=changed==0;
    std::cout<<"TFX_SLICE_START changed="<<changed<<std::endl;
  }
  if(vfx){
   // Repeat the midpoint after a non-monotonic seek; procedural effects
   // must not depend on render history or advance with the wall clock.
   Frame repeated=settle(.5,4);
   behavior=delta(repeated,mid,1)==0;
   auto equalPixel=[&](const Frame&f,const Frame&r,unsigned x,unsigned y){
    if(f.size()!=r.size()||f.size()!=W*H*4)return false;
    size_t i=4*(y*W+x);
    return std::abs(int(f[i])-int(r[i]))<=2&&std::abs(int(f[i+1])-int(r[i+1]))<=2&&std::abs(int(f[i+2])-int(r[i+2]))<=2;
   };
   if(name=="portal"){
    // With refraction and glow disabled: B at the opening, A in the corner.
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_swirl",0);
    obs_data_set_double(opts,"param_ripple",0);obs_data_set_double(opts,"param_rim_gain",0);obs_data_set_double(opts,"param_fringe",0);
    obs_data_set_double(opts,"param_debris",0);obs_source_update(fx,opts);obs_data_release(opts);
    Frame open=settle(.35,4);
    behavior&=equalPixel(open,B,W/2,H/2)&&equalPixel(open,A,2,2);
    // Disable distortion and light to measure the aspect-correct circular
    // aperture along both axes. Limit the radius to fit the shorter side.
    Frame small=settle(.22,4);
    int dx=0,dy=0;
    for(unsigned x=W/2;x<W&&equalPixel(small,B,x,H/2);x++)dx++;
    for(unsigned y=H/2;y<H&&equalPixel(small,B,W/2,y);y++)dy++;
    behavior&=dx>0&&dy>0&&std::abs(dx-dy)<=5;
    std::cout<<"VFX_PORTAL radii="<<dx<<","<<dy<<std::endl;
   }else if(name=="spatial_gallery"){
    Frame nearA=settle(.001f,4),nearB=settle(.999f,4);
    auto nearEndpoint=[&](const Frame& f,const Frame& ref){
      if(f.size()!=ref.size()||f.size()!=W*H*4)return false;
      size_t alphaDiff=0;for(size_t i=3;i<f.size();i+=4)alphaDiff+=f[i]!=ref[i];
      std::cout<<"VFX_SPATIAL endpoint_pixels="<<delta(f,ref,3)<<" alpha_diff="<<alphaDiff<<std::endl;
      return delta(f,ref,3)<W*H/200&&alphaDiff<W*H/200;
    };
    bool continuity=nearEndpoint(nearA,A)&&nearEndpoint(nearB,B);
    behavior&=continuity;
    // Isolate the analytic projection. At midprogress the camera has
    // travelled halfway between equally sized panels and dolly distance
    // is 2.4; spacing is 2.2 panel half-widths.
    opts=obs_source_get_settings(fx);
    obs_data_set_double(opts,"param_panel_tilt",0);
    obs_data_set_double(opts,"param_floor_reflection",0);
    obs_source_update(fx,opts);obs_data_release(opts);
    Frame planar=settle(.5,4);
    auto check=[&](unsigned x,const Frame&source,float panelCenter){
      const float u=(x+.5f)/W,world=1.1f+(u*2-1)*2.4f;
      const float sourceU=(world-panelCenter+1)*.5f;
      unsigned sx=std::min(W-1,unsigned(sourceU*W));
      if(planar.size()!=source.size()||sourceU<0||sourceU>=1)return false;
      size_t d=(H/2*W+x)*4,ref=(H/2*W+sx)*4;
      return std::abs(int(planar[d])-int(source[ref]))<=4&&
        std::abs(int(planar[d+1])-int(source[ref+1]))<=4;
    };
    bool projection=check(W/5,A,0)&&check(4*W/5,B,2.2f);
    auto center=(H/2*W+W/2)*4;
    bool gap=planar.size()==A.size()&&planar[center]<100&&planar[center+1]<100;
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_floor_reflection",1);
    obs_source_update(fx,opts);obs_data_release(opts);
    Frame mirror=settle(.5,4);
    size_t reflected=0,upper=0;
    if(mirror.size()==planar.size())for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
      size_t i=(y*W+x)*4;
      bool changed=std::abs(int(mirror[i])-int(planar[i]))>4||std::abs(int(mirror[i+1])-int(planar[i+1]))>4;
      if(y>H/2)reflected+=changed;else upper+=changed;
    }
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_panel_tilt",30);
    obs_source_update(fx,opts);obs_data_release(opts);
    Frame angled=settle(.5,4);
    bool tilt=delta(angled,mirror)>100;
    behavior&=projection&&gap&&reflected>20&&upper==0&&tilt;
    std::cout<<"VFX_SPATIAL projection="<<projection<<" gap="<<gap<<" reflected="<<reflected<<" upper="<<upper<<" tilt="<<tilt<<std::endl;
   }else if(name=="ember_particles"){
    auto dense=[&](double mix){
      auto* cfg=obs_source_get_settings(fx);
      obs_data_set_double(cfg,"param_particle_mix",mix);
      obs_data_set_double(cfg,"param_particle_life",.65);
      obs_source_update(fx,cfg);obs_data_release(cfg);
      settle(.001f,3);
      auto before=settle(.03f,3);
      Frame live;
      for(int i=2;i<=19;++i)live=settle(i*.05f,2);
      auto nearEnd=settle(.9999f,4);
      auto rewind=settle(.03f,3);
      return std::array<Frame,4>{before,live,nearEnd,rewind};
    };
    auto on=dense(1),off=dense(0);
    auto live=delta(on[1],off[1],3),end=delta(on[2],B,3),rewind=delta(on[0],on[3],3);
    behavior=live>W*H/100&&end==0&&rewind==0;
    std::cout<<"VFX_EMBER_PARTICLES live="<<live<<" end="<<end<<" rewind="<<rewind<<std::endl;
   }else if(name=="ember_dissolve"){
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_edge_gain",0);obs_source_update(fx,opts);obs_data_release(opts);
    Frame noGlow=settle(.5,4);
    size_t changed=delta(mid,noGlow,8);behavior&=changed>50&&changed<W*H/2;
    std::cout<<"VFX_EDGE pixels="<<changed<<std::endl;
   }else if(name=="fracture"){
    // Crack stage retains the outgoing frame away from thin boundaries;
    // later a significant area has revealed exact incoming scene pixels.
    Frame cracked=settle(.10,4),scattered=settle(.70,4);
    size_t intact=0,revealed=0;
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
     intact+=equalPixel(cracked,A,x,y);revealed+=equalPixel(scattered,B,x,y);
    }
    behavior&=intact>W*H/2&&revealed>W*H/8;
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_seed",29);obs_source_update(fx,opts);obs_data_release(opts);
    Frame alternate=settle(.5,4);behavior&=delta(alternate,mid)>W*H/10;
    auto setFracture=[&](const char* key,double val){auto* cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,key,val);obs_source_update(fx,cfg);obs_data_release(cfg);};
    auto* fp=obs_source_properties(fx);
    bool controls=fp&&obs_properties_get(fp,"param_tilt")&&obs_properties_get(fp,"param_thickness")&&obs_properties_get(fp,"param_direction_x")&&obs_properties_get(fp,"param_direction_y")&&obs_properties_get(fp,"param_turbulence")&&obs_properties_get(fp,"param_bounce");
    if(fp)obs_properties_destroy(fp);
    setFracture("param_seed",7);
    setFracture("param_tilt",0);setFracture("param_thickness",0);
    auto flat=settle(.52,4);
    setFracture("param_tilt",1.3);auto tilted=settle(.52,4);
    setFracture("param_thickness",.06);auto thick=settle(.52,4);
    setFracture("param_direction_x",1);auto right=settle(.52,4);
    setFracture("param_direction_x",-1);auto left=settle(.52,4);
    setFracture("param_direction_x",0);setFracture("param_turbulence",.5);auto gust=settle(.52,4);
    setFracture("param_turbulence",0);setFracture("param_gravity",2);setFracture("param_bounce",0);auto fall=settle(.8,4);
    setFracture("param_bounce",.75);auto bounced=settle(.8,4);
    auto earlier=settle(.32,4);(void)earlier;
    bool repeat=bounced==settle(.8,4);
    behavior&=controls&&delta(flat,tilted)>W*H/100&&delta(tilted,thick)>W*H/200&&delta(right,left)>W*H/10&&delta(gust,thick)>W*H/100&&delta(fall,bounced)>W*H/200&&repeat;
    preview("fracture_flat",flat);preview("fracture_tilted",tilted);preview("fracture_thick",thick);preview("fracture_bounce",bounced);
    std::cout<<"VFX_FRACTURE_3D controls="<<controls<<" tilt="<<delta(flat,tilted)<<" thickness="<<delta(tilted,thick)<<" direction="<<delta(right,left)<<" turbulence="<<delta(gust,thick)<<" bounce="<<delta(fall,bounced)<<" repeat="<<repeat<<std::endl;
    std::cout<<"VFX_FRACTURE intact="<<intact<<" revealed="<<revealed<<" seed_delta="<<delta(alternate,mid)<<std::endl;
   }else if(name=="hyperspace"){
    // Cruise center should be a dark tunnel, not a simple crossfade.
    auto i=4*((H/2)*W+W/2);
    behavior&=mid[i]<100&&mid[i+1]<100&&mid[i+2]<100;
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_stretch",.06);obs_source_update(fx,opts);obs_data_release(opts);
    Frame shortStars=settle(.5,4);
    auto bright=[](const Frame&f){size_t n=0;for(size_t i=0;i<f.size();i+=4)n+=f[i+2]>145;return n;};
    behavior&=bright(mid)>bright(shortStars)+30;
    std::cout<<"VFX_STARS short="<<bright(shortStars)<<" long="<<bright(mid)<<std::endl;
   }else if(name=="scan_reveal"){
    opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_scan_gain",0);obs_source_update(fx,opts);obs_data_release(opts);
    Frame plain=settle(.5,4);behavior&=delta(plain,mid)>100;
    behavior&=equalPixel(plain,B,W/8,H/2)&&equalPixel(plain,A,7*W/8,H/2);
    opts=obs_source_get_settings(fx);obs_data_set_int(opts,"param_scan_mode",1);obs_source_update(fx,opts);obs_data_release(opts);
    Frame radial=settle(.35,4);behavior&=equalPixel(radial,B,W/2,H/2)&&equalPixel(radial,A,1,1);
   }
   if(name=="voronoi_assembly"){
      auto set=[&](const char* key,double val){auto* cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,key,val);obs_source_update(fx,cfg);obs_data_release(cfg);};
      auto* props=obs_source_properties(fx);
      behavior=behavior&&props&&obs_properties_get(props,"param_scatter")&&obs_properties_get(props,"param_stagger")&&obs_properties_get(props,"param_spin_direction")&&obs_properties_get(props,"param_edge_shade");
      if(props)obs_properties_destroy(props);
      auto baseline=settle(.42,4);
      set("param_scatter",0);auto noScatter=settle(.42,4);
      set("param_scatter",1.4);auto scattered=settle(.42,4);
      set("param_stagger",0);auto simultaneous=settle(.42,4);
      set("param_stagger",.6);auto staggered=settle(.42,4);
      set("param_spin_direction",-1);auto reverse=settle(.42,4);
      behavior=behavior&&delta(noScatter,scattered)>W*H/100&&delta(simultaneous,staggered)>W*H/100&&delta(staggered,reverse)>W*H/100;
      behavior=behavior&&settle(.001,4)==A&&settle(.999,4)==B;
      preview("voronoi_assembly_reverse",reverse);
   }
   std::cout<<"VFX_BEHAVIOR "<<name<<" PASS="<<behavior<<std::endl;
  }
  Frame last=settle(.999999f,4);
  size_t controlDelta=delta(low,high),curveDelta=delta(mid,curved);
  control=control&&original>0.9&&original<1.1&&std::abs(curve)<.001&&controlDelta>30&&curveDelta>100;
  preview(name+".25",early);preview(name+".50",mid);preview(name+".75",late);
  size_t da=delta(first,A,1),db=delta(last,B,1),ma=delta(mid,A),mb=delta(mid,B),dm=delta(mid,blend),movement=delta(early,late);
  size_t opaque=0;for(size_t i=3;i<mid.size();i+=4)opaque+=mid[i]==255;
  bool distinct=true;
  // Sparse seeks show Ember Particles' underlying dissolve, not its debris.
  if(name!="ember_particles"){
    for(auto&prior:mids)distinct&=delta(prior,mid)>200;
    mids.push_back(mid);
  }
  ++tested;
  bool ok=started&&clock&&state=="succeeded"&&first==A&&last==B&&ma>300&&mb>300&&(name=="fade"?dm<300:dm>300)&&control&&catalog&&maskOK&&behavior&&movement>500&&opaque==W*H&&(distinct||name=="texture_mask");
  std::cout<<"TFX_TRANSITION "<<name<<" state="<<state<<" start_delta="<<da<<" end_delta="<<db<<" mid_A="<<ma<<" mid_B="<<mb<<" mid_crossfade="<<dm<<" motion="<<movement<<" opaque="<<opaque<<" strength_delta="<<controlDelta<<" curve_delta="<<curveDelta<<" control="<<control<<" catalog="<<catalog<<" distinct="<<distinct<<" PASS="<<ok<<std::endl;
  all&=ok;obs_set_output_source(0,nullptr);obs_source_dec_showing(fx);obs_transition_clear(fx);obs_source_remove(fx);obs_source_release(fx);drainUI();obs_wait_for_destroy_queue();
 }
 obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_remove(a);obs_source_remove(b);obs_source_release(a);obs_source_release(b);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 all=all&&tested>0;std::cout<<"TFX_TRANSITION_TOTAL tested="<<tested<<" PASS="<<all<<std::endl;return all?0:1;
}
