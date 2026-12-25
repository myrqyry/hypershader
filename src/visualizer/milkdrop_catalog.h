#ifndef HS_MILKDROP_CATALOG_H
#define HS_MILKDROP_CATALOG_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <obs.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_milkdrop_catalog hs_milkdrop_catalog;
bool hs_milkdrop_catalog_available(void);
hs_milkdrop_catalog *hs_milkdrop_catalog_create(const char *directory, obs_source_t *source);
void hs_milkdrop_catalog_destroy(hs_milkdrop_catalog *);
bool hs_milkdrop_catalog_refresh(hs_milkdrop_catalog *);
bool hs_milkdrop_catalog_download(hs_milkdrop_catalog *, const char *path);
uint64_t hs_milkdrop_catalog_revision(hs_milkdrop_catalog *);
void hs_milkdrop_catalog_status(hs_milkdrop_catalog *, char *out, size_t capacity);
void hs_milkdrop_catalog_populate(hs_milkdrop_catalog *, obs_property_t *, const char *search, const char *selected);
bool hs_milkdrop_catalog_cached(hs_milkdrop_catalog *, const char *path, char *out, size_t capacity);
/* Stable SHA-derived IDs (built-ins 0–2, custom file 3). */
void hs_milkdrop_catalog_check(hs_milkdrop_catalog *);
void hs_milkdrop_catalog_add_downloaded(hs_milkdrop_catalog *, obs_property_t *, int64_t selected);
int64_t hs_milkdrop_catalog_downloaded_id(hs_milkdrop_catalog *, const char *path);
int64_t hs_milkdrop_catalog_next(hs_milkdrop_catalog *, int64_t current);
bool hs_milkdrop_catalog_name(hs_milkdrop_catalog *, int64_t id, char *out, size_t);
char *hs_milkdrop_catalog_data(hs_milkdrop_catalog *, int64_t id); /* bfree; verified bytes */
#ifdef __cplusplus
}
#endif
#endif
