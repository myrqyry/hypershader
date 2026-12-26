// Actual plugin mode and selected OBS PCM path; only numerical test data,
// no media file or audio playback.
#include <obs.h>
#include "hypershader-source-inventory.hpp"
#include <obs-module.h>
#include <util/platform.h>
#include <graphics/graphics.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <mutex>
#include <utility>
using namespace std::chrono_literals;
constexpr int W = 384, H = 256;
using Frame = std::vector<uint8_t>;
static std::mutex ui_mutex;
static std::vector<std::pair<obs_task_t, void *>> ui_tasks;
static void queue_ui(obs_task_t task, void *arg, bool wait)
{
	if (wait)
		std::abort();
	std::lock_guard<std::mutex> lock(ui_mutex);
	ui_tasks.emplace_back(task, arg);
}
static void drain_ui()
{
	std::vector<std::pair<obs_task_t, void *>> tasks;
	{
		std::lock_guard<std::mutex> lock(ui_mutex);
		tasks.swap(ui_tasks);
	}
	for (auto &t : tasks)
		t.first(t.second);
}

#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s line %d\n",#x,__LINE__);return 1;}}while(0)
static const char *name(void *)
{
	return "Milkdrop numeric PCM fixture";
}
static void *create(obs_data_t *, obs_source_t *)
{
	return new int(1);
}
static void destroy(void *p)
{
	delete static_cast<int *>(p);
}
static obs_source_info fixture = {.id = "hs_milkdrop_pcm_fixture",
				  .type = OBS_SOURCE_TYPE_INPUT,
				  .output_flags = OBS_SOURCE_AUDIO,
				  .get_name = name,
				  .create = create,
				  .destroy = destroy};
struct Status {
	long long rendered, uploaded, audio, nonzero;
	long long preset;
	long long uploaded_width, uploaded_height;
	bool selected;
	std::string error;
};
static Status status(obs_source_t *s)
{
	calldata_t args;
	calldata_init(&args);
	if (!proc_handler_call(obs_source_get_proc_handler(s), "hypershader_milkdrop_status_v1", &args))
		throw std::runtime_error("missing status procedure");
	Status st{calldata_int(&args, "rendered"),
		  calldata_int(&args, "uploaded"),
		  calldata_int(&args, "audio_frames"),
		  calldata_int(&args, "nonzero_frames"),
		  calldata_int(&args, "active_preset"),
		  calldata_int(&args, "uploaded_width"),
		  calldata_int(&args, "uploaded_height"),
		  calldata_bool(&args, "selected"),
		  calldata_string(&args, "error") ? calldata_string(&args, "error") : ""};
	calldata_free(&args);
	return st;
}
static Frame render(obs_source_t *source)
{
	Frame frame(W * H * 4);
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
		gs_stage_texture(stage, gs_texrender_get_texture(target));
		uint8_t *p = nullptr;
		uint32_t pitch = 0;
		if (gs_stagesurface_map(stage, &p, &pitch)) {
			for (int y = 0; y < H; y++)
				std::memcpy(frame.data() + size_t(y) * W * 4, p + size_t(y) * pitch, W * 4);
			gs_stagesurface_unmap(stage);
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
	return frame;
}
static size_t changed(const Frame &a, const Frame &b)
{
	size_t n = 0;
	for (size_t i = 0; i < a.size(); i += 4) {
		if (std::abs(int(a[i]) - int(b[i])) > 6 || std::abs(int(a[i + 1]) - int(b[i + 1])) > 6 ||
		    std::abs(int(a[i + 2]) - int(b[i + 2])) > 6)
			n++;
	}
	return n;
}
static size_t opaque(const Frame &f)
{
	size_t n = 0;
	for (size_t i = 3; i < f.size(); i += 4)
		n += f[i] == 255;
	return n;
}
static void feed(obs_source_t *s, bool signal, uint64_t timestamp)
{
	std::array<float, 480> l{}, r{};
	for (size_t i = 0; i < l.size(); i++) {
		l[i] = signal ? 0.8f * std::sin(float(i) * 0.018f) : 0.f;
		r[i] = l[i];
	}
	obs_source_audio a = {};
	a.data[0] = reinterpret_cast<uint8_t *>(l.data());
	a.data[1] = reinterpret_cast<uint8_t *>(r.data());
	a.frames = l.size();
	a.speakers = SPEAKERS_STEREO;
	a.samples_per_sec = 48000;
	a.format = AUDIO_FORMAT_FLOAT_PLANAR;
	a.timestamp = timestamp;
	obs_source_output_audio(s, &a);
}
int main(int argc, char **argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	CHECK(argc == 4);
	const std::string custom = std::string(argv[3]) + "/stable.milk";
	std::ofstream(custom)
		<< "[preset00]\nfDecay=0\nzoom=1\nrot=0\nwarp=0\nwave_a=0\nob_size=0.04\nob_r=0.1\nob_g=0.5\nob_b=0.8\nob_a=1\nib_size=0.08\nib_a=1\nper_frame_1=ib_r=0.1+min(1,bass*0.5);ib_g=0.12;ib_b=0.3;\n";
	CHECK(obs_startup("en-US", nullptr, nullptr));
	obs_set_ui_task_handler(queue_ui);
	obs_audio_info audio{};
	audio.samples_per_sec = 48000;
	audio.speakers = SPEAKERS_STEREO;
	CHECK(obs_reset_audio(&audio));
	obs_video_info v{};
	v.graphics_module = "libobs-opengl";
	v.fps_num = 60;
	v.fps_den = 1;
	v.base_width = W;
	v.base_height = H;
	v.output_width = W;
	v.output_height = H;
	v.output_format = VIDEO_FORMAT_RGBA;
	v.scale_type = OBS_SCALE_DISABLE;
	CHECK(obs_reset_video(&v) == OBS_VIDEO_SUCCESS);
	obs_register_source(&fixture);
	obs_module_t *m = nullptr;
	CHECK(obs_open_module(&m, argv[1], argv[2]) == MODULE_SUCCESS && obs_init_module(m));
	const bool live_catalog = std::getenv("HS_MILKDROP_CATALOG_LIVE") != nullptr;
	const std::string chosen = live_catalog ? "Supernova/Radiate/Geiss - 3D - Luz.milk"
						: "Test/Original - Cache fixture.milk";
	const std::string sha = live_catalog ? "ce2ab33773db6ccca9520ffd1ae2a0a56cf20332"
					     : "7ce82611d9982a517805a1a3be70fe7ce02c757e";
	const std::string fixture_bytes =
		"[preset00]\nfDecay=0.94\nzoom=1.005\nrot=0.007\nwarp=0\nwave_a=0.7\nwave_r=0.2\nwave_g=0.6\nwave_b=1\nob_size=0.06\nob_r=0.3\nob_g=0.7\nob_b=0.6\nob_a=1\n";
	const size_t expected_bytes = live_catalog ? 949 : fixture_bytes.size();
	if (!live_catalog) {
		char *path = obs_module_get_config_path(m, "milkdrop-presets");
		CHECK(path);
		const std::filesystem::path directory(path);
		bfree(path);
		std::filesystem::create_directories(directory);
		std::ofstream(directory / (sha + ".milk"), std::ios::binary) << fixture_bytes;
		// Original visual fixture and its exact Git object metadata;
		// no HTTP or third-party preset is needed by CI.
		std::ofstream(directory / "tree-0180df21f5e0bd39b9060cc5de420ed2f1f9e509.json")
			<< "{\"tree\":[{\"type\":\"blob\",\"mode\":\"100644\",\"path\":\"" << chosen << "\",\"sha\":\""
			<< sha << "\",\"size\":" << expected_bytes << "}]}";
	}
	auto *input = obs_source_create(fixture.id, "Milkdrop numeric input", nullptr, nullptr);
	CHECK(input);
	CHECK(hypershader_source_inventory().first);
	auto *settings = obs_data_create();
	obs_data_set_string(settings, "shader_file", "shaders/root/source.phosphor_scope.effect");
	obs_data_set_int(settings, "source_width", W);
	obs_data_set_int(settings, "source_height", H);
	obs_data_set_int(settings, "source_renderer", 1);
	obs_data_set_int(settings, "milkdrop_preset", 3);
	obs_data_set_string(settings, "milkdrop_file", custom.c_str());
	obs_data_set_double(settings, "milkdrop_fade", 0);
	obs_data_set_bool(settings, "enable_sound", true);
	obs_data_set_string(settings, "audio_source", "Milkdrop numeric input");
	auto *viz = obs_source_create("hypershader_source", "Milkdrop Mode", settings, nullptr);
	CHECK(viz);
	obs_data_release(settings);
	obs_source_inc_showing(input);
	obs_source_inc_showing(viz);
	obs_set_output_source(0, viz);
	obs_set_output_source(1, input);
	auto test_properties = [&]() {
		auto *props = obs_source_properties(viz);
		bool good = props && obs_properties_get(props, "source_renderer") &&
			    obs_property_visible(obs_properties_get(props, "milkdrop_render_scale")) &&
			    obs_property_visible(obs_properties_get(props, "milkdrop_file")) &&
			    obs_property_visible(obs_properties_get(props, "audio_source")) &&
			    !obs_property_visible(obs_properties_get(props, "preset"));
		if (props)
			obs_properties_destroy(props);
		return good;
	};
	CHECK(test_properties());
	auto settle = [&](bool signal, int n) {
		for (int i = 0; i < n; i++) {
			feed(input, signal, os_gettime_ns());
			std::this_thread::sleep_for(10ms);
		}
		drain_ui();
		return render(viz);
	};
	auto dark = settle(false, 170);
	auto before = status(viz);
	fprintf(stdout, "MILKDROP_START rendered=%lld uploaded=%lld audio=%lld preset=%lld error=%s alpha=%zu\n",
		before.rendered, before.uploaded, before.audio, before.preset, before.error.c_str(), opaque(dark));
	CHECK(before.selected && before.preset == 3 && before.error.empty() && before.uploaded > 0 &&
	      before.uploaded_width == W && before.uploaded_height == H && opaque(dark) > W * H * 9 / 10);
	auto bright = settle(true, 130);
	auto after = status(viz);
	printf("MILKDROP_PCM changed=%zu frames=%lld\n", changed(dark, bright), after.audio - before.audio);
	CHECK(after.audio > before.audio && changed(dark, bright) > W * H / 100);
	obs_source_set_muted(input, true);
	auto muted = settle(true, 75);
	(void)muted;
	auto muted_start = status(viz);
	settle(true, 100);
	auto muted_end = status(viz);
	printf("MILKDROP_MUTE accepted=%lld nonzero=%lld\n", muted_end.audio - muted_start.audio,
	       muted_end.nonzero - muted_start.nonzero);
	CHECK(muted_end.audio > muted_start.audio && muted_end.nonzero == muted_start.nonzero);
	obs_source_set_muted(input, false);
	auto edit = [&](auto fn) {
		auto *s = obs_source_get_settings(viz);
		fn(s);
		obs_source_update(viz, s);
		obs_data_release(s);
	};
	const auto before_scale = status(viz).uploaded;
	edit([&](obs_data_t *s) { obs_data_set_int(s, "milkdrop_render_scale", 50); });
	auto scaled_frame = settle(false, 90);
	auto scaled = status(viz);
	CHECK(scaled.uploaded > before_scale && scaled.uploaded_width == W / 2 &&
	      scaled.uploaded_height == H / 2 && obs_source_get_width(viz) == W &&
	      obs_source_get_height(viz) == H && opaque(scaled_frame) > W * H * 9 / 10);
	printf("MILKDROP_SCALE internal=%lldx%lld canvas=%dx%d\n", scaled.uploaded_width,
	       scaled.uploaded_height, W, H);
	edit([&](obs_data_t *s) { obs_data_set_int(s, "milkdrop_render_scale", 100); });
	auto restored_scale_frame = settle(false, 90);
	auto restored_scale = status(viz);
	CHECK(restored_scale.uploaded > scaled.uploaded && restored_scale.uploaded_width == W &&
	      restored_scale.uploaded_height == H && opaque(restored_scale_frame) > W * H * 9 / 10);
	const std::string constant = std::string(argv[3]) + "/constant.milk";
	std::ofstream(constant)
		<< "[preset00]\nfDecay=0\nzoom=1\nrot=0\nwarp=0\nwave_a=0\nob_size=0.08\nob_r=0.2\nob_g=0.7\nob_b=0.5\nob_a=1\n";
	edit([&](obs_data_t *s) { obs_data_set_string(s, "milkdrop_file", constant.c_str()); });
	auto prior = settle(false, 80);
	edit([&](obs_data_t *s) { obs_data_set_string(s, "milkdrop_file", "/not-found-test.milk"); });
	auto rejected = settle(false, 65);
	auto invalid = status(viz);
	printf("MILKDROP_REJECT active=%lld changed=%zu error=%s\n", invalid.preset, changed(prior, rejected),
	       invalid.error.c_str());
	auto green = [](const Frame &frame) {
		size_t count = 0;
		for (size_t i = 0; i < frame.size(); i += 4)
			count += frame[i + 1] > 75 && frame[i + 1] > frame[i] + 25 && frame[i + 1] > frame[i + 2] + 12;
		return count;
	};
	printf("MILKDROP_RETAIN green=%zu/%zu opaque=%zu/%zu\n", green(prior), green(rejected), opaque(prior),
	       opaque(rejected));
	CHECK(!invalid.error.empty() && invalid.preset == 3 && green(prior) > W * H / 50 &&
	      green(rejected) > W * H / 50 && opaque(rejected) > W * H * 9 / 10);
	const std::string textured = std::string(argv[3]) + "/external.milk";
	std::ofstream(textured)
		<< "[preset00]\nshapecode_0_enabled=1\nshapecode_0_textured=1\nshapecode_0_image=not-allowed\n";
	edit([&](obs_data_t *s) { obs_data_set_string(s, "milkdrop_file", textured.c_str()); });
	auto rejected_texture = settle(false, 55);
	auto ts = status(viz);
	CHECK(ts.preset == 3 && ts.error.find("External Milkdrop shape textures") != std::string::npos &&
	      opaque(rejected_texture) > W * H * 9 / 10);
	printf("MILKDROP_EXTERNAL_TEXTURE_REJECTED=1\n");
	edit([&](obs_data_t *s) { obs_data_set_int(s, "milkdrop_preset", 1); });
	auto next = settle(false, 100);
	CHECK(status(viz).preset == 1 && status(viz).error.empty() && changed(prior, next) > W * H / 100);
	edit([&](obs_data_t *s) { obs_data_set_int(s, "source_renderer", 0); });
	auto stopped = settle(false, 60);
	(void)stopped;
	auto native = status(viz);
	CHECK(!native.selected);
	auto *saved = obs_source_get_settings(viz);
	CHECK(std::string(obs_data_get_string(saved, "shader_file")) == "shaders/root/source.phosphor_scope.effect");
	obs_data_release(saved);
	auto at = native.rendered;
	std::this_thread::sleep_for(150ms);
	CHECK(status(viz).rendered == at);
	edit([&](obs_data_t *s) {
		obs_data_set_int(s, "source_renderer", 1);
		obs_data_set_int(s, "milkdrop_preset", 2);
	});
	auto again = settle(false, 100);
	CHECK(status(viz).selected && status(viz).preset == 2 && opaque(again) > W * H * 9 / 10);
	edit([&](obs_data_t *s) {
		obs_data_set_int(s, "milkdrop_auto", 1);
		obs_data_set_double(s, "milkdrop_duration", 2.0);
	});
	settle(false, 310);
	auto cycled = status(viz);
	printf("MILKDROP_CYCLE preset=%lld\n", cycled.preset);
	CHECK(cycled.preset != 2 && cycled.error.empty());
	// No selected input uses the same default OBS mix, not a second recorder.
	edit([&](obs_data_t *s) {
		obs_data_set_string(s, "audio_source", "");
		obs_data_set_int(s, "milkdrop_auto", 0);
	});
	auto mix_before = status(viz);
	settle(true, 120);
	auto mix_after = status(viz);
	printf("MILKDROP_MIX accepted=%lld nonzero=%lld\n", mix_after.audio - mix_before.audio,
	       mix_after.nonzero - mix_before.nonzero);
	CHECK(mix_after.audio > mix_before.audio && mix_after.nonzero > mix_before.nonzero);
	// Hiding the last showing reference retires its context; native mode and
	// source state remain available when it is shown again.
	obs_set_output_source(0, nullptr);
	obs_source_dec_showing(viz);
	std::this_thread::sleep_for(250ms);
	auto hidden = status(viz).rendered;
	std::this_thread::sleep_for(200ms);
	CHECK(status(viz).rendered == hidden);
	obs_source_inc_showing(viz);
	obs_set_output_source(0, viz);
	auto restored = settle(true, 100);
	CHECK(status(viz).rendered > hidden && opaque(restored) > W * H * 9 / 10);
	printf("MILKDROP_VISIBILITY_PASS=1\n");
	{
		// The identical picker/restore/cycling test is also mandatory offline.
		auto *peer_settings = obs_source_get_settings(viz);
		auto *peer = obs_source_create("hypershader_source", "Peer Milkdrop", peer_settings, nullptr);
		obs_data_release(peer_settings);
		CHECK(peer);
		auto button = [&](const char *key) {
			auto *props = obs_source_properties(viz);
			auto *p = props ? obs_properties_get(props, key) : nullptr;
			bool result = p && obs_property_visible(p) && obs_property_button_clicked(p, viz);
			if (props)
				obs_properties_destroy(props);
			return result;
		};
		auto catalog_status = [&]() {
			auto *props = obs_source_properties(viz);
			auto *p = props ? obs_properties_get(props, "milkdrop_catalog_status") : nullptr;
			std::string status = p ? obs_property_description(p) : "missing";
			if (props)
				obs_properties_destroy(props);
			return status;
		};
		obs_set_output_source(0, nullptr);
		obs_source_dec_showing(viz);
		std::atomic<int> catalog_updates{0};
		auto *signals = obs_source_get_signal_handler(viz);
		auto catalog_notify = +[](void *data, calldata_t *) {
			static_cast<std::atomic<int> *>(data)->fetch_add(1);
		};
		signal_handler_connect(signals, "update_properties", catalog_notify, &catalog_updates);
		CHECK(button("milkdrop_catalog_refresh"));
		std::string catalog_text;
		for (int i = 0; i < 220; i++) {
			std::this_thread::sleep_for(100ms);
			drain_ui();
			catalog_text = catalog_status();
			if (catalog_text.find("presets indexed") != std::string::npos)
				break;
		}
		printf("MILKDROP_CATALOG_STATUS %s\n", catalog_text.c_str());
		CHECK(catalog_text.find(live_catalog ? "9795 presets indexed" : "1 presets indexed") !=
		      std::string::npos);
		drain_ui();
		CHECK(catalog_updates.load() > 0);
		signal_handler_disconnect(signals, "update_properties", catalog_notify, &catalog_updates);
		obs_source_inc_showing(viz);
		obs_set_output_source(0, viz);
		edit([&](obs_data_t *s) {
			obs_data_set_string(s, "milkdrop_catalog_search",
					    live_catalog ? "Geiss - 3D - Luz" : "Original - Cache fixture");
		});
		auto *props = obs_source_properties(viz);
		auto *list = obs_properties_get(props, "milkdrop_catalog_entry");
		bool found = false;
		for (size_t i = 0; i < obs_property_list_item_count(list); i++)
			found |= chosen == obs_property_list_item_string(list, i);
		obs_properties_destroy(props);
		CHECK(found);
		edit([&](obs_data_t *s) { obs_data_set_string(s, "milkdrop_catalog_entry", chosen.c_str()); });
		if (live_catalog) {
			CHECK(!button("milkdrop_catalog_use"));
			CHECK(button("milkdrop_catalog_download"));
			for (int i = 0; i < 220; i++) {
				std::this_thread::sleep_for(100ms);
				drain_ui();
				catalog_text = catalog_status();
				if (catalog_text.find("Downloaded:") != std::string::npos)
					break;
			}
			printf("MILKDROP_CATALOG_DOWNLOAD %s\n", catalog_text.c_str());
			CHECK(catalog_text.find("Downloaded:") == 0);
		} else {
			printf("MILKDROP_CATALOG_OFFLINE_FIXTURE_PASS=1\n");
		}
		props = obs_source_properties(viz);
		auto *picker = obs_properties_get(props, "milkdrop_preset");
		long long downloaded_id = -1;
		for (size_t i = 0; i < obs_property_list_item_count(picker); i++) {
			if (std::string(obs_property_list_item_name(picker, i)) == "Downloaded: " + chosen)
				downloaded_id = obs_property_list_item_int(picker, i);
		}
		obs_properties_destroy(props);
		CHECK(downloaded_id >= 4);
		bool peer_found = false;
		for (int i = 0; i < 60 && !peer_found; i++) {
			auto *peer_props = obs_source_properties(peer);
			auto *peer_picker = obs_properties_get(peer_props, "milkdrop_preset");
			for (size_t j = 0; j < obs_property_list_item_count(peer_picker); j++)
				if (obs_property_list_item_int(peer_picker, j) == downloaded_id)
					peer_found = true;
			obs_properties_destroy(peer_props);
			std::this_thread::sleep_for(100ms);
			drain_ui();
		}
		CHECK(peer_found);
		obs_source_remove(peer);
		obs_source_release(peer);
		drain_ui();
		obs_wait_for_destroy_queue();
		drain_ui();
		printf("MILKDROP_SHARED_DOWNLOAD_PASS=1\n");
		CHECK(button("milkdrop_catalog_use"));
		auto *remote_settings = obs_source_get_settings(viz);
		CHECK(obs_data_get_int(remote_settings, "milkdrop_preset") == downloaded_id);
		obs_data_release(remote_settings);
		auto remote_frame = settle(true, 150);
		CHECK(status(viz).preset == downloaded_id && status(viz).error.empty() &&
		      opaque(remote_frame) > W * H * 9 / 10);
		printf("MILKDROP_CATALOG_DROPDOWN_PASS=1 id=%lld alpha=%zu\n", downloaded_id, opaque(remote_frame));
		// From the last built-in, timed cycling enters the downloaded pool.
		edit([&](obs_data_t *s) {
			obs_data_set_int(s, "milkdrop_preset", 2);
			obs_data_set_int(s, "milkdrop_auto", 1);
			obs_data_set_double(s, "milkdrop_duration", 2);
		});
		bool reached = false;
		for (int i = 0; i < 37; i++) {
			settle(true, 10);
			if (status(viz).preset == downloaded_id) {
				reached = true;
				break;
			}
		}
		CHECK(reached && status(viz).error.empty());
		printf("MILKDROP_DOWNLOADED_CYCLE_PASS=1 id=%lld\n", downloaded_id);
		// A newly created source with only the saved ID restores the cache offline.
		auto *saved_remote = obs_source_get_settings(viz);
		obs_data_set_int(saved_remote, "milkdrop_preset", downloaded_id);
		obs_data_set_int(saved_remote, "milkdrop_auto", 0);
		auto *serialized = obs_data_create_from_json(obs_data_get_json(saved_remote));
		CHECK(serialized && obs_data_get_int(serialized, "milkdrop_preset") == downloaded_id);
		obs_data_release(saved_remote);
		auto *restored_source = obs_source_create("hypershader_source", "Cached Milkdrop", serialized, nullptr);
		obs_data_release(serialized);
		CHECK(restored_source);
		obs_source_inc_showing(restored_source);
		bool restored_cache = false;
		for (int i = 0; i < 60; i++) {
			std::this_thread::sleep_for(100ms);
			drain_ui();
			render(restored_source);
			auto st = status(restored_source);
			if (st.preset == downloaded_id && st.uploaded > 0 && st.error.empty()) {
				restored_cache = true;
				break;
			}
		}
		CHECK(restored_cache);
		printf("MILKDROP_DOWNLOADED_RESTORE_PASS=1 id=%lld\n", downloaded_id);
		// Mutate the isolated cached file to prove the real worker does not
		// render a corrupt download. The next timer falls through to builtin.
		char *cache_file = obs_module_get_config_path(m, ("milkdrop-presets/" + sha + ".milk").c_str());
		CHECK(cache_file && std::filesystem::is_regular_file(cache_file));
		{
			std::ofstream corrupt(cache_file, std::ios::binary | std::ios::trunc);
			corrupt << std::string(expected_bytes, 'x');
		}
		bfree(cache_file);
		// The dropdown stores the configured starting preset, not the
		// currently cycling ID. Select a distinct starting preset first.
		edit([&](obs_data_t *s) {
			obs_data_set_int(s, "milkdrop_preset", 0);
			obs_data_set_int(s, "milkdrop_auto", 0);
		});
		settle(false, 50);
		CHECK(status(viz).preset == 0);
		edit([&](obs_data_t *s) { obs_data_set_int(s, "milkdrop_preset", 2); });
		settle(false, 50);
		CHECK(status(viz).preset == 2);
		edit([&](obs_data_t *s) {
			obs_data_set_int(s, "milkdrop_preset", 2);
			obs_data_set_int(s, "milkdrop_auto", 2);
			obs_data_set_double(s, "milkdrop_duration", 2);
		});
		bool skipped = false;
		for (int i = 0; i < 42; i++) {
			settle(false, 10);
			auto st = status(viz);
			CHECK(st.preset != downloaded_id);
			if (st.preset == 0 && st.error.empty()) {
				skipped = true;
				break;
			}
		}
		CHECK(skipped);
		printf("MILKDROP_CORRUPT_CYCLE_SKIPPED=1\n");
		obs_source_dec_showing(restored_source);
		obs_source_remove(restored_source);
		obs_source_release(restored_source);
		drain_ui();
		obs_wait_for_destroy_queue();
		drain_ui();
	}
	printf("MILKDROP_SOURCE_PASS=1 pcm=%lld rendered=%lld uploaded=%lld\n", status(viz).audio, status(viz).rendered,
	       status(viz).uploaded);
	// Release the capturing source while the input is still valid. Drain
	// source-owned deferred UI tasks and observe actual worker destruction.
	obs_set_output_source(0, nullptr);
	obs_source_dec_showing(viz);
	obs_source_remove(viz);
	obs_source_release(viz);
	drain_ui();
	obs_wait_for_destroy_queue();
	drain_ui();
	obs_set_output_source(1, nullptr);
	obs_source_dec_showing(input);
	obs_source_remove(input);
	obs_source_release(input);
	obs_wait_for_destroy_queue();
	drain_ui();
	obs_shutdown();
	printf("MILKDROP_TEARDOWN_PASS=1\n");
	return 0;
}
