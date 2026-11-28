#include "controller_signals.h"
#include <atomic>
#include <cmath>
#include <cstring>
namespace {
using Slot=std::atomic<uint64_t>;
Slot cc[16*128]{},notes[16*128]{},osc[128]{};
constexpr uint64_t TimeMask=(UINT64_C(1)<<48)-1;
Slot *slotFor(int driver,unsigned channel,unsigned number){
 if(channel>=16||number>=128)return nullptr;
 if(driver==HS_DRIVER_MIDI_CC)return &cc[channel*128+number];
 if(driver==HS_DRIVER_MIDI_NOTE)return &notes[channel*128+number];
 if(driver==HS_DRIVER_OSC&&channel==0)return &osc[number];
 return nullptr;
}
template<size_t N> void clear(Slot (&slots)[N]){
 for(auto&s:slots)s.store(0,std::memory_order_relaxed);
}
bool paddedString(const unsigned char*data,size_t size,size_t&offset,const unsigned char*&str,size_t&len){
 if(offset>=size)return false;
 str=data+offset;
 const auto*zero=static_cast<const unsigned char*>(memchr(str,0,size-offset));
 if(!zero)return false;
 len=size_t(zero-str);
 const size_t padded=(len+4)&~size_t(3);
 if(padded>size-offset)return false;
 for(size_t i=len;i<padded;i++)if(str[i])return false;
 offset+=padded;return true;
}
}
extern "C" bool hs_controller_publish(int driver,unsigned channel,unsigned number,float value,uint64_t now_ms){
 auto*s=slotFor(driver,channel,number);
 if(!s||!now_ms||now_ms>TimeMask||!std::isfinite(value)||value<0||value>1)return false;
 const uint64_t q=static_cast<uint64_t>(std::lround(value*65535.f));
 s->store((now_ms<<16)|q,std::memory_order_release);return true;
}
extern "C" bool hs_controller_read(int driver,unsigned channel,unsigned number,int age_ms,uint64_t now_ms,float*out){
 auto*s=slotFor(driver,channel,number);
 if(!s||!out||age_ms<100||age_ms>60000)return false;
 const uint64_t packed=s->load(std::memory_order_acquire),stamp=packed>>16;
 if(!stamp||now_ms<stamp||now_ms-stamp>=static_cast<uint64_t>(age_ms))return false;
 *out=static_cast<float>(packed&65535u)/65535.f;return true;
}
extern "C" void hs_controller_clear(int driver){
 if(driver==HS_DRIVER_MIDI_CC)clear(cc);
 else if(driver==HS_DRIVER_MIDI_NOTE)clear(notes);
 else if(driver==HS_DRIVER_OSC)clear(osc);
}
extern "C" bool hs_osc_decode(const unsigned char*data,size_t size,unsigned*slot,float*value){
 if(!data||!slot||!value||size>256||size<12)return false;
 size_t offset=0,len=0;const unsigned char*str=nullptr;
 constexpr char prefix[]="/hypershader/";
 constexpr size_t prefixLen=sizeof(prefix)-1;
 if(!paddedString(data,size,offset,str,len)||len<=prefixLen||len>prefixLen+3||
    memcmp(str,prefix,prefixLen))return false;
 const auto*digits=str+prefixLen;const auto n=len-prefixLen;
 if(n>1&&digits[0]=='0')return false;
 unsigned parsed=0;
 for(size_t i=0;i<n;i++){
  if(digits[i]<'0'||digits[i]>'9')return false;
  parsed=parsed*10+unsigned(digits[i]-'0');
 }
 if(parsed>=128||!paddedString(data,size,offset,str,len)||len!=2||str[0]!=','||size-offset!=4)return false;
 uint32_t bits=0;
 for(size_t i=0;i<4;i++)bits=(bits<<8)|data[offset+i];
 float v;
 if(str[1]=='f')memcpy(&v,&bits,sizeof v);
 else if(str[1]=='i'&&bits<=1)v=static_cast<float>(bits);
 else return false;
 if(!std::isfinite(v)||v<0||v>1)return false;
 *slot=parsed;*value=v;return true;
}
