#include "../src/visualizer/milkdrop_catalog.cpp"
#include <cassert>
#include <iostream>
int main()
{
	assert(blob_sha("") == "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391");
	assert(blob_sha("hello\n") == "ce013625030ba8dba906f756967f9e9ca394464a");
	assert(encoded("A/B #%.milk") == "A/B%20%23%25.milk");
	assert(!valid_path("../x.milk") && !valid_path("A//B.milk") && !valid_path("A/x.milk2") &&
	       !valid_path("/absolute.milk"));
	const std::string body = "[preset00]\nzoom=1\n";
	Entry good{"folder/test.milk", blob_sha(body), body.size()};
	assert(preset_bytes(body, good) && !preset_bytes(body + "x", good));
	std::string json = "{\"tree\":[{\"type\":\"blob\",\"mode\":\"100644\",\"path\":\"" + good.path +
			   "\",\"sha\":\"" + good.sha + "\",\"size\":" + std::to_string(good.size) +
			   "},{\"type\":\"blob\",\"mode\":\"120000\",\"path\":\"symlink.milk\",\"sha\":\"" + good.sha +
			   "\",\"size\":10}]}";
	auto out = parse(json);
	assert(out.size() == 1 && out[0].path == good.path);
	bool failed = false;
	try {
		parse("{\"truncated\":true,\"tree\":[]}");
	} catch (...) {
		failed = true;
	}
	assert(failed);
	auto directory = std::filesystem::temp_directory_path() / ("hs-catalog-test-" + std::to_string(getpid()));
	store(directory, good, body);
	assert(preset_bytes(read_regular(directory / (good.sha + ".milk"), max_preset), good));
	std::filesystem::create_symlink(directory / (good.sha + ".milk"), directory / "link.milk");
	assert(read_regular(directory / "link.milk", max_preset).empty());
	// An aliased cache root cannot cross the intended file boundary.
	const auto alias = directory.string() + "-alias";
	std::filesystem::create_directory_symlink(directory, alias);
	assert(read_regular(std::filesystem::path(alias) / (good.sha + ".milk"), max_preset).empty());
	bool denied = false;
	try {
		store_file(alias, "unexpected.milk", body);
	} catch (...) {
		denied = true;
	}
	assert(denied && !std::filesystem::exists(directory / "unexpected.milk"));
	std::filesystem::remove(alias);
	std::atomic<bool> stopping{true};
	bool cancelled = false;
	try {
		installed_entries(directory, {good}, &stopping);
	} catch (...) {
		cancelled = true;
	}
	assert(cancelled);
	store_file(directory, std::string("tree-") + tree_revision + ".json", json);
	{
		auto cache = std::unique_ptr<hs_milkdrop_catalog, decltype(&hs_milkdrop_catalog_destroy)>(
			hs_milkdrop_catalog_create(directory.c_str(), nullptr), hs_milkdrop_catalog_destroy);
		assert(cache && hs_milkdrop_catalog_refresh(cache.get()));
		cache->worker.join();
		const auto id = entry_id(good);
		assert(id >= 4 && hs_milkdrop_catalog_downloaded_id(cache.get(), good.path.c_str()) == id);
		assert(hs_milkdrop_catalog_next(cache.get(), 0) == 1 && hs_milkdrop_catalog_next(cache.get(), 1) == 2);
		assert(hs_milkdrop_catalog_next(cache.get(), 2) == id &&
		       hs_milkdrop_catalog_next(cache.get(), id) == 0);
		auto *bytes = hs_milkdrop_catalog_data(cache.get(), id);
		assert(bytes && body == bytes);
		bfree(bytes);
		char path[4096];
		assert(hs_milkdrop_catalog_cached(cache.get(), good.path.c_str(), path, sizeof(path)));
		assert(std::filesystem::path(path) == directory / (good.sha + ".milk"));
		store_file(directory, good.sha + ".milk", std::string(body.size(), 'x'));
		assert(!hs_milkdrop_catalog_cached(cache.get(), good.path.c_str(), path, sizeof(path)));
		assert(!hs_milkdrop_catalog_data(cache.get(), id));
		assert(hs_milkdrop_catalog_next(cache.get(), 2) == 0);
		assert(!hs_milkdrop_catalog_download(cache.get(), "https://example.com/x.milk"));
	}
	std::filesystem::remove_all(directory);
	std::cout << "MILKDROP_CATALOG_UNIT_PASS\n";
}
