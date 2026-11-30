#pragma once
#include "sight_tensor_v1.h"
#include "sight_sd_tensor_v1.h"
#include <cmath>
#include <cstring>
#include <cstddef>
#include <vector>
// Representation-independent numerical descriptors, not semantic features.
inline bool hs_tensor_signal(const sight_tensor_v1& s,const void* bytes,size_t n,unsigned kind,unsigned metric,float& value){
    value=0;
    const unsigned element=(kind==4||kind==5)?2:4;
    if(!bytes||kind<1||kind>6||s.abi_version!=1||s.struct_size!=sizeof(s)||s.kind!=kind||
       s.dtype!=(element==2?2u:1u)||!s.sequence||!s.continuity||!s.source_width||!s.source_height||
       !s.channels||s.channels>96||!s.height||s.height>128||!s.width||s.width>128||
       s.bytes!=uint64_t(s.channels)*s.height*s.width*element||s.bytes>n||s.bytes>SIGHT_TENSOR_MAX_BYTES||
       s.model_sha256[64]!=0)return false;
    for(unsigned i=0;i<64;++i)if(!((s.model_sha256[i]>='0'&&s.model_sha256[i]<='9')||
        (s.model_sha256[i]>='a'&&s.model_sha256[i]<='f')))return false;
    if(metric>=4&&metric-4>=s.channels)return false;
    const size_t plane=size_t(s.height)*s.width;
    const size_t start=metric>=4?(metric-4)*plane:0,count=metric>=4?plane:plane*s.channels;
    const auto* p=static_cast<const uint8_t*>(bytes);
    double abs_sum=0,square=0,sum=0;size_t nonzero=0;
    for(size_t i=start;i<start+count;++i){
        double x;
        if(element==4){int32_t v;std::memcpy(&v,p+i*4,4);x=v;}
        else{uint16_t v;std::memcpy(&v,p+i*2,2);unsigned e=(v>>10)&31,m=v&1023;
            if(e==31)return false;
            x=std::ldexp(double(m+(e?1024:0)),e?int(e)-25:-24);if(v&0x8000)x=-x;}
        abs_sum+=std::abs(x);square+=x*x;sum+=x;nonzero+=x!=0;
    }
    double v=metric==0?abs_sum/count:metric==2?double(nonzero)/count:metric==3?sum/count:std::sqrt(square/count);
    value=float(metric==2?v:metric==3?.5+.5*v/(1+std::abs(v)):v/(1+v));
    return std::isfinite(value);
}

// Distinct FP32 diffusion ABI; no shape-only conversion from MLVC.
inline bool hs_sd_tensor_signal(const sight_sd_tensor_v1&s,const void*bytes,size_t n,unsigned metric,float&value){
    value=0;
    const auto&m=s.meta;
    if(!bytes||s.abi_version!=1||s.struct_size!=sizeof(s)||m.version!=1||
       !m.stream||!m.epoch||!m.sequence||!s.sequence||s.generated>1||
       m.width<8||m.width>128||m.width%8||m.height<8||m.height>128||m.height%8||
       metric>7||s.bytes!=uint64_t(m.width)*m.height*16||s.bytes>n||s.bytes>SIGHT_SD_TENSOR_MAX_BYTES||
       !s.capture_ns||s.ready_ns<s.capture_ns||s.published_ns<s.ready_ns||s.expires_ns<s.published_ns||
       (!s.generated&&s.ready_ns!=s.capture_ns)||s.stream_name[96]!=0)return false;
    bool model=false,vae=false;
    for(unsigned i=0;i<32;i++){model|=m.model[i]!=0;vae|=m.vae[i]!=0;}
    if(!model||!vae)return false;
    const auto*p=static_cast<const uint8_t*>(bytes);
    const size_t plane=size_t(m.width)*m.height,total=plane*4;
    const size_t start=metric>=4?(metric-4)*plane:0,count=metric>=4?plane:total;
    double abs_sum=0,square=0,sum=0;size_t nonzero=0;
    for(size_t i=0;i<total;i++){
        float v;std::memcpy(&v,p+i*4,4);
        if(!std::isfinite(v)||std::abs(v)>64.f)return false;
        if(i<start||i>=start+count)continue;
        const double x=v;abs_sum+=std::abs(x);square+=x*x;sum+=x;nonzero+=x!=0;
    }
    double v=metric==0?abs_sum/count:metric==2?double(nonzero)/count:metric==3?sum/count:std::sqrt(square/count);
    value=float(metric==2?v:metric==3?.5+.5*v/(1+std::abs(v)):v/(1+v));
    return std::isfinite(value);
}

// Keep signed FP32 values unnormalized. One texel contains the four
// channels at the same spatial position. Validation covers all planes.
inline bool hs_sd_tensor_rgba(const sight_sd_tensor_v1&s,const void*bytes,size_t n,std::vector<float>&out){
    out.clear();
    float ignored=0;
    if(!hs_sd_tensor_signal(s,bytes,n,0,ignored))return false;
    const size_t plane=size_t(s.meta.width)*s.meta.height;
    const auto*p=static_cast<const uint8_t*>(bytes);
    out.resize(plane*4);
    for(size_t i=0;i<plane;i++)for(size_t c=0;c<4;c++)
        std::memcpy(&out[i*4+c],p+(c*plane+i)*sizeof(float),sizeof(float));
    return true;
}
