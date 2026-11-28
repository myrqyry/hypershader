// Real libobs probe: pulsed PCM -> hypershader audio worker -> beat uniforms -> pixels.
// R=audio_level, G=audio_envelope, B=audio_beat. Asserts nonzero onsets and a clean
// fallback to zero during silence. No plugin mocks; reads back real GPU frames.
// The shader must live under the supplied data directory: the loader rejects paths
// outside it as a security measure.
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <vector>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
#include <mutex>

constexpr unsigned W = 128, H = 128;
using Frame = std::vector<uint8_t>;
struct TestSource { gs_texture_t *texture = nullptr; };
static TestSource *active = nullptr;

static const char *source_name(void *) { return "Beat fixture"; }
static uint32_t source_width(void *) { return W; }
static uint32_t source_height(void *) { return H; }

static void *source_create(obs_data_t *, obs_source_t *)
{
	auto *s = new TestSource();
	obs_enter_graphics();
	uint8_t blank[W * H * 4] = {0};
	for (size_t i = 3; i < sizeof(blank); i += 4)
		blank[i] = 255;
	const uint8_t *rows[1] = {blank};
	s->texture = gs_texture_create(W, H, GS_RGBA, 1, rows, 0);
	obs_leave_graphics();
	active = s;
	return s;
}

static void source_destroy(void *p)
{
	auto *s = static_cast<TestSource *>(p);
	obs_enter_graphics();
	if (s && s->texture)
		gs_texture_destroy(s->texture);
	obs_leave_graphics();
	if (active == s)
		active = nullptr;
	delete s;
}

static void source_render(void *data, gs_effect_t *)
{
	auto *s = static_cast<TestSource *>(data);
	if (s && s->texture)
		obs_source_draw(s->texture, 0, 0, W, H, false);
}

static obs_source_info fixture_info = {
	.id = "hyper_beat_fixture",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_AUDIO,
	.get_name = source_name,
	.create = source_create,
	.destroy = source_destroy,
	.get_width = source_width,
	.get_height = source_height,
	.video_render = source_render,
};

static Frame render(obs_source_t *source)
{
	Frame frame;
	obs_enter_graphics();
	auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	auto *stage = gs_stagesurface_create(W, H, GS_RGBA);
	if (target && stage && gs_texrender_begin(target, W, H)) {
		gs_projection_push();
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0, float(W), 0, float(H), -100, 100);
		struct vec4 clear = {0, 0, 0, 0};
		gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
		obs_source_video_render(source);
		gs_matrix_pop();
		gs_projection_pop();
		gs_texrender_end(target);
		if (auto *tex = gs_texrender_get_texture(target)) {
			gs_stage_texture(stage, tex);
			uint8_t *data = nullptr;
			uint32_t pitch = 0;
			if (gs_stagesurface_map(stage, &data, &pitch)) {
				frame.resize(W * H * 4);
				for (unsigned y = 0; y < H; y++)
					std::memcpy(frame.data() + y * W * 4, data + y * pitch, W * 4);
				gs_stagesurface_unmap(stage);
			}
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
	return frame;
}

// Same native PCM fixture, with realistic monotonic half-second pulses
// and explicit teardown for the new tempo regression.
static std::mutex uiMutex;
static std::vector<std::pair<obs_task_t,void*>> uiTasks;
static void queueUI(obs_task_t task,void*arg,bool wait){
 if(wait)std::abort();std::lock_guard<std::mutex> lock(uiMutex);uiTasks.emplace_back(task,arg);
}
static void drainUI(){
 std::vector<std::pair<obs_task_t,void*>> local;
 {std::lock_guard<std::mutex> lock(uiMutex);local.swap(uiTasks);}
 for(auto&t:local)t.first(t.second);
}
static bool tempoFixture(obs_source_t*source,obs_source_t*filter){
 using namespace std::chrono;
 const auto start=steady_clock::now();
 auto deadline=start;
 double phase=0;
 auto frame=[&](bool pcm){
  if(pcm){
   const double elapsed=duration<double>(steady_clock::now()-start).count();
   bool tone=std::fmod(elapsed,.5)<.065;
   std::array<float,1024> l{};
   for(auto&v:l){v=tone?.7f*std::sin(phase):0;phase+=6.283185307179586*94./48000.;if(phase>6.283185307179586)phase-=6.283185307179586;}
   obs_source_audio a{};a.frames=l.size();a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.timestamp=os_gettime_ns();
   a.data[0]=a.data[1]=reinterpret_cast<const uint8_t*>(l.data());obs_source_output_audio(source,&a);
  }
  drainUI();auto f=render(source);deadline+=milliseconds(21);
  if(deadline<steady_clock::now())deadline=steady_clock::now();
  std::this_thread::sleep_until(deadline);
  return f;
 };
 auto rate=[&](int n){auto*s=obs_source_get_settings(filter);obs_data_set_int(s,"perf_tempo_rate",n);obs_source_update(filter,s);obs_data_release(s);};
 auto measure=[&](int frames,double min,double max){
  int count=0,phaseLow=255,phaseHigh=0;
  for(int i=0;i<frames;i++){
   auto f=frame(true);
   calldata_t cd;calldata_init(&cd);
   bool called=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_tempo_status",&cd);
   double bpm=calldata_float(&cd,"bpm"),confidence=calldata_float(&cd,"confidence");
   if(i>12&&called&&calldata_bool(&cd,"valid")&&confidence>=.66&&bpm>=min&&bpm<=max&&f.size()==W*H*4&&
      std::abs(double(f[0])-bpm*255/480)<3){
    ++count;phaseLow=std::min(phaseLow,int(f[1]));phaseHigh=std::max(phaseHigh,int(f[1]));
   }
   calldata_free(&cd);
  }
  std::printf("TEMPO_PCM range=%.0f:%.0f valid=%d phase=%d:%d\n",min,max,count,phaseLow,phaseHigh);
  return count>=15&&phaseHigh-phaseLow>75;
 };
 // Let the actual onset estimator acquire the pulse train.
 for(int i=0;i<175;i++)frame(true);
 bool normal=measure(65,100,145);
 rate(0);bool half=measure(80,50,72.5);
 rate(2);bool twice=measure(65,200,290);
 for(int i=0;i<24;i++)frame(false);
 auto f=frame(false);
 calldata_t cd;calldata_init(&cd);
 bool stale=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_tempo_status",&cd)&&!calldata_bool(&cd,"valid")&&f.size()==W*H*4&&f[0]<=2&&f[1]<=2&&f[2]<=2;
 calldata_free(&cd);
 const bool ok=normal&&half&&twice&&stale;
 std::printf("TEMPO_PCM_PROBE normal=%d half=%d double=%d stale=%d PASS=%d\n",normal,half,twice,stale,ok);
 return ok;
}
static bool spectralFixture(obs_source_t*source,obs_source_t*filter,unsigned rate){
 double phase=0;
 auto sample=[&](double hz,bool send=true){
  std::array<float,1024> pcm{};
  for(auto&v:pcm){v=hz>0?.7f*std::sin(phase):0.f;phase+=6.283185307179586*hz/rate;}
  obs_source_audio a{};a.frames=pcm.size();a.samples_per_sec=rate;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.timestamp=os_gettime_ns();
  a.data[0]=a.data[1]=reinterpret_cast<const uint8_t*>(pcm.data());if(send)obs_source_output_audio(source,&a);
  drainUI();auto f=render(source);std::this_thread::sleep_for(std::chrono::milliseconds(22));return f;
 };
 auto at=[](const Frame&f,unsigned y,unsigned channel){return f.size()==W*H*4?int(f[4*(y*W+W/2)+channel]):-1;};
 bool ok=true;
 for(double hz:{220.,440.,6000.}){
  Frame f;for(int i=0;i<60;i++)f=sample(hz);
  const double centroid=at(f,H/4,0)*8000./255.,rolloff=at(f,H/4,1)*8000./255.,pitch=at(f,H/4,2)*500./255.;
  const bool descriptor=std::abs(centroid-hz)<65&&std::abs(rolloff-hz)<100&&at(f,3*H/4,0)>250;
  const bool pitched=(hz>500?at(f,3*H/4,1)<=2&&pitch<4:(std::abs(pitch-hz)<6&&at(f,3*H/4,1)>250&&std::abs(at(f,3*H/4,2)-at(f,H/4,2))<=2));
  printf("SPECTRAL_PCM hz=%.0f centroid=%.1f rolloff=%.1f pitch=%.1f descriptors=%d pitch_ok=%d PASS=%d\n",hz,centroid,rolloff,pitch,descriptor,pitched,descriptor&&pitched);
  ok&=descriptor&&pitched;
 }
 Frame f;for(int i=0;i<35;i++)f=sample(0);
 bool silence=at(f,H/4,0)<=2&&at(f,H/4,1)<=2&&at(f,H/4,2)<=2&&at(f,3*H/4,0)<=2&&at(f,3*H/4,1)<=2;
 for(int i=0;i<50;i++)f=sample(440);
 bool reacquired=at(f,3*H/4,0)>250&&at(f,3*H/4,1)>250;
 for(int i=0;i<30;i++)f=sample(0,false);
 bool stale=at(f,H/4,0)<=2&&at(f,H/4,1)<=2&&at(f,H/4,2)<=2&&at(f,3*H/4,0)<=2&&at(f,3*H/4,1)<=2;
 printf("SPECTRAL_LIFECYCLE silence=%d reacquired=%d stale=%d PASS=%d\n",silence,reacquired,stale,silence&&reacquired&&stale);
 return ok&&silence&&reacquired&&stale;
}
static bool bassFixture(obs_source_t*source,obs_source_t*filter,unsigned rate){
 double phase=0;
 auto sample=[&](double hz,bool send=true){
  std::array<float,1024> pcm{};
  for(auto&v:pcm){v=hz>0?.7f*std::sin(phase):0.f;phase+=6.283185307179586*hz/rate;}
  obs_source_audio a{};a.frames=pcm.size();a.samples_per_sec=rate;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.timestamp=os_gettime_ns();
  a.data[0]=a.data[1]=reinterpret_cast<const uint8_t*>(pcm.data());if(send)obs_source_output_audio(source,&a);
  drainUI();auto f=render(source);std::this_thread::sleep_for(std::chrono::milliseconds(24));return f;
 };
 auto at=[](const Frame&f,unsigned y,unsigned channel){return f.size()==W*H*4?int(f[4*(y*W+W/2)+channel]):-1;};
 bool ok=true;
 unsigned expected=0;
 for(double hz:{35.,65.,105.,180.}){
  Frame f;for(int i=0;i<42;i++)f=sample(hz);
  int b[]={at(f,H/4,0),at(f,H/4,1),at(f,H/4,2),at(f,3*H/4,0)};
  bool good=at(f,3*H/4,1)>250&&b[expected]>150&&b[expected]<205;
  for(unsigned i=0;i<4;i++)if(i!=expected)good&=b[i]<15;
  printf("BASS_PCM rate=%u hz=%.0f bands=%d,%d,%d,%d valid=%d PASS=%d\n",rate,hz,b[0],b[1],b[2],b[3],at(f,3*H/4,1),good);
  ++expected;ok&=good;
 }
 Frame f;for(int i=0;i<35;i++)f=sample(1000);
 bool fast=at(f,3*H/4,2)>20&&at(f,H/4,0)<5&&at(f,H/4,1)<5&&at(f,H/4,2)<5&&at(f,3*H/4,0)<5&&at(f,3*H/4,1)>250;
 for(int i=0;i<35;i++)f=sample(0);
 bool quiet=at(f,H/4,0)<=2&&at(f,H/4,1)<=2&&at(f,H/4,2)<=2&&at(f,3*H/4,0)<=2&&at(f,3*H/4,1)>250;
 for(int i=0;i<35;i++)f=sample(65);
 bool reacquired=at(f,H/4,1)>150;
 for(int i=0;i<25;i++)f=sample(0,false);
 bool stale=at(f,H/4,0)<=2&&at(f,H/4,1)<=2&&at(f,H/4,2)<=2&&at(f,3*H/4,0)<=2&&at(f,3*H/4,1)<=2;
 printf("BASS_LIFECYCLE fast=%d quiet=%d reacquired=%d stale=%d PASS=%d\n",fast,quiet,reacquired,stale,fast&&quiet&&reacquired&&stale);
 return ok&&fast&&quiet&&reacquired&&stale;
}
int main(int argc, char **argv)
{
	if (argc < 4) {
		std::fprintf(stderr, "usage: %s <module> <data> <effect>\n", argv[0]);
		return 2;
	}
	if (!obs_startup("en-US", nullptr, nullptr))
		return 3;
    const bool tempoMode=argc>4&&!strcmp(argv[4],"tempo");
    const bool holdMode=argc>4&&!strcmp(argv[4],"hold");
    const bool spectralMode=argc>4&&!strcmp(argv[4],"spectral");
    const bool bassMode=argc>4&&!strcmp(argv[4],"bass");
    if(tempoMode||holdMode||spectralMode||bassMode)obs_set_ui_task_handler(queueUI);
	obs_audio_info audio{};
	audio.samples_per_sec = (spectralMode||bassMode)&&std::getenv("HS_TEST_44100")?44100:48000;
	audio.speakers = SPEAKERS_STEREO;
	if (!obs_reset_audio(&audio))
		return 4;
	obs_video_info vid{};
	vid.graphics_module = "libobs-opengl";
	vid.fps_num = 30;
	vid.fps_den = 1;
	vid.base_width = W;
	vid.base_height = H;
	vid.output_width = W;
	vid.output_height = H;
	vid.output_format = VIDEO_FORMAT_RGBA;
	vid.scale_type = OBS_SCALE_DISABLE;
	if (obs_reset_video(&vid) != OBS_VIDEO_SUCCESS)
		return 5;
	obs_register_source(&fixture_info);
	obs_module_t *module = nullptr;
	if (obs_open_module(&module, argv[1], argv[2]) != MODULE_SUCCESS || !obs_init_module(module))
		return 6;

	auto *source = obs_source_create("hyper_beat_fixture", "Beat fixture", nullptr, nullptr);
	auto *settings = obs_data_create();
	obs_data_set_string(settings, "shader_file", argv[3]);
	obs_data_set_bool(settings, "enable_sound", true);
	obs_data_set_string(settings, "audio_source", "Beat fixture");
	obs_data_set_bool(settings, "audio_debug", false);
	obs_data_set_bool(settings, "audio_test_tone", false);
	obs_data_set_int(settings, "input_mode", 0);
	obs_data_set_int(settings, "audio_fft_size", 1024);
	obs_data_set_int(settings, "audio_window_type", 1);
	obs_data_set_double(settings, "speed", 0.0);
    if(holdMode)obs_data_set_double(settings,"audio_smoothing",1.);
	auto *filter = obs_source_create("hypershader_filter", "Beat probe", settings, nullptr);
	obs_data_release(settings);
	if (!source || !filter)
		return 7;
	obs_source_filter_add(source, filter);
	obs_source_inc_showing(source);
	obs_set_output_source(0, source);

 if(tempoMode||spectralMode||bassMode){
  const bool ok=bassMode?bassFixture(source,filter,audio.samples_per_sec):spectralMode?spectralFixture(source,filter,audio.samples_per_sec):tempoFixture(source,filter);
  obs_set_output_source(0,nullptr);obs_source_dec_showing(source);
  obs_source_filter_remove(source,filter);obs_source_remove(filter);obs_source_release(filter);
  obs_source_remove(source);obs_source_release(source);drainUI();obs_wait_for_destroy_queue();drainUI();obs_shutdown();
  return ok?0:1;
 }

	// Pulse: 4 frames of tone, 7 frames of silence, repeated. Onsets must fire.
	int maxR = 0, maxG = 0, maxB = 0;
	double phase = 0.0;
	const double two_pi = 6.283185307179586;
	for (int f = 0; f < 120; f++) {
		const bool tone = (f % 11) < 4;
		std::array<float, 2048> l{}, r{};
		for (size_t j = 0; j < l.size(); j++) {
			float s = tone ? 0.70f * std::sin(phase) : 0.0f;
			l[j] = s;
			r[j] = s;
			phase += two_pi * 440.0 / 48000.0;
			if (phase > two_pi)
				phase -= two_pi;
		}
		obs_source_audio pcm{};
		pcm.frames = uint32_t(l.size());
		pcm.samples_per_sec = 48000;
		pcm.speakers = SPEAKERS_STEREO;
		pcm.format = AUDIO_FORMAT_FLOAT_PLANAR;
		pcm.timestamp = os_gettime_ns();
		pcm.data[0] = reinterpret_cast<const uint8_t *>(l.data());
		pcm.data[1] = reinterpret_cast<const uint8_t *>(r.data());
		obs_source_output_audio(source, &pcm);

		Frame fr = render(source);
		if (fr.size() == W * H * 4) {
			for (unsigned y = 0; y < H; y++) {
				for (unsigned x = 0; x < W; x++) {
					size_t i = (y * W + x) * 4;
					if (fr[i + 0] > maxR) maxR = fr[i + 0];
					if (fr[i + 1] > maxG) maxG = fr[i + 1];
					if (fr[i + 2] > maxB) maxB = fr[i + 2];
				}
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(21));
	}

	// Long silence afterwards: the envelope and impulse must fall back to zero.
	int silR = 0, silG = 0, silB = 0;
	for (int f = 0; f < 60; f++) {
		std::array<float, 2048> l{}, r{};
		obs_source_audio pcm{};
		pcm.frames = uint32_t(l.size());
		pcm.samples_per_sec = 48000;
		pcm.speakers = SPEAKERS_STEREO;
		pcm.format = AUDIO_FORMAT_FLOAT_PLANAR;
		pcm.timestamp = os_gettime_ns();
		pcm.data[0] = reinterpret_cast<const uint8_t *>(l.data());
		pcm.data[1] = reinterpret_cast<const uint8_t *>(r.data());
		obs_source_output_audio(source, &pcm);
		Frame fr = render(source);
		if (f >= 50 && fr.size() == W * H * 4) {
			silR = silG = silB = 0;
			for (size_t i = 0; i < fr.size(); i += 4) {
				if (fr[i + 0] > silR) silR = fr[i + 0];
				if (fr[i + 1] > silG) silG = fr[i + 1];
				if (fr[i + 2] > silB) silB = fr[i + 2];
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(21));
	}

    if(holdMode){
        auto*props=obs_source_properties(filter);
        auto*control=obs_properties_get(props,"audio_smoothing");
        bool property=control&&obs_property_visible(control)&&obs_property_get_type(control)==OBS_PROPERTY_FLOAT;
        obs_properties_destroy(props);
        bool held=maxR<=2&&maxG>8&&maxB>8&&silG<=2&&silB<=2;
        auto*s=obs_source_get_settings(filter);
        obs_data_set_double(s,"audio_smoothing",0.);obs_source_update(filter,s);obs_data_release(s);
        int released=0;
        for(int f=0;f<50;f++){
            std::array<float,1024> samples{};
            for(auto&v:samples){v=.7f*std::sin(phase);phase+=two_pi*440./48000.;}
            obs_source_audio pcm{};pcm.frames=samples.size();pcm.samples_per_sec=48000;pcm.speakers=SPEAKERS_STEREO;
            pcm.format=AUDIO_FORMAT_FLOAT_PLANAR;pcm.timestamp=os_gettime_ns();
            pcm.data[0]=pcm.data[1]=reinterpret_cast<const uint8_t*>(samples.data());
            obs_source_output_audio(source,&pcm);
            drainUI();auto frame=render(source);
            if(!frame.empty())released=std::max(released,int(frame[0]));
            std::this_thread::sleep_for(std::chrono::milliseconds(22));
        }
        bool ok=property&&held&&released>8;
        std::printf("VISUAL_SMOOTHING property=%d held_level=%d envelope=%d beat=%d released_level=%d PASS=%d\n",property,maxR,maxG,maxB,released,ok);
        obs_set_output_source(0,nullptr);obs_source_dec_showing(source);
        obs_source_filter_remove(source,filter);obs_source_remove(filter);obs_source_release(filter);
        obs_source_remove(source);obs_source_release(source);drainUI();obs_wait_for_destroy_queue();drainUI();obs_shutdown();
        return ok?0:1;
    }

	const bool pass = maxR > 8 && maxG > 8 && maxB > 8 && silG <= 2 && silB <= 2;
	std::printf("BEAT_PROBE max_level=%d max_envelope=%d max_beat=%d "
		    "silence_level=%d silence_envelope=%d silence_beat=%d PASS=%d\n",
		    maxR, maxG, maxB, silR, silG, silB, pass);
	std::fflush(stdout);

	/* Exit without libobs source teardown: this probe's result is already
	 * reported, and the plugin's audio-source stop path has a pre-existing
	 * teardown race that is unrelated to what is being measured here. */
	std::_Exit(pass ? 0 : 1);
}
