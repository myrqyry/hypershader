#include "interop/sight_tensor_signal.h"
#include "shader/modulation-routes.h"
#include <cassert>
#include <vector>
#include <cmath>
#include <cstring>
#include <iostream>
int main(){
    sight_tensor_v1 s{};
    s.abi_version=1;s.struct_size=sizeof(s);s.kind=2;s.dtype=1;
    s.channels=2;s.height=1;s.width=2;s.bytes=16;s.sequence=1;
    s.continuity=1;s.source_width=320;s.source_height=180;
    strcpy(s.model_sha256,"c37ee2f5aa418c1fbdd44e4bd95483faad84cbea592367b305e787042f845457");
    int32_t a[]={-2,2,0,0};float v=0;
    assert(hs_tensor_signal(s,a,sizeof(a),2,0,v)&&fabs(v-.5f)<1e-6);
    assert(hs_tensor_signal(s,a,sizeof(a),2,1,v)&&fabs(v-sqrtf(2)/(1+sqrtf(2)))<1e-6);
    assert(hs_tensor_signal(s,a,sizeof(a),2,2,v)&&v==.5f);
    assert(hs_tensor_signal(s,a,sizeof(a),2,3,v)&&v==.5f);
    assert(hs_tensor_signal(s,a,sizeof(a),2,4,v)&&fabs(v-2.f/3)<1e-6);
    assert(hs_tensor_signal(s,a,sizeof(a),2,5,v)&&v==0);
    assert(!hs_tensor_signal(s,a,sizeof(a),2,6,v));
    assert(!hs_tensor_signal(s,a,15,2,0,v));
    assert(!hs_tensor_signal(s,a,sizeof(a),3,0,v));
    s.kind=5;s.dtype=2;s.bytes=8;
    uint16_t h[]={0xbc00,0x3c00,0,0};
    assert(hs_tensor_signal(s,h,sizeof(h),5,0,v)&&fabs(v-1.f/3)<1e-6);
    h[0]=0x7c00;assert(!hs_tensor_signal(s,h,sizeof(h),5,0,v));
    hs_mod_route r{};
    const char* uuid="aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
    assert(hs_mod_route_decode(&r,"param_amount",HS_DRIVER_NEURAL_TENSOR,1,.5,uuid,500,1,1));
    assert(r.data.tensor_kind==2&&r.data.tensor_metric==1);
    assert(hs_mod_route_decode(&r,"param_amount",HS_DRIVER_NEURAL_TENSOR,1,.5,uuid,500,6,4));
    assert(r.data.tensor_kind==7&&r.data.tensor_metric==4);
    assert(!hs_mod_route_decode(&r,"param_amount",HS_DRIVER_NEURAL_TENSOR,1,.5,uuid,500,6,8));
    assert(!hs_mod_route_decode(&r,"param_amount",HS_DRIVER_NEURAL_TENSOR,1,.5,uuid,500,7,1));
    sight_sd_tensor_v1 sd{};
    sd.abi_version=1;sd.struct_size=sizeof(sd);sd.meta.version=1;sd.meta.width=8;sd.meta.height=8;
    sd.meta.stream=1;sd.meta.epoch=1;sd.meta.sequence=1;sd.sequence=1;sd.bytes=1024;
    sd.meta.model[0]=1;sd.meta.vae[0]=2;sd.capture_ns=sd.ready_ns=100;sd.published_ns=200;sd.expires_ns=300;
    strcpy(sd.stream_name,"test");
    float f[256]{};for(int i=0;i<64;i++)f[i]=2.f;
    assert(hs_sd_tensor_signal(sd,f,sizeof(f),0,v)&&fabs(v-1.f/3)<1e-6);
    assert(hs_sd_tensor_signal(sd,f,sizeof(f),4,v)&&fabs(v-2.f/3)<1e-6);
    assert(hs_sd_tensor_signal(sd,f,sizeof(f),5,v)&&v==0);
    assert(!hs_sd_tensor_signal(sd,f,sizeof(f),8,v));
    f[255]=NAN;assert(!hs_sd_tensor_signal(sd,f,sizeof(f),4,v));
    f[255]=0;
    f[2]=-3.5f;f[64+2]=1.25f;f[128+2]=-0.125f;f[192+2]=4.25f;
    std::vector<float> packed;
    assert(hs_sd_tensor_rgba(sd,f,sizeof(f),packed)&&packed.size()==256);
    assert(packed[8]==-3.5f&&packed[9]==1.25f&&packed[10]==-.125f&&packed[11]==4.25f);
    assert(packed[0]==2.f&&packed[1]==0&&packed[2]==0&&packed[3]==0);
    f[255]=INFINITY;assert(!hs_sd_tensor_rgba(sd,f,sizeof(f),packed)&&packed.empty());
    f[255]=0;sd.meta.vae[0]=0;assert(!hs_sd_tensor_signal(sd,f,sizeof(f),4,v));
    assert(!hs_sd_tensor_rgba(sd,f,sizeof(f),packed)&&packed.empty());
    assert(!hs_mod_route_decode(&r,"param_amount",HS_DRIVER_NEURAL_TENSOR,1,.5,"bad",500,1,1));
    std::cout<<"NEURAL_TENSOR_UNIT_PASS=1\n";
}
