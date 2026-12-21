// Isolated render probe with a real plugin filter and real libobs GPU readback.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <filesystem>
#include <chrono>
#include <thread>
#include <iostream>
#include <vector>
#include <set>
#include <cmath>
#include <cstring>
#include <algorithm>
using namespace std::chrono_literals;
namespace fs = std::filesystem;
constexpr uint32_t W = 160, H = 90;
static bool adaptiveSharpen = false, posterize = false, colorAdjust = false;
struct TestSource {
	gs_texture_t *texture = nullptr;
};
const char *source_name(void *)
{
	return "Controlled video for import probe";
}
uint32_t source_w(void *)
{
	return W;
}
uint32_t source_h(void *)
{
	return H;
}
void *source_create(obs_data_t *, obs_source_t *)
{
	auto *s = new TestSource;
	std::vector<uint8_t> pixels(W * H * 4, 255);
	for (uint32_t y = 0; y < H; ++y)
		for (uint32_t x = 0; x < W; ++x) {
			size_t i = (y * W + x) * 4;
			pixels[i] = uint8_t(255 * x / W);
			pixels[i + 1] = uint8_t(255 * y / H);
			pixels[i + 2] = 65;
            if (adaptiveSharpen || posterize || colorAdjust) {
                // Opaque, asymmetric and non-linear fixture: a ramp alone
                // cannot distinguish sharpening from a pass-through shader.
                pixels[i] = uint8_t(20 + (x * 11 + y * 7 + (x % 5) * 19) % 210);
                pixels[i+1] = uint8_t(15 + (x * 3 + y * 13 + (y % 7) * 11) % 220);
                pixels[i+2] = uint8_t(30 + (x * 5 + y * 17 + ((x+y)%3)*23) % 195);
            }
		}
	const uint8_t *data = pixels.data();
	obs_enter_graphics();
	s->texture = gs_texture_create(W, H, GS_RGBA, 1, &data, GS_DYNAMIC);
	obs_leave_graphics();
	return s;
}
void source_destroy(void *o)
{
	auto *s = (TestSource *)o;
	obs_enter_graphics();
	if (s->texture)
		gs_texture_destroy(s->texture);
	obs_leave_graphics();
	delete s;
}
void source_render(void *o, gs_effect_t *)
{
	auto *s = (TestSource *)o;
	if (s && s->texture)
		obs_source_draw(s->texture, 0, 0, W, H, false);
}
obs_source_info source_info{.id = "shader_corpus_test_image",
			    .type = OBS_SOURCE_TYPE_INPUT,
			    .output_flags = OBS_SOURCE_VIDEO,
			    .get_name = source_name,
			    .create = source_create,
			    .destroy = source_destroy,
			    .get_width = source_w,
			    .get_height = source_h,
			    .video_render = source_render};
struct Result {
    std::vector<uint8_t> pixels;
	size_t distinct = 0;
	float mean = 0;
	float mean_difference = 0;
	size_t nonzero = 0;
};
Result render(obs_source_t *source)
{
	Result out;
	obs_enter_graphics();
	auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	auto *stage = gs_stagesurface_create(W, H, GS_RGBA);
	if (target && stage && gs_texrender_begin(target, W, H)) {
		gs_projection_push();
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0, float(W), 0, float(H), -100, 100);
		obs_source_video_render(source);
		gs_matrix_pop();
		gs_projection_pop();
		gs_texrender_end(target);
		if (auto *tex = gs_texrender_get_texture(target)) {
			gs_stage_texture(stage, tex);
			uint8_t *data = nullptr;
			uint32_t pitch = 0;
			if (gs_stagesurface_map(stage, &data, &pitch)) {
                out.pixels.resize(W*H*4);
                for (uint32_t y=0;y<H;++y)
                    std::memcpy(out.pixels.data()+y*W*4,data+y*pitch,W*4);

				uint64_t sum = 0, difference = 0;
				std::set<uint32_t> bins;
				for (uint32_t y = 0; y < H; y += 3)
					for (uint32_t x = 0; x < W; x += 3) {
						const uint8_t *pixel = data + y * pitch + x * 4;
						sum += unsigned(pixel[0]) + pixel[1] + pixel[2];
						difference += std::abs(int(pixel[0]) - int(255 * x / W)) +
							      std::abs(int(pixel[1]) - int(255 * y / H)) +
							      std::abs(int(pixel[2]) - 65);
						bins.insert((uint32_t(pixel[0] >> 4) << 8) |
							    (uint32_t(pixel[1] >> 4) << 4) | (uint32_t(pixel[2] >> 4)));
						if (pixel[0] || pixel[1] || pixel[2])
							out.nonzero++;
					}
				out.mean = float(sum) / float(((H + 2) / 3) * ((W + 2) / 3) * 3);
				out.mean_difference = float(difference) / float(((H + 2) / 3) * ((W + 2) / 3) * 3);
				out.distinct = bins.size();
				gs_stagesurface_unmap(stage);
			}
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
	return out;
}
// Independent CPU oracle for Szion's documented five-tap adaptive
// sharpen. Compute from actual dry readback to avoid orientation guesses.
bool sharpen_matches(const Result& dry,const Result& actual,double strength)
{
    if(dry.pixels.size()!=W*H*4||actual.pixels.size()!=dry.pixels.size())return false;
    auto sample=[&](int x,int y,int k){
        x=std::clamp(x,0,int(W)-1);y=std::clamp(y,0,int(H)-1);
        return double(dry.pixels[(y*W+x)*4+k])/255.0;
    };
    int worst=0;size_t changed=0,outliers=0,alphaChanged=0;
    for(int y=0;y<int(H);++y)for(int x=0;x<int(W);++x){
        size_t i=(y*W+x)*4;
        for(int k=0;k<3;++k){
            const double c=sample(x,y,k),n=sample(x,y-1,k),s=sample(x,y+1,k),
                e=sample(x+1,y,k),w=sample(x-1,y,k);
            const double lo=std::min({c,n,s,e,w}),hi=std::max({c,n,s,e,w});
            const double limit=std::max(hi-lo,.001)*.5;
            const double d=std::clamp(c-(n+s+e+w)*.25,-limit,limit);
            const int expected=int(std::lround(255*std::clamp(c+d*strength*1.5,lo,hi)));
            int error=std::abs(expected-int(actual.pixels[i+k]));
            worst=std::max(worst,error);outliers+=error>2;
            changed+=std::abs(int(dry.pixels[i+k])-int(actual.pixels[i+k]))>2;
        }
        alphaChanged+=dry.pixels[i+3]!=actual.pixels[i+3];
    }
    std::cout<<"ADAPTIVE_SHARPEN strength="<<strength<<" max_delta="<<worst
             <<" outliers="<<outliers<<" changed="<<changed<<" alpha_changed="<<alphaChanged<<"\n";
    return outliers==0&&alphaChanged==0&&(strength==0?changed==0:changed>W*H/4);
}
bool scalar_matches(const Result& dry,const Result& actual,double levels,
                    double brightness,double contrast,double saturation,double warmth)
{
    if(dry.pixels.size()!=W*H*4||actual.pixels.size()!=dry.pixels.size())return false;
    int worst=0;size_t changed=0,outliers=0,alphaChanged=0;
    for(size_t i=0;i<dry.pixels.size();i+=4){
        double rgb[3];
        for(int k=0;k<3;++k)rgb[k]=double(dry.pixels[i+k])/255.0;
        if(posterize){
            for(auto& c:rgb)c=std::floor(c*(levels-1)+.5)/(levels-1);
        }else{
            for(auto& c:rgb)c=(c-.5)*contrast+.5+brightness;
            double luma=.2126*rgb[0]+.7152*rgb[1]+.0722*rgb[2];
            for(auto& c:rgb)c=luma+(c-luma)*saturation;
            rgb[0]+=warmth*.08;rgb[1]+=warmth*.015;rgb[2]-=warmth*.08;
        }
        for(int k=0;k<3;++k){
            int expected=int(std::lround(255*std::clamp(rgb[k],0.0,1.0)));
            int error=std::abs(expected-int(actual.pixels[i+k]));
            worst=std::max(worst,error);outliers+=error>2;
            changed+=std::abs(int(dry.pixels[i+k])-int(actual.pixels[i+k]))>2;
        }
        alphaChanged+=dry.pixels[i+3]!=actual.pixels[i+3];
    }
    const bool neutral=!posterize&&brightness==0&&contrast==1&&saturation==1&&warmth==0;
    std::cout<<"MANIFEST_PIXELS "<<(posterize?"posterize":"color-adjust")<<" levels="<<levels
             <<" brightness="<<brightness<<" contrast="<<contrast<<" saturation="<<saturation
             <<" warmth="<<warmth<<" max_delta="<<worst<<" outliers="<<outliers
             <<" changed="<<changed<<" alpha_changed="<<alphaChanged<<"\n";
    return outliers==0&&alphaChanged==0&&(neutral?changed==0:changed>W*H/4);
}
// Dense independent curve sampling, not a repeat of the cubic solver.
bool bezier_matches(const Result& actual)
{
    if (actual.pixels.size() != W*H*4) return false;
    const double x[] = {.08, -.08, .65, .12};
    const double y[] = {.10, .10, .52, .13};
    bool ok = true;
    for (int n = 0; n < 4; ++n) {
        double distance2 = 1.0;
        for (int i = 0; i <= 65536; ++i) {
            double t = i / 65536.0;
            double dx = -.4 + .8 * t - x[n];
            double dy = (n == 3 ? 0.0 : 2.0*t*(1.0-t)) - y[n];
            distance2 = std::min(distance2, dx*dx + dy*dy);
        }
        const auto* p = &actual.pixels[((H/2)*W + 20 + 40*n)*4];
        double measured = (p[0]*256u + p[1])/65535.0;
        double expected = std::sqrt(distance2);
        std::cout << "ELASTIC_WHIP fixture=" << n << " gpu=" << measured
                  << " reference=" << expected << " valid=" << int(p[2]) << "\n";
        ok &= p[2] == 255 && p[3] == 255 && std::abs(measured-expected) <= .0001;
    }
    return ok;
}
int main(int argc, char **argv)
{
	if (argc != 4 && argc != 5)
		return 2;
    adaptiveSharpen=argc==5&&std::string(argv[4])=="--adaptive-sharpen";
    posterize=argc==5&&std::string(argv[4])=="--posterize";
    colorAdjust=argc==5&&std::string(argv[4])=="--color-adjust";
    const bool elasticWhip=argc==5&&std::string(argv[4])=="--elastic-whip";
    if(argc==5&&!adaptiveSharpen&&!posterize&&!colorAdjust&&!elasticWhip)return 2;
	if (!obs_startup("en-US", nullptr, nullptr))
		return 2;
	obs_video_info video{};
	video.graphics_module = "libobs-opengl";
	video.fps_num = 30;
	video.fps_den = 1;
	video.base_width = W;
	video.base_height = H;
	video.output_width = W;
	video.output_height = H;
	video.output_format = VIDEO_FORMAT_RGBA;
	video.scale_type = OBS_SCALE_DISABLE;
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
		return 2;
	obs_register_source(&source_info);
	obs_module_t *module = nullptr;
	if (obs_open_module(&module, argv[1], argv[2]) != MODULE_SUCCESS || !obs_init_module(module))
		return 2;
	char *dirRaw = obs_module_get_config_path(module, "builder-applied");
	if (!dirRaw)
		return 2;
	fs::path dir(dirRaw);
	bfree(dirRaw);
	fs::create_directories(dir);
	bool ok = true;
	for (int n = 3; n < 4; ++n) {
		std::string managedName = "abcdef01-0000-0000-0000-000000000000.effect";
		fs::copy_file(argv[n], dir / managedName, fs::copy_options::overwrite_existing);
		std::string logical = "managed/builder-applied/" + managedName;
		auto *source = obs_source_create("shader_corpus_test_image", "Corpus frame", nullptr, nullptr);
        Result dry;
        if(adaptiveSharpen||posterize||colorAdjust)dry=render(source);
		auto *filter = obs_source_create("hypershader_filter", "Corpus fixture", nullptr, nullptr);
		obs_source_filter_add(source, filter);
		obs_source_inc_showing(source);
		auto *privateData = obs_source_get_private_settings(filter);
		obs_data_set_string(privateData, "hypershader_builder_compile_path", logical.c_str());
		obs_data_set_string(privateData, "hypershader_builder_compile_state", "pending");
		obs_data_set_string(privateData, "hypershader_builder_compile_error", "");
		obs_data_release(privateData);
		auto *settings = obs_source_get_settings(filter);
		obs_data_set_int(settings, "preset", 1);
		obs_data_set_int(settings, "preset_schema", 2);
		obs_data_set_string(settings, "shader_file", logical.c_str());
		obs_source_update(filter, settings);
		obs_data_release(settings);
		std::string state = "timeout", error = "";
		for (int tries = 0; tries < 100; ++tries) {
			std::this_thread::sleep_for(40ms);
			auto *priv = obs_source_get_private_settings(filter);
			state = obs_data_get_string(priv, "hypershader_builder_compile_state");
			error = obs_data_get_string(priv, "hypershader_builder_compile_error");
			obs_data_release(priv);
			if (state == "succeeded" || state == "failed")
				break;
		}
		Result a = render(source);
		std::cout << "RENDER file=" << fs::path(argv[n]).filename() << " compile=" << state
			  << " bins=" << a.distinct << " mean=" << a.mean << " nonzero=" << a.nonzero
			  << " input_delta=" << a.mean_difference << "\n";
        if(elasticWhip){
            ok &= state == "succeeded" && bezier_matches(a);
        }else if(adaptiveSharpen){
            if(state!="succeeded")std::cerr<<"Adaptive Sharpen compile failed: "<<error<<"\n";
            ok &= state=="succeeded";
            ok &= sharpen_matches(dry,a,0.45); // manifest default before any control edit
            for(double strength:{0.0,0.45,1.5}){
                auto* cfg=obs_source_get_settings(filter);
                obs_data_set_double(cfg,"param_strength",strength);
                obs_source_update(filter,cfg);obs_data_release(cfg);
                std::this_thread::sleep_for(200ms);
                ok &= sharpen_matches(dry,render(source),strength);
            }
        }else if(posterize||colorAdjust){
            ok &= state=="succeeded";
            ok &= scalar_matches(dry,a,6,0,1,1,0);
            auto set=[&](double levels,double brightness,double contrast,double saturation,double warmth){
                auto* cfg=obs_source_get_settings(filter);
                if(posterize)obs_data_set_double(cfg,"param_sz_levels",levels);
                else{
                    obs_data_set_double(cfg,"param_sz_brightness",brightness);
                    obs_data_set_double(cfg,"param_sz_contrast",contrast);
                    obs_data_set_double(cfg,"param_sz_saturation",saturation);
                    obs_data_set_double(cfg,"param_sz_warmth",warmth);
                }
                obs_source_update(filter,cfg);obs_data_release(cfg);
                std::this_thread::sleep_for(200ms);
                ok &= scalar_matches(dry,render(source),levels,brightness,contrast,saturation,warmth);
            };
            if(posterize){set(2,0,1,1,0);set(16,0,1,1,0);set(32,0,1,1,0);}
            else{set(6,.15,1.2,.5,.6);set(6,-.2,.75,1.8,-.8);set(6,0,1,1,0);}
        }else{
		ok &= state == "succeeded" && a.distinct >= 5 && a.nonzero > 0 && a.mean_difference > 2;
        }
		obs_source_dec_showing(source);
		obs_source_filter_remove(source, filter);
		obs_source_release(filter);
		obs_source_release(source);
	}
	obs_shutdown();
	std::cout << "CORPUS_PIXEL_PASS=" << ok << "\n";
	return ok ? 0 : 1;
}
