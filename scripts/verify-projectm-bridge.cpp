// Real projectM 4.1.8 -> independent EGL context -> native OBS graphics proof.
// Original visual presets and numeric PCM fixtures, no media or audio output.
// This executable is not a plugin, product source, background service or
// installed library. See docs/projectm-integration.md for the boundary.
#include <EGL/egl.h>
#include <GL/gl.h>
#include <projectM-4/projectM.h>
#include <obs.h>
#include <graphics/graphics.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <vector>
#include <string>
#include <cstdint>

using Clock = std::chrono::steady_clock;
static void require(bool ok, const char *message)
{
	if (!ok)
		throw std::runtime_error(message);
}
static double ms(Clock::time_point a, Clock::time_point b)
{
	return std::chrono::duration<double, std::milli>(b - a).count();
}
static double p95(std::vector<double> v)
{
	std::sort(v.begin(), v.end());
	return v[(v.size() - 1) * 95 / 100];
}
struct Surface {
	EGLDisplay display = EGL_NO_DISPLAY;
	EGLSurface surface = EGL_NO_SURFACE;
	EGLContext context = EGL_NO_CONTEXT;
	Surface(int w, int h)
	{
		display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		require(display != EGL_NO_DISPLAY, "EGL display");
		require(eglInitialize(display, nullptr, nullptr), "EGL init");
		require(eglBindAPI(EGL_OPENGL_API), "EGL OpenGL API");
		const EGLint attrs[] = {EGL_SURFACE_TYPE,
					EGL_PBUFFER_BIT,
					EGL_RENDERABLE_TYPE,
					EGL_OPENGL_BIT,
					EGL_RED_SIZE,
					8,
					EGL_GREEN_SIZE,
					8,
					EGL_BLUE_SIZE,
					8,
					EGL_ALPHA_SIZE,
					8,
					EGL_NONE};
		EGLConfig config;
		EGLint count;
		require(eglChooseConfig(display, attrs, &config, 1, &count) && count > 0, "EGL config");
		const EGLint pb[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
		surface = eglCreatePbufferSurface(display, config, pb);
		require(surface != EGL_NO_SURFACE, "EGL pbuffer");
		const EGLint ctx[] = {EGL_CONTEXT_MAJOR_VERSION,
				      3,
				      EGL_CONTEXT_MINOR_VERSION,
				      3,
				      EGL_CONTEXT_OPENGL_PROFILE_MASK,
				      EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
				      EGL_NONE};
		context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctx);
		require(context != EGL_NO_CONTEXT, "EGL context");
		require(eglMakeCurrent(display, surface, surface, context), "EGL current");
	}
	~Surface()
	{
		if (display != EGL_NO_DISPLAY) {
			eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
			if (context != EGL_NO_CONTEXT)
				eglDestroyContext(display, context);
			if (surface != EGL_NO_SURFACE)
				eglDestroySurface(display, surface);
			eglTerminate(display);
		}
	}
};
static const char *cool = R"MILK([preset00]
fDecay=0
zoom=1
rot=0
warp=0.0
wave_a=0
ob_size=0.025
ob_r=0.08
ob_g=0.62
ob_b=0.82
ob_a=1.0
ib_size=0.04
ib_a=1.0
per_frame_1=ib_r=0.1+min(1,bass*0.5);ib_g=0.12;ib_b=0.3;
)MILK";
static const char *warm = R"MILK([preset00]
fDecay=0.87
zoom=1.01
rot=-0.012
warp=0
wave_a=0
ob_size=0.08
ob_r=0.94
ob_g=0.28
ob_b=0.12
ob_a=1
ib_size=0.04
ib_r=0.24
ib_g=0.12
ib_b=0.04
ib_a=1
)MILK";
struct ObsGuard {
	~ObsGuard() { obs_shutdown(); }
};
struct ProjectMGuard {
	projectm_handle instance;
	~ProjectMGuard()
	{
		if (instance)
			projectm_destroy(instance);
	}
};
struct Frame {
	std::vector<uint8_t> rgba;
};
static size_t differences(const Frame &a, const Frame &b)
{
	size_t n = 0;
	for (size_t i = 0; i < a.rgba.size(); i += 4) {
		if (std::abs(int(a.rgba[i]) - int(b.rgba[i])) > 5 ||
		    std::abs(int(a.rgba[i + 1]) - int(b.rgba[i + 1])) > 5 ||
		    std::abs(int(a.rgba[i + 2]) - int(b.rgba[i + 2])) > 5)
			n++;
	}
	return n;
}
int main(int argc, char **argv)
{
	try {
		const int w = argc > 1 ? std::stoi(argv[1]) : 640, h = argc > 2 ? std::stoi(argv[2]) : 360;
		require(w > 0 && h > 0 && w <= 1920 && h <= 1080, "dimensions");
		require(obs_startup("en-US", nullptr, nullptr), "obs startup");
		ObsGuard obs;
		obs_video_info v{};
		v.graphics_module = "libobs-opengl";
		v.fps_num = 60;
		v.fps_den = 1;
		v.base_width = w;
		v.base_height = h;
		v.output_width = w;
		v.output_height = h;
		v.output_format = VIDEO_FORMAT_RGBA;
		v.scale_type = OBS_SCALE_DISABLE;
		require(obs_reset_video(&v) == OBS_VIDEO_SUCCESS, "obs video");
		std::array<Frame, 6> frames;
		std::vector<double> timings;
		std::exception_ptr failure;
		std::thread worker([&] {
			try {
				Surface surf(w, h);
				printf("PROJECTM_GL renderer=%s version=%s\n", glGetString(GL_RENDERER),
				       glGetString(GL_VERSION));
				auto pm = projectm_create();
				require(pm != nullptr, "projectM create");
				ProjectMGuard engine{pm};
				projectm_set_window_size(pm, w, h);
				projectm_set_fps(pm, 60);
				projectm_set_mesh_size(pm, 64, 48);
				projectm_set_preset_locked(pm, true);
				unsigned rejected = 0;
				projectm_set_preset_switch_failed_event_callback(
					pm,
					[](const char *, const char *m, void *p) {
						++*static_cast<unsigned *>(p);
						fprintf(stderr, "PRESET_ERROR %s\n", m);
					},
					&rejected);
				projectm_load_preset_data(pm, cool, false);
				require(rejected == 0, "load cool preset");
				const auto frame_bytes = size_t(w) * h * 4;
				std::vector<uint8_t> reverse(frame_bytes);
				// Numerical PCM fixture only. No audio playback, media, or soundtrack.
				std::array<float, 512> pcm{};
				auto capture = [&](Frame &f) {
					f.rgba.resize(frame_bytes);
					for (int y = 0; y < h; y++)
						std::memcpy(f.rgba.data() + size_t(y) * w * 4,
							    reverse.data() + size_t(h - 1 - y) * w * 4, size_t(w) * 4);
				};
				auto render = [&](bool signal) {
					for (size_t i = 0; i < pcm.size(); i++)
						pcm[i] = signal ? 0.75f * std::sin(float(i) * 0.018f) : 0.0f;
					auto start = Clock::now();
					projectm_pcm_add_float(pm, pcm.data(), pcm.size(), PROJECTM_MONO);
					projectm_opengl_render_frame(pm);
					glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, reverse.data());
					require(glGetError() == GL_NO_ERROR, "projectM GL error");
					// OBS source is opaque in this proof (RGB content, not a false transparent overlay).
					for (size_t i = 3; i < reverse.size(); i += 4)
						reverse[i] = 255;
					timings.push_back(ms(start, Clock::now()));
				};
				for (int i = 0; i < 45; i++) {
					render(false);
					if (i == 35)
						capture(frames[5]);
					if (i == 44)
						capture(frames[0]);
				}
				for (int i = 0; i < 45; i++) {
					render(true);
					if (i == 44)
						capture(frames[1]);
				}
				projectm_load_preset_file(pm, "/definitely-not-a-hypershader-preset.milk", false);
				require(rejected == 1, "missing preset must report failure");
				render(true);
				capture(frames[2]);
				projectm_set_soft_cut_duration(pm, 0.3);
				projectm_load_preset_data(pm, warm, true);
				require(rejected == 1, "warm preset");
				for (int i = 0; i < 35; i++) {
					render(false);
					if (i == 0)
						capture(frames[3]);
					std::this_thread::sleep_for(std::chrono::milliseconds(12));
				}
				capture(frames[4]);
			} catch (...) {
				failure = std::current_exception();
			}
		});
		worker.join();
		if (failure)
			std::rethrow_exception(failure);
		printf("PROJECTM_SILENCE_CHANGED=%zu SIGNAL_CHANGED=%zu SWITCH_CHANGED=%zu RENDER_READBACK_P95_MS=%.3f\n",
		       differences(frames[5], frames[0]), differences(frames[0], frames[1]),
		       differences(frames[0], frames[4]), p95(timings));
		// Allow sub-pixel edge variation (<0.1% of the frame), not a moving baseline.
		require(differences(frames[5], frames[0]) * 1000 < size_t(w * h), "silent baseline drift");
		printf("PROJECTM_REJECT_RETAIN_CHANGED=%zu\n", differences(frames[1], frames[2]));
		require(differences(frames[1], frames[2]) < size_t(w * h) / 100,
			"failed preset must retain active output");
		require(differences(frames[0], frames[1]) > size_t(w * h) / 100, "PCM should affect pixels");
		require(differences(frames[0], frames[4]) > size_t(w * h) / 100, "preset change should affect pixels");
		obs_enter_graphics();
		auto *tex = gs_texture_create(w, h, GS_RGBA, 1, nullptr, GS_DYNAMIC);
		auto *stage = gs_stagesurface_create(w, h, GS_RGBA);
		auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		require(tex && stage && target, "OBS texture allocation");
		unsigned exact = 0;
		std::vector<double> copies;
		for (auto &f : frames) {
			auto start = Clock::now();
			gs_texture_set_image(tex, f.rgba.data(), w * 4, false);
			auto end = Clock::now();
			copies.push_back(ms(start, end));
			gs_texrender_reset(target);
			require(gs_texrender_begin(target, w, h), "OBS draw begin");
			gs_projection_push();
			gs_matrix_push();
			gs_matrix_identity();
			gs_ortho(0, float(w), 0, float(h), -100, 100);
			struct vec4 clear = {0, 0, 0, 0};
			gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
			auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
			auto *image = gs_effect_get_param_by_name(effect, "image");
			gs_effect_set_texture(image, tex);
			while (gs_effect_loop(effect, "Draw"))
				gs_draw_sprite(tex, 0, w, h);
			gs_matrix_pop();
			gs_projection_pop();
			gs_texrender_end(target);
			gs_stage_texture(stage, gs_texrender_get_texture(target));
			uint8_t *p = nullptr;
			uint32_t stride = 0;
			require(gs_stagesurface_map(stage, &p, &stride), "OBS stage map");
			bool equal = true;
			for (int y = 0; y < h; y++)
				equal &= std::memcmp(p + size_t(y) * stride, f.rgba.data() + size_t(y) * w * 4,
						     w * 4) == 0;
			gs_stagesurface_unmap(stage);
			exact += equal;
		}
		gs_stagesurface_destroy(stage);
		gs_texrender_destroy(target);
		gs_texture_destroy(tex);
		obs_leave_graphics();
		printf("OBS_EXACT_TEXTURES=%u/%zu UPLOAD_P95_MS=%.3f RESOLUTION=%dx%d\n", exact, frames.size(),
		       p95(copies), w, h);
		require(exact == frames.size(), "pixel mismatch");
		return 0;
	} catch (const std::exception &e) {
		fprintf(stderr, "BRIDGE_FAIL %s\n", e.what());
		return 1;
	}
}
