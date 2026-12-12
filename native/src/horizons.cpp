#include "scene.h"
#include "horizon_shaders.h"
#include <GLES3/gl3.h>
#include <android/log.h>

namespace solar { extern GLuint textures[]; }

namespace horizons {
struct Frame {
    const float* vp;
    V origin,viewer,head;
    V basis[3];
    float elapsed,focal;
    bool solar;
};
struct Program {
    GLuint handle=0;
    GLint vp,basis,origin,viewer,head,t,star,sparks,focal;
    GLint loc(const char* name) const {return glGetUniformLocation(handle,name);}
    bool init(const char* vertex,const char* fragment) {
        handle=glCreateProgram();
        auto attach=[&](GLenum type,const char* src){
            GLuint shader=glCreateShader(type);
            const char* code[]={common,src};
            glShaderSource(shader,2,code,nullptr);
            glCompileShader(shader);
            GLint ok=0;
            glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
            if(!ok){
                char msg[1024]{};
                glGetShaderInfoLog(shader,sizeof(msg),nullptr,msg);
                __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Horizon shader %s",msg);
            }
            glAttachShader(handle,shader);
            glDeleteShader(shader);
        };
        attach(GL_VERTEX_SHADER,vertex);
        attach(GL_FRAGMENT_SHADER,fragment);
        glLinkProgram(handle);
        GLint ok=0;
        glGetProgramiv(handle,GL_LINK_STATUS,&ok);
        if(!ok){
            char msg[1024]{};
            glGetProgramInfoLog(handle,sizeof(msg),nullptr,msg);
            __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Horizon link %s",msg);
            return false;
        }
        vp=loc("vp"); basis=loc("basis"); origin=loc("origin"); viewer=loc("viewer");
        t=loc("t"); star=loc("solar"); sparks=loc("sparks"); focal=loc("focal");head=loc("head");
        glUseProgram(handle);
        glUniform1i(loc("earth"),0);
        glUniform1i(loc("cloud"),1);
        glUniform1i(loc("field"),2);
        return true;
    }
    void use(const Frame& f) const {
        glUseProgram(handle);
        glUniformMatrix4fv(vp,1,GL_FALSE,f.vp);
        glUniformMatrix3fv(basis,1,GL_FALSE,&f.basis[0].x);
        glUniform3f(origin,f.origin.x,f.origin.y,f.origin.z);
        glUniform3f(viewer,f.viewer.x,f.viewer.y,f.viewer.z);
        glUniform3f(head,f.head.x,f.head.y,f.head.z);
        glUniform1f(t,f.elapsed);
        glUniform1f(focal,f.focal);
        glUniform1i(star,f.solar);
    }
} earth,sun,limb,aurora,arcs,dawn,orbital;
GLuint vao=0;
bool ready=false;
}

bool initHorizons(){
    using namespace horizons;
    glGenVertexArrays(1,&vao);
    ready=earth.init(surfaceVS,earthFS) && sun.init(surfaceVS,sunFS) &&
        limb.init(limbVS,limbFS) && aurora.init(auroraVS,auroraFS) && arcs.init(arcVS,arcFS) &&
        dawn.init(dawnVS,dawnFS) && orbital.init(orbitalVS,orbitalFS);
    glUseProgram(0);
    return ready;
}

void drawHorizons(const Scene& s,const float* vp,V eye){
    using namespace horizons;
    const Journey& trip=s.trip;
    if(!ready || (trip.world!=2 && trip.world!=8))return;
    V up{0,1,0},right=unit(cross(trip.forward,up)),forward=cross(up,right);
    V delta=eye-trip.origin;
    V viewer{dot(delta,right),delta.y,dot(delta,forward)};
    V middle=trip.head-trip.origin;
    V head{dot(middle,right),middle.y,dot(middle,forward)};
    GLint rect[4];
    glGetIntegerv(GL_VIEWPORT,rect);
    float focal=.5f*rect[3]*cross({vp[1],vp[5],vp[9]},{vp[3],vp[7],vp[11]}).len();
    Frame f{vp,trip.origin,viewer,head,{right,up,forward},trip.elapsed,focal,trip.world==8};
    constexpr int maps[]={2,8,10};
    for(int slot=0;slot<3;slot++){
        glActiveTexture(GL_TEXTURE0+slot);
        glBindTexture(GL_TEXTURE_2D,solar::textures[maps[slot]]);
    }
    glBindVertexArray(vao);
    glDepthMask(GL_TRUE);
    // Local +Z points *forward*. This reflection reverses winding.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    (f.solar?sun:earth).use(f);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,386,90);
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    if(!f.solar){
        orbital.use(f);
        glDrawArraysInstanced(GL_TRIANGLES,0,180,4);
    }
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE,GL_ONE);
    limb.use(f);
    glDrawArrays(GL_TRIANGLE_STRIP,0,514);
    if(f.solar){
        arcs.use(f);
        glUniform1i(arcs.sparks,0);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,210,54);
        glUniform1i(arcs.sparks,1);
        glDrawArraysInstanced(GL_POINTS,0,126,54);
    }else{
        dawn.use(f);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        aurora.use(f);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,834,6);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
}

void shutdownHorizons(){
    using namespace horizons;
    ready=false;
    for(auto* program:{&earth,&sun,&limb,&aurora,&arcs,&dawn,&orbital}){
        glDeleteProgram(program->handle);
        program->handle=0;
    }
    glDeleteVertexArrays(1,&vao);
    vao=0;
}
