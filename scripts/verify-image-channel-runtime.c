#include <obs.h>
#include <graphics/graphics.h>
#include <stdio.h>

#include "channel_image_compat.h"
#include "channel_image_worker.h"
#include <util/platform.h>

/* Read actual GPU pixels, not merely decoder status. */
static bool color(gs_texture_t *texture, unsigned component)
{
    if (!texture) return false;
    gs_stagesurf_t *stage = gs_stagesurface_create(2, 2, GS_RGBA);
    if (!stage) return false;
    gs_stage_texture(stage, texture);
    uint8_t *pixels = NULL;
    uint32_t stride = 0;
    bool match = false;
    if (gs_stagesurface_map(stage, &pixels, &stride)) {
        match = pixels[component] > 100 && pixels[(component+1)%3] < 30 &&
                pixels[(component+2)%3] < 30 && pixels[3] > 200;
        gs_stagesurface_unmap(stage);
    }
    gs_stagesurface_destroy(stage);
    return match;
}

static bool await_image(struct hs_channel_worker *worker, size_t slot, hs_channel_image_t *image)
{
    for (int i = 0; i < 500; ++i) {
        obs_enter_graphics();
        int result = hs_channel_worker_commit(worker, slot, image);
        obs_leave_graphics();
        if (result != 0) return result > 0;
        os_sleep_ms(5);
    }
    return false;
}

static bool async_images(const char *png, const char *gif)
{
    struct hs_channel_worker *worker = hs_channel_worker_create();
    if (!worker) return false;
    hs_channel_image_t image = {0};
    bool ok = hs_channel_worker_request(worker, 0, png) && await_image(worker, 0, &image);
    obs_enter_graphics();
    ok = ok && color(hs_channel_image_texture(&image), 0);
    obs_leave_graphics();
    ok = ok && hs_channel_worker_request(worker, 0, "/missing/hs-test-image.png");
    // Failed replacement must never evict the previous valid texture.
    for (int i=0; i<100; ++i) {
        obs_enter_graphics();
        ok = ok && hs_channel_worker_commit(worker, 0, &image) == 0 &&
             color(hs_channel_image_texture(&image), 0);
        obs_leave_graphics();
        os_sleep_ms(5);
    }
    ok = ok && hs_channel_worker_request(worker, 0, png);
    ok = ok && hs_channel_worker_request(worker, 0, gif);
    ok = ok && await_image(worker, 0, &image);
    obs_enter_graphics();
    ok = ok && hs_channel_image_animated(&image) &&
         hs_channel_image_advance(&image, 150000000ULL) &&
         color(hs_channel_image_texture(&image), 1);
    obs_leave_graphics();
    hs_channel_worker_request(worker, 0, png);
    hs_channel_worker_cancel(worker, 0);
    os_sleep_ms(100);
    obs_enter_graphics();
    ok = ok && hs_channel_worker_commit(worker, 0, &image) == 0 &&
         hs_channel_image_animated(&image);
    obs_leave_graphics();
    hs_channel_worker_request(worker, 1, gif);
    hs_channel_worker_destroy(worker);
    obs_enter_graphics();
    hs_channel_image_free(&image);
    obs_leave_graphics();
    printf("Async channel decode, failure retention, newest request, GIF, cancel and teardown: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

// A compressed texture cannot be read via direct RGBA staging. Sample it
// through the same public graphics API used by the filter, then stage RGBA.
static bool sample_compressed(gs_texture_t *texture, bool alpha)
{
    if (!texture || gs_texture_get_color_format(texture) != (alpha?GS_DXT5:GS_DXT1) ||
        gs_texture_get_width(texture)!=8 || gs_texture_get_height(texture)!=4)
        return false;
    gs_texrender_t *target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    bool ok=false;
    if (target && gs_texrender_begin(target,8,4)) {
        gs_ortho(0,8,0,4,-100,100);
        gs_blend_state_push();
        gs_enable_blending(false);
        gs_effect_t *effect=obs_get_base_effect(OBS_EFFECT_DEFAULT);
        gs_effect_set_texture(gs_effect_get_param_by_name(effect,"image"),texture);
        while(gs_effect_loop(effect,"Draw"))gs_draw_sprite(texture,0,8,4);
        gs_blend_state_pop();
        gs_texrender_end(target);
        gs_stagesurf_t *stage=gs_stagesurface_create(8,4,GS_RGBA);
        if(stage){
            gs_stage_texture(stage,gs_texrender_get_texture(target));
            uint8_t *pixels=NULL;uint32_t stride=0;
            if(gs_stagesurface_map(stage,&pixels,&stride)){
                const uint8_t *a=pixels+stride+4,*b=pixels+stride+6*4;
                ok=a[0]>240&&a[1]<10&&a[2]<10&&(alpha?(a[3]>=62&&a[3]<=66):a[3]>240)&&
                   b[0]<10&&b[1]>240&&b[2]<10&&(alpha?(b[3]>=190&&b[3]<=194):b[3]>240);
                gs_stagesurface_unmap(stage);
            }
            gs_stagesurface_destroy(stage);
        }
    }
    if(target)gs_texrender_destroy(target);
    return ok;
}
static bool compressed_image(const char *dds,const char *bad,bool alpha)
{
    struct hs_channel_worker *worker=hs_channel_worker_create();
    if(!worker)return false;
    hs_channel_image_t image={0};
    bool ok=hs_channel_worker_request(worker,0,dds)&&await_image(worker,0,&image);
    obs_enter_graphics();
    ok=ok&&sample_compressed(hs_channel_image_texture(&image),alpha)&&!hs_channel_image_animated(&image);
    gs_texture_t *original=hs_channel_image_texture(&image);
    obs_leave_graphics();
    if(ok){
        ok=hs_channel_worker_request(worker,0,bad);
        for(int i=0;i<100;++i){
            obs_enter_graphics();
            ok=ok&&hs_channel_worker_commit(worker,0,&image)==0&&hs_channel_image_texture(&image)==original;
            obs_leave_graphics();
            os_sleep_ms(5);
        }
        obs_enter_graphics();
        ok=ok&&sample_compressed(hs_channel_image_texture(&image),alpha);
        obs_leave_graphics();
    }
    hs_channel_worker_destroy(worker);
    obs_enter_graphics();hs_channel_image_free(&image);obs_leave_graphics();
    printf("%s channel compressed format, asymmetric RGB/alpha pixels, invalid replacement retention: %s\n",alpha?"BC3":"BC1",ok?"PASS":"FAIL");
    return ok;
}

// Independent workers, identical blocks under distinct filenames, plus a
// small test-only budget. No software texture double: pointers are libobs GPU textures.
static int await_result(struct hs_channel_worker *worker,size_t slot,hs_channel_image_t *image)
{
    for(int i=0;i<500;++i){
        obs_enter_graphics();
        int result=hs_channel_worker_commit(worker,slot,image);
        obs_leave_graphics();
        if(result)return result;
        os_sleep_ms(5);
    }
    return 0;
}
static bool shared_compressed(const char *bc1,const char *alias,const char *changed,const char *bc3)
{
    struct hs_channel_worker *a=hs_channel_worker_create(),*b=hs_channel_worker_create();
    if(!a||!b){hs_channel_worker_destroy(a);hs_channel_worker_destroy(b);return false;}
    hs_channel_image_t first={0},peer={0},alpha={0};
    bool loaded=hs_channel_worker_request(a,0,bc1)&&await_image(a,0,&first)&&
                hs_channel_worker_request(b,0,alias)&&await_image(b,0,&peer)&&
                hs_channel_worker_request(b,1,bc3)&&await_image(b,1,&alpha);
    obs_enter_graphics();
    gs_texture_t *shared=hs_channel_image_texture(&first);
    bool equal=loaded&&shared&&shared==hs_channel_image_texture(&peer)&&
               shared!=hs_channel_image_texture(&alpha);
    obs_leave_graphics();
    // 16-byte BC1 + 32-byte BC3 exhausts the test budget. A different
    // 16-byte BC1 must not replace the still-visible peer.
    bool rejected=hs_channel_worker_request(b,0,changed)&&await_result(b,0,&peer)==-1;
    obs_enter_graphics();
    bool retained=shared==hs_channel_image_texture(&peer)&&sample_compressed(shared,false);
    hs_channel_image_free(&first);
    bool survives=sample_compressed(hs_channel_image_texture(&peer),false);
    hs_channel_image_free(&alpha);
    obs_leave_graphics();
    bool retry=hs_channel_worker_request(b,0,changed)&&await_image(b,0,&peer);
    obs_enter_graphics();
    bool distinct=retry&&hs_channel_image_texture(&peer)!=shared;
    hs_channel_image_free(&peer);
    obs_leave_graphics();
    hs_channel_worker_destroy(a);hs_channel_worker_destroy(b);
    bool ok=loaded&&equal&&rejected&&retained&&survives&&distinct;
    printf("COMPRESSED_RESIDENCY shared=%d budget_reject=%d retained=%d peer_survives=%d retry_distinct=%d PASS=%d\n",
           equal,rejected,retained,survives,distinct,ok);
    return ok;
}

int main(int argc, char **argv)
{
	if (argc != 10)
		return 2;
	if (!obs_startup("en-US", NULL, NULL))
		return 3;

	struct obs_video_info info = {0};
	info.graphics_module = "libobs-opengl";
	info.fps_num = 30;
	info.fps_den = 1;
	info.base_width = info.output_width = 128;
	info.base_height = info.output_height = 128;
	info.output_format = VIDEO_FORMAT_RGBA;
	info.colorspace = VIDEO_CS_DEFAULT;
	info.range = VIDEO_RANGE_DEFAULT;
	info.scale_type = OBS_SCALE_DISABLE;
	if (obs_reset_video(&info) != OBS_VIDEO_SUCCESS) {
		obs_shutdown();
		return 4;
	}

	if (!hs_channel_image_runtime_init()) {
		obs_shutdown();
		return 5;
	}

    hs_channel_image_t cpu_only={0};
    if(!hs_channel_image_decode(&cpu_only,argv[1])||hs_channel_image_texture(&cpu_only)!=NULL||gs_get_context()!=NULL)return 8;
    puts("CPU_ONLY_RETIRE_BEGIN");fflush(stdout);
    hs_channel_image_free(&cpu_only);
    puts("CPU_ONLY_RETIRE_END");fflush(stdout);
    if (!async_images(argv[1], argv[2]) || !compressed_image(argv[4],argv[5],false) || !compressed_image(argv[6],argv[7],true) || !shared_compressed(argv[4],argv[8],argv[9],argv[6])) {
        obs_shutdown();
        return 7;
    }
	hs_channel_image_t image = {0};
	bool empty_safe = !hs_channel_image_loaded(&image) && hs_channel_image_texture(&image) == NULL;
	if (!empty_safe) {
		obs_shutdown();
		return 6;
	}
	obs_enter_graphics();
	bool loaded = hs_channel_image_load(&image, argv[1]);
	gs_texture_t *texture = hs_channel_image_texture(&image);
	bool valid = loaded && texture && gs_texture_get_width(texture) == 2 && gs_texture_get_height(texture) == 2;
    hs_channel_image_free(&image);
    bool animated=hs_channel_image_load(&image, argv[2]) && hs_channel_image_animated(&image);
    bool initial=animated && color(hs_channel_image_texture(&image),0);
    bool advanced=animated && hs_channel_image_advance(&image,150000000ULL) && color(hs_channel_image_texture(&image),1);
    bool restarted=animated && hs_channel_image_restart(&image) && color(hs_channel_image_texture(&image),0);
    bool advanced_again=animated && hs_channel_image_advance(&image,150000000ULL) && color(hs_channel_image_texture(&image),1);
    valid=valid && initial && animated && advanced && restarted && advanced_again;
    /* Restart-on-reaction: no hidden advance, duplicate frame is inert,
     * and an activation displays the first frame before advancing. */
    uint64_t t=1000000000ULL;
    hs_channel_image_play(&image,t,HS_IMAGE_RESTART,false,false);
    hs_channel_image_play(&image,t+150000000ULL,HS_IMAGE_RESTART,false,false);
    bool hidden=color(hs_channel_image_texture(&image),1);
    t+=200000000ULL;
    hs_channel_image_play(&image,t,HS_IMAGE_RESTART,true,true);
    bool edge=color(hs_channel_image_texture(&image),0);
    hs_channel_image_play(&image,t,HS_IMAGE_RESTART,true,true);
    bool duplicate=color(hs_channel_image_texture(&image),0);
    hs_channel_image_play(&image,t+150000000ULL,HS_IMAGE_RESTART,true,true);
    bool running=color(hs_channel_image_texture(&image),1);
    // Resume: paused time must not be added to the clip.
    t+=200000000ULL;
    hs_channel_image_play(&image,t,HS_IMAGE_RESUME,false,false);
    hs_channel_image_play(&image,t+200000000ULL,HS_IMAGE_RESUME,false,false);
    bool paused=color(hs_channel_image_texture(&image),1);
    hs_channel_image_play(&image,t+210000000ULL,HS_IMAGE_RESUME,true,true);
    bool resumed=color(hs_channel_image_texture(&image),1);
    hs_channel_image_play(&image,t+280000000ULL,HS_IMAGE_RESUME,true,true);
    bool resumed_next=color(hs_channel_image_texture(&image),2);
    // A long render gap never causes a fast-forward on return.
    hs_channel_image_play(&image,t+2000000000ULL,HS_IMAGE_CONTINUOUS,false,false);
    bool no_catchup=color(hs_channel_image_texture(&image),2);
    hs_channel_image_play(&image,t+2150000000ULL,HS_IMAGE_CONTINUOUS,false,false);
    bool continuous=color(hs_channel_image_texture(&image),0);
    bool playback=hidden&&edge&&duplicate&&running&&paused&&resumed&&resumed_next&&no_catchup&&continuous;
    valid=valid&&playback;
    printf("GIF_PLAYBACK hidden=%d edge=%d duplicate=%d running=%d paused=%d resumed=%d next=%d no_catchup=%d continuous=%d PASS=%d\n",
           hidden,edge,duplicate,running,paused,resumed,resumed_next,no_catchup,continuous,playback);
    printf("GIF animated=%d advanced=%d restarted=%d advanced_again=%d\n",animated,advanced,restarted,advanced_again);
    hs_channel_image_free(&image);
    bool finite=hs_channel_image_load(&image,argv[3]);
    for(int i=0;i<10;i++) hs_channel_image_advance(&image,150000000ULL);
    bool finished=finite&&color(hs_channel_image_texture(&image),2);
    bool replay=hs_channel_image_restart(&image)&&color(hs_channel_image_texture(&image),0)
        &&hs_channel_image_advance(&image,150000000ULL)&&color(hs_channel_image_texture(&image),1);
    valid=valid&&finished&&replay;
    printf("GIF_ONESHOT finished=%d replay=%d PASS=%d\n",finished,replay,finished&&replay);


	hs_channel_image_free(&image);
	obs_leave_graphics();

	printf("OBS_IMAGE_RUNTIME=%u EMPTY_SAFE=%d LOADED=%d PASS=%d\n",
	       obs_get_version(), empty_safe, loaded, valid);
	obs_shutdown();
	return valid ? 0 : 7;
}
