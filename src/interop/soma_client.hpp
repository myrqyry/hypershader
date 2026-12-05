#pragma once
#include <obs.h>
#include <util/platform.h>
#include <QString>
#include <string>

namespace hs {
using SomaCall = bool (*)(obs_data_t *, obs_data_t *);
struct SomaResult {
	bool available = false, enabled = false;
	QString state, ticket, text, error;
};
inline SomaResult somaCall(SomaCall call, const char *op, const QString &ticket = {}, const QString &prompt = {})
{
	if (!call)
		return {};
	auto *request = obs_data_create();
	auto *response = obs_data_create();
	obs_data_set_int(request, "version", 1);
	obs_data_set_string(request, "op", op);
	obs_data_set_string(request, "ticket", ticket.toUtf8().constData());
	obs_data_set_string(request, "prompt", prompt.toUtf8().constData());
	SomaResult result;
	if (call(request, response) && obs_data_get_int(response, "version") == 1) {
		result.available = true;
		result.enabled = obs_data_get_bool(response, "enabled");
		result.state = QString::fromUtf8(obs_data_get_string(response, "state"));
		result.ticket = QString::fromUtf8(obs_data_get_string(response, "ticket"));
		result.text = QString::fromUtf8(obs_data_get_string(response, "text"));
		result.error = QString::fromUtf8(obs_data_get_string(response, "error"));
	}
	obs_data_release(response);
	obs_data_release(request);
	return result;
}
// Control thread only. Resolve every time; never retain provider pointers.
inline SomaResult somaCall(const char *op, const QString &ticket = {}, const QString &prompt = {})
{
	auto *module = obs_get_module("live-latent-lab-soma");
	auto *library = module ? obs_get_module_lib(module) : nullptr;
	auto call = library ? reinterpret_cast<SomaCall>(os_dlsym(library, "soma_inference_v1")) : nullptr;
	return somaCall(call, op, ticket, prompt);
}
} // namespace hs
