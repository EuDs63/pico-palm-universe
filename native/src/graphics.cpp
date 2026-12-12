#include "scene.h"
#include "solar_shaders.h"
#include <GLES3/gl3.h>
#include <android/log.h>
#include <vector>
#include <cstdint>

void drawHands(const Scene&, const float* viewProj, V eye);
bool initSaturn();
void drawSaturn(const Scene&, const float*, V);
void shutdownSaturn();
bool initHorizons();
void drawHorizons(const Scene&, const float*, V);
void shutdownHorizons();
bool initSatellites();
void drawSatellites(const Scene&, const float*, V);
void shutdownSatellites();
bool initPortal();
void shutdownPortal();

namespace solar {
constexpr float tau=6.28318530718f;
constexpr int clouds=8, rings=9, field=10, sky=11, count=12;
GLuint textures[count]{};
bool ready=false;
bool hasSaturn=false,hasHorizons=false,hasSatellites=false;
struct Vertex { V p; float u,v; };
struct Basis { V x{1,0,0},y{0,1,0},z{0,0,1}; };
static_assert(sizeof(Basis)==9*sizeof(float));
struct Mesh {
    GLuint vao=0,vbo=0,ibo=0;
    GLsizei size=0;
    GLenum mode=GL_TRIANGLES;
    void upload(const std::vector<Vertex>& data, GLenum primitive,
                const std::vector<GLushort>& indices={}) {
        mode=primitive;
        glGenVertexArrays(1,&vao);
        glBindVertexArray(vao);
        glGenBuffers(1,&vbo);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,data.size()*sizeof(Vertex),data.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)sizeof(V));
        size=data.size();
        if(!indices.empty()){
            glGenBuffers(1,&ibo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ibo);
            size=indices.size();
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,size*sizeof(GLushort),indices.data(),GL_STATIC_DRAW);
        }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER,0);
    }
    void draw() const {
        glBindVertexArray(vao);
        if(ibo) glDrawElements(mode,size,GL_UNSIGNED_SHORT,nullptr);
        else glDrawArrays(mode,0,size);
    }
    void clear(){
        glDeleteBuffers(1,&vbo);
        glDeleteBuffers(1,&ibo);
        glDeleteVertexArrays(1,&vao);
        *this={};
    }
} globe,plane,tracks,stars,belt;

void geometry(){
    std::vector<Vertex> data;
    std::vector<GLushort> indices;
    constexpr int w=96,h=64;
    for(int j=0;j<=h;++j) for(int i=0;i<=w;++i){
        float u=float(i)/w,v=float(j)/h,b=(v-.5f)*tau*.5f;
        data.push_back({{-cosf(u*tau)*cosf(b),sinf(b),sinf(u*tau)*cosf(b)},u,v});
        if(i==w||j==h)continue;
        int k=j*(w+1)+i;
        for(int offset: {0,1,w+1,1,w+2,w+1}) indices.push_back(GLushort(k+offset));
    }
    globe.upload(data,GL_TRIANGLES,indices);
    plane.upload({{{-1,-1,0},0,0},{{1,-1,0},1,0},{{-1,1,0},0,1},{{1,1,0},1,1}},GL_TRIANGLE_STRIP);
    data.clear();
    for(int i=0;i<=256;++i) {
        float a=i*tau/256;
        for(float s:{-1.f,1.f})data.push_back({{cosf(a),0,sinf(a)},a,s});
    }
    tracks.upload(data,GL_TRIANGLE_STRIP);
    uint32_t seed=38849;
    auto rnd=[&](){seed=1664525u*seed+1013904223u; return seed/4294967296.f;};
    data.clear();
    for(int i=0;i<14500;++i){
        float a=rnd()*tau,y=2*rnd()-1,r=sqrtf(1-y*y);
        data.push_back({{r*cosf(a),y,r*sinf(a)},rnd(),rnd()});
    }
    stars.upload(data,GL_POINTS);
    data.clear();
    for(int i=0;i<2300;++i){
        float a=rnd()*tau,r=.498f+.041f*(rnd()+rnd()-1);
        data.push_back({{r*cosf(a),.024f*(rnd()-.5f),r*sinf(a)},rnd(),rnd()});
    }
    belt.upload(data,GL_POINTS);
}

void bindTex(int i,int slot=0){
    glActiveTexture(GL_TEXTURE0+slot);
    glBindTexture(GL_TEXTURE_2D,textures[i]);
}
bool uploadTextures(AAssetManager* manager){
    AAsset* asset=AAssetManager_open(manager,"solar.bin",AASSET_MODE_STREAMING);
    if(!asset)return false;
    glGenTextures(count,textures);
    bool ok=true;
    std::vector<uint8_t> data;
    for(int i=0;i<count;++i){
        uint32_t h[3];
        if(AAsset_read(asset,h,12)!=12 || !h[0] || !h[1] || h[0]>2048 || h[1]>2048 ||
           (h[2]!=1 && h[2]!=3 && h[2]!=4)){ok=false;break;}
        data.resize(h[0]*h[1]*h[2]);
        if(AAsset_read(asset,data.data(),data.size())!=int(data.size())){ok=false;break;}
        bindTex(i);
        GLenum fmt=h[2]==4?GL_RGBA:h[2]==3?GL_RGB:GL_RED;
        GLint internal=h[2]==4?GL_SRGB8_ALPHA8:h[2]==3?GL_RGB8:GL_R8;
        glTexImage2D(GL_TEXTURE_2D,0,internal,h[0],h[1],0,fmt,GL_UNSIGNED_BYTE,data.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,i==rings?GL_CLAMP_TO_EDGE:GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,i==field?GL_REPEAT:GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==field?GL_LINEAR:GL_LINEAR_MIPMAP_LINEAR);
        if(i!=field)glGenerateMipmap(GL_TEXTURE_2D);
    }
    AAsset_close(asset);
    return ok;
}

GLuint compile(GLenum type,const char* src,const char* extra){
    GLuint shader=glCreateShader(type);
    const char* all[]={header,extra,src};
    glShaderSource(shader,3,all,nullptr);
    glCompileShader(shader);
    GLint ok=0;
    glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){
        char msg[2048]{};
        glGetShaderInfoLog(shader,sizeof(msg),nullptr,msg);
        __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Shader %s",msg);
    }
    return shader;
}
struct Frame { const Scene& s; const float* vp; V eye; float px,py; };
struct Program {
    GLuint id=0;
    GLint vp,rot,center,eye,light,air,pixel,radius,tm,highlight,kind;
    GLint loc(const char* n)const{return glGetUniformLocation(id,n);}
    bool init(const char* vs,const char* fs,const char* extra=""){
        GLuint a=compile(GL_VERTEX_SHADER,vs,""),b=compile(GL_FRAGMENT_SHADER,fs,extra);
        id=glCreateProgram();
        glAttachShader(id,a);glAttachShader(id,b);
        glLinkProgram(id);glDeleteShader(a);glDeleteShader(b);
        GLint ok=0;
        glGetProgramiv(id,GL_LINK_STATUS,&ok);
        if(!ok){
            char msg[2048]{};
            glGetProgramInfoLog(id,sizeof(msg),nullptr,msg);
            __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Link %s",msg);
            return false;
        }
        glUseProgram(id);
        vp=loc("vp");rot=loc("rot");center=loc("center");eye=loc("eye");
        light=loc("light");air=loc("air");pixel=loc("pixel");radius=loc("radius");
        tm=loc("tm");highlight=loc("highlight");kind=loc("kind");
        glUniform1i(loc("tex"),0);glUniform1i(loc("clouds"),1);glUniform1i(loc("rings"),2);
        return true;
    }
    void use(const Frame& f)const{
        glUseProgram(id);
        glUniformMatrix4fv(vp,1,GL_FALSE,f.vp);
        glUniform3f(eye,f.eye.x,f.eye.y,f.eye.z);
        glUniform1f(tm,f.s.time);
        glUniform2f(pixel,f.px,f.py);
    }
    void place(V p,float r,Basis basis={},float glow=0)const{
        glUniform3f(center,p.x,p.y,p.z);
        glUniform1f(radius,r);
        glUniform1f(highlight,glow);
        glUniformMatrix3fv(rot,1,GL_FALSE,&basis.x.x);
    }
    void material(int i,V l)const{
        constexpr float tint[8][4]={
           {.54f,.65f,.84f,.08f},{1,.65f,.24f,.51f},{.15f,.59f,1,.84f},{1,.30f,.10f,.21f},
           {1,.72f,.55f,.24f},{1,.70f,.31f,.27f},{.43f,1,1,.44f},{.14f,.41f,1,.55f}};
        glUniform1i(kind,i);
        glUniform3f(light,l.x,l.y,l.z);
        glUniform4fv(air,1,tint[i]);
    }
} planet,sun,aura,atmos,ring,orbit,points,back;

Basis pivot(int i,float angle){
    constexpr float tilt[]={.04f,-.04f,-.40f,-.43f,-.07f,-.39f,1.71f,-.50f,0};
    float c=cosf(tilt[i]),s=sinf(tilt[i]),pitch=i==5?.33f:i==8?0:.035f;
    V x{c,s*cosf(pitch),s*sinf(pitch)},y{-s,c*cosf(pitch),c*sinf(pitch)},z=cross(x,y);
    return {x*cosf(angle)-z*sinf(angle),y,x*sinf(angle)+z*cosf(angle)};
}
Basis face(V p,V eye){
    V z=unit(eye-p);
    V x=unit(cross(fabsf(z.y)>.99f?V{0,0,1}:V{0,1,0},z));
    return {x,cross(z,x),z};
}
V key(const Scene& s,const Planet& p,V eye){
    V d=unit(s.center-p.pos);
    float inspect=std::min(1.f,std::max(0.f,(p.radius-.029f)*40))*p.highlight;
    Basis f=face(p.pos,eye);
    return unit(d*(1-inspect)+unit(f.z*.75f-f.x*1.3f+f.y*.62f)*inspect);
}
}

void initGraphics(AAssetManager* manager){
    using namespace solar;
    geometry();
    ready=uploadTextures(manager) &&
        planet.init(sphereVS,planetFS) && sun.init(sphereVS,sunFS,noise) &&
        aura.init(planeVS,auraFS,noise) && atmos.init(planeVS,atmosFS) &&
        ring.init(planeVS,ringFS) && orbit.init(orbitVS,orbitFS) &&
        points.init(pointsVS,pointsFS) && back.init(sphereVS,skyFS);
    glUseProgram(0);
    __android_log_print(ready?ANDROID_LOG_INFO:ANDROID_LOG_ERROR,"PalmUniverse",
        "Solar textures and GLES3 programs %s",ready?"ready":"failed");
    hasSaturn=initSaturn();
    hasHorizons=initHorizons();
    hasSatellites=initSatellites();
    bool portal=initPortal();
    __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","Journey programs saturn=%d horizons=%d portal=%d moons=%d",
        hasSaturn,hasHorizons,portal,hasSatellites);
}

static void renderLayer(const Scene& s,const float* viewProj,V eye,bool space){
    using namespace solar;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glClearDepthf(1);
    glClearColor(0,0,0,s.mr?0.f:1.f);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    if(!space)drawHands(s,viewProj,eye);
    if(!ready)return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    GLint rect[4];
    glGetIntegerv(GL_VIEWPORT,rect);
    Frame f{s,viewProj,eye,2.f/rect[2],2.f/rect[3]};
    // Scale point sprites with angular magnification, including asymmetric XR frusta.
    V y{viewProj[1],viewProj[5],viewProj[9]}, w{viewProj[3],viewProj[7],viewProj[11]};
    float angularPixel=f.py/std::max(.7f,cross(y,w).len());
    const V up{0,1,0};
    const V east=cross(s.trip.forward,up);
    auto align=[&](V v){return east*v.x+up*v.y-s.trip.forward*v.z;};
    if(!s.mr){
        float az=space?s.trip.orbit:0.f;
        Basis skyRot{{cosf(az),0,sinf(az)},up,{-sinf(az),0,cosf(az)}};
        glDepthMask(GL_FALSE);
        back.use(f);
        back.place(eye,8.f,skyRot);
        bindTex(sky);
        globe.draw();
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE,GL_ONE,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        points.use(f);
        glUniform2f(points.pixel,f.px,angularPixel);
        glUniform1i(points.kind,0);
        points.place(eye,7.f,skyRot);
        stars.draw();
        glDisable(GL_BLEND);
    }
    glDepthMask(GL_TRUE);
    if(space){
        int dest=s.trip.world;
        if(dest==5 && hasSaturn) drawSaturn(s,viewProj,eye);
        else if((dest==2 || dest==8) && hasHorizons) drawHorizons(s,viewProj,eye);
        else {
            int i=std::clamp(dest,0,7);
            V right=cross(s.trip.forward,{0,1,0});
            V center=s.trip.origin+s.trip.forward*23+V{0,-3,0};
            V light=unit(right*(-.87f)+V{0,.41f,0}-s.trip.forward*.42f);
            glEnable(GL_CULL_FACE);
            planet.use(f);
            bindTex(i);bindTex(field,1);bindTex(rings,2);
            // Slow the apparent flow when the globe fills both eyes.
            float spin=i==4?.008f*s.trip.elapsed:(i==1?.28f*s.planets[i].spin:.012f*s.trip.elapsed);
            Basis surface=pivot(i,spin);
            planet.place(center,15.f,{align(surface.x),align(surface.y),align(surface.z)});
            planet.material(i,light);
            globe.draw();
            glDisable(GL_CULL_FACE);
            if(hasSatellites && dest!=2 && dest!=5 && dest!=8)drawSatellites(s,viewProj,eye);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        drawHands(s,viewProj,eye);
        glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);glUseProgram(0);
        return;
    }
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    if(s.sun>.0001f){
        sun.use(f);
        sun.place(s.center,s.sun,pivot(8,s.time*.064f));
        bindTex(field);
        globe.draw();
    }
    bindTex(clouds,1);
    bindTex(rings,2);
    planet.use(f);
    const float start[]={.54f,-1.4f,-1.86f,-.66f,-1.61f,-.75f,0,-1.65f};
    for(int i=0;i<8;i++){
        const Planet& p=s.planets[i];
        if(p.radius<.0001f)continue;
        bindTex(i);
        planet.place(p.pos,p.radius,pivot(i,p.spin+start[i]),p.highlight);
        planet.material(i,key(s,p,eye));
        globe.draw();
    }

    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    if(s.open>.01f){
        orbit.use(f);
        for(int i=0;i<8;i++){
            const Planet& p=s.planets[i];
            if(p.orbit<.001f||p.radius<.0001f)continue;
            float fade=std::clamp((s.open-.04f-.041f*i)*2,0.f,1.f);
            V delta=p.pos-s.center;
            glUniform3f(orbit.light,atan2f(delta.z,delta.x),s.mr?.53f:.32f,fade);
            orbit.place(s.center,p.orbit,{},p.highlight);
            tracks.draw();
        }
        points.use(f);
        glUniform2f(points.pixel,f.px,angularPixel);
        glUniform1i(points.kind,1);
        points.place(s.center,s.scale*s.open,pivot(8,-s.time*.08f),s.open);
        belt.draw();
    }
    const Planet& saturn=s.planets[5];
    if(saturn.radius>.0001f){
        ring.use(f);
        Basis b=pivot(5,0);
        ring.place(saturn.pos,2.25f*saturn.radius,{b.x,b.z,b.y});
        ring.material(5,key(s,saturn,eye));
        plane.draw();
    }
    if(!s.mr)glBlendFuncSeparate(GL_ONE,GL_ONE,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    atmos.use(f);
    for(int i=0;i<8;++i){
        const Planet& p=s.planets[i];
        if(p.radius<.0001f)continue;
        atmos.place(p.pos,p.radius*1.85f,face(p.pos,eye),p.highlight);
        atmos.material(i,key(s,p,eye));
        plane.draw();
    }
    if(s.sun>.0001f){
        bindTex(field);
        aura.use(f);
        aura.place(s.center,s.sun*4.6f,face(s.center,eye));
        plane.draw();
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
}

namespace transit {
// One intermediate eye surface, shared by the two eyes during the dissolve.
// At both endpoints we go straight to the swapchain.
GLuint buffer=0,image=0,depth=0;
int fw=0,fh=0;
solar::Program gate;
bool usable=false;
const char *vs=R"(
out vec2 uv;
out vec3 worldRay;
void main(){
    vec2 xy=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(xy*2.-1.,0.,1.);
    uv=xy;
    vec4 world=inverse(vp)*gl_Position;
    worldRay=world.xyz/world.w-eye;
}
)";
const char *fs=R"(
in vec2 uv;
in vec3 worldRay;
out vec4 color;
void main(){
    vec3 ray=normalize(worldRay),dir=normalize(center-eye);
    float a=acos(clamp(dot(ray,dir),-1.,1.));
    float phase=highlight;
    float r=.025+2.48*phase+.79*phase*phase;
    float edge=abs(a-r);
    float veil=.095+.115*phase;
    float cover=(1.-smoothstep(r-veil,r+veil,a))*smoothstep(0.,.065,phase);
    float opacity=mix(cover,1.,smoothstep(.89,1.,phase));
    vec3 c=texture(tex,uv).rgb;
    vec3 x=normalize(cross(dir,abs(dir.y)<.99?vec3(0.,1.,0.):vec3(1.,0.,0.)));
    vec3 y=cross(x,dir);
    float azimuth=atan(dot(ray,y)+.00001,dot(ray,x));
    float filament=.62+.20*sin(azimuth*11.+tm*1.7)+.15*cos(azimuth*37.-tm*1.23);
    float wave=exp(-abs(edge-.024)*105.)*.33+exp(-edge*7.)*.33+exp(-edge*265.);
    float flare=wave*filament*smoothstep(0.,.10,phase)*(1.-smoothstep(.65,1.,phase));
    vec3 band=mix(vec3(.42,.85,1.),vec3(1.,.68,.27),.5+.5*sin(azimuth*2.+tm*.7));
    color=vec4(c*opacity+band*flare*(1.-c*opacity),opacity+(1.-opacity)*min(1.,flare));
}
)";
bool resize(int w,int h){
    if(!usable)return false;
    if(w==fw && h==fh)return true;
    fw=w;fh=h;
    glBindTexture(GL_TEXTURE_2D,image);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glBindRenderbuffer(GL_RENDERBUFFER,depth);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
    glBindFramebuffer(GL_FRAMEBUFFER,buffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,image,0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
    usable=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    return usable;
}
}
bool initPortal(){
    using namespace transit;
    glGenTextures(1,&image);
    glGenRenderbuffers(1,&depth);
    glGenFramebuffers(1,&buffer);
    usable=gate.init(vs,fs);
    glUseProgram(0);
    return usable;
}
void shutdownPortal(){
    using namespace transit;
    glDeleteTextures(1,&image);
    glDeleteRenderbuffers(1,&depth);
    glDeleteFramebuffers(1,&buffer);
    glDeleteProgram(gate.id);
    gate={};fw=fh=0;image=depth=buffer=0;
}
void render(const Scene& s,const float* vp,V eye){
    using namespace transit;
    const Journey& j=s.trip;
    if(j.world<0){
        renderLayer(s,vp,eye,false);
        return;
    }
    Scene space=s;
    space.mr=false;
    if(j.blend>=1.f){
        renderLayer(space,vp,eye,true);
        return;
    }
    Scene room=s;
    if(j.world==8){
        float m=std::min(1.f,j.pull*3);
        room.center=s.center+(j.gate-s.center)*m;
        room.sun+=.092f*j.pull;
    }
    if(j.blend<=0.f){
        renderLayer(room,vp,eye,false);
        return;
    }
    GLint rect[4],dst=0;
    glGetIntegerv(GL_VIEWPORT,rect);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&dst);
    glActiveTexture(GL_TEXTURE0);
    bool valid=resize(rect[2]*3/4,rect[3]*3/4);
    if(valid){
        glBindFramebuffer(GL_FRAMEBUFFER,buffer);
        glViewport(0,0,fw,fh);
        renderLayer(space,vp,eye,true);
        GLenum discard=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&discard);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,dst);
    glViewport(rect[0],rect[1],rect[2],rect[3]);
    if(!valid){
        if(j.blend<.5f)renderLayer(room,vp,eye,false);
        else renderLayer(space,vp,eye,true);
        return;
    }
    renderLayer(room,vp,eye,false);
    glDisable(GL_CULL_FACE);glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);glEnable(GL_BLEND);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,image);
    gate.use({s,vp,eye,2.f/rect[2],2.f/rect[3]});
    gate.place(j.gate,1,{},j.blend);
    glBindVertexArray(0);
    glDrawArrays(GL_TRIANGLES,0,3);
    glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);
    glUseProgram(0);
}

void shutdownGraphics(){
    using namespace solar;
    shutdownPortal();
    shutdownSaturn();
    shutdownHorizons();
    shutdownSatellites();
    ready=false;
    for(Program* p:{&planet,&sun,&aura,&atmos,&ring,&orbit,&points,&back}){
        glDeleteProgram(p->id);
        *p={};
    }
    for(Mesh* m:{&globe,&plane,&tracks,&stars,&belt})m->clear();
    glDeleteTextures(count,textures);
    std::fill_n(textures,count,0u);
}
