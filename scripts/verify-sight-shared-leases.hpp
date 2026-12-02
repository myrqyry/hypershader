#pragma once
#include "interop/sight_gpu_map_v2.h"
#include <array>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <cstring>
// Caller owns the producer reference. A real native consumer (the fixture's
// hypershader render) samples while a diagnostic reader holds another view.
template<class Stat,class Draw,class DrawCount>
bool verify_shared_leases(obs_source_t* producer,const char* proc,uint32_t age,
                          Stat stat,Draw draw,DrawCount count){
    sight_gpu_map_provider_v2 p{};
    p.abi_version=SIGHT_GPU_MAP_ABI_V2;p.struct_size=sizeof(p);
    calldata_t a{};calldata_set_ptr(&a,"provider",&p);
    bool found=proc_handler_call(obs_source_get_proc_handler(producer),proc,&a)&&p.acquire&&p.release;
    calldata_free(&a);
    auto readback=[](const sight_gpu_map_view_v2 &v){
        std::vector<uint8_t> bytes;
        auto *stage=gs_stagesurface_create(v.width,v.height,GS_R8);
        if(stage){
            gs_stage_texture(stage,static_cast<gs_texture_t*>(v.texture));
            uint8_t *pixels=nullptr;uint32_t pitch=0;
            if(gs_stagesurface_map(stage,&pixels,&pitch)){
                if(pixels&&pitch>=v.width){
                    bytes.resize(size_t(v.width)*v.height);
                    for(unsigned y=0;y<v.height;++y)
                        std::memcpy(bytes.data()+size_t(y)*v.width,pixels+size_t(y)*pitch,v.width);
                }
                gs_stagesurface_unmap(stage);
            }
            gs_stagesurface_destroy(stage);
        }
        return bytes;
    };
    bool overlap=false,capacity=false,duplicate=false,stable=false,zero=false,pixels=false;
    for(int attempt=0;found&&attempt<50&&!(overlap&&capacity&&duplicate&&stable&&zero&&pixels);++attempt){
        obs_enter_graphics();
        auto blank=[](){sight_gpu_map_view_v2 v{};v.abi_version=SIGHT_GPU_MAP_ABI_V2;v.struct_size=sizeof(v);return v;};
        auto first=blank();
        if(p.acquire(p.context,age,&first)==1){
            const auto before=count(),uploads=stat("uploads");
            auto original=readback(first);
            // Actual hypershader rendering under our independently pinned map.
            draw();
            overlap |= count()>before&&stat("active")==1;
            pixels |= !original.empty()&&readback(first)==original;
            std::array<sight_gpu_map_view_v2,SIGHT_GPU_MAP_MAX_READERS-1> peers{};
            bool same=true;unsigned held=0;
            for(auto &peer:peers){
                peer=blank();
                if(p.acquire(p.context,age,&peer)!=1){same=false;break;}
                for(unsigned i=0;i<held;++i)same &= peers[i].token!=peer.token;
                ++held;
                same &= peer.token&&peer.token!=first.token&&peer.sequence==first.sequence&&peer.texture==first.texture;
            }
            auto extra=blank();
            const bool extra_ok=p.acquire(p.context,age,&extra)==1;
            capacity |= held==peers.size()&&!extra_ok&&stat("active")==SIGHT_GPU_MAP_MAX_READERS;
            if(extra_ok)p.release(p.context,extra.token);
            for(unsigned i=0;i<held;++i)p.release(p.context,peers[i].token);
            if(held)p.release(p.context,peers[0].token);
            p.release(p.context,0);
            duplicate |= stat("active")==1;
            stable |= same&&held==peers.size()&&stat("uploads")==uploads;
            p.release(p.context,first.token);
            zero |= stat("active")==0;
        }
        obs_leave_graphics();
        if(!(overlap&&capacity&&duplicate&&stable&&zero&&pixels)){
            draw();std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    printf("SHARED_GPU_READERS found=%d overlap=%d capacity=%d duplicate_release=%d same_texture=%d zero=%d pixels=%d\n",
           found,overlap,capacity,duplicate,stable,zero,pixels);
    return found&&overlap&&capacity&&duplicate&&stable&&zero&&pixels;
}
