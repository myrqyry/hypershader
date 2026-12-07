#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QDial>
#include <QTest>
#include <QTimer>
#include <cmath>
#include <thread>
#include <array>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include "interop/audience_envelope_v1.hpp"
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

OBS_DECLARE_MODULE()

namespace {
int failures = 0;
void check(const char *name, bool ok)
{
	blog(ok ? LOG_INFO : LOG_ERROR, "AUDIENCECHECK %s=%d", name, ok);
	if (!ok)
		++failures;
}
obs_source_t *createColor(const char *name, const char *uuid)
{
	auto *entry = obs_data_create();
	obs_data_set_string(entry, "id", "color_source_v3");
	obs_data_set_string(entry, "name", name);
	obs_data_set_string(entry, "uuid", uuid);
	auto *source = obs_load_source(entry);
	obs_data_release(entry);
	return source;
}
long long setting(obs_source_t *source, const char *key)
{
	if (!source)
		return -1;
	auto *data = obs_source_get_settings(source);
	const auto result = obs_data_get_int(data, key);
	obs_data_release(data);
	return result;
}
void emitChat(const QString &id, const QString &user, const QString &origin = "live", const QString &room = "room",
	      bool emote = true)
{
	const QJsonObject actor{{"platform", "twitch"}, {"id", user}, {"username", user}};
	QJsonObject event{
		{"type", "message"},
		{"platform", "twitch"},
		{"channelName", room},
		{"id", id},
		{"origin", origin},
		{"timestamp", QDateTime::currentMSecsSinceEpoch()},
		{"user", actor},
		{"message",
		 QJsonObject{{"id", id},
			     {"platform", "twitch"},
			     {"channelName", room},
			     {"user", actor},
			     {"fragments", QJsonArray{QJsonObject{
						   {"type", emote ? "emote" : "text"},
						   {"emote", QJsonObject{{"id", "test"}, {"provider", "twitch"}}}}}}}}};
	const auto bytes = QJsonDocument(event).toJson(QJsonDocument::Compact);
	calldata_t data;
	calldata_init(&data);
	calldata_set_int(&data, "sequence", 1);
	calldata_set_string(&data, "type", "message");
	calldata_set_string(&data, "platform", "twitch");
	calldata_set_string(&data, "channel", qPrintable(room));
	calldata_set_string(&data, "json", bytes.constData());
	signal_handler_signal(obs_get_signal_handler(), "chatterino7_chat_event_v1", &data);
	calldata_free(&data);
}
bool arm(QAction *menu)
{
	if (!menu)
		return false;
	bool accepted = false;
	QTimer::singleShot(0, qApp, [&] {
		auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		if (!dialog)
			return;
		auto *channel = dialog->findChild<QLineEdit *>("crowd-channel");
		auto *target = dialog->findChild<QComboBox *>("crowd-target");
		auto *full = dialog->findChild<QSpinBox *>("crowd-full");
		auto *low = dialog->findChild<QSpinBox *>("crowd-low");
		auto *high = dialog->findChild<QSpinBox *>("crowd-high");
		auto *buttons = dialog->findChild<QDialogButtonBox *>();
		if (channel && target && target->count() == 1 && full && low && high && buttons) {
			channel->setText("room");
			full->setValue(2);
			low->setValue(10);
			high->setValue(60);
			accepted = buttons->button(QDialogButtonBox::Ok)->isEnabled();
		}
		if (accepted)
			dialog->accept();
		else
			dialog->reject();
	});
	menu->trigger();
	return accepted && menu->text().contains("(armed)");
}
static std::array<int, 3> pixel(obs_source_t *source)
{
	std::array<int, 3> result{-1, -1, -1};
	obs_enter_graphics();
	auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	auto *stage = gs_stagesurface_create(128, 128, GS_RGBA);
	if (target && stage && gs_texrender_begin(target, 128, 128)) {
		struct vec4 clear {};
		gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
		gs_projection_push();
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0, 128, 0, 128, -100, 100);
		obs_source_video_render(source);
		gs_matrix_pop();
		gs_projection_pop();
		gs_texrender_end(target);
		gs_stage_texture(stage, gs_texrender_get_texture(target));
		uint8_t *data = nullptr;
		uint32_t pitch = 0;
		if (gs_stagesurface_map(stage, &data, &pitch)) {
			auto *p = data + 64 * pitch + 64 * 4;
			result = {p[0], p[1], p[2]};
			gs_stagesurface_unmap(stage);
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
	return result;
}
void probe()
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *menu = main->findChild<QAction *>("timeline-crowd-conductor");
	auto *a = createColor("Crowd primary", "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
	auto *b = createColor("Crowd follower", "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb");
	auto *scene = obs_scene_create("Audience fixture");
	if (a)
		obs_scene_add(scene, a);
	if (b)
		obs_scene_add(scene, b);
	obs_frontend_set_current_scene(obs_scene_get_source(scene));
	auto *settings = obs_data_create();
	obs_data_set_string(settings, "shader_file", "shaders/tests/audience_probe.effect");
	obs_data_set_int(settings, "source_width", 128);
	obs_data_set_int(settings, "source_height", 128);
	obs_data_set_bool(settings, "enable_sound", false);
	auto *source = obs_source_create("hypershader_source", "Audience shader", settings, nullptr);
	obs_data_release(settings);
	check("real_modules", menu && a && b && source && obs_get_module("hypershader") && obs_get_module("timeline"));
	auto *baseSettings = obs_data_create();
	obs_data_set_int(baseSettings, "width", 128);
	obs_data_set_int(baseSettings, "height", 128);
	obs_data_set_int(baseSettings, "color", 0xff101010);
	auto *base = obs_source_create("color_source_v3", "Crowd Glow base", baseSettings, nullptr);
	obs_data_release(baseSettings);
	auto *filterSettings = obs_data_create();
	obs_data_set_string(filterSettings, "shader_file", "shaders/root/filter.crowd_glow.effect");
	obs_data_set_bool(filterSettings, "enable_sound", false);
	auto *filter = obs_source_create("hypershader_filter", "Crowd Glow", filterSettings, nullptr);
	obs_data_release(filterSettings);
	check("preset_created", base && filter);
	std::array<int, 3> baseline{-1, -1, -1};
	if (base && filter) {
		obs_source_inc_showing(base);
		baseline = pixel(base);
		obs_source_filter_add(base, filter);
	}

	if (source && menu && a && b) {
		obs_source_inc_showing(source);
		QTest::qWait(1600);
		for (int i = 0; i < 6; ++i) {
			pixel(source);
			QTest::qWait(40);
		}
		auto sample = [&](const char *name) {
			auto p = pixel(source);
			blog(LOG_INFO, "AUDIENCEPIXELS %s=%d,%d,%d", name, p[0], p[1], p[2]);
			return p;
		};
		auto idle = sample("disarmed");
		check("preset_idle_passthrough", base && filter && baseline[0] >= 0 && pixel(base) == baseline);
		check("disarmed_zero", idle[0] >= 0 && idle[0] <= 3 && idle[1] <= 3 && idle[2] >= 60);
		check("arm", arm(menu));
		QTest::qWait(300);
		auto armed = sample("armed_idle");
		check("armed_idle", armed[0] <= 3 && armed[1] >= 250);
		emitChat("one", "a");
		QTest::qWait(400);
		check("one_viewer_no_intensity", sample("one")[0] <= 3);
		emitChat("two", "b");
		QTest::qWait(2500);
		auto live = sample("live");
		check("live_pixel", live[0] > 225 && live[1] >= 250);
		auto glow = base ? pixel(base) : std::array<int, 3>{-1, -1, -1};
		blog(LOG_INFO, "AUDIENCEPIXELS glow=%d,%d,%d", glow[0], glow[1], glow[2]);
		check("preset_live_glow", base && filter && glow[2] > baseline[2] + 20);
		// Stop GUI heartbeat while render remains callable. No fresh timestamps may be fabricated.
		os_sleep_ms(900);
		auto stale = sample("stale");
		check("stale_zero", stale[0] <= 3 && stale[1] <= 3);
		QTest::qWait(450);
		check("heartbeat_recovers", sample("recover")[0] > 225);
		QTest::qWait(8500);
		auto decay = sample("decay");
		check("decay", decay[0] < 65 && decay[1] >= 250);
		QTimer::singleShot(0, qApp, [] {
			if (auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
				d->reject();
		});
		menu->trigger();
		QTest::qWait(350);
		auto stopped = sample("disarm");
		check("disarm_zero", stopped[0] <= 3 && stopped[1] <= 3);
		check("preset_disarm_passthrough", base && filter && pixel(base) == baseline);
		obs_source_dec_showing(source);
	}
	if (source)
		obs_source_release(source);
	if (base && filter) {
		obs_source_filter_remove(base, filter);
		obs_source_dec_showing(base);
	}
	if (filter)
		obs_source_release(filter);
	if (base)
		obs_source_release(base);
	if (a)
		obs_source_release(a);
	if (b)
		obs_source_release(b);
	obs_scene_release(scene);
	blog(LOG_INFO, "AUDIENCECHECK failures=%d", failures);
	main->close();
}
void frontend(enum obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
		QTimer::singleShot(1500, qApp, probe);
}
} // namespace

bool obs_module_load(void)
{
	signal_handler_add(
		obs_get_signal_handler(),
		"void chatterino7_chat_event_v1(int sequence, string type, string platform, string channel, string json)");
	obs_frontend_add_event_callback(frontend, nullptr);
	return true;
}
void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(frontend, nullptr);
}
