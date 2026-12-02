#pragma once
#include <stdbool.h>
#include "urlsource_snapshot_v1.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_data_driver hs_data_driver;
#define HS_DATA_MAX_REQUESTS 8
typedef struct hs_data_request {const char *uuid;int age_ms,channel;} hs_data_request;
typedef struct hs_data_sample {char uuid[37];int age_ms,channel;float value;} hs_data_sample;
typedef struct hs_data_snapshot {size_t count;hs_data_sample items[HS_DATA_MAX_REQUESTS];} hs_data_snapshot;
void hs_data_driver_configure_many(hs_data_driver *driver,const hs_data_request *requests,size_t count);
// Copy all fresh samples under a single nonblocking lock.
void hs_data_driver_snapshot(hs_data_driver *driver,hs_data_snapshot *snapshot);
bool hs_data_snapshot_read(const hs_data_snapshot *snapshot,const char *uuid,int age_ms,int channel,float *value);

hs_data_driver *hs_data_driver_create(void);
void hs_data_driver_destroy(hs_data_driver *driver);
void hs_data_driver_configure(hs_data_driver *driver,const char *uuid,int age_ms);
// channel: 0 = URL Source scalar, 1/2 = normalized JKPS playback X/Y.
void hs_data_driver_configure_channel(hs_data_driver *driver,const char *uuid,int age_ms,int channel);
bool hs_data_driver_read_channel(hs_data_driver *driver,const char *uuid,int age_ms,int channel,float *value);
// Nonblocking cached value. False means use the ordinary shader control.
bool hs_data_driver_read(hs_data_driver *driver,const char *uuid,int age_ms,float *value);
#ifdef HS_DATA_DRIVER_TEST
hs_data_driver *hs_data_driver_create_for_test(urlsource_snapshot_v1_fn reader);
void hs_data_driver_set_gesture_reader_for_test(hs_data_driver *driver,bool (*reader)(const char *,int,float *));
#endif
#ifdef __cplusplus
}
#endif
