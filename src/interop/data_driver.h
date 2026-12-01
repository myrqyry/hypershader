#pragma once
#include <stdbool.h>
#include <string.h>
#include <graphics/graphics.h>
#include "urlsource_snapshot_v1.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_data_driver hs_data_driver;
#define HS_DATA_MAX_KEYS 8
#define HS_DRIVER_NEURAL_TENSOR 14
#define HS_TENSOR_SOURCE_ID "lll.sight.mlvc_decoder_source"
#define HS_SD_TENSOR_KIND 7u
#define HS_SD_PROCESSOR_SOURCE_ID "lll.sight.sd_latent_processor_source"
#define HS_SD_DENOISER_SOURCE_ID "lll.sight.sd_latent_denoiser_source"
static inline bool hs_sd_tensor_source(const char*id){return id&&(!strcmp(id,HS_SD_PROCESSOR_SOURCE_ID)||!strcmp(id,HS_SD_DENOISER_SOURCE_ID));}
static inline bool hs_tensor_source_accepts(const char*id,unsigned kind){return kind==HS_SD_TENSOR_KIND?hs_sd_tensor_source(id):id&&kind>=1&&kind<=6&&!strcmp(id,HS_TENSOR_SOURCE_ID);}
typedef struct hs_data_key { char uuid[37]; int age_ms; unsigned tensor_kind,tensor_metric; } hs_data_key;
typedef struct hs_data_sample { bool valid; float value; } hs_data_sample;
// One explicit SD FP32 texture provider per shader instance.
void hs_data_driver_configure_texture(hs_data_driver *driver,const char *uuid);
// Graphics context only; nonblocking cache acquisition, no provider call.
// The caller owns the texture and upload revision.
bool hs_data_driver_upload_texture(hs_data_driver *driver,gs_texture_t **texture,uint64_t *revision);
void hs_data_driver_configure_many(hs_data_driver *driver,const hs_data_key *keys,size_t count);
void hs_data_driver_read_many(hs_data_driver *driver,const hs_data_key *keys,size_t count,hs_data_sample *samples);
hs_data_driver *hs_data_driver_create(void);
void hs_data_driver_destroy(hs_data_driver *driver);
void hs_data_driver_configure(hs_data_driver *driver,const char *uuid,int age_ms);
// Nonblocking cached value. False means use the ordinary shader control.
bool hs_data_driver_read(hs_data_driver *driver,const char *uuid,int age_ms,float *value);
#ifdef HS_DATA_DRIVER_TEST
hs_data_driver *hs_data_driver_create_for_test(urlsource_snapshot_v1_fn reader);
#endif
#ifdef __cplusplus
}
#endif
