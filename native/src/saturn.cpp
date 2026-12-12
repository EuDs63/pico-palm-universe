#include "scene.h"
#include "saturn_shaders.h"
#include <GLES3/gl3.h>
#include <android/log.h>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace solar { extern GLuint textures[]; }

namespace saturn {
constexpr float tau=6.283185307f, radius=16.3f;
const V center{-3.8f,7.f,-29.f};
const V axis=unit({-.22f,.89f,.3995f});
const V tangent=unit(cross(axis,{0,0,1})), bitangent=cross(tangent,axis);

// Every vertex of a chunk carries the same spin centre and bounding radius.
struct Vertex {V p,n;float u,v;V pivot{};float bound=0;};
struct Range {
    GLsizei start=0,count=0;
    GLenum primitive=GL_TRIANGLES;
};
struct Program {
    GLuint id=0;
    GLint vp,frame,origin,eye,tipA,tipB,t,layer,head,orbit,reveal;
    GLint loc(const char* name){return glGetUniformLocation(id,name);}
    bool init(GLuint vs,const char* fs);
};
enum {Globe,Rings,Ice,Haze,Dust,Flashes,Drift,Powder,Count};
constexpr int sectors=72;
constexpr float orbitSpeed=.0063f, visibleRange=11.5f;
Range ranges[Count];
Program programs[Count];
GLuint vbo=0,vao=0;

GLuint compile(GLenum stage,const char* extra,const char* src){
    GLuint shader=glCreateShader(stage);
    const char* code[]={header,extra,src};
    glShaderSource(shader,3,code,nullptr);
    glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){
        char msg[2048]{};
        glGetShaderInfoLog(shader,sizeof(msg),nullptr,msg);
        __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Saturn shader %s",msg);
    }
    return shader;
}
bool Program::init(GLuint vs,const char* fs){
    GLuint frag=compile(GL_FRAGMENT_SHADER,varyings,fs);
    id=glCreateProgram();
    glAttachShader(id,vs);glAttachShader(id,frag);
    glLinkProgram(id);glDeleteShader(frag);
    GLint ok=0;glGetProgramiv(id,GL_LINK_STATUS,&ok);
    if(!ok){
        char msg[2048]{};
        glGetProgramInfoLog(id,sizeof(msg),nullptr,msg);
        __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Saturn program %s",msg);
        return false;
    }
    vp=loc("vp");frame=loc("frame");origin=loc("origin");eye=loc("eye");t=loc("t");
    tipA=loc("tipA");tipB=loc("tipB");layer=loc("layer");
    head=loc("head");orbit=loc("orbit");reveal=loc("reveal");
    glUseProgram(id);
    glUniform1i(loc("satMap"),0);glUniform1i(loc("ringMap"),1);glUniform1i(loc("field"),2);
    return true;
}

void geometry(){
    std::vector<Vertex> v,glints;
    auto start=[&](int id,GLenum mode){ranges[id]={GLsizei(v.size()),0,mode};};
    auto finish=[&](int id){ranges[id].count=GLsizei(v.size())-ranges[id].start;};
    start(Globe,GL_TRIANGLE_STRIP);
    constexpr int w=128,h=80;
    for(int j=0;j<h;++j){
        if(j)v.push_back(v.back());
        for(int i=0;i<=w;++i) for(int k=1;k>=0;--k){
            float u=float(i)/w,b=float(j+k)/h,lat=(b-.5f)*tau*.5f;
            V n=(tangent*(-cosf(tau*u))+bitangent*sinf(tau*u))*cosf(lat)+axis*sinf(lat);
            Vertex a{center+n*radius,n,u,b};
            if(j&&i==0&&k==1)v.push_back(a);
            v.push_back(a);
        }
    }
    finish(Globe);
    ranges[Haze]=ranges[Globe];
    start(Rings,GL_TRIANGLE_STRIP);
    for(int i=0;i<=384;i++){
        float a=i*tau/384;
        V d=tangent*cosf(a)+bitangent*sinf(a);
        for(float f:{0.f,1.f})
            v.push_back({center+d*(radius*(1.115f+.576f*f)),axis,f,0});
    }
    finish(Rings);

    uint32_t seed=43721;
    auto rnd=[&](){seed=1664525u*seed+1013904223u; return seed/4294967296.f;};
    auto shard=[&](V c,float r,float elongation){
        float phase=rnd(),a=rnd()*tau;
        V up=unit({cosf(a)*.65f,.36f+rnd(),sinf(a)*.65f});
        V x=unit(cross(up,{0,0,1})),z=cross(x,up);
        V bottom=c-up*(r*elongation*.86f)+x*(r*.24f);
        V top=c+up*(r*elongation)+z*(r*.22f);
        V lower[6],upper[6];
        for(int j=0;j<6;j++){
            float u=a+j*tau/6;
            V side=x*cosf(u)+z*sinf(u);
            lower[j]=c+side*(r*(.62f+.43f*rnd()))-up*(r*elongation*(.13f+.35f*rnd()));
            upper[j]=c+side*(r*(.48f+.46f*rnd()))+up*(r*elongation*(.10f+.53f*rnd()));
        }
        auto tri=[&](V p,V q,V b){
            V n=unit(cross(q-p,b-p));float k=rnd();
            for(V point:{p,q,b})v.push_back({point,n,phase,k,c,r*(elongation+.5f)});
        };
        for(int j=0;j<6;j++){
            int i=(j+1)%6;
            tri(bottom,lower[j],lower[i]);tri(lower[j],upper[j],upper[i]);
            tri(lower[j],upper[i],lower[i]);tri(upper[j],top,upper[i]);
        }
        glints.push_back({top,{},phase,rnd(),c,r*(elongation+.5f)});
    };
    start(Ice,GL_TRIANGLES);
    // A few large, asymmetrical foreground clusters anchor the otherwise
    // scale-free, kilometres-wide view. Keep the closest metre clear.
    for(V p:{V{-.98f,-.56f,-1.34f}, V{1.23f,-.64f,-1.45f}, V{-.36f,-.76f,-1.11f},
             V{.68f,-.81f,-1.58f},V{-2.32f,-.33f,-2.10f},V{2.46f,-.22f,-2.72f}}){
        float size=.081f+.096f*rnd();
        shard(p,size,1.78f);
        for(int i=0;i<8;i++){
            V offset{rnd()-.5f,rnd()*.51f-.41f,rnd()-.5f};
            shard(p+offset*(size*4.f),size*(.08f+.38f*rnd()),.72f+rnd());
        }
    }
    auto belt=[&](float r,float scatter){
        float a=tau*rnd(),x=r*cosf(a),z=r*sinf(a);
        float y=-.58f+.046f*r+.085f*x+.04f*z+(rnd()+rnd()-1)*scatter;
        return V{x,y,z};
    };
    for(int i=0;i<570;i++){
        float u=rnd(),r=1.28f+17*u*u;
        V c=belt(r,.35f+r*.055f);
        float k=rnd();
        shard(c,(.0035f+.024f*k*k*k)*r,.6f+rnd()*1.32f);
    }
    finish(Ice);
    start(Dust,GL_POINTS);
    for(int i=0;i<10500;i++){
        float u=rnd(),r=.44f+u*u*18;
        V c=belt(r,i%8==0?1.65f:.32f+r*.027f);
        v.push_back({c,{},rnd(),rnd()});
    }
    finish(Dust);
    start(Flashes,GL_POINTS);
    v.insert(v.end(),glints.begin(),glints.end());
    finish(Flashes);

    // The same tilted plane and radial divisions as the distant ring mesh.
    // Fixed-size sectors let us submit a small contiguous arc during flight.
    auto ringPoint=[&](int sector){
        float f=rnd();
        if(f>.69f && f<.74f)f+=.075f; // Cassini division
        if(f>.908f && f<.916f)f-=.023f;
        float angle=(sector+rnd())*tau/sectors;
        float height=(rnd()+rnd()-1)*(.52f+1.18f*rnd());
        V d=tangent*cosf(angle)+bitangent*sinf(angle);
        return center+d*(radius*(1.115f+.576f*f))+axis*height;
    };
    start(Drift,GL_TRIANGLES);
    for(int i=0;i<sectors;i++)for(int k=0;k<36;k++){
        V c=ringPoint(i);
        float phase=rnd(),q=rnd(),r=.011f+.083f*q*q*q*q;
        V points[4];
        for(int a=0;a<4;a++){
            float u=a*tau/4+phase*tau;
            points[a]=c+V{cosf(u),.33f*(rnd()-.5f),sinf(u)}*(r*(.58f+.46f*rnd()));
        }
        for(float side:{-1.f,1.f}){
            V tip=c+V{rnd()-.5f,side*(.76f+1.03f*rnd()),rnd()-.5f}*r;
            for(int a=0;a<4;a++){
                V p=points[a],b=points[(a+1)%4];
                V n=unit(cross(p-tip,b-tip));float tint=rnd();
                for(V point:{p,b,tip})v.push_back({point,n,phase,tint,c,2*r});
            }
        }
    }
    finish(Drift);
    start(Powder,GL_POINTS);
    for(int i=0;i<sectors;i++)for(int k=0;k<820;k++){
        v.push_back({ringPoint(i),{},rnd(),rnd()});
    }
    finish(Powder);

    glGenVertexArrays(1,&vao);glBindVertexArray(vao);
    glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,v.size()*sizeof(Vertex),v.data(),GL_STATIC_DRAW);
    for(int i=0;i<3;i++){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,i==2?2:3,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                              reinterpret_cast<void*>(i*sizeof(V)));
    }
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex,pivot)));
    glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);
}
}

bool initSaturn(){
    using namespace saturn;
    GLuint vs=compile(GL_VERTEX_SHADER,"",vertex);
    bool ok=true;
    const char* fs[]={planet,ring,ice,haze,dust};
    for(int i=0;i<Flashes;++i)ok=programs[i].init(vs,fs[i])&&ok;
    glDeleteShader(vs);
    glUseProgram(0);
    if(ok)geometry();
    return ok;
}

void drawSaturn(const Scene& s,const float* vp,V eye){
    using namespace saturn;
    if(!vao)return;
    const Journey& j=s.trip;
    V basis[3]={cross(j.forward,{0,1,0}),{0,1,0},j.forward*(-1.f)};
    auto local=[&](V p){
        V d=p-j.origin;
        return V{dot(basis[0],d),d.y,dot(basis[2],d)};
    };
    auto tip=[&](const Hand& h){return h.active?local(h.joints[10]):V{0,60,0};};
    auto set=[](GLint location,V p){glUniform3f(location,p.x,p.y,p.z);};
    // Cull against the ring in the destination's coordinates. Both eyes must
    // reveal the same arc, including when the observer straddles the plane.
    V head=local(j.head), d=head-center;
    float height=dot(d,axis),rho=(d-axis*height).len();
    float radial=rho-std::clamp(rho,radius*1.115f,radius*1.691f);
    float distance=sqrtf(height*height+radial*radial);
    float k=std::clamp((4.8f-distance)/3.4f,0.f,1.f);
    float reveal=k*k*(3.f-2.f*k);
    float phase=fmodf(orbitSpeed*j.elapsed,tau);
    int first=0,span=sectors;
    if(reveal>0 && rho>visibleRange){
        float a=atan2f(dot(d,bitangent),dot(d,tangent))-phase;
        float halfArc=asinf(visibleRange/rho);
        int begin=int(floorf((a-halfArc)*sectors/tau));
        first=(begin%sectors+sectors)%sectors;
        span=int(ceilf((a+halfArc)*sectors/tau))-begin;
    }
    auto draw=[&](int i){
        if(i>=Drift && reveal<=0)return;
        Program& p=programs[i==Drift?Ice:(i==Flashes||i==Powder)?Dust:i];
        glUseProgram(p.id);
        glUniformMatrix4fv(p.vp,1,GL_FALSE,vp);
        glUniformMatrix3fv(p.frame,1,GL_FALSE,&basis[0].x);
        set(p.origin,j.origin);set(p.eye,local(eye));
        set(p.head,head);
        glUniform2f(p.orbit,cosf(phase),sinf(phase));
        glUniform1f(p.reveal,reveal);
        set(p.tipA,tip(s.hands[0]));set(p.tipB,tip(s.hands[1]));
        glUniform1f(p.t,j.elapsed);glUniform1i(p.layer,i);
        const auto& range=ranges[i];
        if(i<Drift){
            glDrawArrays(range.primitive,range.start,range.count);
        }else{
            int step=range.count/sectors;
            int part=std::min(span,sectors-first);
            glDrawArrays(range.primitive,range.start+first*step,part*step);
            if(part<span)glDrawArrays(range.primitive,range.start,(span-part)*step);
        }
    };
    const int slots[]={5,9,10};
    for(int i=0;i<3;i++){
        glActiveTexture(GL_TEXTURE0+i);
        glBindTexture(GL_TEXTURE_2D,solar::textures[slots[i]]);
    }
    glBindVertexArray(vao);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    draw(Drift);draw(Ice);draw(Globe);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE,GL_ONE,GL_ZERO,GL_ONE);
    draw(Haze);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    draw(Rings);
    glBlendFuncSeparate(GL_ONE,GL_ONE,GL_ZERO,GL_ONE);
    draw(Dust);draw(Flashes);draw(Powder);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);glUseProgram(0);
}

void shutdownSaturn(){
    using namespace saturn;
    for(auto& p:programs){glDeleteProgram(p.id);p={};}
    glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);
    vao=vbo=0;
}
