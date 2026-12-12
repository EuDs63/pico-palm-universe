#pragma once
#include <cmath>
#include <algorithm>
#include <android/asset_manager.h>
struct V {
 float x=0,y=0,z=0;
 V operator+(V v) const {return {x+v.x,y+v.y,z+v.z};}
 V operator-(V v) const {return {x-v.x,y-v.y,z-v.z};}
 V operator*(float s) const {return {x*s,y*s,z*s};}
 float len() const {return sqrtf(x*x+y*y+z*z);}
};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){return a*(1.f/std::max(.000001f,a.len()));}
struct Hand {
 bool active=false;
 V joints[26]{}; // XR_EXT_hand_tracking joint indices
 float radii[26]{};
 V palmUp{}; // palmar side normal
};
struct Planet { V pos; float radius=0, spin=0, highlight=0, orbit=0; };
struct Journey {
 int world=-1; // 0..7 planets; 8 Sun
 V origin{},forward{0,0,-1}; // current destination frame; right=cross(forward,{0,1,0})
 V head{}; // real midpoint between eyes, in OpenXR LOCAL metres
 V throttle{}; // joystick, x right, y up, z toward the destination
 V stick{},grip{}; // neutral point and tracked pinch
 int pilot=-1;
 float speed=0; // normalized
 float orbit=0; // horizontal travel angle, radians
 float blend=0; // 0..1, smooth transition, mixed by compositor
 float elapsed=0; // seconds since entering
 float pull=0; // 0..1 pre-entry stretch
 float close=0; // 0..1 return gesture
 float motion=0; // hand movement for the instrument
 V gate{}; // pinch midpoint
 bool returning=false;
};
struct Scene {
 V center;
 float scale=.335f;  // metre multiplier for system
 float sun=0; // radius, metres
 float open=0; // 0..1
 Planet planets[8];
 float time=0;
 bool mr=false; // true for pass-through, background clear transparent
 Hand hands[2]; // 0 left
 Journey trip{};
};
void initGraphics(AAssetManager*);
void render(const Scene&,const float* viewProj,V eye); // 16 floats column major GL, framebuffer viewport pre-bound, renderer clears
void shutdownGraphics();
void step(Scene&,float dt,V head,V forward);
void sound(int note); // 0..7 planets, 8 ignition, 9 expansion, 10 pinch, 11 release
