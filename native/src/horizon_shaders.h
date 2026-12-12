#pragma once

namespace horizons {
constexpr const char* common=R"(#version 300 es
precision highp float;
precision highp int;
uniform mat4 vp;
uniform mat3 basis;
uniform vec3 origin,viewer,head;
uniform float t,focal;
uniform sampler2D earth,cloud,field;
uniform bool solar;
const float pi=3.14159265;
const vec3 center=vec3(0.,-19.5,8.5);
const float radius=19.2;
const vec3 sunlight=vec3(.46,-.070,.88515);
float n(vec2 p){return texture(field,p/256.).r;}
float fb(vec2 p){return n(p)*.57+n(p*2.3+.76)*.29+n(p*5.1)*.14;}
vec4 project(vec3 p){return vp*vec4(origin+basis*p,1.);}
float elevation(vec2 p){
    vec2 d=p-center.xz;
    return center.y+sqrt(max(.01,radius*radius-dot(d,d)));
}
)";

constexpr const char* surfaceVS=R"(
out vec3 normal,toEye;
void main(){
    float a=float(gl_VertexID/2)*2.*pi/192.;
    float b=(float(gl_InstanceID)+float(gl_VertexID%2))*1.70/90.;
    normal=vec3(sin(a)*sin(b),cos(b),cos(a)*sin(b));
    vec3 point=center+radius*normal;
    toEye=viewer-point;
    gl_Position=project(point);
}
)";
constexpr const char* earthFS=R"(
in vec3 normal,toEye;
out vec4 color;
void main(){
    vec3 N=normalize(normal),V=normalize(toEye);
    vec3 sun=normalize(sunlight);
    float edge=clamp(dot(N,V),.0,1.);
    float twilight=smoothstep(-.38,.04,dot(N,sun));
    // Local tangent chart, centred over the western Pacific.
    mat2 chart=mat2(.19,.17,-.084,.38);
    vec2 p=vec2(.756,.674)+chart*N.xz;
    p.y=1.-abs(1.-p.y);
    p.x+=.024*sin(t*.0117);
    vec2 grain=p*920.;
    // Intersect this eye ray with the raised cloud deck. The other eye
    // sees a matching physical layer even when the surface is close.
    const float gap=.11;
    float lift=radius*edge;
    float travel=sqrt(lift*lift+gap*(2.*radius+gap))-lift;
    vec2 parallax=chart*((V.xz*travel-N.xz*gap)/(radius+gap));
    vec2 wind=(p+parallax)*920.+vec2(t*.09,0.);
    float warp=fb(wind*.046)-.5;
    float detail=fb(wind*.73+warp*13.);
    float rock=n(grain*.89);
    vec2 st=p+vec2(rock-.5,n(grain*.37)-.5)*.003;
    vec4 e=texture(earth,st);
    float land=smoothstep(.23,.5,e.a);
    vec2 cUv=p+parallax+vec2(warp,detail-.5)*.016+vec2(.07+.00032*t,.03);
    float c=texture(cloud,cUv).r;
    float shade=texture(cloud,cUv-parallax+vec2(.002,.005)).r;
    c=smoothstep(.018,.78,c+.74*(detail-.5)+.31*warp);
    vec3 base=mix(vec3(.007,.04,.104),vec3(.048,.072,.078),land);
    base+=sqrt(e.rgb)*vec3(.21,.29,.41)*(.55+.55*rock);
    base*=1.-shade*.53;
    vec3 clouds=vec3(.51,.64,.88)*(.47+.45*detail+.22*(1.-shade));
    vec3 lit=mix(base,clouds,c);
    lit*=mix(vec3(.22,.33,.56),vec3(1.32,1.07,.86),twilight);
    // Areas of urban light separate into street clusters on the night side.
    float town=smoothstep(.59,.76,e.a)+.20*land;
    float road=n(grain*2.9);
    float bulbs=smoothstep(.57,.91,road+.13*(rock-.5));
    float streets=n(grain*14.);
    bulbs*=mix(.27+1.53*smoothstep(.31,.82,streets),1.,smoothstep(.00003,.00015,length(fwidth(p))));
    float distant=1.-smoothstep(.0002,.0014,length(fwidth(p)));
    float light=town*(.09+1.21*mix(.17,bulbs,distant))*(1.-.86*c)*(1.-.86*twilight);
    lit+=vec3(1.,.60,.24)*light*1.73;
    float ocean=pow(max(0.,dot(reflect(-sun,N),V)),36.);
    lit+=vec3(.98,.55,.23)*ocean*(1.-land)*(1.-c)*.53;
    float rim=exp(-edge*8.);
    vec3 air=mix(vec3(.035,.40,.95),vec3(.98,.44,.18),ocean);
    color=vec4(lit*(1.-rim*.7)+air*rim*.82+vec3(.018,.075,.14)*exp(-edge*2.7),1.);
}
)";
constexpr const char* sunFS=R"(
in vec3 normal,toEye;
out vec4 color;
void main(){
    vec3 N=normalize(normal);
    float edge=clamp(dot(N,normalize(toEye)),0.,1.);
    vec2 v=N.xz*radius;
    vec2 p=v*1.18+vec2(.035*t,.012*t);
    float swell=fb(p*.67);
    vec2 drift=vec2(swell,fb(p*1.54+18.-.046*t));
    vec2 q=p*4.8+drift*6.;
    float flow=fb(q+vec2(t*.065,0.));
    float cell=n(q*3.7+drift*9.+flow*4.);
    float grain=n(q*10.+cell*2.3);
    float vein=1.-smoothstep(.015,.105,abs(flow-.54+.12*(cell-.5)));
    float heat=clamp(swell*.47+flow*.51+cell*.34+grain*.16+.14*vein-.29,.0,1.);
    vec3 c=mix(vec3(.23,.034,.017),vec3(.89,.285,.038),smoothstep(.13,.70,heat));
    c=mix(c,vec3(1.,.77,.30),smoothstep(.57,.92,heat)*.91);
    c+=vec3(.19,.082,.018)*vein;
    float rim=exp(-edge*5.);
    color=vec4(mix(c,vec3(1.,.55,.16),rim*.77),1.);
}
)";

// A narrow annulus about the exact apparent limb as seen by this eye.
constexpr const char* limbVS=R"(
out vec2 st;
void main(){
    float a=(float(gl_VertexID/2)/256.-.5)*2.*pi;
    float h=mix(-.06,.37,float(gl_VertexID%2));
    vec3 D=normalize(center-viewer);
    vec3 X=normalize(vec3(1.,0.,0.)-D*D.x),Y=cross(D,X);
    float dist=max(radius+.01,length(center-viewer));
    float b=asin(radius/dist)+h;
    vec3 ray=D*cos(b)+(X*sin(a)+Y*cos(a))*sin(b);
    st=vec2(a,h);
    gl_Position=project(viewer+ray*sqrt(dist*dist-radius*radius)*.49);
}
)";
constexpr const char* limbFS=R"(
in vec2 st;
out vec4 color;
void main(){
    float h=st.y;
    float d=abs(h);
    vec3 col;
    if(solar){
        float plume=fb(vec2(st.x*37.,h*4.-t*.19));
        float rays=n(vec2(st.x*280.,h*8.-t*.27));
        col=vec3(.85,.235,.037)*exp(-max(h,0.)*10.5)*(.27+.49*plume+.19*rays);
        col+=vec3(.56,.27,.085)*exp(-d*99.);
    }else{
        vec3 blue=vec3(.068,.34,.98)*.54*exp(-d*39.)+vec3(.19,.6,1.)*.68*exp(-d*245.);
        col=blue;
    }
    col*=smoothstep(-.017,.0,h)*(1.-smoothstep(.265,.37,h));
    color=vec4(col,0.);
}
)";

// The light source stays aligned with the specular highlight on the ocean.
// An orbit can carry it below the horizon; depth testing handles the eclipse.
constexpr const char* dawnVS=R"(
out vec2 st;
void main(){
    vec3 sun=normalize(sunlight);
    vec3 x=normalize(cross(vec3(0.,1.,0.),sun));
    vec3 y=cross(sun,x);
    st=(vec2(float(gl_VertexID%2),float(gl_VertexID/2))*2.-1.)*vec2(.82,.38);
    gl_Position=project(viewer+54.*(sun+x*st.x+y*st.y));
}
)";
constexpr const char* dawnFS=R"(
in vec2 st;
out vec4 color;
void main(){
    float r=length(st);
    vec3 col=vec3(1.,.37,.073)*(.89*exp(-13.*r)+exp(-r*53.));
    col+=vec3(1.,.80,.45)*(1.-smoothstep(.013,.016,r));
    col+=vec3(.8,.26,.08)*exp(-185.*abs(st.y)-abs(st.x)*5.);
    color=vec4(col*(1.-smoothstep(.26,.38,abs(st.y)))*(1.-smoothstep(.56,.81,abs(st.x))),0.);
}
)";

// Four small orbiters provide a stable scale cue above the cloud deck.
// Each instance has a pair of solar panels, an axle and a foil-clad bus.
constexpr const char* orbitalVS=R"(
out vec3 face;
out vec2 cell;
flat out int part;
flat out float beacon;
void main(){
    float i=float(gl_InstanceID);
    float a=i*1.570796+.43+t*(.024+.007*cos(i*2.7));
    float orbit=6.6+2.4*sin(i*4.);
    vec2 radial=vec2(sin(a),cos(a));
    vec2 xz=center.xz+orbit*radial;
    vec3 body=vec3(xz.x,elevation(xz)+2.14+1.04*cos(2.*a+i),xz.y);
    vec3 up=normalize(body-center),tangent=vec3(radial.y,0.,-radial.x);
    vec3 side=cross(up,tangent);
    float tilt=.57*sin(a*3.+i)+.4;
    mat3 frame=mat3(tangent,up*cos(tilt)+side*sin(tilt),side*cos(tilt)-up*sin(tilt));
    part=gl_VertexID/36;
    int f=(gl_VertexID/6)%6;
    int axis=f/2;
    int corner=gl_VertexID%6;
    vec3 v=vec3(0.);
    v[axis]=(f%2==0)?-1.:1.;
    face=frame*v;
    v[(axis+1)%3]=(corner==1||corner==2||corner==4)?1.:-1.;
    v[(axis+2)%3]=(corner==2||corner==4||corner==5)?1.:-1.;
    cell=v.xy;
    vec3 pos;
    if(part<2) pos=v*vec3(.127,.055,.003)+vec3(part==0?-.202:.202,0.,0.);
    else if(part==2) pos=v*vec3(.103,.008,.008);
    else if(part==3) pos=v*vec3(.048,.065,.056);
    else pos=v*.009+vec3(0.,.071,0.);
    float distanceScale=smoothstep(.83,1.84,length(head-body));
    beacon=smoothstep(.70,.94,sin(t*2.65+i*7.));
    gl_Position=project(body+frame*pos*distanceScale);
}
)";
constexpr const char* orbitalFS=R"(
in vec3 face;
in vec2 cell;
flat in int part;
flat in float beacon;
out vec4 color;
void main(){
    vec3 albedo=vec3(.81,.56,.25);
    if(part<2){
        vec2 uv=(cell+.5)*vec2(5.,2.);
        vec2 grid=abs(fract(uv)-.5);
        float stroke=min(grid.x,grid.y);
        float lines=1.-smoothstep(.012,.045+fwidth(stroke),stroke);
        albedo=mix(vec3(.057,.18,.43),vec3(.41,.64,.87),lines*.69);
        albedo=mix(albedo,vec3(.82,.71,.43),smoothstep(.92,.981,max(abs(cell.x),abs(cell.y))));
    }else if(part==2) albedo=vec3(.69,.72,.74);
    else if(part==4) albedo=mix(vec3(.51,.055,.03),vec3(1.7,.75,.39),beacon);
    color=vec4(albedo*(.41+.85*max(0.,dot(face,sunlight))),1.);
}
)";

constexpr const char* auroraVS=R"(
out vec3 st;
out vec3 offset;
void main(){
    float k=float(gl_InstanceID);
    float u=float(gl_VertexID/2)/416.,v=float(gl_VertexID%2);
    float s=u*2.-1.;
    float x=6.*s+1.86*k;
    float d=5.9+2.7*k+1.51*sin(x*1.17+t*.135)+.43*sin(x*2.76-t*.18);
    float a=s*1.58-.72+(.092+.016*k)*sin(x*1.75+t*.12)+k*.077;
    float y=.54+.29*k+.38*sin(x*.62+.23*t)+.12*sin(x*1.47-.19*t);
    y+=.48*sin(a*2.26+.37*k);
    vec3 p=vec3(d*sin(a),y,d*cos(a));
    if(k>1.5){
        // Irregular polar oval with overlapping folds and breaks. Anchoring
        // its footprint to the sphere lets the pilot cross under a curtain.
        a=1.571*(k-2.)+s*1.24+.096*sin(2.2*x+.17*t);
        d=9.1+1.8*sin(.81*x+.083*t)+.53*sin(2.04*x-.14*t);
        p.xz=center.xz+d*vec2(sin(a),cos(a));
        p.y=elevation(p.xz)+2.58+.53*sin(x*.9+.12*t)+.24*sin(x*1.83-.15*t);
    }
    vec3 axis=normalize(p-center);
    p+=(vec3(-.84,2.4+.76*sin(x*.8+.18*t),.71)+axis*1.38)*v;
    st=vec3(u,v,k);
    offset=p-head;
    gl_Position=project(p);
}
)";
constexpr const char* auroraFS=R"(
in vec3 st;
in vec3 offset;
out vec4 color;
void main(){
    float u=st.x,h=st.y,k=st.z;
    float a=92.*u+.60*t+12.*k;
    float w=n(vec2(a*.21,t*.16+k*15.))-.5;
    float b=h-.104-w*.12-.019*sin(a*.74+t*.24);
    float plume=n(vec2(a*.7+w*4.,k+.24*t+h*.4));
    float fiber=n(vec2(a*4.5+w*4.,h*1.4-k-t*.11));
    float low=exp(-abs(b)*79.);
    float vertical=exp(-max(b,0.)*(4.7-1.8*plume))*smoothstep(-.055,.019,b);
    float pulse=.24+.68*n(vec2(a*.12+k*22.,.18*t));
    vec3 tint=mix(vec3(.05,.94,.59),vec3(.32,.21,.75),smoothstep(.02,.48,b));
    vec3 emission=tint*vertical*(.23+.60*plume+.40*fiber);
    emission+=vec3(.18,.94,.56)*low*.38;
    emission*=pulse*smoothstep(.0,.17,u)*(1.-smoothstep(.71,.98,u))*(1.-smoothstep(.59,1.,h));
    float distanceFade=smoothstep(.82,2.5,length(offset));
    // Feather folds viewed edge-on, especially when passing under a sheet.
    vec3 axis=cross(dFdx(offset),dFdy(offset));
    float incidence=abs(dot(axis,offset))/max(1.e-10,length(axis)*length(offset));
    float edge=smoothstep(.012,.28,incidence);
    color=vec4(emission*(k<.5?1.:k<1.5?.62:.49)*distanceFade*edge,0.);
}
)";

// Each bundle is a family of inclined, twisting field lines between two
// footpoints on the sphere. Identical geometry carries the moving embers.
constexpr const char* arcVS=R"(
out vec3 st;
out vec3 offset;
uniform bool sparks;
float hash(float x){return fract(sin(x*8.765+3.46)*4831.43);}
void main(){
    float id=float(gl_InstanceID),k=floor(id/6.);
    float strand=mod(id,6.),j=strand<.5?0.:(strand-3.)*.24;
    float seed=hash(float(gl_VertexID)+id*195.);
    float u=sparks ? fract(seed+t*(.078+.13*hash(seed*21.))) : float(gl_VertexID/2)/104.;
    float side=sparks ? hash(seed*19.)*2.-1. : float(gl_VertexID%2)*2.-1.;
    float phi=u*pi, sy=sin(phi),cx=cos(phi);
    float a=k<.5?-.31:k<1.5?.67:(k-2.)*.8976+.17;
    vec2 front=vec2(sin(a),cos(a));
    vec2 right=vec2(front.y,-front.x);
    float d=k<.5 ? 6.37 : k<1.5 ? 7.8 : 9.4+1.96*cos(k*2.3);
    float r=k<.5 ? 2.16 : k<1.5 ? 1.51 : 1.74+.61*sin(k*2.7);
    float twist=phi*4.+j*3.5+t*.27;
    float height=r*(1.37+.19*sin(.38*t+k)+.37*j);
    vec2 xz=(k<1.5?vec2(0.):center.xz)+front*(d+sy*(1.35*j+.38*sin(twist))+.31*cos(phi*2.))
           +right*(r*cx*(1.+.21*j)+sy*(.47*cos(phi*2.+t*.21)+.62*j));
    xz+=sy*right*(.075*sin(twist*1.66)+.095*j*cos(twist*1.9));
    float y=elevation(xz)-.08+height*sy+(.13*sin(twist)+.12*cos(twist*1.54))*sy;
    float width=(strand<.5?.32:.098+.055*hash(id))*r;
    if(sparks) width=r*(.34+hash(seed*51.)*.89);
    xz+=right*cx*width*side;
    y+=sy*width*side;
    vec3 p=vec3(xz.x,y,xz.y);
    if(k>1.5)p.xz+=front*(height*sy*d/radius);
    if(sparks){
        p+=vec3(hash(seed*91.)-.5,hash(seed*71.),hash(seed*31.)-.5)*sy*.93;
        float size=hash(seed*11.);
        gl_PointSize=clamp(focal*(.009+.104*size*size)/max(.3,length(p-viewer)),1.55,18.);
    }
    offset=p-head;
    st=vec3(u,side,id);
    gl_Position=project(p);
}
)";
constexpr const char* arcFS=R"(
in vec3 st;
in vec3 offset;
out vec4 color;
uniform bool sparks;
void main(){
    float u=st.x,id=st.z;
    float fade=smoothstep(.52,1.75,length(offset));
    if(sparks){
        vec2 v=gl_PointCoord*2.-1.;
        float a=exp(-5.*dot(v,v))*sin(u*pi)*(.98-.61*abs(st.y));
        color=vec4(vec3(1.,.51,.11)*a*fade,0.);
        return;
    }
    float flow=u*16.-t*(1.15+.38*cos(id))+17.*id;
    float bend=n(vec2(flow*.34,t*.18))-.5;
    float x=st.y+.24*bend;
    float streak=n(vec2(flow,x*6.+id));
    float beam=exp(-abs(x)*4.5);
    float core=exp(-abs(x)*32.);
    float pulse=n(vec2(flow*.51,t*.27));
    vec3 c=vec3(.83,.22,.032)*beam*(.13+.68*streak);
    c+=vec3(1.,.61,.19)*core*(.24+.67*pulse);
    if(mod(floor(id+.5),6.)<.5)c=vec3(.67,.096,.027)*exp(-abs(x)*2.6)*(.22+.37*streak);
    color=vec4(c*(1.-smoothstep(.69,1.,abs(st.y)))*fade,0.);
}
)";
}
