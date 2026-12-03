// Real libobs/OpenGL test of barycentric face-surface geometry. No inference mocks.
#include <obs.h>
#include <graphics/graphics.h>
#include "mediapipe/face_surface.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static bool sample(gs_texture_t *texture, unsigned x, unsigned y, std::array<float, 4> &out)
{
	auto *stage = gs_stagesurface_create(HS_FACE_SURFACE_SIZE, HS_FACE_SURFACE_SIZE, GS_RGBA32F);
	if (!stage)
		return false;
	gs_stage_texture(stage, texture);
	uint8_t *pixels = nullptr;
	uint32_t pitch = 0;
	bool ok = gs_stagesurface_map(stage, &pixels, &pitch);
	if (ok) {
		const float *pixel = (const float *)(pixels + y * pitch + x * sizeof(float) * 4);
		for (unsigned i = 0; i < 4; i++)
			out[i] = pixel[i];
		gs_stagesurface_unmap(stage);
	}
	gs_stagesurface_destroy(stage);
	return ok;
}
static std::vector<uint8_t> read_surface(gs_texture_t *texture)
{
    auto *stage = gs_stagesurface_create(HS_FACE_SURFACE_SIZE,HS_FACE_SURFACE_SIZE,GS_RGBA32F);
    if (!stage || !texture) {
        if(stage) gs_stagesurface_destroy(stage);
        return {};
    }
    gs_stage_texture(stage,texture);
    uint8_t *pixels=nullptr;
    uint32_t pitch=0;
    std::vector<uint8_t> out;
    const size_t row=HS_FACE_SURFACE_SIZE*4*sizeof(float);
    if(gs_stagesurface_map(stage,&pixels,&pitch)) {
        if(pitch>=row) {
            out.resize(row*HS_FACE_SURFACE_SIZE);
            for(unsigned y=0;y<HS_FACE_SURFACE_SIZE;++y)
                std::memcpy(out.data()+y*row,pixels+y*pitch,row);
        }
        gs_stagesurface_unmap(stage);
    }
    gs_stagesurface_destroy(stage);
    return out;
}

int main(int argc, char **argv)
{
	if (argc != 2 || !obs_startup("en-US", nullptr, nullptr))
		return 2;
	obs_video_info video{};
	video.graphics_module = "libobs-opengl";
	video.fps_num = 30;
	video.fps_den = 1;
	video.base_width = 256;
	video.base_height = 256;
	video.output_width = 256;
	video.output_height = 256;
	video.output_format = VIDEO_FORMAT_RGBA;
	video.scale_type = OBS_SCALE_DISABLE;
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS) {
		obs_shutdown();
		return 3;
	}
	bool pass = false;
	obs_enter_graphics();
	hs_face_surface *surface = hs_face_surface_create(argv[1]);
	if (surface) {
		std::array<float, 468 * 4> points{};
		for (size_t i = 0; i < 468; i++) {
			points[i * 4] = -1.0f;
			points[i * 4 + 1] = -1.0f;
			points[i * 4 + 3] = 0.0f;
		}
		// Topology triangle zero is [0,11,302]. All other vertices are invalid.
		points[0] = 0.25f;
		points[1] = 0.25f;
		points[3] = 1;
		points[11 * 4] = 0.75f;
		points[11 * 4 + 1] = 0.25f;
		points[11 * 4 + 3] = 1;
		points[302 * 4] = 0.50f;
		points[302 * 4 + 1] = 0.75f;
		points[302 * 4 + 3] = 1;
		const bool drawn = hs_face_surface_render(surface, points.data(), 468);
		std::array<float, 4> center{}, outside{}, cleared{};
		const bool first = drawn && sample(hs_face_surface_texture(surface), 128, 100, center) &&
				   sample(hs_face_surface_texture(surface), 5, 5, outside);
		auto *indices = hs_face_surface_triangles(surface);
		// Check the uploaded triangle lookup using real libobs readback.
		bool indicesValid = false;
		if (indices) {
			auto *stage = gs_stagesurface_create(HS_FACE_TRIANGLE_COUNT, 1, GS_RGBA32F);
			if (stage) {
				gs_stage_texture(stage, indices);
				uint8_t *pixels = nullptr;
				uint32_t pitch = 0;
				if (gs_stagesurface_map(stage, &pixels, &pitch)) {
					const float *tri = (const float *)pixels;
					indicesValid = (tri[0] == 0 && tri[1] == 11 && tri[2] == 302);
					gs_stagesurface_unmap(stage);
				}
				gs_stagesurface_destroy(stage);
			}
		}
        // Z and positive visibility magnitude are not raster inputs.
        const auto initialStats = hs_face_surface_get_stats(surface);
        const auto initialPixels = read_surface(hs_face_surface_texture(surface));
        points[2] = 42.f; points[3] = .5f;
        std::array<float,4> unchanged{}, moved{}, restored{}, repeatedClear{};
        bool reuse = hs_face_surface_render(surface, points.data(), 468) &&
            sample(hs_face_surface_texture(surface),128,100,unchanged) &&
            unchanged == center;
        // A static landmark stream may have new inference Z/confidence
        // every time. Verify a full 120-result run does not flush or draw.
        for (unsigned i=0; i<120; ++i) {
            points[2] = float(i);
            points[3] = .5f + float(i)/240.f;
            reuse &= hs_face_surface_render(surface,points.data(),468);
        }
        reuse &= sample(hs_face_surface_texture(surface),128,100,unchanged) && unchanged == center;
        reuse &= !initialPixels.empty() && read_surface(hs_face_surface_texture(surface)) == initialPixels;
        const auto reusedStats = hs_face_surface_get_stats(surface);
        reuse &= initialStats.vertex_uploads == 1 && initialStats.raster_passes == 1 &&
            reusedStats.vertex_uploads == initialStats.vertex_uploads &&
            reusedStats.raster_passes == initialStats.raster_passes &&
            reusedStats.reused == initialStats.reused + 121;
        points[0] = .01f; points[11*4] = .2f; points[302*4] = .1f;
        bool change = hs_face_surface_render(surface, points.data(),468) &&
            sample(hs_face_surface_texture(surface),128,100,moved) && moved[3] < .05f;
        points[0] = .25f; points[11*4] = .75f; points[302*4] = .50f;
        change &= hs_face_surface_render(surface,points.data(),468) &&
            sample(hs_face_surface_texture(surface),128,100,restored) && restored == center;
        change &= read_surface(hs_face_surface_texture(surface)) == initialPixels;
        const auto changedStats = hs_face_surface_get_stats(surface);
        change &= changedStats.vertex_uploads == 3 && changedStats.raster_passes == 3;
		const bool lost = hs_face_surface_render(surface, nullptr, 0);
		const bool second = lost && sample(hs_face_surface_texture(surface), 128, 100, cleared);
        const auto lostStats = hs_face_surface_get_stats(surface);
        bool emptyReuse = hs_face_surface_render(surface,nullptr,0) &&
            sample(hs_face_surface_texture(surface),128,100,repeatedClear) && repeatedClear == cleared;
        const auto emptyStats = hs_face_surface_get_stats(surface);
        emptyReuse &= lostStats.raster_passes == 4 && lostStats.vertex_uploads == 3 &&
            emptyStats.raster_passes == lostStats.raster_passes &&
            emptyStats.vertex_uploads == lostStats.vertex_uploads &&
            emptyStats.reused == lostStats.reused + 1;
        points[3] = std::nanf("");
        bool invalid = hs_face_surface_render(surface,points.data(),468) &&
            sample(hs_face_surface_texture(surface),128,100,repeatedClear) &&
            repeatedClear[3] < .05f;
        points[3] = 1.f;
        bool recovered = hs_face_surface_render(surface,points.data(),468) &&
            sample(hs_face_surface_texture(surface),128,100,restored) && restored == center;
        printf("FACE_SURFACE_GPU reuse=%d moved=%d empty_reuse=%d invalid=%d reacquired=%d\n",
            int(reuse),int(change),int(emptyReuse),int(invalid),int(recovered));
        pass = reuse && change && emptyReuse && invalid && recovered && first && second && indicesValid && center[3] > 0.95f && center[0] > 0 && center[0] < 1 &&
		       center[1] >= 0 && center[2] >= 0 && center[1] + center[2] <= 1.02f && outside[3] < 0.05f &&
		       cleared[3] < 0.05f;
		printf("FACE_SURFACE_GPU drawn=%d index=%d center=[%.3f %.3f %.3f %.3f] outside_alpha=%.3f lost=%d cleared_alpha=%.3f PASS=%d\n",
		       int(drawn), int(indicesValid), center[0], center[1], center[2], center[3], outside[3], int(lost),
		       cleared[3], int(pass));
		hs_face_surface_destroy(surface);
	}
	obs_leave_graphics();
	obs_shutdown();
	return pass ? 0 : 1;
}
