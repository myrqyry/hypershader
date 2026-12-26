#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_milkdrop hs_milkdrop;
typedef struct hs_milkdrop_catalog hs_milkdrop_catalog;
typedef struct hs_milkdrop_status {
	uint64_t rendered, uploaded, audio_frames, nonzero_frames;
	int64_t active_preset;
	char error[256];
	uint32_t uploaded_width, uploaded_height;
} hs_milkdrop_status;
bool hs_milkdrop_available(void);
hs_milkdrop *hs_milkdrop_create(void);
/* Control lane only. The worker is owned by the source. */
void hs_milkdrop_configure(hs_milkdrop *, bool active, bool audio, int width, int height, int fps, int render_scale, int64_t preset,
			   const char *path, int automatic, double duration, double fade);
void hs_milkdrop_set_catalog(hs_milkdrop *, hs_milkdrop_catalog *);
void hs_milkdrop_visible(hs_milkdrop *, bool visible);
void hs_milkdrop_reload(hs_milkdrop *);
void hs_milkdrop_audio_epoch(hs_milkdrop *);
void hs_milkdrop_pcm(hs_milkdrop *, const float *left, const float *right, size_t frames, bool muted);
bool hs_milkdrop_active(const hs_milkdrop *);
uint64_t hs_milkdrop_status_revision(hs_milkdrop *);
void hs_milkdrop_status_get(hs_milkdrop *, hs_milkdrop_status *);
/* Graphics lane. Never waits for the rendering worker. */
void hs_milkdrop_draw(hs_milkdrop *, uint32_t width, uint32_t height);
/* Control lane stop/join, then graphics lane resource destruction. */
void hs_milkdrop_stop(hs_milkdrop *);
void hs_milkdrop_destroy(hs_milkdrop *);
#ifdef __cplusplus
}
#endif
