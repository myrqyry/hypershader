#include "milkdrop_catalog.h"
#include <obs.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(HS_HAVE_PROJECTM) && defined(HAVE_LIBCURL)
#include <curl/curl.h>
#include <filesystem>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cerrno>
#include <stdexcept>

namespace hs_catalog_detail {
constexpr const char *tree_revision = "0180df21f5e0bd39b9060cc5de420ed2f1f9e509";
constexpr const char *repository = "projectM-visualizer/presets-cream-of-the-crop";
constexpr size_t max_index = 8 * 1024 * 1024, max_preset = 256 * 1024;
constexpr size_t max_results = 200;
struct Entry {
	std::string path, sha;
	size_t size;
};
std::string lower(std::string value)
{
	for (auto &c : value)
		c = char(std::tolower(static_cast<unsigned char>(c)));
	return value;
}
bool hex_sha(const std::string &s)
{
	return s.size() == 40 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
		       return (c >= 'a' && c <= 'f') || (c >= '0' && c <= '9');
	       });
}
bool valid_path(const std::string &s)
{
	if (s.empty() || s.size() > 1024 || s.front() == '/' || s.size() < 5 ||
	    s.compare(s.size() - 5, 5, ".milk") != 0)
		return false;
	size_t start = 0;
	while (start < s.size()) {
		auto slash = s.find('/', start);
		auto part = s.substr(start, slash == std::string::npos ? slash : slash - start);
		if (part.empty() || part == "." || part == ".." || part.find('\\') != std::string::npos ||
		    std::any_of(part.begin(), part.end(), [](unsigned char c) { return c < 32 || c == 127; }))
			return false;
		if (slash == std::string::npos)
			break;
		start = slash + 1;
	}
	return true;
}
std::vector<Entry> parse(const std::string &data)
{
	auto release = [](obs_data_t *x) {
		if (x)
			obs_data_release(x);
	};
	std::unique_ptr<obs_data_t, decltype(release)> root(obs_data_create_from_json(data.c_str()), release);
	if (!root || obs_data_get_bool(root.get(), "truncated"))
		throw std::runtime_error("Incomplete or invalid public catalog");
	auto ar = [](obs_data_array_t *x) {
		if (x)
			obs_data_array_release(x);
	};
	std::unique_ptr<obs_data_array_t, decltype(ar)> tree(obs_data_get_array(root.get(), "tree"), ar);
	if (!tree || obs_data_array_count(tree.get()) > 20000)
		throw std::runtime_error("Invalid public catalog inventory");
	std::vector<Entry> out;
	for (size_t i = 0; i < obs_data_array_count(tree.get()); ++i) {
		std::unique_ptr<obs_data_t, decltype(release)> row(obs_data_array_item(tree.get(), i), release);
		if (!row || std::strcmp(obs_data_get_string(row.get(), "type"), "blob") ||
		    std::strcmp(obs_data_get_string(row.get(), "mode"), "100644"))
			continue;
		std::string path = obs_data_get_string(row.get(), "path"), sha = obs_data_get_string(row.get(), "sha");
		auto size = obs_data_get_int(row.get(), "size");
		if (valid_path(path) && hex_sha(sha) && size > 0 && size <= static_cast<long long>(max_preset))
			out.push_back({std::move(path), std::move(sha), size_t(size)});
	}
	if (out.empty())
		throw std::runtime_error("No supported .milk files in catalog");
	std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) { return a.path < b.path; });
	if (std::adjacent_find(out.begin(), out.end(),
			       [](const Entry &a, const Entry &b) { return a.path == b.path; }) != out.end())
		throw std::runtime_error("Duplicate catalog paths");
	return out;
}
struct Buffer {
	std::string data;
	size_t maximum;
};
size_t receive(char *data, size_t size, size_t count, void *ptr)
{
	auto &b = *static_cast<Buffer *>(ptr);
	if (size && count > (b.maximum - b.data.size()) / size)
		return 0;
	try {
		b.data.append(data, size * count);
	} catch (...) {
		return 0;
	}
	return size * count;
}
int cancel(void *p, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
	return static_cast<std::atomic<bool> *>(p)->load() ? 1 : 0;
}
std::string get(const std::string &url, size_t limit, std::atomic<bool> &stopping)
{
	std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
	if (!curl)
		throw std::runtime_error("Cannot initialize HTTPS downloader");
	Buffer body{{}, limit};
	curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "HyperShader-Milkdrop-Catalog/1");
	curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, 4000L);
	curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, 20000L);
	curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
	curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
	curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, receive);
	curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &body);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, cancel);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &stopping);
	curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
	auto result = curl_easy_perform(curl.get());
	long code = 0;
	curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &code);
	if (result != CURLE_OK)
		throw std::runtime_error(std::string("HTTPS download failed: ") + curl_easy_strerror(result));
	if (code != 200)
		throw std::runtime_error("GitHub returned HTTP " + std::to_string(code));
	return std::move(body.data);
}
std::string encoded(const std::string &path)
{
	static constexpr char hex[] = "0123456789ABCDEF";
	std::string result;
	for (unsigned char c : path) {
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '/' ||
		    c == '-' || c == '_' || c == '.' || c == '~')
			result += char(c);
		else {
			result += '%';
			result += hex[c >> 4];
			result += hex[c & 15];
		}
	}
	return result;
}
// Git blob object identity for cache integrity. TLS and the fixed upstream
// revision establish transport provenance; SHA-1 here is not a signature.
std::string blob_sha(const std::string &body)
{
	std::string input = "blob " + std::to_string(body.size());
	input += '\0';
	input += body;
	const uint64_t bits = uint64_t(input.size()) * 8;
	input += char(0x80);
	while (input.size() % 64 != 56)
		input += '\0';
	for (int shift = 56; shift >= 0; shift -= 8)
		input += char(bits >> shift);
	std::array<uint32_t, 5> h{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
	auto rot = [](uint32_t x, unsigned n) {
		return (x << n) | (x >> (32 - n));
	};
	for (size_t offset = 0; offset < input.size(); offset += 64) {
		std::array<uint32_t, 80> w{};
		for (size_t j = 0; j < 16; j++)
			for (size_t k = 0; k < 4; k++)
				w[j] = (w[j] << 8) | static_cast<unsigned char>(input[offset + j * 4 + k]);
		for (size_t j = 16; j < 80; j++)
			w[j] = rot(w[j - 3] ^ w[j - 8] ^ w[j - 14] ^ w[j - 16], 1);
		auto [a, b, c, d, e] = h;
		for (size_t j = 0; j < 80; j++) {
			uint32_t f, k;
			if (j < 20) {
				f = (b & c) | (~b & d);
				k = 0x5a827999;
			} else if (j < 40) {
				f = b ^ c ^ d;
				k = 0x6ed9eba1;
			} else if (j < 60) {
				f = (b & c) | (b & d) | (c & d);
				k = 0x8f1bbcdc;
			} else {
				f = b ^ c ^ d;
				k = 0xca62c1d6;
			}
			uint32_t t = rot(a, 5) + f + e + k + w[j];
			e = d;
			d = c;
			c = rot(b, 30);
			b = a;
			a = t;
		}
		h[0] += a;
		h[1] += b;
		h[2] += c;
		h[3] += d;
		h[4] += e;
	}
	char hex[41];
	std::snprintf(hex, sizeof(hex), "%08x%08x%08x%08x%08x", h[0], h[1], h[2], h[3], h[4]);
	return hex;
}
bool preset_bytes(const std::string &data, const Entry &entry)
{
	return data.size() == entry.size && data.find('\0') == std::string::npos &&
	       data.find("[preset00]") != std::string::npos && blob_sha(data) == entry.sha;
}
std::string read_regular(const std::filesystem::path &path, size_t limit)
{
	int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
	if (fd < 0)
		return {};
	struct Close {
		int fd;
		~Close() { close(fd); }
	} guard{fd};
	struct stat st {};
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || uint64_t(st.st_size) > limit)
		return {};
	std::string out(size_t(st.st_size), '\0');
	size_t at = 0;
	while (at < out.size()) {
		auto n = read(fd, out.data() + at, out.size() - at);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return {};
		at += size_t(n);
	}
	char extra;
	ssize_t n;
	do {
		n = read(fd, &extra, 1);
	} while (n < 0 && errno == EINTR);
	if (n != 0)
		return {};
	return out;
}
void store_file(const std::filesystem::path &directory, const std::string &filename, const std::string &body)
{
	std::filesystem::create_directories(directory);
	if (std::filesystem::is_symlink(std::filesystem::symlink_status(directory)))
		throw std::runtime_error("Preset cache directory is a symlink");
	auto temp = (directory / ".milkdrop-XXXXXX").string();
	std::vector<char> name(temp.begin(), temp.end());
	name.push_back('\0');
	int fd = mkstemp(name.data());
	if (fd < 0)
		throw std::runtime_error("Cannot create preset cache file");
	bool ok = false;
	size_t at = 0;
	while (at < body.size()) {
		auto n = write(fd, body.data() + at, body.size() - at);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		at += size_t(n);
	}
	const int closed = close(fd);
	if (at == body.size() && closed == 0)
		ok = rename(name.data(), (directory / filename).c_str()) == 0;
	if (!ok) {
		unlink(name.data());
		throw std::runtime_error("Cannot save preset cache file");
	}
}
void store(const std::filesystem::path &directory, const Entry &e, const std::string &body)
{
	if (!preset_bytes(body, e))
		throw std::runtime_error("Downloaded preset does not match its catalog identity or .milk format");
	store_file(directory, e.sha + ".milk", body);
}
} // namespace hs_catalog_detail
using namespace hs_catalog_detail;

struct hs_milkdrop_catalog {
	std::string directory;
	std::mutex mutex;
	std::vector<Entry> entries;
	std::string status = "Load the projectM public catalog (no preset files are bundled).";
	std::atomic<uint64_t> revision{0};
	std::atomic<bool> stopping{false}, busy{false};
	std::thread worker;
	obs_weak_source_t *owner = nullptr;
	hs_milkdrop_catalog(const char *p, obs_source_t *source)
		: directory(p ? p : ""),
		  owner(source ? obs_source_get_weak_source(source) : nullptr)
	{
	}
	~hs_milkdrop_catalog()
	{
		stopping.store(true);
		if (worker.joinable())
			worker.join();
		if (owner)
			obs_weak_source_release(owner);
	}
	void notify_ui()
	{
		if (!owner || stopping.load())
			return;
		obs_weak_source_addref(owner);
		obs_queue_task(
			OBS_TASK_UI,
			[](void *data) {
				auto *weak = static_cast<obs_weak_source_t *>(data);
				if (auto *source = obs_weak_source_get_source(weak)) {
					obs_source_update_properties(source);
					obs_source_release(source);
				}
				obs_weak_source_release(weak);
			},
			owner, false);
	}
	void message(std::string value)
	{
		std::lock_guard<std::mutex> lock(mutex);
		status = std::move(value);
		revision.fetch_add(1);
	}
	bool launch(bool refresh, Entry e = {})
	{
		if (busy.exchange(true))
			return false;
		if (worker.joinable())
			worker.join();
		message(refresh ? "Loading public catalog..." : "Downloading selected preset...");
		try {
			worker = std::thread([this, refresh, e = std::move(e)] {
				try {
					if (refresh) {
						const auto filename = std::string("tree-") + tree_revision + ".json";
						auto data = read_regular(std::filesystem::path(directory) / filename,
									 max_index);
						std::vector<Entry> next;
						if (!data.empty())
							try {
								next = parse(data);
							} catch (const std::exception &) {
							}
						if (next.empty()) {
							data = get(std::string("https://api.github.com/repos/") +
									   repository + "/git/trees/" + tree_revision +
									   "?recursive=1",
								   max_index, stopping);
							next = parse(data);
							store_file(directory, filename, data);
						}
						std::lock_guard<std::mutex> lock(mutex);
						entries = std::move(next);
						status = std::to_string(entries.size()) +
							 " presets indexed. Search by author, category or title.";
						revision.fetch_add(1);
					} else {
						auto body = get(std::string("https://raw.githubusercontent.com/") +
									repository + "/" + tree_revision + "/" +
									encoded(e.path),
								max_preset, stopping);
						if (stopping.load())
							throw std::runtime_error("Download cancelled");
						store(directory, e, body);
						message("Downloaded: " + e.path +
							" — select Use downloaded preset to load.");
					}
				} catch (const std::exception &err) {
					message(err.what());
				} catch (...) {
					message("Catalog request failed");
				}
				busy.store(false);
				revision.fetch_add(1);
				notify_ui();
			});
			return true;
		} catch (...) {
			busy.store(false);
			message("Cannot start catalog worker");
			return false;
		}
	}
};
extern "C" bool hs_milkdrop_catalog_available()
{
	return true;
}
extern "C" hs_milkdrop_catalog *hs_milkdrop_catalog_create(const char *path, obs_source_t *source)
{
	if (!path || !*path)
		return nullptr;
	try {
		return new hs_milkdrop_catalog(path, source);
	} catch (...) {
		return nullptr;
	}
}
extern "C" void hs_milkdrop_catalog_destroy(hs_milkdrop_catalog *c)
{
	delete c;
}
extern "C" bool hs_milkdrop_catalog_refresh(hs_milkdrop_catalog *c)
{
	return c && c->launch(true);
}
extern "C" bool hs_milkdrop_catalog_download(hs_milkdrop_catalog *c, const char *path)
{
	if (!c)
		return false;
	if (!path || !*path) {
		c->message("Select a catalog preset first.");
		return false;
	}
	Entry e;
	{
		std::lock_guard<std::mutex> lock(c->mutex);
		auto it = std::find_if(c->entries.begin(), c->entries.end(),
				       [&](const Entry &x) { return x.path == path; });
		if (it == c->entries.end()) {
			c->status = "Load the catalog and select a valid preset.";
			c->revision.fetch_add(1);
			return false;
		}
		e = *it;
	}
	return c->launch(false, std::move(e));
}
extern "C" uint64_t hs_milkdrop_catalog_revision(hs_milkdrop_catalog *c)
{
	return c ? c->revision.load() : 0;
}
extern "C" void hs_milkdrop_catalog_status(hs_milkdrop_catalog *c, char *out, size_t size)
{
	if (!out || !size)
		return;
	if (!c) {
		std::snprintf(out, size, "Public catalog unavailable");
		return;
	}
	std::lock_guard<std::mutex> lock(c->mutex);
	std::snprintf(out, size, "%s", c->status.c_str());
}
extern "C" void hs_milkdrop_catalog_populate(hs_milkdrop_catalog *c, obs_property_t *p, const char *search,
					     const char *selected)
{
	if (!p)
		return;
	obs_property_list_clear(p);
	obs_property_list_add_string(p, "Select a preset…", "");
	if (!c)
		return;
	auto query = lower(search ? search : "");
	std::lock_guard<std::mutex> lock(c->mutex);
	size_t count = 0;
	bool found = false;
	for (const auto &e : c->entries) {
		if (count >= max_results)
			break;
		if (!query.empty() && lower(e.path).find(query) == std::string::npos)
			continue;
		obs_property_list_add_string(p, e.path.c_str(), e.path.c_str());
		found |= selected && e.path == selected;
		++count;
	}
	if (selected && *selected && !found) {
		auto it = std::find_if(c->entries.begin(), c->entries.end(),
				       [&](const Entry &e) { return e.path == selected; });
		if (it != c->entries.end())
			obs_property_list_add_string(p, it->path.c_str(), it->path.c_str());
	}
}
extern "C" bool hs_milkdrop_catalog_cached(hs_milkdrop_catalog *c, const char *path, char *out, size_t size)
{
	if (!out || !size)
		return false;
	*out = 0;
	if (!c)
		return false;
	if (!path || !*path) {
		c->message("Select a catalog preset first.");
		return false;
	}
	try {
		Entry e;
		{
			std::lock_guard<std::mutex> lock(c->mutex);
			auto it = std::find_if(c->entries.begin(), c->entries.end(),
					       [&](const Entry &x) { return x.path == path; });
			if (it == c->entries.end()) {
				c->status = "Load the catalog and select a valid preset.";
				c->revision.fetch_add(1);
				return false;
			}
			e = *it;
		}
		auto file = (std::filesystem::path(c->directory) / (e.sha + ".milk")).string();
		if (file.size() >= size || !preset_bytes(read_regular(file, max_preset), e)) {
			c->message("Preset is not cached or failed integrity verification. Download it first.");
			return false;
		}
		std::memcpy(out, file.c_str(), file.size() + 1);
		return true;
	} catch (...) {
		return false;
	}
}
#else
struct hs_milkdrop_catalog {};
extern "C" bool hs_milkdrop_catalog_available()
{
	return false;
}
extern "C" hs_milkdrop_catalog *hs_milkdrop_catalog_create(const char *, obs_source_t *)
{
	return nullptr;
}
extern "C" void hs_milkdrop_catalog_destroy(hs_milkdrop_catalog *) {}
extern "C" bool hs_milkdrop_catalog_refresh(hs_milkdrop_catalog *)
{
	return false;
}
extern "C" bool hs_milkdrop_catalog_download(hs_milkdrop_catalog *, const char *)
{
	return false;
}
extern "C" uint64_t hs_milkdrop_catalog_revision(hs_milkdrop_catalog *)
{
	return 0;
}
extern "C" void hs_milkdrop_catalog_status(hs_milkdrop_catalog *, char *out, size_t n)
{
	if (out && n)
		std::snprintf(out, n, "Public catalog unavailable in this build");
}
extern "C" void hs_milkdrop_catalog_populate(hs_milkdrop_catalog *, obs_property_t *, const char *, const char *) {}
extern "C" bool hs_milkdrop_catalog_cached(hs_milkdrop_catalog *, const char *, char *, size_t)
{
	return false;
}
#endif
