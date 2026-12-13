// Independent OpenGL execution of the unmodified upstream GLSL math.
// Input/output readback is from the isolated OBS fixture, not user scenes.
#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"RAVU_REFERENCE_FAIL %d: %s\n",__LINE__,#x);return 1;}}while(0)
static std::string read(const std::string &path){
 std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});
}
static GLuint compile(GLenum type,const std::string&s){
 GLuint sh=glCreateShader(type);const char*p=s.c_str();glShaderSource(sh,1,&p,nullptr);glCompileShader(sh);
 GLint ok=0;glGetShaderiv(sh,GL_COMPILE_STATUS,&ok);
 if(!ok){char log[8192];glGetShaderInfoLog(sh,sizeof(log),nullptr,log);fprintf(stderr,"%s\n",log);glDeleteShader(sh);return 0;}return sh;
}
int main(int argc,char**argv){
 CHECK(argc==3);
 std::string assets=argv[1],evidence=argv[2];
 auto raw=read(assets+"/original.hook");
 auto start=raw.find("const vec3 color_primary"),end=raw.find("//!TEXTURE",start);
 CHECK(start!=std::string::npos&&end!=std::string::npos);
 std::string fragment=R"(#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D inputImage;
uniform sampler2D ravu_zoom_lut3;
uniform sampler2D ravu_zoom_lut3_ar;
#define HOOKED_pos uv
#define HOOKED_size vec2(128.0,96.0)
#define HOOKED_pt (1.0/HOOKED_size)
#define HOOKED_tex(p) texture(inputImage,p)
)"+raw.substr(start,end-start)+"\nvoid main(){color=hook();}\n";
 EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
 CHECK(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr)&&eglBindAPI(EGL_OPENGL_API));
 EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
 EGLConfig config;EGLint count;CHECK(eglChooseConfig(display,attrs,&config,1,&count)&&count);
 EGLint surfaceAttrs[]={EGL_WIDTH,192,EGL_HEIGHT,144,EGL_NONE};
 EGLSurface surface=eglCreatePbufferSurface(display,config,surfaceAttrs);
 EGLint contextAttrs[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};
 EGLContext ctx=eglCreateContext(display,config,EGL_NO_CONTEXT,contextAttrs);
 CHECK(surface!=EGL_NO_SURFACE&&ctx!=EGL_NO_CONTEXT&&eglMakeCurrent(display,surface,surface,ctx));
 GLuint vert=compile(GL_VERTEX_SHADER,R"(#version 330 core
out vec2 uv;
void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=p;gl_Position=vec4(p*2.-1.,0,1);}
)");
 GLuint frag=compile(GL_FRAGMENT_SHADER,fragment);CHECK(vert&&frag);
 GLuint program=glCreateProgram();glAttachShader(program,vert);glAttachShader(program,frag);glLinkProgram(program);
 GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);CHECK(linked);glUseProgram(program);
 std::string input=read(evidence+"/input.rgba"),actual=read(evidence+"/output.rgba");
 CHECK(input.size()==128*96*4&&actual.size()==192*144*4);
 GLuint textures[3];glGenTextures(3,textures);
 auto upload=[&](int index,const char*name,const std::string&data,int w,int h,GLenum format,GLenum type){
  glActiveTexture(GL_TEXTURE0+index);glBindTexture(GL_TEXTURE_2D,textures[index]);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,GL_RGBA,type,data.data());glUniform1i(glGetUniformLocation(program,name),index);
 };
 upload(0,"inputImage",input,128,96,GL_RGBA8,GL_UNSIGNED_BYTE);
 auto weights=read(assets+"/weights.rgba16f"),anti=read(assets+"/antiring.rgba16f");
 CHECK(weights.size()==45*2592*8&&anti.size()==18*2592*8);
 upload(1,"ravu_zoom_lut3",weights,45,2592,GL_RGBA16F,GL_HALF_FLOAT);
 upload(2,"ravu_zoom_lut3_ar",anti,18,2592,GL_RGBA16F,GL_HALF_FLOAT);
 GLuint vao;glGenVertexArrays(1,&vao);glBindVertexArray(vao);
 glViewport(0,0,192,144);glDisable(GL_BLEND);glDisable(GL_DITHER);glDrawArrays(GL_TRIANGLES,0,3);
 std::vector<unsigned char> expected(actual.size());glReadPixels(0,0,192,144,GL_RGBA,GL_UNSIGNED_BYTE,expected.data());CHECK(glGetError()==GL_NO_ERROR);
 double sum=0;int worst=0;size_t over2=0;
 for(size_t i=0;i<actual.size();++i){int error=std::abs(int(static_cast<unsigned char>(actual[i]))-int(expected[i]));sum+=error;worst=std::max(worst,error);over2+=error>2;}
 printf("RAVU_REFERENCE renderer=%s mae=%.6f max=%d over2=%zu components=%zu\n",glGetString(GL_RENDERER),sum/actual.size(),worst,over2,actual.size());
 glDeleteVertexArrays(1,&vao);glDeleteTextures(3,textures);glDeleteProgram(program);glDeleteShader(vert);glDeleteShader(frag);
 eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(display,ctx);eglDestroySurface(display,surface);eglTerminate(display);
 return !(sum/actual.size()<.5&&over2<actual.size()/100);
}
