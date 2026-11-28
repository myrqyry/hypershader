#include "audio/spectral-descriptors.h"
#include "audio/pitch-estimate.h"
#include <cassert>
#include <array>
#include <cmath>
#include <cstdio>
int main(){
 float mags[1025]={};float c=0,r=0;
 assert(!hs_spectral_descriptors(mags,1025,48000,2048,&c,&r)&&c==0&&r==0);
 mags[32]=.2f;mags[128]=.2f;mags[0]=100;
 assert(hs_spectral_descriptors(mags,1025,48000,2048,&c,&r)&&std::abs(c-1875)<.01&&std::abs(r-3000)<.01);
 assert(hs_spectral_pitch_supported(mags,1025,48000,2048));
 mags[32]=NAN;mags[128]=INFINITY;mags[1024]=.1f;
 assert(hs_spectral_descriptors(mags,1025,48000,2048,&c,&r)&&c==24000&&r==24000);
 assert(!hs_spectral_pitch_supported(mags,1025,48000,2048));
 std::array<float,16384> pcm{};
 for(unsigned rate:{44100u,48000u,96000u}){
  for(float hz:{80.f,220.f,440.f}){
   for(unsigned i=0;i<pcm.size();i++)pcm[(i+12345)%pcm.size()]=.7f*std::sin(6.28318530718*hz*i/rate);
   float pitch=hs_pitch_estimate(pcm.data(),pcm.size(),12345,pcm.size(),rate);
   assert(std::abs(pitch-hz)<hz*.025f);
  }
 }
 pcm.fill(0);assert(hs_pitch_estimate(pcm.data(),pcm.size(),0,pcm.size(),48000)==0);
 pcm.fill(.5);assert(hs_pitch_estimate(pcm.data(),pcm.size(),0,pcm.size(),48000)==0);
 assert(hs_pitch_estimate(pcm.data(),pcm.size(),0,256,48000)==0);
 unsigned seed=7;for(auto&x:pcm){seed=1664525u*seed+1013904223u;x=float(seed>>8)/8388608.f-1.f;}
 assert(hs_pitch_estimate(pcm.data(),pcm.size(),0,pcm.size(),48000)==0);
 puts("SPECTRAL_DESCRIPTORS_PASS=1");
}
