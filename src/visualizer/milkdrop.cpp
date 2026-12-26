#include "milkdrop.h"
#include "milkdrop_catalog.h"
#include <obs.h>
#include <graphics/graphics.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <memory>
#include <thread>
#include <vector>
#include <string>
#include <sstream>
#include <cctype>
#include <stdexcept>

#if defined(HS_HAVE_PROJECTM)
#include <X11/Xlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cerrno>
#include <EGL/egl.h>
#include <GL/gl.h>
#include <projectM-4/projectM.h>

namespace {
constexpr size_t pcm_capacity = 8192;
constexpr size_t preset_max = 256 * 1024;
constexpr int builtin_count = 3;
using Clock = std::chrono::steady_clock;

// Independently authored, deliberately small Milkdrop presets. No external textures.
// These are visual equations only; the engine consumes the chosen OBS audio.
constexpr const char *builtins[] = {
	R"MILK([preset00]
fDecay=0.94
zoom=1.006
rot=0.009
warp=0.05
nWaveMode=0
fWaveAlpha=0.9
fWaveScale=1.3
wave_r=0.14
wave_g=0.82
wave_b=0.95
wave_a=0.8
ob_size=0.018
ob_r=0.04
ob_g=0.22
ob_b=0.35
ob_a=0.7
ib_size=0.03
ib_r=0.08
ib_g=0.16
ib_b=0.38
ib_a=0.7
per_frame_1=ib_r=0.12+min(0.8,bass*0.45);zoom=1.006+min(bass*0.01,0.025);rot=0.008+0.004*sin(time);
)MILK",
	R"MILK([preset00]
fDecay=0.965
zoom=1.010
rot=-0.011
warp=0.10
nWaveMode=6
fWaveAlpha=1.1
fWaveScale=1.5
wave_r=1
wave_g=0.42
wave_b=0.13
wave_a=0.72
ob_size=0.035
ob_r=0.75
ob_g=0.12
ob_b=0.20
ob_a=0.8
per_frame_1=wave_g=0.32+0.35*sin(time*0.4);rot=-0.012-min(treb*0.005,0.025);
)MILK",
	R"MILK([preset00]
fDecay=0.92
zoom=1.004
rot=0.002
warp=0.08
nWaveMode=2
fWaveScale=1.2
wave_r=0.48
wave_g=0.23
wave_b=0.92
wave_a=0.85
ob_size=0.025
ob_r=0.19
ob_g=0.55
ob_b=0.3
ob_a=0.8
per_frame_1=wave_r=0.4+0.3*sin(time*0.8);zoom=1.004+min(mid*0.008,0.02);
)MILK"};

struct Config {
	bool run = false, audio = true;
	int w = 640, h = 360, fps = 60, automatic = 0;
	int64_t preset = 0;
	double duration = 20, fade = 1;
	std::string path;
	uint64_t revision = 0, reload = 0;
};
struct Frame {
	std::vector<uint8_t> pixels;
	int w = 0, h = 0;
	uint64_t generation = 0, sequence = 0;
};
struct Sample {
	float l, r;
	uint64_t epoch;
};
float finite_pcm(float v)
{
	return std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0.f;
}

class Context {
	Display *native_display = nullptr;
	EGLDisplay display = EGL_NO_DISPLAY;
	EGLSurface surface = EGL_NO_SURFACE;
	EGLContext context = EGL_NO_CONTEXT;
	projectm_handle pm = nullptr;
	bool initialized = false;
	void close() noexcept
	{
		if (pm) {
			projectm_destroy(pm);
			pm = nullptr;
		}
		if (display != EGL_NO_DISPLAY) {
			eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
			if (context != EGL_NO_CONTEXT)
				eglDestroyContext(display, context);
			if (surface != EGL_NO_SURFACE)
				eglDestroySurface(display, surface);
			// OBS itself may own this display. Balance this EGL client's
			// initialization in an isolated worker, not the OBS context.
			if (initialized)
				eglTerminate(display);
		}
		if (native_display) {
			XCloseDisplay(native_display);
			native_display = nullptr;
		}
	}

public:
	bool failed = false, switch_requested = false, hard_cut = false;
	std::string error;
	Context(int w, int h)
	{
		try {
			native_display = XOpenDisplay(nullptr);
			if (!native_display)
				throw std::runtime_error("Milkdrop requires an available X11/XWayland display");
			display = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(native_display));
			if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
				throw std::runtime_error("Cannot initialize projectM EGL display");
			initialized = true;
			if (!eglBindAPI(EGL_OPENGL_API))
				throw std::runtime_error("OpenGL unavailable");
			const EGLint a[] = {EGL_SURFACE_TYPE,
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
			EGLConfig cfg;
			EGLint count = 0;
			if (!eglChooseConfig(display, a, &cfg, 1, &count) || count != 1)
				throw std::runtime_error("No OpenGL pbuffer configuration");
			const EGLint pb[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
			surface = eglCreatePbufferSurface(display, cfg, pb);
			const EGLint c[] = {EGL_CONTEXT_MAJOR_VERSION,
					    3,
					    EGL_CONTEXT_MINOR_VERSION,
					    3,
					    EGL_CONTEXT_OPENGL_PROFILE_MASK,
					    EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
					    EGL_NONE};
			context = eglCreateContext(display, cfg, EGL_NO_CONTEXT, c);
			if (surface == EGL_NO_SURFACE || context == EGL_NO_CONTEXT ||
			    !eglMakeCurrent(display, surface, surface, context))
				throw std::runtime_error("Cannot create projectM OpenGL context");
			pm = projectm_create();
			if (!pm)
				throw std::runtime_error("projectM initialization failed");
			projectm_set_window_size(pm, w, h);
			projectm_set_mesh_size(pm, 64, 48);
			projectm_set_texture_search_paths(pm, nullptr, 0);
			projectm_set_preset_switch_failed_event_callback(
				pm,
				[](const char *, const char *message, void *p) {
					auto &self = *static_cast<Context *>(p);
					self.failed = true;
					try {
						self.error = message ? std::string(message).substr(0, 220)
								     : "Preset rejected";
					} catch (...) {
					}
				},
				this);
			projectm_set_preset_switch_requested_event_callback(
				pm,
				[](bool hard, void *p) {
					auto &self = *static_cast<Context *>(p);
					self.switch_requested = true;
					self.hard_cut = hard;
				},
				this);
		} catch (...) {
			close();
			throw;
		}
	}
	~Context() { close(); }
	Context(const Context &) = delete;
	projectm_handle get() { return pm; }
	void parameters(const Config &c)
	{
		projectm_set_fps(pm, c.fps);
		// The host owns the exact timed dwell; upstream preset progress is sampled at load.
		projectm_set_preset_duration(pm, 86400.);
		projectm_set_soft_cut_duration(pm, c.fade);
		projectm_set_hard_cut_duration(pm, 2.0);
		projectm_set_hard_cut_enabled(pm, c.automatic == 2);
		projectm_set_preset_locked(pm, c.automatic != 2 || c.preset == builtin_count);
	}
	bool load(int64_t id, const std::string &path, bool smooth, hs_milkdrop_catalog *catalog)
	{
		failed = false;
		error.clear();
		if (id < builtin_count) {
			projectm_load_preset_data(pm, builtins[id], smooth);
			return !failed;
		}
		if (id > builtin_count) {
			std::unique_ptr<char, decltype(&bfree)> bytes(hs_milkdrop_catalog_data(catalog, id), bfree);
			if (!bytes) {
				error = "Downloaded preset missing or failed integrity verification";
				return false;
			}
			return load_data(bytes.get(), smooth);
		}
		// Read only the selected local file. No preset-dependent texture paths.
		auto p = std::filesystem::u8path(path);
		if (p.extension() != ".milk") {
			error = "Choose a local .milk preset (MilkDrop2 double presets are not supported)";
			return false;
		}
		const int fd = open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
		if (fd < 0) {
			error = "Cannot open local .milk preset";
			return false;
		}
		struct Close {
			int fd;
			~Close() { ::close(fd); }
		} guard{fd};
		struct stat st {};
		if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
		    uint64_t(st.st_size) > preset_max) {
			error = "Preset must be a regular file of 1–262144 bytes";
			return false;
		}
		std::string data(size_t(st.st_size), '\0');
		size_t at = 0;
		while (at < data.size()) {
			ssize_t n = read(fd, data.data() + at, data.size() - at);
			if (n < 0 && errno == EINTR)
				continue;
			if (n <= 0) {
				error = "Preset changed during read";
				return false;
			}
			at += size_t(n);
		}
		char extra;
		ssize_t n;
		do {
			n = read(fd, &extra, 1);
		} while (n < 0 && errno == EINTR);
		if (n != 0 || data.find('\0') != std::string::npos || data.find("[preset00]") == std::string::npos) {
			error = "Invalid or changing Milkdrop preset";
			return false;
		}
		return load_data(data, smooth);
	}
	bool load_data(const std::string &data, bool smooth)
	{
		// The pinned dependency excludes its unreviewed image decoder.
		// Catch file-backed shape textures before loading (the engine
		// otherwise resolves them lazily during rendering).
		std::istringstream lines(data);
		std::string line;
		while (std::getline(lines, line)) {
			auto eq = line.find('=');
			if (eq == std::string::npos)
				continue;
			auto key = line.substr(0, eq), value = line.substr(eq + 1);
			auto trim = [](std::string &x) {
				auto a = x.find_first_not_of(" \t\r");
				auto b = x.find_last_not_of(" \t\r");
				x = a == std::string::npos ? "" : x.substr(a, b - a + 1);
			};
			trim(key);
			trim(value);
			std::transform(key.begin(), key.end(), key.begin(),
				       [](unsigned char ch) { return char(std::tolower(ch)); });
			if (key.rfind("shapecode_", 0) == 0 && key.size() > 6 &&
			    key.compare(key.size() - 6, 6, "_image") == 0 && !value.empty()) {
				error = "External Milkdrop shape textures are not supported";
				return false;
			}
		}
		projectm_load_preset_data(pm, data.c_str(), smooth);
		return !failed;
	}
	void frame(std::vector<uint8_t> &bytes, int w, int h)
	{
		projectm_opengl_render_frame(pm);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
		if (glGetError() != GL_NO_ERROR)
			throw std::runtime_error("projectM frame readback failed");
		const size_t stride = size_t(w) * 4;
		for (int y = 0; y < h / 2; y++)
			std::swap_ranges(bytes.begin() + y * stride, bytes.begin() + (y + 1) * stride,
					 bytes.begin() + (h - 1 - y) * stride);
		for (size_t i = 3; i < bytes.size(); i += 4)
			bytes[i] = 255;
	}
};
} // namespace

struct hs_milkdrop {
	std::atomic<bool> active{false}, audio{false}, visible{false}, quit{false};
	std::atomic<uint64_t> epoch{1}, generation{1}, rendered{0}, uploaded{0}, uploaded_extent{0}, audio_frames{0}, nonzero_frames{0},
		status_revision{0};
	std::array<Sample, pcm_capacity> pcm{};
	std::atomic<size_t> head{0}, tail{0};
	std::mutex config_mutex, mail_mutex, status_mutex;
	std::condition_variable cv;
	Config config;
	Frame published, front;
	std::thread worker;
	gs_texture_t *texture = nullptr;
	int tex_w = 0, tex_h = 0;
	int64_t active_preset = -1;
	hs_milkdrop_catalog *catalog = nullptr;
	uint64_t tex_generation = 0;
	std::string error;

	void status(std::string message, int64_t preset)
	{
		std::lock_guard<std::mutex> lock(status_mutex);
		const bool changed = message != error || preset != active_preset;
		if (!message.empty() && message != error)
			blog(LOG_WARNING, "[hypershader] Milkdrop: %s", message.c_str());
		error = std::move(message);
		active_preset = preset;
		if (changed)
			status_revision.fetch_add(1, std::memory_order_release);
	}
	void loop()
	{
		std::unique_ptr<Context> ctx;
		Config applied;
		uint64_t seen = 0, failed_revision = 0, seen_generation = 0;
		int64_t current = -1, cycle_cursor = -1;
		uint64_t seen_catalog = 0;
		bool pending_selection = false;
		auto next_switch = Clock::time_point::max();
		Frame back;
		std::array<float, pcm_capacity * 2> samples{};
		while (!quit.load()) {
			Config c;
			{
				std::unique_lock<std::mutex> lock(config_mutex);
				if (!config.run || !visible.load() || failed_revision == config.revision) {
					lock.unlock();
					ctx.reset();
					lock.lock();
					current = -1;
					cycle_cursor = -1;
					pending_selection = false;
					seen = 0;
					cv.wait_for(lock, std::chrono::milliseconds(100), [&] {
						return quit.load() || (config.run && visible.load() &&
								       failed_revision != config.revision);
					});
					continue;
				}
				c = config;
			}
			if (quit.load())
				break;
			const auto start = Clock::now();
			const uint64_t gen = generation.load(std::memory_order_acquire);
			try {
				if (!ctx || c.w != applied.w || c.h != applied.h || gen != seen_generation) {
					ctx.reset();
					ctx = std::make_unique<Context>(c.w, c.h);
					current = -1;
					cycle_cursor = -1;
					pending_selection = false;
					seen = 0;
					seen_generation = gen;
					back.pixels.resize(size_t(c.w) * c.h * 4);
				}
				hs_milkdrop_catalog_check(catalog);
				const auto catalog_revision = hs_milkdrop_catalog_revision(catalog);
				const bool retry_catalog = pending_selection && seen_catalog != catalog_revision;
				seen_catalog = catalog_revision;
				if (seen != c.revision || retry_catalog) {
					ctx->parameters(c);
					if (current < 0 || c.preset != applied.preset || c.path != applied.path ||
					    c.reload != applied.reload || retry_catalog) {
						pending_selection = false;
						if (ctx->load(c.preset, c.path, current >= 0 && c.fade > 0, catalog)) {
							current = c.preset;
							cycle_cursor = current;
							status("", current);
						} else {
							const auto error = ctx->error;
							pending_selection = c.preset > builtin_count;
							if (current < 0 && pending_selection &&
							    ctx->load(0, "", false, catalog)) {
								current = 0;
								cycle_cursor = 0;
							}
							status(error, current);
							// No valid prior custom preset: show a clear failure, not idle logo.
							if (current < 0) {
								failed_revision = c.revision;
								continue;
							}
						}
					}
					if (c.automatic != applied.automatic || c.duration != applied.duration ||
					    c.preset != applied.preset || c.reload != applied.reload || seen == 0)
						next_switch =
							start + std::chrono::milliseconds(int64_t(c.duration * 1000));
					seen = c.revision;
					applied = c;
				}
				if (c.automatic && c.preset != builtin_count &&
				    ((ctx->switch_requested && ctx->hard_cut && c.automatic == 2) ||
				     start >= next_switch)) {
					const bool smooth = !ctx->hard_cut && c.fade > 0;
					ctx->switch_requested = false;
					ctx->hard_cut = false;
					next_switch = start + std::chrono::milliseconds(int64_t(c.duration * 1000));
					// Integrity-invalid entries are pruned by the catalog. Advance
					// the cursor even if projectM rejects an unsupported preset.
					const auto next = hs_milkdrop_catalog_next(catalog, cycle_cursor);
					cycle_cursor = next;
					if (ctx->load(next, "", smooth, catalog)) {
						current = next;
						status("", current);
					} else if (next >= 4 &&
						   ctx->error ==
							   "Downloaded preset missing or failed integrity verification") {
						const auto fallback = hs_milkdrop_catalog_next(catalog, next);
						cycle_cursor = fallback;
						if (ctx->load(fallback, "", smooth, catalog)) {
							current = fallback;
							status("", current);
						} else
							status(ctx->error, current);
					} else
						status(ctx->error, current);
				}
				const size_t end = head.load(std::memory_order_acquire);
				size_t pos = tail.load(std::memory_order_relaxed);
				const uint64_t e = epoch.load(std::memory_order_acquire);
				size_t count = 0;
				while (pos != end) {
					const auto p = pcm[pos];
					pos = (pos + 1) % pcm_capacity;
					if (c.audio && p.epoch == e) {
						samples[count * 2] = p.l;
						samples[count * 2 + 1] = p.r;
						count++;
					}
				}
				tail.store(pos, std::memory_order_release);
				const size_t max = std::min<size_t>(projectm_pcm_get_max_samples(), pcm_capacity);
				if (count) {
					const size_t n = std::min(count, max);
					projectm_pcm_add_float(ctx->get(), samples.data() + (count - n) * 2,
							       unsigned(n), PROJECTM_STEREO);
					audio_frames.fetch_add(n, std::memory_order_relaxed);
					uint64_t nonzero = 0;
					for (size_t i = count - n; i < count; ++i)
						nonzero += std::fabs(samples[i * 2]) > 0.00001f ||
							   std::fabs(samples[i * 2 + 1]) > 0.00001f;
					nonzero_frames.fetch_add(nonzero, std::memory_order_relaxed);
				} else {
					const size_t n = std::min<size_t>(max, 800);
					std::fill_n(samples.data(), n * 2, 0.f);
					projectm_pcm_add_float(ctx->get(), samples.data(), unsigned(n),
							       PROJECTM_STEREO);
				}
				if (back.pixels.size() != size_t(c.w) * c.h * 4)
					back.pixels.resize(size_t(c.w) * c.h * 4);
				ctx->frame(back.pixels, c.w, c.h);
				back.w = c.w;
				back.h = c.h;
				back.generation = gen;
				back.sequence = rendered.fetch_add(1, std::memory_order_relaxed) + 1;
				{
					std::unique_lock<std::mutex> lock(mail_mutex, std::try_to_lock);
					if (lock.owns_lock())
						std::swap(published, back);
				}
			} catch (const std::exception &e) {
				status(e.what(), current);
				failed_revision = c.revision;
				ctx.reset();
			} catch (...) {
				status("projectM rendering failed", current);
				failed_revision = c.revision;
				ctx.reset();
			}
			std::unique_lock<std::mutex> lock(config_mutex);
			cv.wait_until(lock, start + std::chrono::microseconds(1000000 / c.fps),
				      [&] { return quit.load() || config.revision != c.revision || !visible.load(); });
		}
	}
};

extern "C" bool hs_milkdrop_available()
{
	return true;
}
extern "C" hs_milkdrop *hs_milkdrop_create()
{
	try {
		return new hs_milkdrop;
	} catch (...) {
		return nullptr;
	}
}
extern "C" void hs_milkdrop_set_catalog(hs_milkdrop *m, hs_milkdrop_catalog *c)
{
	if (m)
		m->catalog = c;
}
extern "C" void hs_milkdrop_configure(hs_milkdrop *m, bool active, bool audio, int w, int h, int fps, int render_scale, int64_t preset,
				      const char *path, int automatic, double duration, double fade)
{
	if (!m)
		return;
	try {
		std::lock_guard<std::mutex> lock(m->config_mutex);
		auto &c = m->config;
		Config next;
		next.run = active;
		next.audio = audio;
		const double fit = std::min({1., 1920. / std::max(w, 1), 1080. / std::max(h, 1)});
		const double scale = fit * std::clamp(render_scale, 25, 100) / 100.;
		next.w = std::max(64, int(w * scale));
		next.h = std::max(64, int(h * scale));
		next.fps = std::clamp(fps, 15, 60);
		next.preset = std::max<int64_t>(preset, 0);
		next.path = path ? path : "";
		next.automatic = std::clamp(automatic, 0, 2);
		next.duration = std::isfinite(duration) ? std::clamp(duration, 2., 180.) : 20.;
		next.fade = std::isfinite(fade) ? std::clamp(fade, 0., 10.) : 1.;
		const bool changed = c.run != next.run || c.audio != next.audio || c.w != next.w || c.h != next.h ||
				     c.fps != next.fps || c.preset != next.preset || c.path != next.path ||
				     c.automatic != next.automatic || c.duration != next.duration ||
				     c.fade != next.fade;
		if (!changed)
			return;
		if (c.run != next.run)
			m->generation.fetch_add(1, std::memory_order_release);
		if (c.run != next.run || c.audio != next.audio)
			m->epoch.fetch_add(1, std::memory_order_release);
		next.revision = c.revision + 1;
		next.reload = c.reload;
		c = std::move(next);
		m->active.store(active, std::memory_order_release);
		m->audio.store(audio, std::memory_order_release);
		if (active && !m->worker.joinable())
			m->worker = std::thread([m] { m->loop(); });
		m->cv.notify_one();
	} catch (...) {
		m->active.store(false);
		m->status("Unable to start projectM renderer", -1);
	}
}
extern "C" void hs_milkdrop_reload(hs_milkdrop *m)
{
	if (m) {
		std::lock_guard<std::mutex> lock(m->config_mutex);
		++m->config.reload;
		++m->config.revision;
		m->cv.notify_one();
	}
}
extern "C" void hs_milkdrop_visible(hs_milkdrop *m, bool v)
{
	if (m) {
		if (m->visible.exchange(v) != v)
			m->epoch.fetch_add(1, std::memory_order_release);
		m->cv.notify_one();
	}
}
extern "C" bool hs_milkdrop_active(const hs_milkdrop *m)
{
	return m && m->active.load(std::memory_order_acquire);
}
extern "C" void hs_milkdrop_audio_epoch(hs_milkdrop *m)
{
	if (m)
		m->epoch.fetch_add(1, std::memory_order_release);
}
extern "C" void hs_milkdrop_pcm(hs_milkdrop *m, const float *l, const float *r, size_t n, bool muted)
{
	if (!m || !m->active.load(std::memory_order_acquire) || !m->audio.load(std::memory_order_acquire) ||
	    !m->visible.load(std::memory_order_acquire))
		return;
	const uint64_t e = m->epoch.load(std::memory_order_acquire);
	size_t head = m->head.load(std::memory_order_relaxed), tail = m->tail.load(std::memory_order_acquire);
	const size_t free = (tail + pcm_capacity - head - 1) % pcm_capacity;
	const size_t keep = std::min(n, free);
	for (size_t i = n - keep; i < n; i++) {
		m->pcm[head] = {muted ? 0.f : finite_pcm(l ? l[i] : 0.f),
				muted ? 0.f : finite_pcm(r ? r[i] : (l ? l[i] : 0.f)), e};
		head = (head + 1) % pcm_capacity;
	}
	m->head.store(head, std::memory_order_release);
}
extern "C" uint64_t hs_milkdrop_status_revision(hs_milkdrop *m)
{
	return m ? m->status_revision.load(std::memory_order_acquire) : 0;
}
extern "C" void hs_milkdrop_status_get(hs_milkdrop *m, hs_milkdrop_status *out)
{
	if (!out)
		return;
	*out = {};
	out->active_preset = -1;
	if (!m) {
		std::strcpy(out->error, "Milkdrop renderer unavailable");
		return;
	}
	out->rendered = m->rendered.load();
	out->uploaded = m->uploaded.load();
	const uint64_t extent = m->uploaded_extent.load(std::memory_order_acquire);
	out->uploaded_width = uint32_t(extent >> 32);
	out->uploaded_height = uint32_t(extent);
	out->audio_frames = m->audio_frames.load();
	out->nonzero_frames = m->nonzero_frames.load();
	std::lock_guard<std::mutex> lock(m->status_mutex);
	out->active_preset = m->active_preset;
	std::snprintf(out->error, sizeof(out->error), "%s", m->error.c_str());
}
extern "C" void hs_milkdrop_draw(hs_milkdrop *m, uint32_t w, uint32_t h)
{
	if (!m || !m->active.load())
		return;
	const uint64_t gen = m->generation.load(std::memory_order_acquire);
	{
		std::unique_lock<std::mutex> lock(m->mail_mutex, std::try_to_lock);
		if (lock.owns_lock() && m->published.sequence && m->published.generation == gen &&
		    m->published.sequence > m->front.sequence)
			std::swap(m->front, m->published);
	}
	if (m->front.generation == gen && m->front.sequence && m->front.sequence != m->uploaded.load()) {
		if (!m->texture || m->tex_w != m->front.w || m->tex_h != m->front.h) {
			auto *replacement = gs_texture_create(m->front.w, m->front.h, GS_RGBA, 1, nullptr, GS_DYNAMIC);
			if (replacement) {
				if (m->texture)
					gs_texture_destroy(m->texture);
				m->texture = replacement;
				m->tex_w = m->front.w;
				m->tex_h = m->front.h;
			}
		}
		if (m->texture && m->tex_w == m->front.w && m->tex_h == m->front.h) {
			gs_texture_set_image(m->texture, m->front.pixels.data(), m->front.w * 4, false);
			m->tex_generation = gen;
			m->uploaded_extent.store((uint64_t(uint32_t(m->front.w)) << 32) | uint32_t(m->front.h),
						 std::memory_order_release);
			m->uploaded.store(m->front.sequence);
		}
	}
	if (!m->texture || m->tex_generation != gen)
		return;
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	auto *image = effect ? gs_effect_get_param_by_name(effect, "image") : nullptr;
	if (!image)
		return;
	gs_effect_set_texture(image, m->texture);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(m->texture, 0, w, h);
}
extern "C" void hs_milkdrop_stop(hs_milkdrop *m)
{
	if (!m)
		return;
	m->active.store(false);
	m->quit.store(true);
	m->cv.notify_one();
	if (m->worker.joinable())
		m->worker.join();
}
extern "C" void hs_milkdrop_destroy(hs_milkdrop *m)
{
	if (m) {
		if (m->texture)
			gs_texture_destroy(m->texture);
		delete m;
	}
}
#else
struct hs_milkdrop {};
extern "C" bool hs_milkdrop_available()
{
	return false;
}
extern "C" hs_milkdrop *hs_milkdrop_create()
{
	return nullptr;
}
extern "C" void hs_milkdrop_configure(hs_milkdrop *, bool, bool, int, int, int, int, int64_t, const char *, int, double,
				      double)
{
}
extern "C" void hs_milkdrop_set_catalog(hs_milkdrop *, hs_milkdrop_catalog *) {}
extern "C" void hs_milkdrop_visible(hs_milkdrop *, bool) {}
extern "C" void hs_milkdrop_reload(hs_milkdrop *) {}
extern "C" void hs_milkdrop_audio_epoch(hs_milkdrop *) {}
extern "C" void hs_milkdrop_pcm(hs_milkdrop *, const float *, const float *, size_t, bool) {}
extern "C" bool hs_milkdrop_active(const hs_milkdrop *)
{
	return false;
}
extern "C" uint64_t hs_milkdrop_status_revision(hs_milkdrop *)
{
	return 0;
}
extern "C" void hs_milkdrop_status_get(hs_milkdrop *, hs_milkdrop_status *out)
{
	if (out) {
		*out = {};
		out->active_preset = -1;
		std::strcpy(out->error, "Milkdrop renderer unavailable on this platform");
	}
}
extern "C" void hs_milkdrop_draw(hs_milkdrop *, uint32_t, uint32_t) {}
extern "C" void hs_milkdrop_stop(hs_milkdrop *) {}
extern "C" void hs_milkdrop_destroy(hs_milkdrop *) {}
#endif
