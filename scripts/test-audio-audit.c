#include "audio/audio_processor.h"
#include <math.h>
#include <util/platform.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"AUDIO AUDIT FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    CHECK(obs_startup("en-US",NULL,NULL));
    CHECK(!obs_get_audio());
    struct hypershader_data *s=calloc(1,sizeof(*s));
    CHECK(s);
    atomic_init(&s->probe_running,true);
    probe_audio_mixes_thread(s);
    bool probe_ok=!atomic_load(&s->probe_running);
    CHECK(!pthread_mutex_init(&s->probe_mutex,NULL));
    CHECK(!hs_mix_probe_start(NULL));
    for(int i=0;i<3;++i){
        CHECK(hs_mix_probe_start(s));
        for(int j=0;j<100&&atomic_load(&s->probe_running);++j)
            os_sleep_ms(2);
        CHECK(!atomic_load(&s->probe_running)&&s->probe_joinable);
    }
    hs_mix_probe_stop(s);
    CHECK(!s->probe_joinable&&!atomic_load(&s->probe_running));
    CHECK(hs_mix_probe_start(s));
    hs_mix_probe_stop(s);
    CHECK(!s->probe_joinable&&!atomic_load(&s->probe_running));
    pthread_mutex_destroy(&s->probe_mutex);

    enum {N=1024};
    float window[N],pcm[N],in[N],history[AUDIO_TEX_WIDTH]={0};
    kiss_fft_cpx bins[N/2+1];
    for(int i=0;i<N;++i){window[i]=1.0f;pcm[i]=sinf(6.283185307179586f*16*i/N);}
    s->audio_window_size=s->fft_n=N;
    s->audio_sample_rate=48000;
    s->fft_cfg=kiss_fftr_alloc(N,0,NULL,NULL);
    CHECK(s->fft_cfg);
    s->fft_in=in;s->fft_out=bins;s->fft_window=window;
    CHECK(!pthread_mutex_init(&s->audio_results_lock,NULL));
    compute_audio_features(s,pcm,N);
    uint8_t raw[AUDIO_TEX_WIDTH];
    memcpy(raw,s->audio_texture_data,sizeof(raw));
    s->fft_texture_history=history;
    for(int i=0;i<32;++i)compute_audio_features(s,pcm,N);
    unsigned peak=0,difference=0;
    for(int i=0;i<AUDIO_TEX_WIDTH;++i){
        if(raw[i]>peak)peak=raw[i];
        unsigned delta=(unsigned)abs((int)raw[i]-(int)s->audio_texture_data[i]);
        if(delta>difference)difference=delta;
    }
    bool spectrum_ok=peak>=18&&peak<=20&&difference<=1;
    printf("AUDIO_PROBE_NO_OUTPUT PASS=%d\nAUDIO_FFT_FALLBACK peak=%u max_difference=%u PASS=%d\n",probe_ok,peak,difference,spectrum_ok);
    kiss_fftr_free(s->fft_cfg);
    pthread_mutex_destroy(&s->audio_results_lock);
    free(s);
    obs_shutdown();
    return probe_ok&&spectrum_ok?0:1;
}
