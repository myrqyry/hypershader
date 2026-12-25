#pragma once
#include <obs.h>
#include <set>
#include <string>
// The five native registrations are mandatory. Type Studio exists only in
// the Qt build; renderer choices must not register additional source types.
inline std::pair<bool, size_t> hypershader_source_inventory()
{
	std::set<std::string> ids;
	const char *id = nullptr;
	bool unique = true;
	for (size_t i = 0; obs_enum_source_types(i, &id); ++i)
		if (id && std::string(id).rfind("hypershader_", 0) == 0)
			unique &= ids.insert(id).second;
	const size_t count = ids.size();
	ids.erase("hypershader_type_studio");
	const std::set<std::string> required = {"hypershader_filter", "hypershader_source", "hypershader_transition",
						"hypershader_anime4k_x2", "hypershader_ravu_local"};
	return {unique && ids == required, count};
}
