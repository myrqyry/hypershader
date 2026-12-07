// Test-only companion module, never distributed. Real OBS/Soma/hypershader UI,
// deterministic local HTTP fixture; this is not a model-quality test.
#include "../src/interop/soma_client.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QCheckBox>
#include <QGroupBox>
#include <QDockWidget>
#include <QTabWidget>
#include <QGraphicsView>
#include <QGraphicsProxyWidget>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QListWidget>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <memory>
#include <functional>
#include <cmath>

OBS_DECLARE_MODULE()
namespace {
void finish(QMainWindow *main, bool ok, const QString &message)
{
	QFile file(qEnvironmentVariable("SOMA_HOST_RECEIPT"));
	if (file.open(QIODevice::WriteOnly))
		file.write((QString(ok ? "PASS " : "FAIL ") + message + "\n").toUtf8());
	blog(ok ? LOG_INFO : LOG_ERROR, "[soma-host-probe] %s", qPrintable(message));
	QTimer::singleShot(100, main, [main] { main->close(); });
}

// Exercise the existing particle graph with actual Soma peer inference.
bool until(const std::function<bool()> &ready,int ms=6000)
{
	QElapsedTimer timer;timer.start();
	while(timer.elapsed()<ms){if(ready())return true;QEventLoop loop;QTimer::singleShot(25,&loop,&QEventLoop::quit);loop.exec();}
	return ready();
}
void particles(QMainWindow *main)
{
	auto *dock=main->findChild<QDockWidget*>("ShaderBuilderDock");
	auto *tabs=dock?dock->findChild<QTabWidget*>("shaderBuilderTabs"):nullptr;
	auto *panel=dock?dock->findChild<QWidget*>("hsNativeParticlePanel"):nullptr;
	if(!dock||!tabs||!panel)return finish(main,false,"particle workspace unavailable");
	dock->show();tabs->setCurrentWidget(panel);
	auto *prompt=panel->findChild<QLineEdit*>("hsParticleSomaPrompt");
	auto *compose=panel->findChild<QPushButton*>("hsParticleSomaCompose");
	auto *accept=panel->findChild<QPushButton*>("hsParticleSomaAccept");
	auto *draft=panel->findChild<QPlainTextEdit*>("hsParticleSomaDraft");
	auto *status=panel->findChild<QLabel*>("hsParticleStatus");
	auto *canvas=panel->findChild<QGraphicsView*>("hsParticleGraphCanvas");
	auto *build=panel->findChild<QPushButton*>("hsParticleBuild");
	if(!prompt||!compose||!accept||!draft||!status||!canvas||!build)return finish(main,false,"particle composer controls unavailable");
	for(auto *group:panel->findChildren<QGroupBox*>())if(group->title().startsWith("Soma"))group->setChecked(true);
	auto value=[&](const char *key)->QDoubleSpinBox*{
		for(auto *item:canvas->scene()->items())if(auto *proxy=qgraphicsitem_cast<QGraphicsProxyWidget*>(item))
			if(proxy->widget())if(auto *v=proxy->widget()->findChild<QDoubleSpinBox*>(QString("hsGraphValue_")+key))return v;
		return nullptr;
	};
	if(!value("emission_rate")||!value("gravity_y"))return finish(main,false,"particle graph controls missing");
	const auto oldRate=value("emission_rate")->value(),oldGravity=value("gravity_y")->value();
	prompt->setText("Invalid particle fixture");compose->click();
	if(!until([&]{return status->text().contains("patch rejected");})||accept->isEnabled()||value("emission_rate")->value()!=oldRate)
		return finish(main,false,"invalid particle patch accepted: "+status->text());
	prompt->setText("Valid particle fixture");compose->click();
	if(!until([&]{return accept->isEnabled();})||value("emission_rate")->value()!=oldRate)
		return finish(main,false,"particle draft changed graph or failed: "+status->text());
	value("gravity_y")->setValue(-.6);
	accept->click();
	if(!status->text().contains("Recipe changed")||value("emission_rate")->value()!=oldRate)
		return finish(main,false,"stale particle patch accepted");
	value("gravity_y")->setValue(oldGravity);
	compose->click();
	if(!until([&]{return accept->isEnabled();}))return finish(main,false,"second particle draft failed");
	draft->setPlainText("{\"particle_count\":32.5}");
	if(accept->isEnabled())return finish(main,false,"invalid edited patch accepted");
	draft->setPlainText(R"({"emission_rate":42,"gravity_y":-0.4,"color_r":0,"color_g":1,"color_b":0,"end_r":0,"end_g":1,"end_b":0,"particle_size":0.04})");
	if(!accept->isEnabled())return finish(main,false,"valid edited patch refused");
	accept->click();
	if(!value("emission_rate")||value("emission_rate")->value()!=42||std::abs(value("gravity_y")->value()+.4)>.0001||
	   !status->text().contains("recipe only")||accept->isEnabled())
		return finish(main,false,"particle graph update failed");
	compose->click();
	if(compose->text()!="Cancel Soma generation")return finish(main,false,"particle request not admitted");
	tabs->setCurrentIndex(0);
	if(compose->text()!="Compose with Soma"||!draft->toPlainText().isEmpty())return finish(main,false,"particle hide cancellation failed");
	// Select a disposable real filter and verify a native render, not
	// screen capture of a window that may be obscured in the isolated host.
	auto *settings=obs_data_create();
	obs_data_set_int(settings,"width",128);obs_data_set_int(settings,"height",128);
	obs_data_set_int(settings,"color",0xff000000);
	auto *base=obs_source_create("color_source_v3","Soma particle test canvas",settings,nullptr);
	obs_data_release(settings);
	auto *filter=obs_source_create("hypershader_filter","Soma particle test filter",nullptr,nullptr);
	if(!base||!filter){if(base)obs_source_release(base);if(filter)obs_source_release(filter);return finish(main,false,"particle target creation failed");}
	obs_source_filter_add(base,filter);obs_source_inc_showing(base);
	auto cleanup=[&]{obs_source_filter_remove(base,filter);obs_source_release(filter);obs_source_dec_showing(base);obs_source_remove(base);obs_source_release(base);};
	auto path=[&]{auto *s=obs_source_get_settings(filter);auto result=QString::fromUtf8(obs_data_get_string(s,"shader_file"));obs_data_release(s);return result;};
	const auto initial=path();
	auto *refresh=dock->findChild<QPushButton*>("shaderBuilderTargetRefresh");
	auto *list=dock->findChild<QListWidget*>("activeShaderInstances");
	auto *apply=dock->findChild<QPushButton*>("shaderBuilderApplyButton");
	if(!refresh||!list||!apply){cleanup();return finish(main,false,"particle target controls missing");}
	refresh->click();
	for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(filter)))list->setCurrentRow(i);
	if(!list->currentItem()||list->currentItem()->data(Qt::UserRole).toString()!=QString::fromUtf8(obs_source_get_uuid(filter))){cleanup();return finish(main,false,"particle target selection failed");}
	tabs->setCurrentWidget(panel);build->click();
	auto *editor=dock->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
	auto *compile=dock->findChild<QLabel*>("shaderBuilderCompileStatus");
	if(!editor||!compile||!until([&]{return compile->text().contains("Native validation passed");},12000)||
	   !editor->toPlainText().contains("// @particle_value emission_rate 42.000000000")||path()!=initial){
		cleanup();return finish(main,false,"particle native compile or isolation failed: "+(compile?compile->text():QString{}));
	}
	apply->click();
	if(!until([&]{return compile->text().startsWith("Submitted revision compiled successfully")&&path().startsWith("managed/builder-applied/");},12000)){
		cleanup();return finish(main,false,"particle explicit apply failed");
	}
	int green=0;
	bool rendered=until([&]{
		green=0;obs_enter_graphics();
		auto *target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto *stage=gs_stagesurface_create(128,128,GS_RGBA);
		if(target&&stage&&gs_texrender_begin(target,128,128)){
			vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
			obs_source_video_render(base);gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
			gs_stage_texture(stage,gs_texrender_get_texture(target));uint8_t *pixels=nullptr;uint32_t pitch=0;
			if(gs_stagesurface_map(stage,&pixels,&pitch)){for(int y=0;y<128;++y)for(int x=0;x<128;++x){auto *q=pixels+y*pitch+x*4;green+=q[1]>60&&q[1]>q[0]+40&&q[1]>q[2]+40;}gs_stagesurface_unmap(stage);}
		}
		if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return green>10;
	},8000);
	blog(LOG_INFO,"SOMA_PARTICLE_RENDER green_pixels=%d",green);cleanup();
	if(!rendered)return finish(main,false,"composed applied recipe produced no green pixels");

	finish(main,true,"actual Soma particle draft, invalid/edited/stale rejection, graph-only update, hide cancellation, native compile, explicit apply and GPU readback");
}
void run(QMainWindow *main)
{
	auto *port = main->findChild<QSpinBox *>("soma-generation-port");
	auto *model = main->findChild<QLineEdit *>("soma-generation-model");
	auto *key = main->findChild<QLineEdit *>("soma-generation-key");
	auto *share = main->findChild<QCheckBox *>("soma-share-inference");
	auto *apply = main->findChild<QPushButton *>("soma-apply-sharing");
	auto *prompt = main->findChild<QPlainTextEdit *>("shaderBuilderAiPrompt");
	auto *editor = main->findChild<QPlainTextEdit *>("shaderBuilderCodeEditor");
	auto *button = main->findChild<QPushButton *>("shaderBuilderSomaButton");
	auto *status = main->findChild<QLabel *>("shaderBuilderAiStatus");
	auto *validate = main->findChild<QPushButton *>("shaderBuilderValidateButton");
	auto *compileStatus = main->findChild<QLabel *>("shaderBuilderCompileStatus");
	if (!port || !model || !key || !share || !apply || !prompt || !editor || !button || !status || !validate ||
	    !compileStatus)
		return finish(main, false, "native controls unavailable");
	auto discovery = hs::somaCall("discover");
	if (!discovery.available || discovery.enabled)
		return finish(main, false, "default discovery not disabled");
	prompt->setPlainText("Fixture shader");
	const auto before = editor->toPlainText();
	button->click();
	if (!status->text().contains("sharing disabled") || editor->toPlainText() != before)
		return finish(main, false, "disabled provider fallback or mutation");
	auto *server = new QTcpServer(main);
	if (!server->listen(QHostAddress::LocalHost))
		return finish(main, false, "fixture loopback unavailable");
	QObject::connect(server, &QTcpServer::newConnection, server, [server] {
		auto *socket = server->nextPendingConnection();
		QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
			const auto bytes = socket->property("request").toByteArray() + socket->readAll();
			socket->setProperty("request", bytes);
			const auto split = bytes.indexOf("\r\n\r\n");
			if (split < 0)
				return;
			const auto request = QJsonDocument::fromJson(bytes.mid(split + 4));
			if (request.isNull())
				return;
			if (!bytes.contains("Authorization: Bearer fixture-key") || (!bytes.contains("Fixture shader") && !bytes.contains("particle fixture")) ||
			    request.object().value("max_tokens").toInt() != 1024) {
				socket->disconnectFromHost();
				return;
			}
			const QString result=bytes.contains("Invalid particle fixture")?QStringLiteral(R"({"emission_rate":121})"):
				bytes.contains("Valid particle fixture")?QStringLiteral(R"({"emission_rate":42,"gravity_y":-0.4,"color_g":0.75})"):
				QStringLiteral("// soma-host-fixture\nvoid hs_shade_pixel(out vec4 fragColor, in vec2 fragCoord) { fragColor = vec4(1.0, 0.0, 0.0, 1.0); }");
			const auto body =
				QJsonDocument(
					QJsonObject{
						{"choices",
						 QJsonArray{QJsonObject{
							 {"message",
							  QJsonObject{
								  {"content",
								   result}}}}}}})
					.toJson(QJsonDocument::Compact);
			socket->write(
				"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
				QByteArray::number(body.size()) + "\r\n\r\n" + body);
			socket->disconnectFromHost();
		});
	});
	port->setValue(server->serverPort());
	model->setText("fixture");
	key->setText("fixture-key");
	share->setChecked(true);
	apply->click();
	if (!hs::somaCall("discover").enabled)
		return finish(main, false, "explicit shared configuration failed");
	if(qEnvironmentVariableIntValue("SOMA_PARTICLE_PROBE")==1)return particles(main);
	button->click();
	if (button->text() != "Cancel Soma generation")
		return finish(main, false, "actual consumer admission failed: " + status->text());
	if (hs::somaCall("read", "unknown-ticket").state != "unknown")
		return finish(main, false, "invalid ticket not rejected");
	auto *timer = new QTimer(main);
	auto *elapsed = new QElapsedTimer;
	elapsed->start();
	QObject::connect(timer, &QTimer::timeout, main, [=] {
		if (button->text() == "Cancel Soma generation" && elapsed->elapsed() < 10000)
			return;
		timer->stop();
		delete elapsed;
		if (!editor->toPlainText().contains("soma-host-fixture") || !status->text().contains("Generated draft"))
			return finish(main, false, "consumer result not delivered: " + status->text());
		validate->click();
		auto *compilerPoll = new QTimer(main);
		auto deadline = std::make_shared<QElapsedTimer>();
		deadline->start();
		QObject::connect(compilerPoll, &QTimer::timeout, main, [=] {
			const bool passed = compileStatus->text().contains("Native validation passed");
			if (!passed && deadline->elapsed() < 12000 && !compileStatus->text().contains("failed"))
				return;
			compilerPoll->stop();
			if (!passed)
				return finish(main, false,
					      "private native shader validation: " + compileStatus->text());
			// Revoke sharing during a second admitted request. The draft must survive.
			const auto draft = editor->toPlainText();
			button->click();
			if (button->text() != "Cancel Soma generation")
				return finish(main, false, "second request not admitted");
			share->setChecked(false);
			QTimer::singleShot(600, main, [=] {
				finish(main,
				       !hs::somaCall("discover").enabled && button->text() == "Generate with Soma" &&
					       editor->toPlainText() == draft,
				       "actual OBS module discovery, disabled refusal, native shader draft delivery, private compile, revocation");
			});
		});
		compilerPoll->start(100);
	});
	timer->start(100);
}
void event(enum obs_frontend_event e, void *)
{
	if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
		if (main)
			QTimer::singleShot(1000, main, [main] { run(main); });
	} else if (e == OBS_FRONTEND_EVENT_EXIT)
		obs_frontend_remove_event_callback(event, nullptr);
}
} // namespace
bool obs_module_load(void)
{
	if (qEnvironmentVariableIsEmpty("SOMA_HOST_RECEIPT"))
		return false;
	obs_frontend_add_event_callback(event, nullptr);
	return true;
}
