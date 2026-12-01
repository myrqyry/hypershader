// SPDX-License-Identifier: GPL-2.0-or-later
#include "channel_image_worker.h"
#include "runtime/asset-worker.hpp"
#include <filesystem>
#include <string>

namespace {
struct Decoded {
    hs_channel_image_t image{};
    Decoded() = default;
    Decoded(const Decoded &) = delete;
    Decoded &operator=(const Decoded &) = delete;
    Decoded(Decoded &&other) noexcept : image(std::exchange(other.image, {})) {}
    Decoded &operator=(Decoded &&other) noexcept
    {
        if (this != &other) {
            hs_channel_image_free(&image);
            image = std::exchange(other.image, {});
        }
        return *this;
    }
    ~Decoded() { hs_channel_image_free(&image); }
};

std::optional<Decoded> decode(const std::string &path)
{
    // Restrict local inputs to regular files, not sockets or device streams.
    // The original OBS decoder owns image/GIF state; no texture is created here.
    std::error_code ec;
    const auto file = std::filesystem::u8path(path);
    if (!std::filesystem::is_regular_file(file, ec) || ec)
        return {};
    const auto bytes = std::filesystem::file_size(file, ec);
    if (ec || bytes > 64ULL * 1024 * 1024)
        return {};
    Decoded result;
    if (!hs_channel_image_decode(&result.image, path.c_str()))
        return {};
    return result;
}
}

struct hs_channel_worker {
    starter::runtime::AssetWorker<std::string, Decoded, 4> worker{decode};
};

extern "C" struct hs_channel_worker *hs_channel_worker_create(void)
{
    try { return new hs_channel_worker; }
    catch (...) { return nullptr; }
}

extern "C" void hs_channel_worker_destroy(struct hs_channel_worker *worker)
{
    delete worker;
}

extern "C" bool hs_channel_worker_request(struct hs_channel_worker *worker, size_t slot, const char *path)
{
    if (!worker || !path || !*path) return false;
    try { return worker->worker.request(slot, std::string(path)); }
    catch (...) {
        worker->worker.cancel(slot);
        return false;
    }
}

extern "C" void hs_channel_worker_cancel(struct hs_channel_worker *worker, size_t slot)
{
    if (worker) worker->worker.cancel(slot);
}

extern "C" int hs_channel_worker_commit(struct hs_channel_worker *worker, size_t slot, hs_channel_image_t *image)
{
    if (!worker || !image) return 0;
    auto candidate = worker->worker.take(slot);
    if (!candidate) return 0;
    if (!hs_channel_image_upload(&candidate->image))
        return -1;
    hs_channel_image_free(image);
    *image = std::exchange(candidate->image, {});
    return 1;
}
