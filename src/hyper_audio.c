#include "hyper_audio.h"
#include "audio_thread.h"
#include <math.h>
#include <util/threading.h>
#include <util/platform.h>
#include <obs-module.h>
#include "audio/audio_processor.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

bool hyper_audio_init(struct hypershader_data *s)
{
	if (!s)
		return false;

    memset(s->stereo_render.pcm,128,sizeof(s->stereo_render.pcm));
    memset(s->stereo_result.pcm,128,sizeof(s->stereo_result.pcm));
	// Default settings
	audio_t *audio=obs_get_audio();
    atomic_init(&s->audio_sample_rate,audio?(int)audio_output_get_sample_rate(audio):48000);
	s->audio_window_size = 1024;

	// Initialize atomic locks for audio
	pthread_mutex_init(&s->audio_lock, NULL);
	pthread_mutex_init(&s->audio_results_lock, NULL);
	pthread_cond_init(&s->audio_cv, NULL);

	// Initialize audio thread state machine
	if (!audio_thread_manager_init(&s->audio_thread_mgr)) {
		blog(LOG_ERROR, "[hypershader] Failed to init audio thread manager");
		goto fail;
	}

	// Initialize FFT settings
	s->fft_n = 1;
	while (s->fft_n < s->audio_window_size)
		s->fft_n <<= 1;

	s->fft_cfg = kiss_fftr_alloc(s->fft_n, 0, NULL, NULL);
	s->fft_in = bzalloc(s->fft_n * sizeof(kiss_fft_scalar));
	s->fft_out = bzalloc((s->fft_n / 2 + 1) * sizeof(kiss_fft_cpx));
	s->fft_window = bzalloc(s->audio_window_size * sizeof(float));

	// Generate Window Function (Hann default)
	for (int i = 0; i < s->audio_window_size; i++) {
		s->fft_window[i] =
			0.5f * (1.0f - cosf(2.0f * (float)M_PI * (float)i / (float)(s->audio_window_size - 1)));
	}

	s->fft_texture_history = bzalloc(AUDIO_TEX_WIDTH * sizeof(float));

	/* Initialize lock-free ring buffer (4x window size, power of 2) */
	size_t lockfree_capacity = s->audio_window_size * 4;
	size_t actual_capacity = 1;
	while (actual_capacity < lockfree_capacity)
		actual_capacity <<= 1;

	s->audio_lockfree_ring.data = bzalloc(actual_capacity * sizeof(float));
	s->audio_lockfree_ring.capacity = actual_capacity;
	s->audio_lockfree_ring.history_capacity = 16384;
	s->audio_lockfree_ring.history = bzalloc(16384 * sizeof(float));
	atomic_store(&s->audio_lockfree_ring.write_pos, 0);
	atomic_store(&s->audio_lockfree_ring.read_pos, 0);
	atomic_store(&s->audio_lockfree_ring.reset_pos, 0);
	atomic_store(&s->audio_lockfree_ring.reset_pending, false);

    s->stereo_ring.capacity=4096;
    s->stereo_ring.data=bzalloc(s->stereo_ring.capacity*sizeof(*s->stereo_ring.data));
    if(!s->stereo_ring.data)s->stereo_ring.capacity=0;
    atomic_init(&s->stereo_ring.write,0);atomic_init(&s->stereo_ring.read,0);

	/* Initialize timestamp and latency monitoring */
	s->last_audio_ts = 0;
	s->audio_latency_monitor.avg_process_time_ns = 0;
	s->audio_latency_monitor.consecutive_overruns = 0;

	if (!s->fft_cfg || !s->fft_in || !s->fft_out || !s->fft_window) {
		goto fail;
	}

	/* Check lock-free ring allocation */
	if (!s->audio_lockfree_ring.data || !s->audio_lockfree_ring.history) {
		blog(LOG_ERROR, "[hypershader] Failed to allocate lock-free audio ring buffer");
		goto fail;
	}

	s->audio_system_healthy = true;
	return true;

fail:
	hyper_audio_destroy(s);
	return false;
}

void hyper_audio_destroy(struct hypershader_data *s)
{
	if (!s)
		return;

	if (s->fft_cfg) {
		kiss_fftr_free(s->fft_cfg);
		s->fft_cfg = NULL;
	}
	bfree(s->fft_in);
	s->fft_in = NULL;
	bfree(s->fft_out);
	s->fft_out = NULL;
	bfree(s->fft_window);
	s->fft_window = NULL;
	bfree(s->audio_status_message);
	s->audio_status_message = NULL;
	bfree(s->fft_texture_history);
	s->fft_texture_history = NULL;

    bfree(s->stereo_ring.data);s->stereo_ring.data=NULL;s->stereo_ring.capacity=0;

	/* Free pre-allocated scratch buffer */
	bfree(s->audio_mono_scratch);
	s->audio_mono_scratch = NULL;
	s->audio_mono_scratch_size = 0;

	/* Free lock-free ring buffer */
	bfree(s->audio_lockfree_ring.data);
	s->audio_lockfree_ring.data = NULL;
	s->audio_lockfree_ring.capacity = 0;
	bfree(s->audio_lockfree_ring.history);
	s->audio_lockfree_ring.history = NULL;
	s->audio_lockfree_ring.history_capacity = 0;

	/* Free pre-allocated audio worker buffer */
	bfree(s->audio_localbuf);
	s->audio_localbuf = NULL;
	s->audio_localbuf_size = 0;

	/* Destroy thread manager */
	audio_thread_manager_destroy(&s->audio_thread_mgr);

	/* Destroy pthread primitives */
	pthread_mutex_destroy(&s->audio_lock);
	pthread_mutex_destroy(&s->audio_results_lock);
	pthread_cond_destroy(&s->audio_cv);
}

void hyper_audio_update_settings(struct hypershader_data *s, obs_data_t *settings)
{
	if (!s || !settings)
		return;

	long long requested_fft = obs_data_get_int(settings, "audio_fft_size");
	int new_fft = requested_fft >= 2 && requested_fft <= 16384 &&
		!(requested_fft & (requested_fft - 1)) ? (int)requested_fft : 1024;
	int new_window = (int)obs_data_get_int(settings, "audio_window_type");
	if (new_fft <= 0)
		new_fft = 1024;

    const bool stereo=obs_data_get_bool(settings,"stereo_analysis")&&s->stereo_ring.data;
    uint_fast64_t stereo_request=atomic_load_explicit(&s->stereo_request,memory_order_relaxed);
    while((bool)(stereo_request&1)!=stereo){
        const uint_fast64_t next=((stereo_request+2)&~UINT64_C(1))|(uint64_t)stereo;
        if(atomic_compare_exchange_weak_explicit(&s->stereo_request,&stereo_request,next,memory_order_release,memory_order_relaxed))break;
    }
    const uint32_t scope=hs_scope_encode(obs_data_get_int(settings,"scope_trigger_mode"),
        obs_data_get_int(settings,"scope_trigger_fallback"),obs_data_get_int(settings,"scope_trigger_samples"),
        obs_data_get_int(settings,"scope_trigger_level"),obs_data_get_int(settings,"scope_trigger_hysteresis"));
    uint_fast64_t request=atomic_load_explicit(&s->scope_request,memory_order_relaxed);
    while((uint32_t)request!=scope){
        const uint64_t next=((request+UINT64_C(0x100000000))&UINT64_C(0xffffffff00000000))|scope;
        if(atomic_compare_exchange_weak_explicit(&s->scope_request,&request,next,memory_order_release,memory_order_relaxed))break;
    }

	/* The settings callback can run many times before the worker wakes up.
	 * Compare both active and pending configurations under the same lock so
	 * a single 0->1024 request doesn't get queued/logged every frame. */
	pthread_mutex_lock(&s->audio_lock);
	bool active_matches = new_fft == s->audio_fft_size && new_window == s->audio_window_type;
	bool pending_matches = atomic_load_explicit(&s->audio_reconfig_pending, memory_order_seq_cst) &&
		new_fft == s->next_audio_fft_size && new_window == s->next_audio_window_type;
	if (!active_matches && !pending_matches) {
		blog(LOG_INFO, "[hypershader] Scheduling FFT reconfig: %d->%d", s->audio_fft_size, new_fft);
		s->next_audio_fft_size = new_fft;
		s->next_audio_window_type = new_window;
		atomic_store_explicit(&s->audio_reconfig_pending, true, memory_order_seq_cst);
		pthread_cond_signal(&s->audio_cv);
	}
	pthread_mutex_unlock(&s->audio_lock);
}

static void stereo_neutral(struct hs_stereo_result *r)
{
    if(!r->stamp)return;
    memset(r,0,sizeof(*r));memset(r->pcm,128,sizeof(r->pcm));
}
void hyper_audio_snapshot(struct hypershader_data *s, float *out_level, float *out_peak, float *out_bands,
			  float *out_beat, float *out_envelope, float *out_music, uint8_t *out_texture, double *out_phase8, uint64_t *out_music_stamp)
{
	if (!s)
		return;

    const uint64_t scope_request=atomic_load_explicit(&s->scope_request,memory_order_acquire);
    const bool triggered=hs_scope_decode((uint32_t)scope_request).mode!=0;
    if (!atomic_load_explicit(&s->workload_active,memory_order_acquire) ||
        !atomic_load_explicit(&s->audio_capture_admitted,memory_order_acquire) ||
        atomic_load_explicit(&s->audio_capture_epoch,memory_order_acquire)!=
        atomic_load_explicit(&s->workload_epoch,memory_order_seq_cst)) {
        atomic_store_explicit(&s->scope_live_snapshot,scope_request|((uint64_t)(triggered?HS_SCOPE_WAITING:HS_SCOPE_FREE)<<HS_SCOPE_STATE_SHIFT),memory_order_release);
        stereo_neutral(&s->stereo_render);
        if(out_level)*out_level=0;
        if(out_peak)*out_peak=0;
        if(out_bands)memset(out_bands,0,8*sizeof(float));
        if(out_beat)*out_beat=0;
        if(out_envelope)*out_envelope=0;
        if(out_music)memset(out_music,0,HS_MUSIC_FIELDS*sizeof(float));
        if(out_phase8)*out_phase8=0;
        if(out_music_stamp)*out_music_stamp=0;
        if(out_texture){
            memset(out_texture,0,AUDIO_TEX_WIDTH);
            memset(out_texture+AUDIO_TEX_WIDTH,128,AUDIO_TEX_WIDTH);
        }
        return;
    }
	pthread_mutex_lock(&s->audio_results_lock);
    const uint64_t stereo_request=atomic_load_explicit(&s->stereo_request,memory_order_acquire);
    if(stereo_request&1){
        const uint64_t now=os_gettime_ns(),pcm=atomic_load_explicit(&s->last_audio_capture_ns,memory_order_acquire);
        const struct hs_stereo_result *r=&s->stereo_result;
        if(r->epoch==stereo_request&&r->stamp&&now>=r->stamp&&now-r->stamp<=HS_STEREO_FRESH_NS&&
           pcm&&now>=pcm&&now-pcm<=HS_STEREO_FRESH_NS){
            if(s->stereo_render.stamp!=r->stamp||s->stereo_render.epoch!=r->epoch)
                memcpy(&s->stereo_render,r,sizeof(*r));
        }else stereo_neutral(&s->stereo_render);
    }else stereo_neutral(&s->stereo_render);

	if (out_level)
		*out_level = s->audio_level;

	if (out_peak)
		*out_peak = s->audio_peak;

	// out_bands should be size 8
	if (out_bands) {
		// Assuming user passes correct size or we iterate 8
		// hypershader_data defines audio_bands as float[8]
		memcpy(out_bands, s->audio_bands, sizeof(float) * 8);
	}

	if (out_beat)
		*out_beat = s->audio_beat;

	if (out_envelope)
		*out_envelope = s->audio_envelope;
	if (out_music)
        memcpy(out_music,s->audio_music,sizeof(s->audio_music));
    if(out_music){
        const unsigned request=atomic_load_explicit(&s->spectral_request,memory_order_acquire);
        const uint64_t now=request?os_gettime_ns():0,pcm=request?atomic_load_explicit(&s->last_audio_capture_ns,memory_order_acquire):0;
        const bool fresh=request&&request==s->spectral_result_request&&s->spectral_result_epoch==
            atomic_load_explicit(&s->scope_route_epoch,memory_order_acquire)&&pcm&&now>=pcm&&now-pcm<=UINT64_C(250000000)&&
            s->spectral_result_stamp&&now>=s->spectral_result_stamp&&now-s->spectral_result_stamp<=UINT64_C(250000000);
        if(!fresh)memset(out_music+HS_MUSIC_CENTROID,0,(HS_MUSIC_BASS_SUB-HS_MUSIC_CENTROID)*sizeof(float));
        const bool bass_fresh=(request&HS_BASS_REQUEST)&&s->bass_result_epoch==
            atomic_load_explicit(&s->scope_route_epoch,memory_order_acquire)&&pcm&&now>=pcm&&now-pcm<=UINT64_C(250000000)&&
            s->bass_result_stamp&&now>=s->bass_result_stamp&&now-s->bass_result_stamp<=UINT64_C(250000000);
        if(!bass_fresh)memset(out_music+HS_MUSIC_BASS_SUB,0,(HS_MUSIC_FIELDS-HS_MUSIC_BASS_SUB)*sizeof(float));
    }
    if(out_phase8)*out_phase8=s->audio_music_phase8;
    if(out_music_stamp)*out_music_stamp=s->audio_music_stamp;

	// out_texture should be AUDIO_TEX_WIDTH * AUDIO_TEX_HEIGHT bytes (512*2 typically)
	if (out_texture) {
        memcpy(out_texture, s->audio_texture_data, sizeof(uint8_t) * AUDIO_TEX_WIDTH * AUDIO_TEX_HEIGHT);
        enum hs_scope_state state=HS_SCOPE_FREE;
        if(triggered){
            const uint64_t now=os_gettime_ns(),pcm=atomic_load_explicit(&s->last_audio_capture_ns,memory_order_acquire);
            const bool matches=s->scope_result_request==scope_request&&s->scope_result_epoch==atomic_load_explicit(&s->scope_route_epoch,memory_order_acquire);
            const bool fresh=matches&&pcm&&now>=pcm&&now-pcm<=HS_SCOPE_FRESH_NS&&
                s->scope_result_stamp&&now>=s->scope_result_stamp&&now-s->scope_result_stamp<=HS_SCOPE_FRESH_NS;
            state=fresh?s->scope_result_state:HS_SCOPE_WAITING;
            if(!fresh)memset(out_texture+AUDIO_TEX_WIDTH,128,HS_SCOPE_WIDTH);
        }else if(hs_scope_decode((uint32_t)s->scope_result_request).mode)
            memset(out_texture+AUDIO_TEX_WIDTH,128,HS_SCOPE_WIDTH);
        atomic_store_explicit(&s->scope_live_snapshot,scope_request|((uint64_t)state<<HS_SCOPE_STATE_SHIFT),memory_order_release);
	}

	pthread_mutex_unlock(&s->audio_results_lock);
}
