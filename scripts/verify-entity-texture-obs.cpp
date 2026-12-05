// Real libobs/OpenGL texture transfer and readback; no live OBS session.
#include <obs.h>
#include "scene/entity_texture.h"
#include <array>
#include <cstdio>
#include <cstring>

using Records = std::array<float, HS_ENTITY_CAPACITY * 4>;
static bool matches(gs_texture_t *texture, const Records &expected)
{
    if (!texture || gs_texture_get_width(texture) != HS_ENTITY_CAPACITY ||
        gs_texture_get_height(texture) != 1 || gs_texture_get_color_format(texture) != GS_RGBA32F)
        return false;
    auto *stage = gs_stagesurface_create(HS_ENTITY_CAPACITY, 1, GS_RGBA32F);
    if (!stage) return false;
    gs_stage_texture(stage, texture);
    uint8_t *bytes = nullptr;
    uint32_t pitch = 0;
    bool ok = false;
    if (gs_stagesurface_map(stage, &bytes, &pitch)) {
        ok = pitch >= sizeof(expected) && std::memcmp(bytes, expected.data(), sizeof(expected)) == 0;
        gs_stagesurface_unmap(stage);
    }
    gs_stagesurface_destroy(stage);
    return ok;
}

int main()
{
    if (!obs_startup("en-US", nullptr, nullptr)) return 2;
    obs_video_info video{};
    video.graphics_module = "libobs-opengl";
    video.fps_num = 30;
    video.fps_den = 1;
    video.base_width = video.base_height = video.output_width = video.output_height = 256;
    video.output_format = VIDEO_FORMAT_RGBA;
    video.scale_type = OBS_SCALE_DISABLE;
    if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS) { obs_shutdown(); return 3; }
    obs_enter_graphics();
    hs_entity_texture cache{}, other{};
    Records data{};
    for (size_t i = 0; i < HS_ENTITY_CAPACITY; ++i)
        data[i*4] = data[i*4+1] = -1;
    const auto empty = data;
    data[0] = .25f; data[1] = .75f; data[2] = .03f; data[3] = 1;
    bool ok = hs_entity_texture_update(&cache, data.data()) && matches(cache.texture, data);
    auto *original = cache.texture;
    for (int i=0; i<120; ++i)
        ok &= hs_entity_texture_update(&cache, data.data());
    ok &= cache.uploads == 1 && cache.reused == 120 && cache.texture == original && matches(cache.texture,data);
    data[0] = .5f;
    ok &= hs_entity_texture_update(&cache,data.data()) && cache.uploads == 2 && matches(cache.texture,data);
    data[4] = .7f; data[5] = .1f; data[6] = .06f; data[7] = 2;
    ok &= hs_entity_texture_update(&cache,data.data()) && cache.uploads == 3 && matches(cache.texture,data);
    ok &= hs_entity_texture_update(&other,empty.data()) && matches(other.texture,empty) && matches(cache.texture,data);
    data = empty;
    ok &= hs_entity_texture_update(&cache,data.data()) && cache.uploads == 4 && matches(cache.texture,empty);
    ok &= hs_entity_texture_update(&cache,data.data()) && cache.uploads == 4 && cache.reused == 121;
    ok &= cache.texture == original;
    hs_entity_texture_destroy(&cache);
    ok &= !cache.texture && !cache.valid;
    ok &= hs_entity_texture_update(&cache,data.data()) && cache.uploads == 1 && matches(cache.texture,empty);
    hs_entity_texture_destroy(&other);
    hs_entity_texture_destroy(&cache);
    obs_leave_graphics();
    obs_shutdown();
    printf("ENTITY_TEXTURE_GPU unchanged=120 changed=3 independent=1 recreated=1 PASS=%d\n", int(ok));
    return ok ? 0 : 1;
}
