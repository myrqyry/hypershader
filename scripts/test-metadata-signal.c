#include "audio/metadata_signal.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    const float bands[8] = {10,11,12,13,14,15,16,17};
    const float music[HS_MUSIC_FIELDS] = {20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36};
    const float stereo[HS_ST_FIELDS]={.2f,.4f,-1.f,.9f,.333f,1.f};
    const struct { const char *tag; float value; } cases[] = {
        {"level",1},{"PEAK",2},{"beat",3},{"envelope",4},
        {"bass",10},{"mid",13},{"treble",16},
        {"band0",10},{"band1",11},{"band2",12},{"band3",13},
        {"band4",14},{"band5",15},{"band6",16},{"band7",17},
        {"kick",20},{"snare",21},{"flux",22},{"bpm",23},
        {"beat_phase",24},{"bar_phase",25},{"beat_confidence",26},
        {"spectral_centroid_hz",27},{"spectral_rolloff_hz",28},{"spectral_valid",29},{"pitch_hz",30},{"pitch_valid",31},
        {"bass_sub",32},{"bass_low",33},{"bass_mid",34},{"bass_upper",35},{"bass_detail_valid",36},
        {"stereo_left",.2f},{"stereo_right",.4f},{"STEREO_CORRELATION",-1.f},
        {"stereo_width",.9f},{"stereo_balance",.333f},{"stereo_valid",1.f},
        {"band8",0},{"levelx",0},{"",0},{NULL,0}
    };
    for (unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i)
        assert(hs_metadata_signal_value(hs_metadata_signal_resolve(cases[i].tag),
            1,2,3,4,bands,music,stereo)==cases[i].value);
    puts("METADATA_SIGNAL_PASS=1");
}
