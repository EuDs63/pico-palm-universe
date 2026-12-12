"""Run native/src graphics, hands and interactions on an offscreen Windows ANGLE surface.
Usage: python native/tests/preview.py [elapsed seconds] [camera azimuth in degrees].
Requires the Windows C++ SDK and VS Code's ANGLE DLLs (override with ANGLE_DIR).
Only Android logging, asset streams and headset services are replaced.
"""
import ctypes as c
from pathlib import Path
import os, re, shutil, struct, subprocess, sys, zlib

root=Path(__file__).resolve().parents[2]
src=root/'native/src'
cache=root.parent/'.tools/native'
if not cache.is_dir(): cache=root/'.tools/native'
out=cache/'preview'
out.mkdir(parents=True,exist_ok=True)
os.chdir(out)
def latest(path):
    return sorted(Path(path).iterdir())[-1]
vc=latest('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/MSVC')
sdk=Path('C:/Program Files (x86)/Windows Kits/10')
version=latest(sdk/'Include').name
tools=vc/'bin/Hostx64/x64'
inc=sdk/'Include'/version
lib=sdk/'Lib'/version
os.environ['INCLUDE']=os.pathsep.join(str(p) for p in [vc/'include',inc/'ucrt',inc/'shared',inc/'um'])
os.environ['LIB']=os.pathsep.join(str(p) for p in [vc/'lib/x64',lib/'um/x64',lib/'ucrt/x64'])
os.environ['PATH']=str(tools)+os.pathsep+os.environ['PATH']
ndk=next(cache.glob('android-ndk-*/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include'))
for name in ['GLES3/gl3.h','GLES3/gl3platform.h','KHR/khrplatform.h']:
    Path(name).parent.mkdir(exist_ok=True)
    shutil.copy(ndk/name,name)
Path('android').mkdir(exist_ok=True)
Path('android/log.h').write_text('''#pragma once
#include <cstdio>
#define ANDROID_LOG_INFO 4
#define ANDROID_LOG_ERROR 6
#define __android_log_print(level,tag,...) (std::printf(__VA_ARGS__),std::printf("\\n"))
''')
Path('android/asset_manager.h').write_text('''#pragma once
#include <cstdio>
using AAssetManager=void;
using AAsset=FILE;
constexpr int AASSET_MODE_STREAMING=0;
inline AAsset* AAssetManager_open(void*,const char* name,int){return fopen(name,"rb");}
inline int AAsset_read(AAsset* f,void* p,size_t n){return int(fread(p,1,n,f));}
inline void AAsset_close(AAsset* f){fclose(f);}
''')
Path('frame.cpp').write_text('''#include "scene.h"
#include "flight.h"
void restoreSystem(Scene&,V,float);
void shutdownHands();
void drawRoom(const float*){}
void sound(int){}
void onPlaced(V,float){}
extern "C" __declspec(dllexport) void frame(float dt,float azimuth,float aspect,int mr,int simulateHand,int world,float mix,float advance,float yaw,float climb) {
    Scene scene{};
    scene.mr=bool(mr);
    restoreSystem(scene,{},.335f);
    for(int i=0;i<int(dt*90);++i) step(scene,1.f/90.f,{0,.4f,.8f},{0,0,-1});
    float a=azimuth*.0174532925f;
    V eye{.82f*sinf(a),.455f,.82f*cosf(a)};
    V z=unit(eye-V{0,-.03f,0}), x=unit(cross({0,1,0},z)), y=cross(z,x);
    if(simulateHand){
        // The index finger crosses the optical axis, in front of the Sun.
        Hand& h=scene.hands[0];
        h.active=true;
        V p=eye-z*.54f;
        h.joints[0]=p-y*.066f+x*.017f;
        h.joints[1]=h.joints[0]-y*.033f;
        for(int j=2;j<=5;j++)
            h.joints[j]=h.joints[1]-x*(.015f*(j-1))+y*(.012f*(j-1));
        for(int i=0;i<4;i++)for(int j=0;j<5;j++)
            h.joints[6+i*5+j]=p+x*(.019f*i)+y*(.025f*(j-3));
    }
    if(world>=0){
        scene.trip.world=world;
        scene.trip.origin=eye;
        scene.trip.forward={0,0,-1};
        FlightRig rig;
        rig.enter(scene.trip,eye,{0,0,-1});
        rig.distance-=advance;
        rig.lift=climb;
        rig.yaw=yaw*.0174532925f;
        rig.pose(scene.trip);
        scene.trip.elapsed=dt;
        scene.trip.blend=mix;
        scene.trip.gate=eye+V{0,-.04f,-.50f};
        float pitch=(world==2||world==8)?.1047f:0.f;
        z=V{sinf(a)*cosf(pitch),sinf(pitch),cosf(a)*cosf(pitch)};
        x=unit(cross({0,1,0},z));y=cross(z,x);
    }
    float f=world==5?.89f:(world>=0?1.24f:3.52f),nearClip=.032f,farClip=100;
    float b=(nearClip+farClip)/(nearClip-farClip),d=2*nearClip*farClip/(nearClip-farClip);
    x=x*(f/aspect);y=y*f;
    float vp[]={x.x,y.x,b*z.x,-z.x,x.y,y.y,b*z.y,-z.y,x.z,y.z,b*z.z,-z.z,
        -dot(x,eye),-dot(y,eye),d-b*dot(z,eye),dot(z,eye)};
    initGraphics(nullptr);
    render(scene,vp,eye);
    shutdownHands();shutdownGraphics();
}
''')
files=[src/n for n in ('graphics.cpp','hands.cpp','interactions.cpp','saturn.cpp','horizons.cpp','satellites.cpp') if (src/n).exists()]
functions=sorted(set(re.findall(r'\bgl[A-Z]\w+(?=\()', '\n'.join(p.read_text() for p in files))))
Path('gl.def').write_text('LIBRARY libGLESv2.dll\nEXPORTS\n'+'\n'.join(functions)+'\n')
subprocess.run([tools/'lib.exe','/nologo','/def:gl.def','/machine:x64','/out:gles.lib'],check=True)
subprocess.run([tools/'cl.exe','/nologo','/EHsc','/utf-8','/std:c++17','/D_CRT_SECURE_NO_WARNINGS',
                '/O2','/I.','/I'+str(src),'/LD','frame.cpp',*files,'gles.lib'],check=True)
angle=os.environ.get('ANGLE_DIR') or str(next(Path('D:/Microsoft VS Code').glob('*/libEGL.dll')).parent)
dll_dir=os.add_dll_directory(angle)
gl=c.WinDLL(str(Path(angle)/'libGLESv2.dll'))
egl=c.WinDLL(str(Path(angle)/'libEGL.dll'))
app=c.CDLL(str(out/'frame.dll'))
width,height=1800,1125
I,P=c.c_int,c.c_void_p
def attributes(*items):
    return (I*(len(items)+1))(*items,0x3038)
for name in ['eglGetDisplay','eglCreatePbufferSurface','eglCreateContext']:
    getattr(egl,name).restype=P
display=P(egl.eglGetDisplay(None))
assert display and egl.eglInitialize(display,None,None),hex(egl.eglGetError())
cfg=P()
num=I()
params=attributes(0x3033,1,0x3040,64,0x3021,8,0x3022,8,0x3023,8,0x3024,8,0x3025,24)
assert egl.eglChooseConfig(display,params,c.byref(cfg),1,c.byref(num)) and num.value,hex(egl.eglGetError())
surface=P(egl.eglCreatePbufferSurface(display,cfg,attributes(0x3057,width,0x3056,height)))
ctx=P(egl.eglCreateContext(display,cfg,None,attributes(0x3098,3)))
assert surface and ctx and egl.eglMakeCurrent(display,surface,surface,ctx),hex(egl.eglGetError())
gl.glGetString.restype=c.c_char_p
print(gl.glGetString(0x1F02),gl.glGetString(0x1F01))
gl.glViewport(0,0,width,height)
app.frame.argtypes=[c.c_float,c.c_float,c.c_float,c.c_int,c.c_int,c.c_int,c.c_float,c.c_float,c.c_float,c.c_float]
app.frame.restype=None
os.chdir(root/'native/assets')
elapsed=float(sys.argv[1]) if len(sys.argv)>1 else 1.3
azimuth=float(sys.argv[2]) if len(sys.argv)>2 else 0
def frame(mr,hand=0,world=-1,mix=0,route=(0,0,0)):
    app.frame(elapsed,azimuth,width/height,mr,hand,world,mix,*route)
    pixels=c.create_string_buffer(width*height*4)
    gl.glReadPixels(0,0,width,height,0x1908,0x1401,pixels)
    err=gl.glGetError()
    assert not err,hex(err)
    data=pixels.raw
    alpha=data[3::4]
    if world>=0:
        if mix==1: assert min(alpha)==255
        else: assert min(alpha)<10 and max(alpha)==255
        assert max(data[0::4])>90 and len(set(data[0::4]))>60
        return data
    assert max(alpha)==255 and min(alpha)==(0 if mr else 255)
    assert data[::4].count(255)>500
    if mr:
        for i in range(0,len(data),4):
            r,g,b,a=data[i:i+4]
            assert max(r,g,b)<=a+1,(r,g,b,a)
    return data
def chunk(name,data):
    return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
def save(data,name):
    rows=b''.join(b'\0'+data[y*width*4:(y+1)*width*4] for y in reversed(range(height)))
    image=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,6,0,0,0))
    image+=chunk(b'IDAT',zlib.compress(rows,6))+chunk(b'IEND',b'')
    (root/'native'/name).write_bytes(image)
    print('Saved',name)
if len(sys.argv)>3 and sys.argv[3]=='--fly':
    (root/'native/build').mkdir(parents=True,exist_ok=True)
    for name,world,advance,yaw,lift in [
            ('saturn-descent',5,6.5,0,0),('saturn-crossing',5,8.55,0,0),
            ('saturn-below',5,11.3,0,-1.2),('saturn-night',5,5,130,0),
            ('earth-low',2,5,0,0),('earth-high',2,0,50,3),
            ('jupiter-near',4,5.6,0,0),('jupiter-orbit',4,2,85,1)]:
        save(frame(1,0,world,1,(advance,yaw,lift)),'build/'+name+'.png')
    sys.exit(0)
if len(sys.argv)>3:
    for world in map(int,sys.argv[3:]):
        save(frame(1,0,world,1),['mercury','venus','earth','mars','jupiter','saturn','uranus','neptune','sun'][world]+'.png')
    save(frame(1,0,5,.32),'portal.png')
    sys.exit(0)
center=(width*(height//2)+width//2)*4
assert frame(1)[center+3]==255
assert frame(1,1)[center+3]==0
assert frame(0,1)[center]<80
save(frame(0),'preview.png')
print('MR and VR frames passed, saved native/preview.png')
