// SPDX-License-Identifier: GPL-2.0-or-later
#include "channel_image_worker.h"
#include "runtime/asset-worker.hpp"
#include "runtime/noise-field-cache.hpp"
#include "runtime/block-dds.hpp"
#include <filesystem>
#include <string>
#include <variant>
#include <vector>
#include <algorithm>
#include <cmath>
#include <array>
#include <memory>
#include <mutex>
#ifdef HS_HAVE_FASTNOISE2
#include <FastNoise/FastNoise.h>
#endif

namespace {
using BlockPtr=std::shared_ptr<const hypershader::BlockImage>;
// Worker-side identity: hash accelerates exact byte comparison, never
// substitutes for it. No file path/mtime dependency and no graphics calls.
struct InternSlot {
    uint64_t hash=0;
    std::weak_ptr<const hypershader::BlockImage> image;
};
std::mutex block_intern_mutex;
std::array<InternSlot,512> block_intern;
BlockPtr intern_blocks(hypershader::BlockImage image)
{
    uint64_t hash=14695981039346656037ULL;
    for(auto byte:image.blocks){hash^=byte;hash*=1099511628211ULL;}
    std::lock_guard<std::mutex> lock(block_intern_mutex);
    InternSlot *empty=nullptr;
    for(auto &slot:block_intern){
        auto current=slot.image.lock();
        if(!current){if(!empty)empty=&slot;continue;}
        if(slot.hash==hash&&current->width==image.width&&current->height==image.height&&
           current->format==image.format&&current->blocks==image.blocks)return current;
    }
    if(!empty)return {};
    auto result=std::make_shared<const hypershader::BlockImage>(std::move(image));
    empty->hash=hash;
    empty->image=result;
    return result;
}

#ifndef HS_COMPRESSED_TEXTURE_BUDGET_BYTES
#define HS_COMPRESSED_TEXTURE_BUDGET_BYTES (128ULL*1024*1024)
#endif
constexpr size_t compressed_budget=HS_COMPRESSED_TEXTURE_BUDGET_BYTES;
// All registry access is serialized by OBS graphics ownership, not by the
// worker mutex. Fixed slots; no allocations or byte comparisons to find hits.
struct ResidentBlock {
    BlockPtr image;
    graphics_t *context=nullptr;
    gs_texture_t *texture=nullptr;
    size_t refs=0;
};
std::array<ResidentBlock,256> resident_blocks;
size_t resident_bytes=0;

void release_resident(void *lease)
{
    auto &entry=*static_cast<ResidentBlock*>(lease);
    if(--entry.refs)return;
    gs_texture_destroy(entry.texture);
    resident_bytes-=entry.image->blocks.size();
    entry={};
    blog(LOG_DEBUG,"[hypershader] Compressed residency retired; payload=%llu",
         (unsigned long long)resident_bytes);
}

bool acquire_resident(const BlockPtr &image, hs_channel_image_t &output)
{
    ResidentBlock *empty=nullptr,*match=nullptr;
    auto *context=gs_get_context();
    if(!context)return false;
    for(auto &entry:resident_blocks){
        if(!entry.refs){if(!empty)empty=&entry;continue;}
        if(entry.context==context&&entry.image==image){match=&entry;break;}
    }
    if(!match){
        const size_t bytes=image->blocks.size();
        if(!empty||bytes>compressed_budget||resident_bytes>compressed_budget-bytes){
            blog(LOG_WARNING,"[hypershader] Compressed image residency limit reached; previous channel retained");
            return false;
        }
        const uint8_t *blocks=image->blocks.data();
        const auto format=image->format==hypershader::BlockFormat::BC1?GS_DXT1:GS_DXT5;
        auto *texture=gs_texture_create(image->width,image->height,format,1,&blocks,0);
        if(!texture)return false;
        empty->image=image;
        empty->context=context;
        empty->texture=texture;
        resident_bytes+=bytes;
        match=empty;
        blog(LOG_DEBUG,"[hypershader] Compressed residency uploaded; payload=%llu",
             (unsigned long long)resident_bytes);
    }else{
        blog(LOG_DEBUG,"[hypershader] Compressed residency reused; payload=%llu",
             (unsigned long long)resident_bytes);
    }
    ++match->refs;
    output.generated_texture=match->texture;
    output.generated_lease=match;
    output.release_generated_lease=release_resident;
    return true;
}

struct Decoded {
    hs_channel_image_t image{};
    hypershader::NoiseFieldPtr pixels;
    uint32_t size = 0;
    BlockPtr compressed;
    Decoded() = default;
    Decoded(const Decoded &) = delete;
    Decoded &operator=(const Decoded &) = delete;
    Decoded(Decoded &&other) noexcept : image(std::exchange(other.image, {})), pixels(std::move(other.pixels)), size(other.size), compressed(std::move(other.compressed)) {}
    Decoded &operator=(Decoded &&other) noexcept
    {
        if (this != &other) {
            hs_channel_image_free(&image);
            image = std::exchange(other.image, {});
            pixels = std::move(other.pixels);
            size = other.size;
            compressed = std::move(other.compressed);
        }
        return *this;
    }
    ~Decoded() { hs_channel_image_free(&image); }
};

std::optional<Decoded> decode_image(const std::string &path)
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
    auto name=file.filename().u8string();
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char ch){
        return char(ch>='A'&&ch<='Z'?ch-'A'+'a':ch);
    });
    const bool bc1=name.size()>=8&&name.compare(name.size()-8,8,".bc1.dds")==0;
    const bool bc3=name.size()>=8&&name.compare(name.size()-8,8,".bc3.dds")==0;
    if(bc1||bc3){
        auto decoded=hypershader::read_block_dds(file,bytes,bc1?hypershader::BlockFormat::BC1:hypershader::BlockFormat::BC3);
        if(!decoded)return {};
        result.compressed=intern_blocks(std::move(*decoded));
        if(!result.compressed)return {};
        return result;
    }
    if (!hs_channel_image_decode(&result.image, path.c_str()))
        return {};
    return result;
}

#ifdef HS_HAVE_FASTNOISE2
// All access happens on source asset workers, never on the graphics lane.
hypershader::NoiseFieldCache noiseCache(16u * 1024u * 1024u, 32);
hypershader::NoiseFieldPixels generate_noise(const hs_noise_request &r)
{
    // Construct only known, shallow graphs. No untrusted serialized node trees.
    FastNoise::SmartNode<> graph;
    if (r.mode == 2) {
        auto cell = FastNoise::New<FastNoise::CellularDistance>();
        if (!cell) return {};
        cell->SetScale(1.0f);
        graph = cell;
    } else {
        auto simplex = FastNoise::New<FastNoise::Simplex>();
        if (!simplex) return {};
        simplex->SetScale(1.0f);
        if (r.mode == 1) {
            auto fractal = FastNoise::New<FastNoise::FractalRidged>();
            if (!fractal) return {};
            fractal->SetSource(simplex);
            fractal->SetOctaveCount(r.octaves);
            graph = fractal;
        } else {
            auto fractal = FastNoise::New<FastNoise::FractalFBm>();
            if (!fractal) return {};
            fractal->SetSource(simplex);
            fractal->SetOctaveCount(r.octaves);
            graph = fractal;
        }
        if (r.mode == 3) {
            auto warp = FastNoise::New<FastNoise::DomainWarpGradient>();
            if (!warp) return {};
            warp->SetScale(2.0f);
            warp->SetWarpAmplitude(1.25f);
            warp->SetSource(graph);
            graph = warp;
        }
    }
    const size_t count = size_t(r.size) * size_t(r.size);
    std::vector<float> values(count);
    const float step = float(r.scale) / float(r.size);
    if (r.tile)
        graph->GenTileable2D(values.data(), r.size, r.size, step, step, r.seed);
    else
        graph->GenUniformGrid2D(values.data(), 0, 0, r.size, r.size, step, step, r.seed);
    hypershader::NoiseFieldPixels pixels(count * 4);
    for (size_t i = 0; i < count; ++i) {
        if (!std::isfinite(values[i])) return {};
        const auto n = uint8_t(std::lround(std::clamp(values[i] * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f));
        pixels[i*4] = pixels[i*4+1] = pixels[i*4+2] = n;
        pixels[i*4+3] = 255;
    }
    blog(LOG_DEBUG, "[hypershader] Generated procedural field mode=%d size=%d seed=%d octaves=%d scale=%d tile=%d",
         r.mode,r.size,r.seed,r.octaves,r.scale,int(r.tile));
    return pixels;
}
#endif

using Request = std::variant<std::string, hs_noise_request>;
std::optional<Decoded> decode(const Request &request)
{
    if (const auto *path = std::get_if<std::string>(&request))
        return decode_image(*path);
#ifdef HS_HAVE_FASTNOISE2
    const auto &r = std::get<hs_noise_request>(request);
    if (!hs_noise_valid(&r)) return {};
    const hypershader::NoiseFieldKey key{r.mode,r.size,r.seed,r.octaves,r.scale,int(r.tile)};
    auto pixels = noiseCache.get(key, [&] { return generate_noise(r); });
    if (!pixels) return {};
    Decoded result;
    result.size = uint32_t(r.size);
    result.pixels = std::move(pixels);
    return result;
#else
    return {};
#endif
}
}

struct hs_channel_worker {
    starter::runtime::AssetWorker<Request, Decoded, 4> worker{decode};
};

extern "C" bool hs_noise_available(void)
{
#ifdef HS_HAVE_FASTNOISE2
    return true;
#else
    return false;
#endif
}

extern "C" bool hs_noise_valid(const hs_noise_request *r)
{
    return r && r->mode >= 0 && r->mode <= 3 && r->size >= 64 && r->size <= 1024 &&
        !(r->size & (r->size - 1)) && r->seed >= -1000000 && r->seed <= 1000000 &&
        r->octaves >= 1 && r->octaves <= 5 && r->scale >= 1 && r->scale <= 32;
}
extern "C" bool hs_noise_equal(const hs_noise_request *a, const hs_noise_request *b)
{
    return a && b && a->mode == b->mode && a->size == b->size && a->seed == b->seed &&
        a->octaves == b->octaves && a->scale == b->scale && a->tile == b->tile;
}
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

extern "C" bool hs_channel_worker_request_noise(struct hs_channel_worker *worker, size_t slot, const hs_noise_request *request)
{
    if (!worker) return false;
    if (!hs_noise_available() || !hs_noise_valid(request)) {
        worker->worker.cancel(slot);
        return false;
    }
    try { return worker->worker.request(slot, *request); }
    catch (...) { worker->worker.cancel(slot); return false; }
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
    if(candidate->compressed){
        if(!acquire_resident(candidate->compressed,candidate->image))return -1;
    } else if (candidate->size) {
        const uint8_t *pixels = candidate->pixels->data();
        candidate->image.generated_texture = gs_texture_create(candidate->size, candidate->size, GS_RGBA, 1, &pixels, 0);
        if (!candidate->image.generated_texture) return -1;
    } else if (!hs_channel_image_upload(&candidate->image))
        return -1;
    hs_channel_image_free(image);
    *image = std::exchange(candidate->image, {});
    return 1;
}
