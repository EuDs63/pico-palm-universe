// Offline Android arm64 EGL smoke test. Run from a directory containing solar.bin.
// Uses the production renderer, with no NativeActivity, OpenXR or sensor access.
#include "scene.h"
#include "flight.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>

// Linker wrappers replace only the packaged-asset stream in graphics.cpp.
extern "C" AAsset* __wrap_AAssetManager_open(AAssetManager*,const char* name,int) {
    if (std::strcmp(name,"solar.bin")!=0) return nullptr;
    FILE* file=std::fopen("./solar.bin","rb");
    if (!file) std::perror("./solar.bin");
    return reinterpret_cast<AAsset*>(file);
}
extern "C" int __wrap_AAsset_read(AAsset* asset,void* data,size_t size) {
    return int(std::fread(data,1,size,reinterpret_cast<FILE*>(asset)));
}
extern "C" void __wrap_AAsset_close(AAsset* asset) {
    std::fclose(reinterpret_cast<FILE*>(asset));
}

void drawRoom(const float*) {}
void sound(int) {}
void onPlaced(V,float) {}
void restoreSystem(Scene&,V,float);
void shutdownHands();
namespace solar { extern bool ready,hasSaturn,hasHorizons,hasSatellites; }
namespace transit { extern bool usable; }

namespace {
constexpr int width=600,height=500;

struct Surface {
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext context=EGL_NO_CONTEXT;
    EGLSurface buffer=EGL_NO_SURFACE;
    bool open() {
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display==EGL_NO_DISPLAY || !eglInitialize(display,nullptr,nullptr) ||
            !eglBindAPI(EGL_OPENGL_ES_API)) return false;
        EGLint spec[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,
            EGL_DEPTH_SIZE,24,EGL_NONE};
        EGLConfig config;
        EGLint count=0;
        if (!eglChooseConfig(display,spec,&config,1,&count) || count!=1) return false;
        EGLint size[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
        buffer=eglCreatePbufferSurface(display,config,size);
        if (buffer==EGL_NO_SURFACE) return false;
        EGLint version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        return context!=EGL_NO_CONTEXT && eglMakeCurrent(display,buffer,buffer,context);
    }
    ~Surface() {
        if (display==EGL_NO_DISPLAY) return;
        eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if (context!=EGL_NO_CONTEXT) eglDestroyContext(display,context);
        if (buffer!=EGL_NO_SURFACE) eglDestroySurface(display,buffer);
        eglTerminate(display);
    }
};

bool checkGL(const char* stage) {
    GLenum error=glGetError();
    if (error==GL_NO_ERROR) return true;
    std::fprintf(stderr,"FAIL %s GL error 0x%x\n",stage,error);
    return false;
}

bool testFrame(const Scene& source,int world,float blend,const char* label,
               float advance=0,float yaw=0,float lift=0,bool steering=false) {
    Scene scene=source;
    V eye{0,.16f,.62f};
    scene.mr=true;
    scene.trip.world=world;
    FlightRig rig;
    rig.enter(scene.trip,eye,{0,0,-1});
    rig.distance-=advance;
    rig.yaw=yaw;
    rig.lift=lift;
    rig.pose(scene.trip);
    scene.trip.elapsed=3.4f;
    scene.trip.gate=eye+V{0,-.04f,-.50f};
    scene.trip.blend=blend;
    if(steering){
        V start=eye+V{0,0,-.40f},grip=start+V{.12f,0,0};
        rig.begin(scene.trip,1,start,{0,0,-1});
        rig.move(scene.trip,grip,1.f/90.f);
        Hand& h=scene.hands[1];
        h.active=true;
        for(auto& joint:h.joints)joint=grip;
        h.joints[0]=grip+V{.025f,-.045f,0};
    }
    constexpr float nearClip=.032f,farClip=100;
    constexpr float b=(nearClip+farClip)/(nearClip-farClip);
    constexpr float d=2*nearClip*farClip/(nearClip-farClip);
    float f=world==5?.89f:1.24f;
    const float vp[]={f*height/width,0,0,0, 0,f,0,0, 0,0,b,-1,
                      0,-f*eye.y,d-b*eye.z,eye.z};
    glViewport(0,0,width,height);
    render(scene,vp,eye);
    std::vector<uint8_t> data(width*height*4);
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    if (!checkGL(label)) return false;
    int lo=255,hi=0,transparent=0,opaque=0,lit=0;
    uint32_t hash=2166136261u;
    for (size_t i=0;i<data.size();i+=4) {
        int value=std::max({data[i],data[i+1],data[i+2]});
        lo=std::min(lo,value);hi=std::max(hi,value);
        transparent+=data[i+3]<10;
        opaque+=data[i+3]==255;
        lit+=value>60;
        hash=(hash^value)*16777619u;
    }
    bool alpha=blend==1.f ? opaque==width*height : transparent>100 && opaque>100;
    bool pass=hi-lo>45 && lit>100 && alpha && transit::usable;
    if(steering){
        // Look for the luminous zero-position ring around the optical axis.
        float r=.020f/.40f*f*height*.5f;
        int cyan=0;
        for(int y=-16;y<16;y++)for(int x=-16;x<16;x++){
            if(std::abs(std::hypot(x+.5f,y+.5f)-r)>2.f)continue;
            int i=4*((height/2+y)*width+width/2+x);
            if(data[i]<90 && data[i+1]>200 && data[i+2]>235)++cyan;
        }
        pass=pass && cyan>=30;
        std::printf("Flight guide cyan pixels %d\n",cyan);
    }
    std::printf("%s %-10s world=%d blend=%.2f range=%d..%d lit=%d opaque=%d clear=%d hash=%08x\n",
        pass?"PASS":"FAIL",label,world,blend,lo,hi,lit,opaque,transparent,hash);
    return pass;
}
}

int main() {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    Surface surface;
    if (!surface.open()) {
        std::fprintf(stderr,"FAIL EGL initialization 0x%x\n",eglGetError());
        return 1;
    }
    std::printf("%s | %s | %dx%d\n",glGetString(GL_RENDERER),glGetString(GL_VERSION),width,height);
    initGraphics(nullptr);
    bool ok=checkGL("init") && solar::ready && solar::hasSaturn && solar::hasHorizons &&
            solar::hasSatellites && transit::usable;
    if (!ok) {
        std::fprintf(stderr,"FAIL init solar=%d saturn=%d horizons=%d satellites=%d portal=%d\n",
            solar::ready,solar::hasSaturn,solar::hasHorizons,solar::hasSatellites,transit::usable);
    } else {
        Scene scene{};
        restoreSystem(scene,{},.335f);
        for (int i=0;i<90;++i) step(scene,1.f/90.f,{0,.16f,.62f},{0,0,-1});
        const char* names[]={"Mercury","Venus","Earth","Mars","Jupiter","Saturn","Uranus","Neptune","Sun"};
        ok=testFrame(scene,-1,0,"System");
        for (int i=0;i<=8;i++) ok=testFrame(scene,i,1,names[i]) && ok;
        ok=testFrame(scene,5,.32f,"Portal") && ok;
        ok=testFrame(scene,5,1,"Crossing",8.55f) && ok;
        ok=testFrame(scene,5,1,"Below",11.3f,0,-1.2f) && ok;
        ok=testFrame(scene,5,1,"FarSide",4,2.55f,1.5f) && ok;
        ok=testFrame(scene,2,1,"EarthLow",5) && ok;
        ok=testFrame(scene,2,1,"EarthHigh",0,1.2f,3) && ok;
        ok=testFrame(scene,4,1,"JupiterIn",5.6f) && ok;
        ok=testFrame(scene,4,1,"JupiterArc",2,1.35f,1) && ok;
        ok=testFrame(scene,8,1,"FarSun",1,3.14f) && ok;
        ok=testFrame(scene,5,1,"Steering",8.55f,0,0,true) && ok;
    }
    shutdownHands();
    shutdownGraphics();
    ok=checkGL("shutdown") && ok;
    std::puts(ok?"PASS all frames":"FAIL renderer test");
    return ok?0:1;
}
