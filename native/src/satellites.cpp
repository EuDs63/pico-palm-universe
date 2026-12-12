#include "scene.h"
#include "satellite_shaders.h"
#include <GLES3/gl3.h>
#include <android/log.h>

namespace satellites {
GLuint program=0;
GLint vp,origin,axisX,axisY,light,tint,planet,clockUniform,variation,mode,head,fade,speed;
void vector(GLint uniform,V v){glUniform3f(uniform,v.x,v.y,v.z);}
void draw(int kind,V p,V x,V y,V color,float seed=0){
    vector(origin,p);vector(axisX,x);vector(axisY,y);vector(tint,color);
    glUniform1i(mode,kind);
    glUniform1f(variation,seed);
    if(kind==6)glDrawArrays(GL_POINTS,0,448);
    else if(kind>=4){
        int steps=kind==4?40:16;
        glDrawArrays(GL_TRIANGLES,0,3*steps*steps);
    }else glDrawArrays(GL_TRIANGLE_STRIP,0,kind<2?514:4);
}
}

void shutdownSatellites(){
    glDeleteProgram(satellites::program);
    satellites::program=0;
}

bool initSatellites(){
    using namespace satellites;
    program=glCreateProgram();
    auto attach=[](GLenum kind,const char* code){
        GLuint shader=glCreateShader(kind);
        const char* parts[]={common,code};
        glShaderSource(shader,2,parts,nullptr);
        glCompileShader(shader);
        GLint ok=0;
        glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        if(!ok){
            char msg[1024]{};
            glGetShaderInfoLog(shader,sizeof msg,nullptr,msg);
            __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Satellite shader %s",msg);
        }
        glAttachShader(program,shader);
        glDeleteShader(shader);
    };
    attach(GL_VERTEX_SHADER,vertex);
    attach(GL_FRAGMENT_SHADER,fragment);
    glLinkProgram(program);
    GLint ok=0;
    glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){
        char msg[1024]{};
        glGetProgramInfoLog(program,sizeof msg,nullptr,msg);
        __android_log_print(ANDROID_LOG_ERROR,"PalmUniverse","Satellite link %s",msg);
        shutdownSatellites();
        return false;
    }
    auto loc=[](const char* name){return glGetUniformLocation(program,name);};
    vp=loc("vp");origin=loc("origin");axisX=loc("axisX");axisY=loc("axisY");
    light=loc("light");tint=loc("tint");planet=loc("planet");clockUniform=loc("time");
    variation=loc("variation");mode=loc("mode");
    head=loc("head");fade=loc("fade");speed=loc("speed");
    return true;
}

void drawSatellites(const Scene& s,const float* matrix,V eye){
    using namespace satellites;
    int world=s.trip.world;
    if(!program || world<0 || world>7 || world==2 || world==5)return;
    float t=s.trip.elapsed;
    V o=s.trip.origin,f=s.trip.forward,u{0,1,0},r=unit(cross(f,u));
    V p=o+f*23-u*3;
    V key=unit(r*(-.87f)+u*.41f-f*.42f);
    glUseProgram(program);
    glBindVertexArray(0);
    glUniformMatrix4fv(vp,1,GL_FALSE,matrix);
    glUniform1f(clockUniform,t);
    glUniform1f(speed,s.trip.speed);
    vector(head,s.trip.head);
    vector(light,key);vector(planet,p);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);

    // Inclined orbital planes are expressed in the same destination basis
    // as the rotating planet. Both eyes share the fade and culling distances.
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glCullFace(GL_BACK);
    auto moon=[&](float distance,float angle,float rate,float incline,float pitch,
                  float radius,V color,float seed,float aspect=1.f){
        V x=r*cosf(incline)+u*sinf(incline);
        V z=unit(f+cross(x,f)*pitch);
        V y=cross(x,z);
        angle+=t*rate;
        V q=p+(x*sinf(angle)-z*cosf(angle))*distance;
        V ray=q-s.trip.head;
        float range=ray.len();
        float near=std::max(.70f,2.1f*radius);
        if(range<=near)return;
        // Skip bodies entirely behind the opaque sphere.
        float along=std::clamp(dot(p-s.trip.head,ray)/(range*range),0.f,1.f);
        if((s.trip.head+ray*along-p).len()<14.87f-radius*1.2f)return;
        float a=std::min(1.f,(range-near)/std::max(1.2f,1.7f*radius));
        if(a<1.f){glEnable(GL_BLEND);glDepthMask(GL_FALSE);}
        else {glDisable(GL_BLEND);glDepthMask(GL_TRUE);}
        glUniform1f(fade,a*a*(3-2*a));
        float spin=seed*.53f+t*(aspect<1.f?.062f:.027f);
        V equator=x*cosf(spin)-z*sinf(spin);
        draw(aspect<1.f?5:4,q,equator*radius,y*(aspect*radius),color,seed);
    };
    if(world==4){
        // Io, Europa, Ganymede and Callisto. The radii are compressed so a
        // complete circuit reveals all four without a long empty transfer.
        moon(17.5f,.105f,.022f,.10f,-.21f,.52f,{1.f,.76f,.32f},1);
        moon(19.4f,1.61f,.018f,-.09f,.04f,.46f,{.83f,.89f,.99f},2);
        moon(18.3f,3.02f,.017f,-.20f,.16f,.78f,{.81f,.72f,.61f},3);
        moon(21.1f,4.83f,.014f,.09f,-.10f,.70f,{.67f,.62f,.58f},4);
        for(int i=0;i<6;i++)
            moon(16.2f+.43f*(i%3),.55f+1.0472f*i,.027f,.24f,-.12f,
                 .13f+.06f*(i%2),{.65f,.52f,.42f},5.8f*i,.7f);
    }else if(world==3){
        moon(18.3f,.097f,.025f,-.18f,-.21f,.57f,{.71f,.57f,.49f},6.3f,.74f);
        moon(20.3f,3.37f,.015f,-.29f,.15f,.29f,{.75f,.60f,.51f},2.8f,.81f);
    }else if(world==0){
        for(int i=0;i<20;i++){
            float phase=i*2.39996f;
            moon(17.f+1.53f*(i%5),phase+.12f,.013f+.004f*(i%4),
                 .39f*sinf(i*1.32f),-.25f*cosf(i*.81f),i%4==0?.39f:.13f,
                 {.81f,.69f,.58f},4.2f*i,.61f+.18f*sinf(phase));
        }
    }else if(world==6 || world==7){
        float tilt=world==6?1.71f:-.5f;
        float pitch=world==6?.30f:.40f;
        moon(17.9f,.21f,.022f,tilt,pitch,.47f,{.79f,.85f,.94f},3.45f);
        moon(18.5f,3.26f,.018f,tilt,pitch,.54f,{.67f,.81f,.88f},1.13f);
        moon(27.7f,1.52f,.008f,tilt,pitch,.42f,{.61f,.70f,.81f},5.13f);
        moon(29.1f,4.62f,.007f,tilt,pitch,.36f,{.74f,.79f,.91f},6.83f);
    }
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);

    // Only shade a narrow annulus beyond the spherical horizon.
    constexpr V sky[]={{.27f,.18f,.10f},{1.f,.54f,.15f},{},{.99f,.37f,.16f},
                       {.63f,.55f,.43f},{},{.27f,.88f,.96f},{.20f,.43f,1.f}};
    V axis=unit(eye-p);
    float d=(eye-p).len();
    if(d>15.05f){
        float tangent=15.f*sqrtf(1-225.f/(d*d));
        V x=unit(cross(u,axis))*tangent;
        draw(0,p+axis*(225.f/d),x,cross(axis,x),sky[world]);
    }
    // Parallel light has no parallax. Keep the luminous disc aligned with
    // the actual key direction even on the dark side of the planet.
    V sx=unit(cross(key,u))*(world==0?21.f:world<=3?15.f:9.f);
    draw(2,eye+key*65.f,sx,cross(sx,key),{1.f,.71f,.37f});

    if(world>=6){
        float tilt=world==6?1.71f:-.5f;
        V x=r*cosf(tilt)+u*sinf(tilt);
        V z=unit(f+cross(x,f)*(world==6?.30f:.40f));
        draw(1,p,x*15,z*15,world==6?V{.63f,.94f,1}:V{.60f,.72f,1},world==6?1.f:.66f);
    }
    if(world==1){
        // The active vents follow the planet's slow spin into the night side.
        for(int i=0;i<15;++i){
            float angle=.66f+2.0944f*(i/5)+.16f*sinf(2.3f*i)-.28f*s.planets[1].spin;
            V n=unit(r*sinf(angle)-f*cosf(angle)+u*(.39f-.17f*(i%5)));
            if(dot(s.trip.head-p,n)<15.f)continue;
            V x=unit(cross(u,n))*(i%5==2?1.12f:.59f);
            draw(3,p+n*15.03f,x,cross(n,x)*.73f,{1.f,.255f,.038f},3.7f*i);
        }
    }
    draw(6,p,r,f,world<4?V{1.f,.72f,.43f}:V{.80f,.90f,1.f},float(world)*7.14f);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}
