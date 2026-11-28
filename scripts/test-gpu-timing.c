#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#include <graphics/graphics.h>
#include "interop/gpu_timing.h"
#include <assert.h>
#include <stdio.h>
static int first_ready,last_ready,reads,issued,deleted;
int gs_get_device_type(void){return GS_DEVICE_OPENGL;}
const GLubyte *glGetString(GLenum name){assert(name==GL_VERSION);return (const GLubyte*)"3.3";}
void glGetQueryiv(GLenum target,GLenum pname,GLint *data){assert(target==GL_TIMESTAMP&&pname==GL_QUERY_COUNTER_BITS);*data=64;}
void glGenQueries(GLsizei n,GLuint *ids){assert(n==2);ids[0]=41;ids[1]=42;}
void glDeleteQueries(GLsizei n,const GLuint *ids){assert(n==2&&ids[0]==41&&ids[1]==42);++deleted;}
void glQueryCounter(GLuint id,GLenum target){assert((id==41||id==42)&&target==GL_TIMESTAMP);++issued;}
void glGetQueryObjectiv(GLuint id,GLenum pname,GLint *params){
 assert(pname==GL_QUERY_RESULT_AVAILABLE);*params=id==41?first_ready:last_ready;
}
void glGetQueryObjectui64v(GLuint id,GLenum pname,GLuint64 *params){
 assert(pname==GL_QUERY_RESULT&&first_ready&&last_ready);++reads;
 *params=id==41?100:1000100;
}
int main(void){
 struct hs_gpu_timer t={0};uint64_t ns=0;
 assert(hs_gpu_timer_begin(&t,100));hs_gpu_timer_end(&t);
 assert(issued==2&&!hs_gpu_timer_begin(&t,101));
 assert(!hs_gpu_timer_poll(&t,200,&ns)&&reads==0);
 last_ready=1;
 assert(!hs_gpu_timer_poll(&t,300,&ns)&&reads==0);
 first_ready=1;
 assert(hs_gpu_timer_poll(&t,400,&ns)&&ns==1000000&&reads==2);
 first_ready=last_ready=0;
 assert(hs_gpu_timer_begin(&t,500));hs_gpu_timer_end(&t);
 assert(!hs_gpu_timer_poll(&t,1000000501,&ns)&&reads==2&&deleted==1&&!t.pending);
 hs_gpu_timer_reset(&t);assert(deleted==1);
 puts("GPU_TIMING_NONBLOCKING_PASS=1");
}
