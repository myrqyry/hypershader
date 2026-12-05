#include "../src/interop/soma_client.hpp"
#include <cstdio>

static bool fixture(obs_data_t *req, obs_data_t *res)
{
	if (obs_data_get_int(req, "version") != 1)
		return false;
	obs_data_set_int(res, "version", 1);
	obs_data_set_bool(res, "enabled", true);
	const std::string op = obs_data_get_string(req, "op");
	if (op == "submit" && std::string(obs_data_get_string(req, "prompt")) == "fixture prompt") {
		obs_data_set_string(res, "state", "pending");
		obs_data_set_string(res, "ticket", "fixture-ticket");
	} else if (op == "read" && std::string(obs_data_get_string(req, "ticket")) == "fixture-ticket") {
		obs_data_set_string(res, "state", "succeeded");
		obs_data_set_string(res, "text", "fixture shader");
	} else
		obs_data_set_string(res, "state", "rejected");
	return true;
}

int main()
{
	auto absent = hs::somaCall(nullptr, "discover");
	if (absent.available)
		return 1;
	auto submitted = hs::somaCall(fixture, "submit", {}, "fixture prompt");
	if (!submitted.available || submitted.state != "pending" || submitted.ticket != "fixture-ticket")
		return 2;
	auto result = hs::somaCall(fixture, "read", submitted.ticket);
	if (result.state != "succeeded" || result.text != "fixture shader")
		return 3;
	if (hs::somaCall(fixture, "read", "wrong").state != "rejected")
		return 4;
	puts("Soma optional consumer contract PASS");
}
