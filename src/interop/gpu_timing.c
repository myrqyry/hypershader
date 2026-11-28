#include "gpu_timing.h"
#include <graphics/graphics.h>
#include <string.h>
#ifdef HS_HAVE_GL_READBACK_FENCE
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif
/* OBS's gs_timer_get_data may block even after checking availability.
 * Use nested-safe GL timestamp pairs, never an elapsed query spanning a
 * nested shader. No glFinish, fence waits, flush, or blocking result read. */
void hs_gpu_timer_reset(struct hs_gpu_timer *t){
#ifdef HS_HAVE_GL_READBACK_FENCE
 if(t->queries[0]||t->queries[1])glDeleteQueries(2,t->queries);
#endif
 memset(t,0,sizeof *t);
}
bool hs_gpu_timer_begin(struct hs_gpu_timer *t,uint64_t now){
#ifdef HS_HAVE_GL_READBACK_FENCE
 if(t->pending)return false;
 if(!t->checked){
  t->checked=true;
  if(gs_get_device_type()==GS_DEVICE_OPENGL&&glGetString(GL_VERSION)){
   GLint bits=0;
   glGetQueryiv(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits);
   t->supported=bits>=32;
  }
 }
 if(!t->supported)return false;
 if(!t->queries[0]){
  glGenQueries(2,t->queries);
  if(!t->queries[0]||!t->queries[1]){hs_gpu_timer_reset(t);t->checked=true;return false;}
 }
 glQueryCounter(t->queries[0],GL_TIMESTAMP);t->started=now;return true;
#else
 (void)now;t->checked=true;return false;
#endif
}
void hs_gpu_timer_end(struct hs_gpu_timer *t){
#ifdef HS_HAVE_GL_READBACK_FENCE
 glQueryCounter(t->queries[1],GL_TIMESTAMP);t->pending=true;
#else
 (void)t;
#endif
}
bool hs_gpu_timer_poll(struct hs_gpu_timer *t,uint64_t now,uint64_t *ns){
#ifdef HS_HAVE_GL_READBACK_FENCE
 if(!t->pending)return false;
 if(now<t->started||now-t->started>UINT64_C(1000000000)){hs_gpu_timer_reset(t);return false;}
 GLint first=0,last=0;
 glGetQueryObjectiv(t->queries[1],GL_QUERY_RESULT_AVAILABLE,&last);
 if(!last)return false;
 glGetQueryObjectiv(t->queries[0],GL_QUERY_RESULT_AVAILABLE,&first);
 if(!first)return false;
 GLuint64 a=0,b=0;
 glGetQueryObjectui64v(t->queries[0],GL_QUERY_RESULT,&a);
 glGetQueryObjectui64v(t->queries[1],GL_QUERY_RESULT,&b);
 t->pending=false;
 if(b<a||b-a>UINT64_C(1000000000))return false;
 *ns=b-a;return true;
#else
 (void)t;(void)now;(void)ns;return false;
#endif
}
