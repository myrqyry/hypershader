// Test-only companion module, never distributed. Real OBS/Soma/HyperShader UI,
// deterministic local HTTP fixture; this is not a model-quality test.
#include "../src/interop/soma_client.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QCheckBox>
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
			if (!bytes.contains("Authorization: Bearer fixture-key") || !bytes.contains("Fixture shader") ||
			    request.object().value("max_tokens").toInt() != 1024) {
				socket->disconnectFromHost();
				return;
			}
			const auto body =
				QJsonDocument(
					QJsonObject{
						{"choices",
						 QJsonArray{QJsonObject{
							 {"message",
							  QJsonObject{
								  {"content",
								   "// soma-host-fixture\nvoid hs_shade_pixel(out vec4 fragColor, in vec2 fragCoord) { fragColor = vec4(1.0, 0.0, 0.0, 1.0); }"}}}}}}})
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
