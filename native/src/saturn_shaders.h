#pragma once

namespace saturn {
const char* header=R"(#version 300 es
precision highp float;
precision highp int;
uniform mat4 vp;
uniform mat3 frame;
uniform vec3 origin,eye,head,tipA,tipB;
uniform vec2 orbit;
uniform float t,reveal;
uniform int layer;
uniform sampler2D satMap,ringMap,field;
const vec3 center=vec3(-3.8,7.,-29.);
const float R=16.3;
const vec3 light=vec3(-.817,.515,.259);
const vec3 axis=vec3(-.220,.890,.3995);
const vec3 gold=vec3(1.,.665,.31);
const vec3 blue=vec3(.32,.81,1.);
)";
const char* vertex=R"(
layout(location=0) in vec3 p;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 pivot;
out vec3 pos,n;
out vec3 bary;
out vec3 crystalCoord;
out vec2 st;
out float reach,visibility;
vec3 orbitPoint(vec3 point){
  vec3 d=point-center;
  return center+orbit.x*d-orbit.y*cross(axis,d)+(1.-orbit.x)*axis*dot(axis,d);
}
vec3 rotateAround(vec3 v,vec3 a,vec2 cs){
  return v*cs.x+cross(a,v)*cs.y+a*dot(a,v)*(1.-cs.x);
}
void main(){
  pos=p; n=normal; st=uv; crystalCoord=p;
  bary=vec3(0.);
  if(layer==3)pos=center+1.15*(p-center);
  reach=0.; visibility=1.;
  bool ice=layer==2 || layer==6;
  bool flakes=layer==4 || layer==7;
  if(ice || flakes || layer==5){
    vec3 c=flakes?p:pivot.xyz;
    if(layer>=6)c=orbitPoint(c);
    else c+=vec3(.05*sin(t*.29+uv.x*38.),.027*cos(t*.42+uv.x*19.),0.);
    // Use the eye midpoint, never the individual eye, for near-field removal.
    float distanceToHead=length(c-head);
    visibility=smoothstep(.48,.99,distanceToHead-pivot.w);
    if(layer>=6)visibility*=reveal*(1.-smoothstep(6.6,11.4,distanceToHead));
    if(visibility<=0.){
      gl_Position=vec4(2.,2.,2.,1.);
      gl_PointSize=1.;
      return;
    }
    if(flakes){
      pos=c;
    }else{
      float seed=uv.x;
      vec3 a=normalize(vec3(seed-.4,fract(seed*43.)-.47,.28));
      float theta=t*(.37+1.05*fract(seed*22.))*(layer==6?1.:.18);
      vec2 cs=vec2(cos(theta),sin(theta));
      pos=c+rotateAround(p-pivot.xyz,a,cs)*visibility;
      n=rotateAround(normal,a,cs);
      bary[gl_VertexID%3]=1.;
    }
    vec3 nearest=length(pos-tipA)<length(pos-tipB)?tipA:tipB;
    vec3 delta=pos-nearest;
    float d=length(delta);
    reach=1.-smoothstep(.035,.30,d);
    if(flakes)pos+=.075*reach*delta/max(.01,d);
  }
  vec4 clip=vp*vec4(origin+frame*pos,1.);
  gl_Position=clip;
  if(flakes || layer==5){
    float shimmer=pow(.5+.5*cos(uv.x*210.+t*1.8),7.);
    st.y=shimmer;
    gl_PointSize=layer==5?3.+shimmer*18.:
      clamp((2.+8.*uv.y)*(1.+shimmer*.94)/max(.15,clip.w),1.25,7.)+reach*2.;
    if(layer==7)gl_PointSize=clamp((3.4+uv.y*9.)/max(.6,clip.w),1.5,10.);
  }
}
)";
const char* varyings=R"(
in vec3 pos,n;
in vec3 bary;
in vec3 crystalCoord;
in vec2 st;
in float reach,visibility;
out vec4 color;
float noise2(vec2 p){return texture(field,p/256.).r;}
float ringAlpha(float f){
 return texture(ringMap,vec2(f,.5)).a*smoothstep(.0,.01,f)*(1.-smoothstep(.985,1.,f));
}
)";

const char* planet=R"(
void main(){
  vec3 N=normalize(n),V=normalize(eye-pos);
  float mu=clamp(dot(N,V),0.,1.);
  float latitude=dot(N,axis);
  vec2 uv=st+vec2(t*.0009,0.);
  float wind=noise2(vec2(uv.x*30.,uv.y*270.));
  float eddy=noise2(vec2(uv.x*84.+wind,uv.y*550.));
  uv.y+=.00145*(wind-.5)+.0006*(eddy-.5);
  vec3 pigment=sqrt(texture(satMap,uv).rgb);
  float band=latitude+.001*eddy+.0014*wind;
  float wisps=.016*sin(band*432.)+.013*sin(band*785.)+.019*sin(band*207.);
  pigment*=.98+wisps+.032*wind+.028*eddy;
  pigment=mix(pigment,vec3(.40,.53,.56),smoothstep(.64,.99,abs(latitude))*.65);
  float d=dot(N,light);
  float sun=smoothstep(-.12,.24,d)*(.28+.76*sqrt(max(0.,d)));
  // Trace the key light through the ring plane to project Cassini's division.
  vec3 q=(pos-center)/R;
  float travel=-dot(q,axis)/dot(light,axis);
  float f=(length(q+travel*light)-1.115)/.576;
  float shade=ringAlpha(f)*smoothstep(.0,.1,travel);
  sun*=1.-.69*shade;
  vec3 c=pigment*(vec3(1.1,1.02,.90)*sun+vec3(.045,.067,.119));
  c+=vec3(.16,.11,.064)*(1.-smoothstep(.04,.54,abs(latitude)))*(1.-sun);
  c+=vec3(.43,.24,.086)*exp(-abs(d)*8.)*(1.-.5*shade);
  c+=mix(vec3(.21,.48,.73),vec3(1.,.77,.49),smoothstep(-.35,.36,d))*
    (pow(1.-mu,4.)*.54+pow(1.-mu,14.)*.68)*(.42+.48*sun);
  color=vec4(c,1.);
}
)";
const char* ring=R"(
void main(){
  float f=st.x;
  vec4 texel=texture(ringMap,vec2(f,.5));
  vec3 local=(pos-center)/R;
  float s=min(dot(local,light),0.);
  float sun=smoothstep(.91,1.07,length(local-s*light));
  float swirls=noise2(vec2(f*440.,0.));
  float grain=noise2(pos.xz*10.);
  float streak=.86+.19*swirls+.10*grain+.038*sin(867.*f)+.023*sin(421.*f);
  vec3 c=mix(vec3(.12,.19,.32),vec3(1.06,.96,.88),sun)*sqrt(texel.rgb)*streak;
  c+=.14*vec3(.48,.78,1.)*smoothstep(.6,1.,f);
  float a=clamp(texel.a*1.1,0.,1.);
  // Keep the distant bands intact and dissolve the local plane into grains.
  // At grazing incidence, fade the last sliver before the plane flips sides.
  float depth=length(pos-head);
  float feather=smoothstep(2.7,8.5,depth+1.3*(grain-.5));
  float slope=abs(dot(head-center,axis))/max(depth,.01);
  a*=mix(1.,feather,reveal)*smoothstep(.001,.022,slope);
  color=vec4(c*a,a);
}
)";
const char* ice=R"(
void main(){
  vec3 V=normalize(eye-pos);
  vec3 N=normalize(n);
  N=faceforward(N,-V,N);
  float diffuse=dot(N,light);
  float rim=pow(max(0.,1.-abs(dot(N,V))),2.);
  float spec=max(0.,dot(reflect(-light,N),V));
  float fracture=noise2(27.*crystalCoord.xy+11.*crystalCoord.z);
  float vein=noise2(79.*crystalCoord.yz+22.*crystalCoord.x+fracture);
  float frost=smoothstep(.61,.98,.48*vein+.52*fracture);
  float sun=smoothstep(-.26,.94,diffuse);
  float internal=pow(max(0.,dot(reflect(V,N),light)),4.);
  float crystal=.21+.81*st.y+.16*fracture;
  vec3 c=vec3(.012,.035,.087)+vec3(.075,.25,.34)*crystal;
  // Warm underside reflections from the ring plane against a cold sky.
  vec3 reflected=reflect(-V,N);
  float reflectedGold=exp(-8.*abs(dot(reflected,axis)+.19));
  c+=vec3(.27,.39,.53)*rim+vec3(.24,.32,.45)*internal;
  c+=vec3(.54,.29,.12)*reflectedGold;
  c+=sun*mix(vec3(.75,.48,.22),vec3(.52,.62,.73),st.x)*(.79+.17*fracture);
  c+=frost*(.13+.26*sun)*blue;
  c+=vec3(.98,.81,.53)*(pow(spec,20.)*.39+pow(spec,160.)*1.75);
  // Irregular internal refractions and frost tracing the facets at grazing incidence.
  float stria=dot(crystalCoord,vec3(28.,66.,43.))+.62*fracture+.16*vein;
  float crack=pow(.5+.5*cos(stria*2.),14.)*(1.-smoothstep(.28,1.58,fwidth(stria)));
  float edge=min(min(bary.x,bary.y),bary.z);
  float width=max(.00001,fwidth(edge));
  float lip=1.-smoothstep(.0,width*.98,edge);
  c+=mix(blue,vec3(1.,.92,.66),sun)*(.16*crack+lip*(.095+.27*rim+.28*spec));
  c+=reach*vec3(.99,.51,.16)*(.46+rim);
  float depth=length(pos-eye);
  c=mix(c,vec3(.30,.43,.64),smoothstep(3.,26.,depth)*.67);
  if(layer==6){
    vec3 q=(pos-center)/R;
    float exposed=smoothstep(.94,1.08,length(q-min(0.,dot(q,light))*light));
    c*=mix(vec3(.35,.51,.79),vec3(1.,.95,.90),exposed);
  }
  color=vec4(c,1.);
}
)";
const char* haze=R"(
void main(){
  // The back faces are depth-tested against the opaque globe.
  vec3 N=normalize(n), V=normalize(eye-pos);
  if(dot(N,V)>0. || dot(eye-center,V)<=0.)discard;
  float rim=length(cross(eye-center,V))/R;
  float x=max(.0,rim-1.);
  float d=dot(N,light);
  vec3 c=mix(vec3(.09,.27,.62),vec3(1.,.51,.18),smoothstep(-.35,.25,d));
  c*=(exp(-x*55.)*.51+exp(-x*14.)*.17)*(.52+.46*max(.0,d));
  c*=1.-smoothstep(.09,.15,x);
  color=vec4(c,0.);
}
)";
const char* dust=R"(
void main(){
  vec2 q=gl_PointCoord*2.-1.;
  float r=dot(q,q);
  vec3 c=mix(vec3(.35,.61,.98),vec3(1.,.84,.57),st.x);
  float glow=exp(-r*4.8)*(.26+st.y*.64);
  if(layer==5){
    float star=exp(-min(abs(q.x),abs(q.y))*26.)*exp(-r*2.7);
    glow=star*st.y+exp(-r*8.)*st.y*.71;
  }
  if(layer==7){
    c=mix(vec3(.50,.81,1.),vec3(1.,.76,.47),st.x);
    glow=exp(-r*3.6)*(.49+.64*st.y);
  }
  color=vec4((c*glow+gold*reach*exp(-r*3.))*visibility,0.);
}
)";
}
