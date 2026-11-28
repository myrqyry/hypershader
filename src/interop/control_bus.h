#ifndef HS_CONTROL_BUS_H
#define HS_CONTROL_BUS_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HS_DRIVER_OBS_BUS 12
#define HS_BUS_VALUES 16
#define HS_BUS_SOURCE_ID "hypershader_control_bus"
typedef struct hs_bus_key {uint64_t hi,lo;} hs_bus_key;
static inline bool hs_bus_key_decode(const char *uuid,hs_bus_key *key){
 if(!uuid||!key||strlen(uuid)!=36)return false;
 hs_bus_key k={0,0};unsigned digits=0;
 for(unsigned i=0;i<36;i++){
  const char c=uuid[i];
  if(i==8||i==13||i==18||i==23){if(c!='-')return false;continue;}
  const int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
  if(d<0)return false;
  uint64_t *word=digits<16?&k.hi:&k.lo;*word=(*word<<4)|(unsigned)d;++digits;
 }
 if(!k.hi&&!k.lo)return false;
 *key=k;return true;
}
bool hs_bus_read(hs_bus_key key,unsigned number,float *out);
void hs_register_control_bus(void);
#ifdef __cplusplus
}
#endif
#endif
