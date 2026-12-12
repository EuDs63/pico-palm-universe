#include "scene.h"
#include "flight.h"
#include <cstdio>

void restoreSystem(Scene&,V,float);

namespace {
struct Events {
    int notes[12]{}, placements=0;
    V center{};
    float scale=0;
} events;
int errors=0;
void check(bool ok,const char* label) {
    if (!ok) {
        std::fprintf(stderr,"FAIL %s\n",label);
        ++errors;
    }
}
bool near(V a,V b,float eps=.002f) { return (a-b).len()<eps; }

// Synthetic OpenXR palm, wrist, thumb tip and index tip positions in metres.
// Move the measured fingertip to a known world position, with no randomness.
struct Sim {
    Scene s{};
    int hz;
    explicit Sim(int rate):hz(rate) { events={}; }
    void hand(int i,V point,bool pinch=false,float up=1.f) {
        Hand& h=s.hands[i];
        h.active=true;
        h.joints[0]=point+V{0,0,.085f};
        h.joints[1]=point+V{0,0,.137f};
        h.joints[5]=pinch ? point : point+V{.055f,0,0};
        h.joints[10]=point;
        h.joints[15]=point;
        h.palmUp={0,up,0};
    }
    void pair(V mid,float width,bool pinch) {
        hand(0,mid-V{width*.5f,0,0},pinch);
        hand(1,mid+V{width*.5f,0,0},pinch);
    }
    void frame() { step(s,1.f/hz,{0,0,0},{0,0,-1}); }
    void run(float seconds) {
        int frames=int(std::round(seconds*hz));
        for(int i=0;i<frames;i++) frame();
    }
    void checkOrbits() const {
        check(s.open>.99f,"fully expanded");
        float previous=0;
        for (const Planet& p:s.planets) {
            check(p.orbit>previous && p.radius>0,"eight distinct visible orbits");
            check(std::abs((p.pos-s.center).len()-p.orbit)<.002f,"planet on orbit");
            check(std::abs(p.pos.y-s.center.y)<.002f,"horizontal orbit");
            previous=p.orbit;
        }
    }
};

void palmAndSun(int hz) {
    Sim sim(hz);
    V mid{0,-.3f,-.55f};
    sim.hand(0,mid,false,-1);
    sim.run(.5f);
    check(events.notes[8]==0,"palm down does not ignite");
    sim.hand(0,mid);
    sim.run(.75f);
    check(events.notes[8]==1 && sim.s.sun>.027f,"one raised palm ignites");
    V moved=mid+V{.15f,0,0};
    sim.hand(0,moved);
    sim.run(.4f);
    check(near(sim.s.center,sim.s.hands[0].joints[0]+V{0,.094f,0}),"sun follows palm");
    sim.pair(mid,.2f,false);
    sim.run(.6f);
    check(events.notes[9]==0,"hands together hold the seed");
    sim.pair(mid,.42f,false);
    sim.run(2);
    sim.checkOrbits();
    check(events.notes[9]==1,"hands apart expand once");
    sim.hand(0,sim.s.center,true);
    sim.run(1.5f);
    check(events.notes[8]==2 && sim.s.open<.01f,"sun pinch folds the system");
    sim.hand(0,mid);
    sim.run(.1f);
    sim.hand(0,mid,true);
    sim.run(2);
    check(events.notes[9]==2,"single pinch expands the system again");
    sim.checkOrbits();
}

void planetNotes(int hz) {
    Sim sim(hz);
    restoreSystem(sim.s,{0,-.25f,-.55f},.6f);
    sim.run(1.2f);
    for (int i=0;i<8;i++) {
        sim.hand(0,sim.s.planets[i].pos);
        sim.frame();
        check(events.notes[i]==1 && sim.s.planets[i].highlight>.9f,"planet note and highlight");
        sim.s.hands[0].active=false;
        sim.run(.4f);
    }
    auto& earth=sim.s.planets[2];
    sim.hand(0,earth.pos+V{0,.038f,0},true);
    sim.run(.4f);
    V close{-.11f,-.05f,-.27f};
    sim.hand(0,close,true);
    sim.run(.35f);
    check(near(earth.pos,close) && earth.radius>.055f,"nearby pinch lifts and magnifies");
    sim.s.hands[0].active=false;
    sim.run(.07f);
    sim.hand(0,close,true);
    sim.run(.1f);
    check(events.notes[11]==0,"brief tracking loss preserves grip");
    sim.hand(0,close);
    sim.run(1);
    check(events.notes[11]==1 && earth.radius<.024f,"release returns planet");
    sim.checkOrbits();
}

void placement(int hz) {
    Sim sim(hz);
    V center{0,-.24f,-.7f}, offset{.12f,.07f,-.2f};
    restoreSystem(sim.s,center,.35f);
    sim.run(1.2f);
    sim.pair(center,.12f,true);
    sim.run(.3f);
    sim.pair(center+offset,1.f,true);
    sim.run(.7f);
    check(near(sim.s.center,center+offset) && std::abs(sim.s.scale-2.5f)<.001f,
          "two-hand move and room-scale limit");
    sim.pair(center+offset,1.f,false);
    sim.run(.6f);
    check(events.placements==1 && near(events.center,sim.s.center) &&
          events.scale==sim.s.scale,"one placement on release");
    sim.pair(center,.6f,true);
    sim.run(.3f);
    sim.s.hands[0].active=false;
    sim.s.hands[1].active=false;
    sim.run(.5f);
    check(events.placements==1,"tracking loss does not save a placement");
    sim.pair(center,.2f,true);
    sim.run(.25f);
    V restored{.8f,-.3f,-1.1f};
    restoreSystem(sim.s,restored,.8f);
    sim.checkOrbits();
    sim.run(.6f);
    sim.pair(center+offset,.6f,true);
    sim.run(.4f);
    sim.pair(center+offset,.6f,false);
    sim.run(.5f);
    check(events.placements==1 && near(sim.s.center,restored) && sim.s.scale==.8f,
          "external restore cancels ongoing gesture until release");
    sim.pair(center,.14f,false);
    sim.run(.7f);
    check(near(sim.s.center,restored),"short palm gesture preserves anchor");
    sim.run(1.9f);
    check(events.placements==1 && sim.s.open<.02f && events.notes[8]==1,
          "cupped hands recall without writing over placement");
    sim.pair(center,.42f,false);
    sim.run(2);
    sim.checkOrbits();
    restoreSystem(sim.s,center,.01f);
    check(sim.s.scale==.16f && near(sim.s.center,center),"restore clamps minimum scale");
}

void journey(int hz, int world) {
    Sim sim(hz);
    V home{0,-.22f,-.55f}, mid{.02f,-.16f,-.43f};
    restoreSystem(sim.s,home,.52f);
    sim.run(1.25f);
    if(world==8){
        sim.hand(0,home,true);
        sim.run(.43f);
        sim.hand(0,mid);
        sim.run(.6f);
    }else{
        sim.hand(0,sim.s.planets[world].pos,true);
        sim.run(.4f);
    }
    sim.pair(mid,.16f,true);
    sim.run(.2f);
    check(sim.s.trip.world==world && sim.s.trip.blend==0,"second pinch arms the desired world");
    sim.pair(mid,.24f,true);
    sim.run(.2f);
    check(sim.s.trip.pull>.22f && sim.s.trip.blend==0,"preview starts before entering");
    sim.s.hands[1].active=false;
    sim.run(.06f);
    check(sim.s.trip.world==world,"portal tolerates brief hand loss");
    sim.pair(mid,.52f,true);
    sim.run(.55f);
    check(sim.s.trip.blend>.15f && sim.s.trip.blend<.56f,"entering");
    sim.pair(mid,.5f,false);
    sim.run(1.65f);
    check(sim.s.trip.blend==1 && !sim.s.trip.returning,"immersive");
    V previous=sim.s.center;
    restoreSystem(sim.s,{1,2,3},.5f);
    check(sim.s.trip.world==world && near(sim.s.center,previous),"late anchor cannot interrupt flight");
    auto& j=sim.s.trip;
    V homeFlight=j.origin,stick={.18f,-.22f,-.35f};
    sim.s.hands[0].active=false;
    sim.hand(1,stick,true);
    sim.run(.2f);
    sim.hand(1,stick+V{.006f,.005f,-.003f},true);
    sim.run(2.1f);
    check(j.pilot==1 && !j.returning && near(homeFlight,j.origin),"pinch dead zone and long grip");
    sim.hand(1,stick+V{0,0,-.13f},true);
    sim.run(3.95f);
    check((j.origin-homeFlight).len()>5 && !j.returning,"fly forward rather than returning");
    if(world==5){
        V center=j.origin+V{-3.8f,7,-29};
        V axis={-.22f,.89f,.3995f};
        check(dot(axis,center)>0,"straight approach crossed the ring plane");
    }
    sim.hand(1,stick);
    sim.frame();
    V stopped=j.origin;
    check(j.pilot==-1 && j.speed==0,"release stops immediately");
    sim.run(1);
    check(near(j.origin,stopped),"no coasting after release");
    sim.hand(1,stick,true);
    sim.run(.05f);
    sim.hand(1,stick+V{.13f,0,0},true);
    sim.run(2.f);
    check(j.orbit>.24f && (j.origin-stopped).len()>1.f,"sustained right orbit");
    sim.s.hands[1].active=false;
    sim.frame();
    stopped=j.origin;
    check(j.pilot==-1 && j.speed==0,"tracking loss stops flight");
    sim.hand(1,stick+V{.14f,.03f,0},true);
    sim.run(.6f);
    check(near(j.origin,stopped),"tracker recovery requires a new pinch");
    sim.s.hands[1].active=false;
    sim.hand(0,stick);
    sim.run(.1f);
    sim.hand(0,stick,true);
    sim.run(.1f);
    sim.hand(0,stick+V{0,.12f,0},true);
    sim.run(1.35f);
    check(j.pilot==0 && j.origin.y<stopped.y-1,"left hand ascends");
    sim.hand(0,stick);
    sim.run(.1f);
    check(near(sim.s.center,previous) && events.placements==0,"flight cannot drag the anchor");
    sim.pair(mid,.14f,false);
    sim.run(.16f);
    check(!sim.s.trip.returning,"brief closeness does not trigger exit");
    sim.run(.5f);
    check(sim.s.trip.returning,"bring hands together to return");
    sim.run(2.6f);
    check(sim.s.trip.world==-1 && sim.s.trip.blend==0 && events.placements==0,"return preserves anchor");
    if(world!=8) {
        check(near(sim.s.center,home) && sim.s.scale==.52f,"original position and scale");
        sim.checkOrbits();
    }
}

void envelope(int world) {
    Journey j{};
    j.world=world;
    FlightRig rig{};
    const V head{2,1.25f,1.55f},f=unit({1,0,-.5f});
    rig.enter(j,head,f);
    rig.pose(j);
    check(near(head,j.origin) && near(f,j.forward),"no jump from arbitrary entry pose");
    V grip{1.5f,1.f,1.f};
    rig.begin(j,1,grip,f);
    float travelled=0;
    bool safe=true;
    for(int i=0;i<6000;i++){
        float step=float(i)/90.f;
        V delta=f*(.13f*cosf(step*.45f))+V{0,.12f*sinf(step*.78f),0}+cross(f,{0,1,0})*.118f;
        float old=j.orbit;
        rig.move(j,grip+delta,1.f/90);
        travelled+=std::remainder(j.orbit-old,6.2831853f);
        V c=rig.center;
        V pivot=j.origin+cross(j.forward,{0,1,0})*c.x+V{0,c.y,0}+j.forward*c.z;
        float r=rig.polar?19.2f:rig.rings?16.3f:15.f;
        safe&=(pivot-head).len()>r+1.08f && std::abs(j.forward.len()-1)<.0001f &&
              std::abs(j.forward.y)<.00001f && std::isfinite(j.speed);
    }
    check(travelled>6.28f && safe,"full orbit with clearance and level horizon");
}

void cancelled(int hz){
    Sim sim(hz);
    restoreSystem(sim.s,{0,-.3f,-.6f},.45f);
    sim.run(1);
    sim.hand(0,sim.s.planets[5].pos,true);
    sim.run(.24f);
    V p=sim.s.planets[5].pos;
    sim.pair(p,.16f,true);
    sim.run(.12f);
    sim.pair(p,.21f,false);
    sim.run(1);
    check(sim.s.trip.world==-1 && events.placements==0,"aborted pull preserves anchor");
    sim.checkOrbits();
}

void fallback(int hz) {
    Sim sim(hz);
    sim.run(24);
    sim.checkOrbits();
    check(events.notes[9]==1,"no hands auto-show exactly once");
    sim.hand(1,{.18f,-.31f,-.54f});
    sim.run(2);
    check(events.notes[8]==1 && sim.s.open<.01f,"palm works after unattended auto-show");
    sim.s.hands[1].active=false;
    sim.run(6);
    sim.checkOrbits();
}
}

void sound(int note) {
    if (note>=0 && note<12) ++events.notes[note];
    else check(false,"sound cue in range");
}
void onPlaced(V center,float scale) {
    events.center=center;
    events.scale=scale;
    ++events.placements;
}
int main() {
    for(int i=0;i<=8;i++)envelope(i);
    for (int hz:{60,72,90,120}) {
        int before=errors;
        palmAndSun(hz);
        planetNotes(hz);
        placement(hz);
        fallback(hz);
        cancelled(hz);
        for(int i=0;i<=8;i++)journey(hz,i);
        std::printf("Interactions at %d Hz: %s\n",hz,before==errors ? "PASS" : "FAIL");
    }
    return errors ? 1 : 0;
}
