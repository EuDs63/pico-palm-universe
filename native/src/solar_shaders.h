#pragma once
namespace solar {
const char *header=R"(#version 300 es
precision highp float;
precision highp int;
uniform mat4 vp;
uniform mat3 rot;
uniform vec3 center,eye,light;
uniform vec4 air;
uniform vec2 pixel;
uniform float radius,tm,highlight;
uniform int kind;
uniform sampler2D tex,clouds,rings;
)";
const char *sphereVS=R"(
layout(location=0) in vec3 p;
layout(location=1) in vec2 uv;
out vec3 normal,viewer;
out vec2 st;
void main(){
  normal=rot*p;
  vec3 world=center+radius*normal;
  viewer=eye-world;
  st=uv;
  gl_Position=vp*vec4(world,1.);
}
)";
const char *planetFS=R"(
in vec3 normal,viewer;
in vec2 st;
out vec4 color;
// World-locked storm detail at orbital altitudes. Slot 1 is a repeatable
// scalar field in this pass, and the cloud map in the tabletop pass.
float gust(vec2 p){return texture(clouds,p*(1./256.)).r-.5;}
vec3 bandedClouds(vec3 q,vec3 base) {
  vec2 uv=vec2(dot(q.xz,vec2(.88,.475)),q.y);
  vec2 swirl=(q.xy-vec2(-.09,.11))*vec2(7.8,14.1);
  float d=dot(swirl,swirl);
  float local=smoothstep(.72,.94,q.z);
  float curl=local*exp(-d*.58);
  float theta=3.8*curl+.05*tm;
  vec2 turns=mat2(cos(theta),sin(theta),-sin(theta),cos(theta))*swirl;
  vec2 p=uv*vec2(28.,139.)+vec2(.042*tm,0.);
  p+=curl*turns*vec2(3.,5.);
  float a=gust(.21*p);
  float b=gust(.57*p+vec2(a*4.,a*1.4));
  vec2 jet=p+vec2(6.*b-4.*a,a+b*1.8);
  float w=gust(jet)*.47+gust(jet*2.3)*.27+gust(jet*5.7)*.16+gust(jet*13.)*.10;
  float line=sin(jet.y*1.12+2.3*w);
  vec3 pigment=base*(.94+.55*w+.24*b+.076*line);
  pigment+=vec3(.19,.13,.08)*smoothstep(.025,.30,w+.09*line);
  float storm=sqrt(d)+w*.12+b*.10;
  vec3 red=mix(vec3(.41,.065,.025),vec3(1.,.45,.18),clamp(.36+.68*w+.33*b+.24*cos(storm*19.+b),0.,1.));
  pigment=mix(pigment,red,local*(1.-smoothstep(.75,1.09,storm)));
  pigment+=vec3(.56,.42,.27)*local*exp(-19.*abs(storm-1.06));
  return max(vec3(.001),pigment);
}
void main(){
  vec3 N=normalize(normal),V=normalize(viewer);
  float d=dot(N,light);
  float rim=pow(max(0.,1.-max(0.,dot(N,V))),3.);
  float diffuse=smoothstep(-.17,.34,d)*(.24+.94*max(0.,d));
  vec4 base=texture(tex,st);
  vec3 albedo=base.rgb,accent=vec3(0.);
  if(radius>10.){
    vec3 q=transpose(rot)*N;
    if(kind==4)albedo=bandedClouds(q,albedo);
    else{
      vec2 p=vec2(dot(q.xz,vec2(.82,.57)),q.y)*vec2(85.,137.);
      float turbulence=gust(p*.18)*.63+gust(p+gust(.23*p)*2.)*.47+gust(p*6.1)*.31;
      albedo*=1.+turbulence*.48;
    }
  }
  if(kind==2){
    vec2 uv=st+vec2(tm*.0023,0.);
    float cloud=texture(clouds,uv).r;
    float shadow=texture(clouds,uv+vec2(.002,.0017)).r;
    albedo=mix(albedo*(1.-.41*shadow),vec3(1.,.975,.97),cloud);
    float glitter=pow(max(dot(reflect(-light,N),V),0.),54.);
    float city=smoothstep(.68,.97,base.a)*(1.-smoothstep(-.4,.0,d));
    accent=vec3(1.,.56,.21)*city*.94*(1.-cloud);
    accent+=vec3(1.,.94,.73)*glitter*diffuse*(1.-step(.25,base.a))*(1.-cloud)*.51;
  }else if(kind==5){
    float den=dot(light,rot[1]);
    float t=-dot(N,rot[1])/(abs(den)<.001?.001:den);
    float r=length(N+light*t);
    float opacity=texture(rings,vec2((r-1.17)/1.08,.5)).a;
    if(t>0. && r>1.17 && r<2.25) diffuse*=1.-.64*opacity;
  }
  float fill=.058+.086*max(0.,dot(N,vec3(-.25,.8,.54)));
  vec3 c=albedo*(fill*vec3(.78,.89,1.12)+diffuse*vec3(1.09,1.02,.96))+accent;
  c+=air.rgb*air.a*rim*(.19+.93*smoothstep(-.54,.41,d));
  c+=vec3(1.,.81,.54)*rim*(max(.0,d)*.21+.49*highlight);
  color=vec4(sqrt(c),1.);
}
)";
const char *skyFS=R"(
in vec2 st;
out vec4 color;
void main(){color=texture(tex,st);}
)";

const char *noise=R"(
float n(vec2 p){return texture(tex,p/256.).r;}
float layers(vec2 p){
 return n(p)*.5+n(p*2.02+vec2(.4,3.1))*.26+n(p*4.1)*.14+n(p*8.1)*.07+n(p*16.25)*.03;
}
)";
const char *sunFS=R"(
in vec3 normal,viewer;
out vec4 color;
void main(){
 vec3 N=normalize(normal);
 vec3 p=transpose(rot)*N;
 vec2 uv=vec2(p.x*.85+p.z*.56,p.y+.2*p.x);
 vec2 path=uv*3.5+vec2(.13*tm,-.025*tm);
 float warp=layers(path);
 vec2 cell=uv*21.+vec2(2.*warp,-2.7*warp)+.32*sin(uv.yx*7.+tm*.16);
 float spots=layers(cell+1.7*layers(path*3.));
 float plasma=layers(uv*62.+vec2(spots*4.,warp*5.)+tm*.06);
 float e=clamp(dot(N,normalize(viewer)),0.,1.);
 float granule=clamp(.5+(spots-.5)*1.46+(plasma-.5)*1.35+(warp-.5)*.65,0.,1.);
 vec3 c=mix(vec3(.86,.16,.018),vec3(1.,.68,.087),smoothstep(.06,.65,granule));
 c=mix(c,vec3(1.,.978,.72),smoothstep(.38,.95,granule)*.85);
 c+=vec3(.36,.21,.073)*(.27+.73*e);
 c=mix(c,vec3(1.,.96,.68),pow(1.-e,4.));
 color=vec4(c,1.);
}
)";
const char *planeVS=R"(
layout(location=0) in vec3 p;
out vec2 q;
out vec3 offset;
void main(){
  q=p.xy;
  offset=rot*vec3(q,0.);
  gl_Position=vp*vec4(center+offset*radius,1.);
}
)";
const char *ringFS=R"(
in vec3 offset;
out vec4 color;
void main(){
 vec3 p=offset*2.25;
 float f=(length(p)-1.17)/1.08;
 vec4 sampleRing=texture(rings,vec2(f,.5));
 // Clamp-to-edge samples nonzero alpha at coarse mip levels outside the disc.
 sampleRing.a*=smoothstep(.0,.02,f)*(1.-smoothstep(.98,1.,f));
 float axis=dot(p,light);
 float lum=smoothstep(.89,1.13,length(p-min(0.,axis)*light));
 vec3 c=sampleRing.rgb*(.21+.84*lum)*(.77+.44*abs(dot(rot[2],light)));
 color=vec4(sqrt(c)*sampleRing.a,sampleRing.a);
}
)";
const char *auraFS=R"(
in vec2 q;
out vec4 color;
void main(){
 vec2 v=q*4.6;
 float r=length(v);
 vec2 ray=v/max(r,.002);
 float fiber=n(ray*82.+r*.8)+.55*n(ray*221.+r*1.4);
 float plasma=layers(ray*13.+r*1.85+tm*.17);
 float x=max(.0,r-1.);
 float soft=exp(-x*1.8)*(.28+fiber*.14);
 float flare=exp(-abs(r-1.)*5.)*plasma*plasma*2.05;
 float film=exp(-r*.61)*.24;
 float beam=exp(-abs(v.y)*12.)*exp(-r*.72)*.29;
 vec3 c=vec3(1.,.365,.046)*(soft+film+flare)+vec3(1.,.56,.15)*beam;
 c+=vec3(1.,.719,.258)*exp(-abs(r-1.)*19.)*(.25+fiber*.37);
 c*=1.-smoothstep(3.5,4.6,r);
 color=vec4(min(c,vec3(1.)),min(c.r,1.));
}
)";
const char *atmosFS=R"(
in vec2 q;
out vec4 color;
void main(){
 float r=length(q)*1.85;
 float side=smoothstep(-.65,.55,dot(rot*vec3(q*1.85,0.),light));
 float a=air.a*(.16+.65*side)*exp(-28.*abs(r-1.));
 float h=highlight*(.58*exp(-26.*abs(r-1.09))+.22*exp(-6.*abs(r-1.09)));
 color=vec4(sqrt(air.rgb)*a+vec3(1.,.72,.28)*h,min(a+h,1.));
}
)";
// Extrude projected tangents, keeping each orbit a fine constant-width stroke.
const char *orbitVS=R"(
layout(location=0) in vec3 p;
layout(location=1) in vec2 uv;
out vec2 st;
void main(){
 vec4 clip=vp*vec4(center+radius*p,1.);
 vec4 tangent=vp*vec4(-p.z,0.,p.x,0.);
 vec2 dir=(tangent.xy*clip.w-clip.xy*tangent.w)/pixel;
 vec2 perp=vec2(-dir.y,dir.x)/max(length(dir),.00001);
 clip.xy+=perp*uv.y*pixel*clip.w*(1.1+.45*highlight);
 gl_Position=clip;
 st=uv;
}
)";
const char *orbitFS=R"(
in vec2 st;
out vec4 color;
void main(){
 float angle=st.x;
 float back=mod(light.x-angle+6.283185,6.283185);
 float tail=exp(-back*1.75);
 float dots=smoothstep(.5,.82,cos(angle*160.));
 vec3 c=mix(vec3(.68,.57,.38),vec3(1.,.81,.48),min(1.,tail+highlight*.45));
 float a=min(1.,light.y+tail*.54+.11*dots+.27*highlight)*light.z;
 a*=1.-smoothstep(.04,.96,abs(st.y));
 color=vec4(c*a,a);
}
)";
const char *pointsVS=R"(
layout(location=0) in vec3 p;
layout(location=1) in vec2 uv;
out vec3 tint;
void main(){
 vec4 clip=vp*vec4(center+radius*(rot*p),1.);
 gl_Position=clip;
 if(kind==0){
   float k=uv.x*uv.x*uv.x;k*=k;
   float twinkle=.72+.24*sin(uv.y*37.+tm*.7);
   float band=exp(-abs(p.y-p.x*.29)*6.);
   tint=mix(vec3(.48,.73,1.),vec3(1.,.76,.50),smoothstep(.4,.9,uv.y))*(.36+.85*k+band*.32)*twinkle;
   gl_PointSize=clamp((1.+k*3.6)*.0015/pixel.y,1.65,6.);
 }else{
   tint=mix(vec3(.44,.55,.72),vec3(.92,.69,.41),uv.x)*(.44+.53*uv.y)*highlight;
   gl_PointSize=clamp(radius*(.002+.004*uv.y)/(pixel.y*max(.1,clip.w)),1.85,3.5);
 }
}
)";
const char *pointsFS=R"(
in vec3 tint;
out vec4 color;
void main(){
 vec2 xy=gl_PointCoord*2.-1.;
 float r=dot(xy,xy);
 vec3 c=min(tint*(exp(-r*4.5)+.19*exp(-r*1.8)),vec3(1.));
 color=vec4(c,max(c.r,max(c.g,c.b)));
}
)";
}
