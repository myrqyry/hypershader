#include "face_surface.h"
#include "face_surface_triangles.h"
#include "face_atlas_uv.h"

#include <obs-module.h>
#include <graphics/vec3.h>
#include <util/bmem.h>
#include <math.h>
#include <string.h>

/* The topology comes from Shadertastic (GPL-2.0-or-later), with no OpenCV
 * dependency. All drawing occurs on OBS's graphics thread. */
struct hs_face_surface {
	gs_texrender_t *render;
	gs_texture_t *triangles;
	gs_texture_t *uv;
	gs_vertbuffer_t *vertices;
	gs_effect_t *effect;
	/* The only raster inputs are valid normalized X/Y coordinates. */
	float last_xy[468][2];
	bool ready;
	size_t last_vertex_count;
	struct hs_face_surface_stats stats;
};

static struct gs_vb_data *face_vertex_data(void)
{
	const size_t capacity = HS_FACE_TRIANGLE_COUNT * 3;
	struct gs_vb_data *data = gs_vbdata_create();
	if (!data)
		return NULL;
	data->num = capacity;
	data->points = bzalloc(capacity * sizeof(*data->points));
	data->num_tex = 2;
	data->tvarray = bzalloc(2 * sizeof(*data->tvarray));
	if (!data->points || !data->tvarray)
		goto error;
	data->tvarray[0].width = 2;
	data->tvarray[1].width = 1;
	data->tvarray[0].array = bzalloc(capacity * 2 * sizeof(float));
	data->tvarray[1].array = bzalloc(capacity * sizeof(float));
	if (!data->tvarray[0].array || !data->tvarray[1].array)
		goto error;
	return data;
error:
	gs_vbdata_destroy(data);
	return NULL;
}

hs_face_surface *hs_face_surface_create(const char *effect_path)
{
	if (!effect_path || !*effect_path)
		return NULL;
	hs_face_surface *surface = bzalloc(sizeof(*surface));
	if (!surface)
		return NULL;
	surface->render = gs_texrender_create(GS_RGBA32F, GS_ZS_NONE);
	surface->effect = gs_effect_create_from_file(effect_path, NULL);
	struct gs_vb_data *data = face_vertex_data();
	if (data)
		surface->vertices = gs_vertexbuffer_create(data, GS_DYNAMIC);
	if (!surface->vertices && data)
		gs_vbdata_destroy(data);
	surface->triangles = gs_texture_create(HS_FACE_TRIANGLE_COUNT, 1, GS_RGBA32F, 1, NULL, GS_DYNAMIC);
	if (!surface->render || !surface->effect || !surface->vertices || !surface->triangles) {
		hs_face_surface_destroy(surface);
		return NULL;
	}

	float *indices = bmalloc(HS_FACE_TRIANGLE_COUNT * 4 * sizeof(float));
	if (!indices) {
		hs_face_surface_destroy(surface);
		return NULL;
	}
	for (size_t i = 0; i < HS_FACE_TRIANGLE_COUNT; ++i) {
		indices[i * 4 + 0] = (float)hs_face_triangle_indices[i][0];
		indices[i * 4 + 1] = (float)hs_face_triangle_indices[i][1];
		indices[i * 4 + 2] = (float)hs_face_triangle_indices[i][2];
		indices[i * 4 + 3] = 0.0f;
	}
	gs_texture_set_image(surface->triangles, (const uint8_t *)indices, HS_FACE_TRIANGLE_COUNT * 16, false);
	bfree(indices);
	return surface;
}

void hs_face_surface_destroy(hs_face_surface *surface)
{
	if (!surface)
		return;
	if (surface->effect)
		gs_effect_destroy(surface->effect);
	if (surface->vertices)
		gs_vertexbuffer_destroy(surface->vertices);
	if (surface->triangles)
		gs_texture_destroy(surface->triangles);
	if (surface->uv)
		gs_texture_destroy(surface->uv);
	if (surface->render)
		gs_texrender_destroy(surface->render);
	bfree(surface);
}

bool hs_face_surface_render(hs_face_surface *surface, const float *landmarks, size_t count)
{
	if (!surface || !surface->render)
		return false;
	/* Canonicalize invalid points and ignore Z/positive visibility magnitude.
	 * Exact comparison is deliberate: no quantization, no animation threshold,
	 * and no hash collision can suppress a real geometry change. */
	float xy[468][2];
	for (size_t i = 0; i < 468; ++i) {
		const float *v = landmarks && count >= 468 ? landmarks + i * 4 : NULL;
		const bool valid = v && isfinite(v[0]) && isfinite(v[1]) && isfinite(v[3]) &&
			v[3] > 0 && v[0] >= 0 && v[0] <= 1 && v[1] >= 0 && v[1] <= 1;
		xy[i][0] = valid ? v[0] : -1.0f;
		xy[i][1] = valid ? v[1] : -1.0f;
	}
	const bool reusable = surface->ready && gs_texrender_get_texture(surface->render);
	if (reusable && memcmp(surface->last_xy, xy, sizeof(xy)) == 0) {
		++surface->stats.reused;
		return true;
	}
	size_t vertex_count = 0;
	struct gs_vb_data *data = gs_vertexbuffer_get_data(surface->vertices);
	float *bary = data->tvarray[0].array;
	float *tri = data->tvarray[1].array;
	for (size_t i = 0; i < HS_FACE_TRIANGLE_COUNT; ++i) {
		const uint16_t *ids = hs_face_triangle_indices[i];
		if (xy[ids[0]][0] < 0 || xy[ids[1]][0] < 0 || xy[ids[2]][0] < 0)
			continue;
		for (size_t j = 0; j < 3; ++j) {
			struct vec3 *p = &data->points[vertex_count];
			p->x = xy[ids[j]][0];
			p->y = xy[ids[j]][1];
			p->z = 0;
			bary[vertex_count * 2] = j == 0 ? 1.0f : 0.0f;
			bary[vertex_count * 2 + 1] = j == 1 ? 1.0f : 0.0f;
			tri[vertex_count] = ((float)i + 0.5f) / (float)HS_FACE_TRIANGLE_COUNT;
			++vertex_count;
		}
	}
	/* Different incomplete detections can still produce the same empty map. */
	if (reusable && !vertex_count && !surface->last_vertex_count) {
		memcpy(surface->last_xy, xy, sizeof(xy));
		++surface->stats.reused;
		return true;
	}
	surface->ready = false;
	if (vertex_count) {
		gs_vertexbuffer_flush(surface->vertices);
		++surface->stats.vertex_uploads;
	}

	gs_texrender_reset(surface->render);
	if (!gs_texrender_begin(surface->render, HS_FACE_SURFACE_SIZE, HS_FACE_SURFACE_SIZE))
		return false;
	gs_projection_push();
	gs_matrix_push();
	gs_matrix_identity();
	/* MediaPipe coordinates are normalized in the video image, y increasing downward. */
	gs_ortho(0.0f, 1.0f, 1.0f, 0.0f, -100.0f, 100.0f);
	const struct vec4 clear = {0, 0, 0, 0};
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	if (vertex_count) {
		gs_blend_state_push();
		gs_enable_blending(false);
		enum gs_cull_mode previous_cull = gs_get_cull_mode();
		gs_set_cull_mode(GS_NEITHER);
		gs_load_vertexbuffer(surface->vertices);
		gs_load_indexbuffer(NULL);
		while (gs_effect_loop(surface->effect, "Draw"))
			gs_draw(GS_TRIS, 0, (uint32_t)vertex_count);
		gs_load_vertexbuffer(NULL);
		gs_set_cull_mode(previous_cull);
		gs_blend_state_pop();
	}
	gs_matrix_pop();
	gs_projection_pop();
	gs_texrender_end(surface->render);
	surface->last_vertex_count = vertex_count;
	memcpy(surface->last_xy, xy, sizeof(xy));
	surface->ready = true;
	++surface->stats.raster_passes;
	return true;
}

struct hs_face_surface_stats hs_face_surface_get_stats(const hs_face_surface *surface)
{
	return surface ? surface->stats : (struct hs_face_surface_stats){0};
}

gs_texture_t *hs_face_surface_texture(const hs_face_surface *surface)
{
	return surface && surface->render ? gs_texrender_get_texture(surface->render) : NULL;
}

gs_texture_t *hs_face_surface_triangles(const hs_face_surface *surface)
{
	return surface ? surface->triangles : NULL;
}

gs_texture_t *hs_face_surface_uv(hs_face_surface *surface)
{
    if (!surface || !surface->ready)
        return NULL;
    if (!surface->uv) {
        float uv[468][4];
        for (size_t i=0;i<468;++i) {
            uv[i][0]=hs_face_atlas_uv[i][0];
            uv[i][1]=hs_face_atlas_uv[i][1];
            uv[i][2]=0.f;
            uv[i][3]=1.f;
        }
        const uint8_t *data=(const uint8_t *)uv;
        surface->uv=gs_texture_create(468,1,GS_RGBA32F,1,&data,0);
    }
    return surface->uv;
}
