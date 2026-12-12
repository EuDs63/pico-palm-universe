#pragma once
#include "scene.h"

// Only the destination moves in LOCAL. OpenXR poses, tracked hands, the saved
// system and the return aperture always stay in their physical coordinate space.
// Local route coordinates are (right, up, forward) in metres.
struct FlightRig {
    V eye{}, bearing{0,0,-1}, neutralFacing{0,0,-1};
    V center{};
    float distance=0, start=0, yaw=0, lift=0;
    bool polar=false, rings=false, armed=false;

    void enter(Journey& j,V head,V forward){
        eye=head;
        bearing=forward;
        polar=j.world==2 || j.world==8;
        rings=j.world==5;
        center=polar ? V{0,-19.5f,8.5f} : rings ? V{-3.8f,7,29} : V{0,-3,23};
        start=distance=std::hypot(center.x,center.z);
        lift=yaw=0;
        armed=false;
        stop(j);
        j.head=j.origin=head;
        j.forward=forward;
        j.orbit=0;
    }
    static float ramp(float x){
        float t=std::clamp(x,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    static float axis(float offset){
        // A 17 mm dead zone filters tremor. Full travel takes roughly 12 cm.
        float mag=std::clamp((std::abs(offset)-.017f)/.102f,0.f,1.f);
        return std::copysign(mag*(.42f+.58f*mag),offset);
    }
    void stop(Journey& j){
        j.throttle={};
        j.pilot=-1;
        j.speed=0;
    }
    void begin(Journey& j,int side,V pinch,V facing){
        j.pilot=side;
        j.stick=j.grip=pinch;
        neutralFacing=facing;
        j.throttle={};
        armed=false;
    }
    void pose(Journey& j) const {
        V up{0,1,0},side=cross(bearing,up);
        V radial=(bearing*center.z+side*center.x)*(1.f/start);
        float y=center.y-lift;
        if(polar){
            // Follow the curvature as the horizon comes closer, maintaining
            // a minimum clearance from the emitting surface even at full dive.
            float r=std::clamp(center.len()+lift-.93f*ramp((start-distance)/7.4f),20.3f,30.f);
            y=-sqrtf(std::max(.01f,r*r-distance*distance));
        }else if(rings){
            // This shallow descent intersects the annulus on a straight push.
            y+=1.85f*ramp((start-distance)/11.f);
        }
        j.orbit=yaw;
        j.forward=bearing*cosf(yaw)+side*sinf(yaw);
        V right=cross(j.forward,up);
        V focus=eye+radial*distance+up*y;
        j.origin=focus-(right*center.x+up*center.y+j.forward*center.z);
    }
    void move(Journey& j,V pinch,float dt){
        // Ignore large discontinuities such as a tracker reacquiring a hand.
        if((pinch-j.grip).len()>.29f){ stop(j);return; }
        j.grip=pinch;
        V drag=pinch-j.stick;
        V request{axis(dot(drag,cross(neutralFacing,{0,1,0}))),axis(drag.y),axis(dot(drag,neutralFacing))};
        request=request*(1.f/std::max(1.f,request.len()));
        float gain=1.f-expf(-dt*(request.len()<j.throttle.len()?17.f:6.8f));
        j.throttle=j.throttle+(request-j.throttle)*gain;
        if(j.throttle.len()<.0001f && request.len()==0)j.throttle={};
        // Horizon stays level. Angular rate is also limited by tangential speed,
        // so distant scenery and nearby ice stay easy to follow at wide ranges.
        float rate=std::min(.35f,(polar?3.2f:5.1f)/distance);
        float cruise=polar?2.15f:rings?3.05f:2.75f;
        float climb=polar?1.65f:2.25f;
        float oldDistance=distance,oldLift=lift;
        distance=std::clamp(distance-dt*cruise*j.throttle.z,polar?1.1f:rings?17.7f:16.65f,
                            polar?16.f:rings?42.f:36.f);
        float floor=polar?20.3f-center.len()+.93f*ramp((start-distance)/7.4f):-12.f;
        lift=std::clamp(lift+dt*climb*j.throttle.y,floor,polar?8.f:12.f);
        yaw=std::remainder(yaw+dt*rate*j.throttle.x,6.283185307f);
        pose(j);
        float t=std::max(.0001f,dt);
        j.speed=std::min(1.f,V{j.throttle.x,(lift-oldLift)/(climb*t),
                              (distance-oldDistance)/(cruise*t)}.len());
    }
};
