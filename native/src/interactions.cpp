#include "scene.h"
#include "flight.h"
#include <android/log.h>

// The XR thread owns both the gesture state and the world anchor.
extern void onPlaced(V center, float scale);

namespace {
constexpr float orbit[] = {.188f,.265f,.353f,.444f,.602f,.757f,.891f,1.03f};
constexpr float size[]  = {.016f,.025f,.030f,.022f,.080f,.060f,.041f,.040f};
constexpr float rate[]  = {.321f,.217f,.160f,.116f,.054f,.037f,.025f,.018f};
constexpr float spin[]  = {.15f,-.09f,.31f,.29f,.58f,.49f,-.28f,.33f};
constexpr float minScale=.16f, maxScale=2.5f, normalScale=.335f;

float gain(float ratePerSec, float dt) { return 1.f-expf(-ratePerSec*dt); }
float smooth(float k) { k=std::clamp(k,0.f,1.f); return k*k*(3.f-2.f*k); }
void cue(const char* event, int note) {
    __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","%s note=%d",event,note);
    sound(note);
}

struct Gesture {
    bool active=false, pinched=false, down=false;
    V palm{}, pinch{}, tip{}, velocity{};
    float raised=0;
    int touching=-1;

    void sample(const Hand& h, float dt) {
        if (!h.active) { *this=Gesture{}; return; }
        // XR_EXT_hand_tracking has a separate palm joint at index zero.
        const V* j=h.joints;
        V v=active ? (j[10]-tip)*(1.f/std::max(.007f,dt)) : V{};
        velocity=velocity+(v-velocity)*gain(22,dt);
        tip=j[10];
        palm=j[0];
        pinch=(j[5]+tip)*.5f;
        bool closed=(j[5]-tip).len() < (pinched ? .041f : .026f);
        down=closed && !pinched;
        pinched=closed;
        active=true;
        bool extended=(j[1]-tip).len()>.106f || (j[1]-j[15]).len()>.12f;
        bool palmUp=h.palmUp.y>.24f || h.palmUp.len()<.1f;
        raised=extended && palmUp && !closed ? raised+dt : 0.f;
    }
};

enum class Phase { Seed, Palm, System };
struct State {
    Scene* scene=nullptr;
    Phase phase=Phase::Seed;
    Gesture hand[2];
    V target{}, startCenter{}, startMid{}, held{};
    float scale=normalScale, startScale=0, startDistance=0;
    float age=0, unseen=0, apart=0, lost=0, blockSun=0, blockTouch=0;
    float sunDelay=0, heat=.06f, flash=0, recall=0;
    int owner=0, grabbed=-1, pendingSun=-1;
    bool resizing=false, waitTogether=false, autoShow=false, requireRelease=false;
    FlightRig flight;
    bool stretching=false, travelling=false;
    float gripTime=0, stretchWidth=0, travelTime=0, absent=0;
    V beforeTravel{};
    float angle[8]={-.65f,2.33f,1.12f,3.5f,.57f,2.62f,4.95f,-.22f};
    float impulse[8]={}, lit[8]={};
    V returnOffset[8]{};

    bool both() const { return hand[0].active && hand[1].active; }
    void ignite(int side) {
        waitTogether=phase==Phase::System && both() && !autoShow;
        phase=Phase::Palm;
        autoShow=false;
        pendingSun=grabbed=-1;
        owner=side;
        age=apart=recall=0;
        scale=.31f;
        flash=1;
        cue("ignition",8);
    }
    void expand(V head,V facing,bool automatic) {
        autoShow=automatic;
        phase=Phase::System;
        age=0;
        scale=normalScale;
        blockSun=1.f;
        target=both() && !automatic ?
            (hand[0].palm+hand[1].palm)*.5f+facing*.095f+V{0,.105f,0} :
            head+facing*.56f-V{0,.17f,0};
        flash=1;
        cue(automatic ? "auto-show" : "expanded",9);
    }

    void release(Scene& s) {
        int i=grabbed;
        if (i<0) return;
        const Planet& p=s.planets[i];
        returnOffset[i]=p.pos-s.center-V{cosf(angle[i]),0,sinf(angle[i])}*p.orbit;
        lit[i]=1;
        impulse[i]=.55f;
        grabbed=-1;
        s.trip=Journey{};
        gripTime=0;
        blockTouch=.38f;
        cue("return",11);
    }

    void startPull(Scene& s,int world){
        stretching=true;
        s.trip.world=world;
        s.trip.gate=(hand[0].pinch+hand[1].pinch)*.5f;
        stretchWidth=std::clamp((hand[0].pinch-hand[1].pinch).len(),.07f,.36f);
        pendingSun=-1;
        lost=0;
        cue("portal-ready",10);
    }

    void steer(Journey& j,float dt,V facing,bool closing){
        int side=hand[0].pinched ? 0 : 1;
        bool solo=hand[0].pinched!=hand[1].pinched;
        if(j.pilot>=0 && (closing || !solo || side!=j.pilot)){
            __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","flight stop world=%d",j.world);
            flight.stop(j);
            flight.armed=false;
        }
        // Require an open hand after the entry pinch or any loss of tracking.
        if(!hand[0].pinched && !hand[1].pinched && (hand[0].active||hand[1].active))
            flight.armed=true;
        if(closing || !solo)return;
        if(j.pilot<0 && flight.armed && hand[side].down){
            flight.begin(j,side,hand[side].pinch,facing);
            cue("flight grip",10);
        }
        if(j.pilot>=0){
            float oldSpeed=j.speed;
            flight.move(j,hand[side].pinch,dt);
            if(oldSpeed<=.12f && j.speed>.12f)
                __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","flight moving world=%d",j.world);
            j.motion=std::max(j.motion,j.speed*.76f);
        }
    }

    // Gestures in a destination never edit the system's original position.
    bool journey(Scene& s,float dt,V head,V facing) {
        auto& trip=s.trip;
        bool pair=both() && hand[0].pinched && hand[1].pinched;
        if(travelling){
            trip.head=head;
            trip.elapsed+=dt;
            trip.motion=std::clamp((hand[0].velocity.len()+hand[1].velocity.len())*.62f,0.f,1.f);
            travelTime=std::clamp(travelTime+dt*(trip.returning?-.82f:.7f),0.f,1.f);
            trip.blend=smooth(travelTime);
            if(trip.returning && travelTime==0){
                int world=trip.world;
                travelling=false;
                trip=Journey{};
                if(grabbed>=0) release(s);
                else { target=beforeTravel; cue("return",11); }
                requireRelease=true;
                age=apart=recall=0;
                blockSun=1;
                autoShow=false;
                __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","journey home world=%d",world);
            }else if(!trip.returning){
                absent=hand[0].active||hand[1].active ? 0.f : absent+dt;
                if(travelTime>=1){
                    bool close=both() && !hand[0].pinched && !hand[1].pinched &&
                                         ((hand[0].palm-hand[1].palm).len()<.195f ||
                                          (hand[0].tip-hand[1].tip).len()<.12f);
                    steer(trip,dt,facing,close);
                    trip.close=std::clamp(trip.close+(close?2.4f:-3.3f)*dt,0.f,1.f);
                    if(trip.close>=1 || absent>24){
                        flight.stop(trip);
                        trip.returning=true;
                        trip.gate=both()?(hand[0].palm+hand[1].palm)*.5f:head+facing*.5f-V{0,.15f,0};
                        if((trip.gate-head).len()<.25f)trip.gate=head+facing*.42f;
                        cue("journey-return",10);
                    }
                }
            }
            return true;
        }
        if(!stretching){
            if(grabbed>=0)gripTime+=dt;
            if(!pair||resizing||requireRelease)return false;
            float width=(hand[0].pinch-hand[1].pinch).len();
            if(grabbed>=0 && gripTime>.12f && width<.52f)startPull(s,grabbed);
            else if((phase==Phase::Palm && age>.3f && width<.40f) ||
                    (pendingSun>=0 && sunDelay<.11f && width<.40f))startPull(s,8);
            else return false;
        }
        if(!pair){
            bool released=(hand[0].active&&!hand[0].pinched)||(hand[1].active&&!hand[1].pinched);
            if(!released && (lost+=dt)<.16f)return true;
            stretching=false;
            lost=0;
            trip=Journey{};
            if(grabbed>=0&&hand[owner].pinched)held=hand[owner].pinch;
            else { release(s); requireRelease=true; }
            return true;
        }
        lost=0;
        float gap=(hand[0].pinch-hand[1].pinch).len();
        float distance=std::clamp(.46f-stretchWidth,.15f,.26f);
        float k=std::clamp((gap-stretchWidth)/distance,0.f,1.f);
        trip.pull+=(k-trip.pull)*gain(23.f,dt);
        trip.gate=(hand[0].pinch+hand[1].pinch)*.5f;
        if((trip.gate-head).len()<.26f)trip.gate=head+unit(trip.gate-head+facing*.02f)*.26f;
        if(grabbed>=0)held=trip.gate;
        if(k>.96f && trip.pull>.84f){
            beforeTravel=target;
            flight.enter(trip,head,facing);
            trip.pull=1;
            stretching=false;
            travelling=true;
            travelTime=absent=0;
            cue("journey-enter",9);
            __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","journey world=%d",trip.world);
        }
        return true;
    }

    bool manipulate(Scene& s,float dt) {
        if (both() && hand[0].pinched && hand[1].pinched && age>.45f) {
            V mid=(hand[0].pinch+hand[1].pinch)*.5f;
            float distance=(hand[0].pinch-hand[1].pinch).len();
            if (!resizing) {
                release(s);
                startScale=s.scale;
                startCenter=s.center;
                startMid=mid;
                startDistance=std::max(.075f,distance);
                resizing=true;
                pendingSun=-1;
                cue("move-scale",10);
            }
            lost=0;
            scale=std::clamp(startScale*std::max(.075f,distance)/startDistance,minScale,maxScale);
            target=startCenter+(mid-startMid);
            return true;
        }
        if (resizing) {
            // Occlusion isn't a release. A short dropout should not move the anchor.
            bool released=false;
            for (auto& h:hand) released|=h.active && !h.pinched;
            if (!released && (lost+=dt)<.20f) return true;
            resizing=false;
            lost=0;
            blockSun=.65f;
            blockTouch=.32f;
            target=s.center;
            scale=s.scale;
            cue(released ? "placed" : "tracking lost",11);
            if (released) onPlaced(s.center,s.scale);
            return true;
        }
        if (grabbed>=0) {
            const auto& h=hand[owner];
            if (h.pinched) { held=h.pinch; lost=0; }
            else if (h.active || (lost+=dt)>.14f) { release(s); lost=0; }
            return true;
        }
        // Leave room for the second hand to join a pinch near the sun.
        if (pendingSun>=0) {
            if (!hand[pendingSun].active) pendingSun=-1;
            else if ((sunDelay-=dt)<=0 || !hand[pendingSun].pinched) ignite(pendingSun);
            return true;
        }
        return false;
    }

    void interact(Scene& s,float dt) {
        // Restoring an anchor is an explicit reset. A pinch held across it
        // must not move the newly restored model or persist another placement.
        if (requireRelease) {
            if (hand[0].pinched || hand[1].pinched) return;
            requireRelease=false;
        }
        if (manipulate(s,dt) || age<.72f) { recall=0; return; }
        // Two cupped hands call a distant (or hidden) anchor back without
        // overwriting it. Only releasing a two-hand placement saves the change.
        bool cupped=both() && hand[0].raised>0 && hand[1].raised>0 &&
            (hand[0].palm-hand[1].palm).len()<.18f &&
            s.hands[0].palmUp.y>.55f && s.hands[1].palmUp.y>.55f;
        recall=cupped ? recall+dt : 0.f;
        if (recall>1.15f) {
            ignite(0);
            return;
        }
        for (int side=0;side<2;side++) {
            auto& h=hand[side];
            if (!h.active) continue;
            V point=h.pinched ? h.pinch : h.tip;
            int i=0;
            float nearest=1e6f;
            for (int k=0;k<8;k++) {
                const Planet& p=s.planets[k];
                float d=(point-p.pos).len()-p.radius;
                if (d<nearest) { nearest=d; i=k; }
            }
            float solar=(point-s.center).len()-s.sun;
            if (h.down && blockSun<=0 && solar<.029f && solar<nearest) {
                pendingSun=side;
                sunDelay=.23f;
                break;
            }
            if (nearest>.03f || h.touching!=i) h.touching=-1;
            if (nearest>.05f) continue;
            lit[i]=std::max(lit[i],.60f);
            if (h.down) {
                owner=side;
                grabbed=i;
                gripTime=0;
                held=h.pinch;
                lost=0;
                lit[i]=1;
                cue("grab",i);
                break;
            }
            if (!h.pinched && nearest<.018f && blockTouch<=0 && h.touching!=i) {
                autoShow=false;
                V radial=unit(s.planets[i].pos-s.center);
                float speed=h.velocity.z*radial.x-h.velocity.x*radial.z;
                impulse[i]=std::clamp(fabsf(speed)<.08f ? .38f : speed*4.5f,-3.f,3.f);
                h.touching=i;
                blockTouch=.22f;
                lit[i]=1;
                cue("touch",i);
            }
        }
    }

    void animate(Scene& s,float dt,bool snap=false) {
        float follow=gain(phase==Phase::Palm || resizing ? 17.f : 10.f,dt);
        s.center=snap ? target : s.center+(target-s.center)*follow;
        s.scale=snap ? scale : s.scale+(scale-s.scale)*follow;
        s.open+=((phase==Phase::System ? 1.f : 0.f)-s.open)*gain(3.8f,dt);
        heat+=((phase==Phase::Seed ? .06f : 1.f)-heat)*gain(5.f,dt);
        flash*=expf(-1.8f*dt);
        s.sun=s.scale*(.036f+.064f*heat)*(1.f+.15f*flash+.012f*sinf(s.time*2.8f));
        for (int i=0;i<8;i++) {
            Planet& p=s.planets[i];
            if (i!=grabbed) angle[i]+=dt*(rate[i]+impulse[i]);
            impulse[i]*=expf(-1.95f*dt);
            lit[i]=std::max(0.f,lit[i]-.72f*dt);
            p.highlight=i==grabbed ? 1.f : lit[i];
            p.spin+=dt*spin[i];
            float ease=smooth((s.open-.04f-.041f*i)/(.61f+.009f*i));
            p.orbit=orbit[i]*s.scale*s.open;
            float radius=size[i]*s.scale*ease*(1.f+.2f*lit[i]);
            if (i==grabbed) {
                p.pos=p.pos+(held-p.pos)*gain(28.f,dt);
                radius=std::max(std::clamp(radius,.058f,.14f),.058f+.117f*s.trip.pull);
            } else {
                returnOffset[i]=returnOffset[i]*expf(-10.f*dt);
                p.pos=s.center+V{cosf(angle[i]),0,sinf(angle[i])}*p.orbit+returnOffset[i];
            }
            p.radius+= (radius-p.radius)*(snap || ease==0.f ? 1.f : gain(14.f,dt));
        }
    }
};
State state;
void resetState(Scene& s) {
    State fresh;
    fresh.scene=&s;
    state=fresh;
}
}

void restoreSystem(Scene& s,V center,float scale) {
    if(state.scene==&s && (state.travelling||state.stretching))return;
    resetState(s);
    s.trip=Journey{};
    state.phase=Phase::System;
    state.target=center;
    state.scale=std::clamp(scale,minScale,maxScale);
    state.heat=s.open=1;
    state.requireRelease=true;
    state.blockSun=1;
    state.animate(s,0,true);
    __android_log_print(ANDROID_LOG_INFO,"PalmUniverse","restored");
}

void step(Scene& s,float dt,V head,V forward) {
    dt=std::clamp(dt,0.f,.08f);
    V facing=unit({forward.x,0,forward.z});
    if (facing.len()<.5f) facing={0,0,-1};
    State& a=state;
    if (a.scene!=&s || (s.time==0 && s.sun==0)) {
        resetState(s);
        a.target=s.center=head+facing*.53f-V{0,.15f,0};
    }
    s.time+=dt;
    a.age+=dt;
    a.blockSun-=dt;
    a.blockTouch-=dt;
    for (int i=0;i<2;i++) a.hand[i].sample(s.hands[i],dt);
    const auto& left=a.hand[0];
    const auto& right=a.hand[1];
    bool any=left.active || right.active;
    a.unseen=any ? 0.f : a.unseen+dt;
    if(a.journey(s,dt,head,facing)){
        if(a.travelling && s.trip.blend<1 && a.grabbed>=0) a.held=s.trip.gate;
        a.animate(s,dt);
        return;
    }
    if(a.phase==Phase::Palm && a.requireRelease){
        if(left.pinched||right.pinched){a.animate(s,dt);return;}
        a.requireRelease=false;
    }
    if (a.autoShow && (left.pinched || right.pinched)) a.autoShow=false;
    if (a.phase==Phase::Seed || a.autoShow) {
        float duration=a.autoShow ? .45f : .17f;
        if (std::max(left.raised,right.raised)>duration) a.ignite(left.raised>=right.raised ? 0 : 1);
        else if (a.phase==Phase::Seed && (left.down || right.down)) a.ignite(left.down ? 0 : 1);
        else if (a.phase==Phase::Seed && (a.unseen>4.f || a.age>7.f)) a.expand(head,facing,true);
    }
    if (a.phase==Phase::Palm) {
        if (any && !a.hand[a.owner].active) a.owner=1-a.owner;
        const auto& h=a.hand[a.owner];
        if (h.active) {
            a.target=h.palm+V{0,.094f,0};
            V offset=a.target-head;
            if (offset.len()<.23f) a.target=head+(offset.len()<.001f ? facing : unit(offset))*.23f;
        }
        float gap=a.both() ? (left.palm-right.palm).len() : 0.f;
        if (gap<.24f) a.waitTogether=false;
        a.apart=gap>.29f && !a.waitTogether ? a.apart+dt : 0;
        if ((a.age>.55f && a.apart>.30f) || (a.age>.55f && h.down) || a.unseen>4.f)
            a.expand(head,facing,false);
    } else if (a.phase==Phase::System) {
        a.interact(s,dt);
    }
    a.animate(s,dt);
}
