#ifndef SYNAPSE_PROGRAM_COLOR_V1_H
#define SYNAPSE_PROGRAM_COLOR_V1_H
#include <stdint.h>
/* Optional Aftermarket reader. Last completed explicit SDR program pixel
 * sample, encoded 0xRRGGBB, or -1 when unavailable. Process lifetime only;
 * not a live signal, not the ink chooser, no capture on read.
 * Resolve/call on the UI thread; never retain a pointer across module unload. */
#define SYNAPSE_PROGRAM_COLOR_V1 "aftermarket_program_color_v1"
typedef int32_t (*synapse_program_color_reader_v1)(void);
static inline uint32_t synapse_program_color_rgba_v1(int32_t rgb) {
    uint32_t c=(uint32_t)rgb;
    return 0xff000000u|((c&0xffu)<<16)|(c&0xff00u)|((c>>16)&0xffu);
}
#endif
