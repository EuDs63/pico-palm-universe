import * as T from 'three';
import {createPlanets} from './planets.mjs';

export const names=['水星','金星','地球','火星','木星','土星','天王星','海王星'];
export const latin=['MERCURY','VENUS','EARTH','MARS','JUPITER','SATURN','URANUS','NEPTUNE'];
export const orbitRadius=[.188,.265,.353,.444,.602,.757,.891,1.03];
const sizes=[.016,.025,.030,.022,.08,.060,.041,.04];
const phases=[-.65,2.33,1.12,3.5,.57,2.62,4.95,-.22];
const rates=[.321,.217,.16,.116,.054,.037,.025,.018];
const clamps=T.MathUtils.clamp, smooth=(v,a,b)=>T.MathUtils.smoothstep(v,a,b);
function seedRandom(seed=10){return ()=> (seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296}
const vec=()=>new T.Vector3();
function field(){
  const N=256,rng=seedRandom(122);
  const tex=new T.DataTexture(Uint8Array.from({length:N*N},()=>rng()*256),N,N,T.RedFormat);
  tex.wrapS=tex.wrapT=T.RepeatWrapping;
  tex.magFilter=tex.minFilter=T.LinearFilter;tex.needsUpdate=true;
  return tex;
}
const noise=`
uniform sampler2D mapNoise;
float n(vec2 p){return texture2D(mapNoise,p/256.).r;}
float layers(vec2 p){
 return n(p)*.5+n(p*2.02+vec2(.4,3.1))*.26+n(p*4.1)*.14+n(p*8.1)*.07+n(p*16.25)*.03;
}
`;
const skyFrag=noise+`
varying vec3 v;
void main(){
 vec3 d=normalize(v);
 float lane=d.y-.29*d.x+.13+.16*d.z;
 vec2 p=vec2(d.x+.43*d.z,d.y-.72*d.z);
 float dust=layers(p*4.+2.*layers(p*2.7));
 float haze=layers(p*11.+dust*3.);
 float gas=exp(-abs(lane+.18*(dust-.5))*6.);
 vec3 c=vec3(.006,.011,.032)+vec3(.013,.032,.072)*max(0.,1.-abs(d.y)*1.6);
 vec3 cloud=mix(vec3(.12,.055,.116),vec3(.047,.128,.24),smoothstep(.2,.8,dust));
 c+=cloud*gas*(.3+dust)*pow(haze,1.58)*1.95;
 c+=vec3(.23,.152,.116)*exp(-abs(lane+.18*(haze-.5))*18.)*max(.0,dust-.35)*1.8;
 c+=vec3(.021,.026,.044)*n(95.*p)*haze;
 gl_FragColor=vec4(c,1.);
}`;
const sphereVert=`
varying vec3 v;
void main(){
 v=position;
 gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
}`;
const dotFrag=`
varying vec3 shine;
void main(){
 vec2 xy=gl_PointCoord*2.-1.;
 float r=dot(xy,xy);
 float f=exp(-r*4.5)+.19*exp(-r*1.8);
 gl_FragColor=vec4(shine,f);
}`;
const starFrag=noise+`
varying vec3 v;
varying float edge;
uniform float t;
void main(){
 vec3 p=normalize(v);
 vec2 uv=vec2(p.x*.85+p.z*.56,p.y+.2*p.x);
 vec2 path=uv*3.5+vec2(.13*t,-.025*t);
 float warp=layers(path);
 vec2 cell=uv*21.+vec2(2.*warp,-2.7*warp)+.32*sin(uv.yx*7.+t*.16);
 float spots=layers(cell+1.7*layers(path*3.));
 float plasma=layers(uv*62.+vec2(spots*4.,warp*5.)+t*.06);
 float e=clamp(edge,0.,1.);
 float granule=clamp(.5+(spots-.5)*1.46+(plasma-.5)*1.35+(warp-.5)*.65,0.,1.);
 vec3 c=mix(vec3(.86,.16,.018),vec3(1.,.68,.087),smoothstep(.06,.65,granule));
 c=mix(c,vec3(1.,.978,.72),smoothstep(.38,.95,granule)*.85);
 c+=vec3(.36,.21,.073)*(.27+.73*e);
 c=mix(c,vec3(1.,.96,.68),pow(1.-e,4.));
 gl_FragColor=vec4(c,1.);
}`;
const glowFrag=noise+`
varying vec2 v;
uniform float t;
uniform float flash;
uniform float ar;
void main(){
 float r=length(v);
 float a=atan(v.y,v.x);
 vec2 ray=v/max(r,.002);
 float fiber=n(ray*82.+r*.8)+.55*n(ray*221.+r*1.4);
 float plasma=layers(ray*13.+r*1.85+t*.17);
 float x=max(.0,r-1.);
 float soft=exp(-x*1.8)*(.28+fiber*.14);
 float flare=exp(-abs(r-1.)*5.)*plasma*plasma*2.05;
 float film=exp(-r*.61)*.24;
 float beam=exp(-abs(v.y)*12.)*exp(-r*.72)*.29;
 vec3 c=vec3(1.,.365,.046)*(soft+film+flare)+vec3(1.,.56,.15)*beam;
 c+=vec3(1.,.719,.258)*exp(-abs(r-1.)*19.)*(.25+fiber*.37);
 c*=1.-smoothstep(4.,5.5,r);
 c*=1.+flash*.9;
 float peak=clamp(max(c.r,max(c.g,c.b)),.0001,1.);
 gl_FragColor=vec4(c/peak,peak);
}`;
function pointMesh(parent, num, fill, vert, uniforms){
 const geom=new T.BufferGeometry(),coords=new Float32Array(num*3),props=new Float32Array(num*3);
 for(let i=0;i<num;i++){const a=fill(i);coords.set(a.slice(0,3),3*i);props.set(a.slice(3),i*3)}
 geom.setAttribute('position',new T.BufferAttribute(coords,3));
 geom.setAttribute('lab',new T.BufferAttribute(props,3));
 const m=new T.Points(geom,new T.ShaderMaterial({vertexShader:vert,fragmentShader:dotFrag,
   blending:T.AdditiveBlending,depthWrite:false,transparent:true,uniforms}));
 m.frustumCulled=false;parent.add(m);return m;
}
export function createCosmos(scene){
 const random=seedRandom(38849),TAU=Math.PI*2;
 const t={value:0},focal={value:850},flare={value:0},mix={value:1},ar={value:0},dustMap={value:field()};
 const shared={t,focal,flash:flare,expansion:mix,mapNoise:dustMap,ar};
 const sky=new T.Group();scene.add(sky);
 const back=new T.Mesh(new T.SphereGeometry(62,40,24),new T.ShaderMaterial({side:T.BackSide,vertexShader:sphereVert,fragmentShader:skyFrag,uniforms:shared,depthWrite:false}));
 back.renderOrder=-100;sky.add(back);
 pointMesh(sky,15600,()=>{
   const a=random()*TAU,p=random()*2-1,k=Math.sqrt(1-p*p),r=15+36*random(),x=Math.cos(a)*k;
   return [r*x,r*p,r*Math.sin(a)*k,random()**6,random(),random()];
 },`
 uniform float focal,t;
 varying vec3 shine;attribute vec3 lab;
 void main(){
   vec4 p=modelViewMatrix*vec4(position,1.);
   float twinkle=.72+.24*sin(lab.z*37.+t*.7);
   float band=exp(-abs(normalize(position).y-normalize(position).x*.29)*6.);
   shine=mix(vec3(.48,.73,1.),vec3(1.,.76,.50),smoothstep(.4,.9,lab.y))*(.36+.85*lab.x+band*.32)*twinkle;
   gl_PointSize=clamp((1.+lab.x*3.6)*focal*.0014,1.1,6.);
   gl_Position=projectionMatrix*p;
 }`,shared);
 const system=new T.Group();scene.add(system);
 const center=new T.Group();system.add(center);
 const sun=new T.Mesh(new T.SphereGeometry(1,72,44),new T.ShaderMaterial({
   uniforms:shared,vertexShader:`
   varying vec3 v; varying float edge;
   void main(){ v=position;vec4 p=modelViewMatrix*vec4(position,1.);
     edge=dot(normalize(normalMatrix*normal),normalize(-p.xyz));
     gl_Position=projectionMatrix*p;
   }`,fragmentShader:starFrag}));
 center.add(sun);
 const aura=new T.Mesh(new T.PlaneGeometry(11.,11.),new T.ShaderMaterial({uniforms:shared,
    vertexShader:`varying vec2 v;void main(){v=position.xy;vec4 p=modelViewMatrix*vec4(0.,0.,0.,1.);
      p.xy+=v*length(modelMatrix[0].xyz);
      gl_Position=projectionMatrix*p;}`,fragmentShader:glowFrag,transparent:true,depthWrite:false,blending:T.AdditiveBlending}));
 aura.renderOrder=2;aura.frustumCulled=false;center.add(aura);
 // Translucent solar prominences, following curved magnetic loops above the limb.
 const streams=pointMesh(center,2650,()=>{
    const a=TAU*random(),r=random(),h=random();
    return [a,r,h,.44+.6*random(),random(),random()];
 },`
  uniform float t,focal;
  varying vec3 shine;attribute vec3 lab;
  void main(){
    float u=fract(position.y+.12*t*lab.x);
    float a=floor(position.x*3.4)/3.4+.245*u+.05*sin(t*.29+position.x);
    float size=sin(3.14159*u);
    float r=.985+size*(.125+.22*lab.y)*(.62+.35*sin(t*.8+floor(position.x*3.4)));
    vec3 w=vec3(r*cos(a),r*sin(a),position.z*.46-.23);
    vec4 mv=modelViewMatrix*vec4(w,1.);
    gl_Position=projectionMatrix*mv;
    gl_PointSize=clamp(.028*focal*length(modelMatrix[0].xyz)/max(.1,-mv.z),1.,5.);
    shine=vec3(1.,.39,.04)*lab.z*lab.x*(1.-size*.45);
  }`,shared);
 streams.renderOrder=3;
 const planets=createPlanets();
 const tracks=[],glints=[],angles=phases.slice(),impulses=Array(8).fill(0),lit=Array(8).fill(0);
 const target=vec(),tmp=vec(),keyLight=vec();
 const grid=new T.Group();system.add(grid);
 const phaseSeed=phases.slice();
 const orbitMesh=new T.RingGeometry(.9988,1.0012,224);
 orbitMesh.rotateX(-Math.PI/2);
 const lineMat=new T.ShaderMaterial({vertexShader:`varying vec2 uv2d;
 void main(){uv2d=position.xz;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
 fragmentShader:`
  uniform float angle,level,fade,ar;
  varying vec2 uv2d;
  void main(){
    float a=atan(uv2d.y,uv2d.x);
    float back=mod(angle-a+6.283185,6.283185);
    float tail=exp(-back*1.75);
    float dots=smoothstep(.5,.82,cos(a*160.));
    vec3 c=mix(vec3(.68,.57,.38),vec3(1.,.81,.48),tail+level*.45);
    gl_FragColor=vec4(c,fade*(.32+.22*ar+.54*tail+.11*dots+.27*level));
  }`,side:T.DoubleSide,transparent:true,depthWrite:false,forceSinglePass:true});
 planets.forEach((planet,i)=>{
   grid.add(planet);
   const mat=lineMat.clone();mat.uniforms={angle:{value:0},level:{value:0},fade:{value:1},ar};
   const ring=new T.Mesh(orbitMesh,mat);
   ring.renderOrder=1;
   ring.scale.setScalar(orbitRadius[i]);
   grid.add(ring);tracks.push(ring);
   const glow=new T.Mesh(new T.PlaneGeometry(1,1),new T.ShaderMaterial({
     uniforms:{strength:{value:0}},
     vertexShader:`varying vec2 q;void main(){
       q=position.xy*2.;
       vec4 p=modelViewMatrix*vec4(0.,0.,0.,1.);p.xy+=position.xy*length(modelMatrix[0].xyz);
       gl_Position=projectionMatrix*p;}`,
     fragmentShader:`varying vec2 q;uniform float strength;void main(){
       float r=length(q);
       float f=.58*exp(-36.*abs(r-.42))+.22*exp(-9.*abs(r-.42));
       gl_FragColor=vec4(1.,.75,.38,strength*f);
     }`,transparent:true,depthWrite:false,blending:T.AdditiveBlending}));
   glow.renderOrder=3;grid.add(glow);glints.push(glow);
 });
 const belt=pointMesh(grid,2700,()=>{
   const a=random()*TAU,r=.498+(random()+random()-1)*.041;
   return [Math.cos(a)*r,(random()-.5)*.024,Math.sin(a)*r,random(),random(),random()];
 },`
  attribute vec3 lab;varying vec3 shine;uniform float focal,expansion,t;
  void main(){vec4 mv=modelViewMatrix*vec4(position,1.);
    gl_Position=projectionMatrix*mv;
    gl_PointSize=clamp(focal*length(modelMatrix[0].xyz)*(.002+.004*lab.y)/max(.1,-mv.z),1.,3.);
    shine=mix(vec3(.44,.55,.72),vec3(.92,.69,.41),lab.x)*(.34+.51*lab.z)*expansion;
  }`,shared);
 const handDust=pointMesh(system,1900,()=>{
   let a=random()*TAU;
   return [a,random(),random(),random(),random(),random()];
 },`
  attribute vec3 lab;varying vec3 shine;uniform float focal,t,expansion,flash;
  void main(){
    float u=fract(position.y+.12*t);
    float a=position.x+t*lab.z*.51+u*1.81;
    float r=.094+pow(u,1.5)*(.135+.79*expansion)*(.84+lab.x*.19);
    vec3 v=vec3(r*cos(a),(position.z-.5)*.24*u,r*sin(a));
    vec4 mv=modelViewMatrix*vec4(v,1.);
    gl_Position=projectionMatrix*mv;gl_PointSize=clamp(.007*lab.z*focal*length(modelMatrix[0].xyz)/max(.1,-mv.z),1.,5.);
    shine=vec3(1.,.50,.12)*lab.y*(.83-.69*expansion+flash)*sin(u*3.14159);
  }`,shared);
 const world=planets.map(()=>vec());
 const star=vec(),inv=new T.Matrix4();
 let zoomIdx=-1,inspect=0;
 function poke(i,amount=1){
   if(i>=0){impulses[i]=clamps(impulses[i]+amount*1.6,-3,3);lit[i]=1}
   flare.value=i<0?1:.26;
 }
 function setFocus(i){zoomIdx=i;inspect=0}
 function reset(){angles.splice(0,8,...phaseSeed);impulses.fill(0);lit.fill(0);setFocus(-1);planets.forEach(p=>{p.rotation.y=0;p.userData.placed=false})}
 function render({time,dt,spread,heat,focalLength,mr,viewer,frozen,grab,hover,hold,inspectAt}){
   t.value=time;focal.value=focalLength;ar.value=mr?1:0;mix.value=spread;
   aura.material.blending=mr?T.NormalBlending:T.AdditiveBlending;
   sky.visible=!mr;sky.position.copy(viewer);
   flare.value*=Math.exp(-dt*1.8);
   center.scale.setScalar((.036+.064*heat)*(1+flare.value*.15+.012*Math.sin(time*2.8)));
   sun.rotation.y=time*.064;sun.rotation.z=.1*Math.sin(time*.14);
   grid.visible=spread>.016;
   grid.scale.setScalar(.1+.9*spread);
   if(!frozen)belt.rotation.y-=dt*.08;
   system.updateMatrixWorld();
   system.getWorldPosition(star);
   const scale=system.scale.x;
   inspect=T.MathUtils.damp(inspect,zoomIdx<0?0:1,6,dt);
   if(!grid.visible)return;
   inv.copy(grid.matrixWorld).invert();
   for(let i=0;i<8;i++){
     const p=planets[i],ring=tracks[i],shine=glints[i];
     if(!frozen&&grab!==i&&zoomIdx!==i){
       angles[i]=(angles[i]+dt*(rates[i]+impulses[i]))%TAU;
       impulses[i]*=Math.exp(-1.95*dt);
     }
     const a=angles[i],r=orbitRadius[i];
     const ease=smooth(spread,.04+.041*i,.65+.05*i);
     const l=lit[i]=Math.max(0,lit[i]-dt*.72);
     const highlight=hover===i||grab===i||zoomIdx===i;
     ring.material.uniforms.angle.value=a;
     ring.material.uniforms.level.value=highlight?.92:l;
     ring.material.uniforms.fade.value=ease*(zoomIdx===-1?1:.42);
     ring.scale.setScalar(r);
     target.set(r*Math.cos(a),0,r*Math.sin(a));
     let size=sizes[i]*Math.max(.0001,ease)*(1+l*.22);
     if(grab===i&&hold){
       target.copy(hold).applyMatrix4(inv);
       size=Math.min(.14/scale,Math.max(size,.059/Math.max(.1,scale)));
     }else if(i===zoomIdx&&inspectAt){
       target.lerp(tmp.copy(inspectAt).applyMatrix4(inv),inspect);
       size=T.MathUtils.lerp(size,i===5?.135:.187,inspect);
     }
     if(!p.userData.placed||spread<.1){
       p.position.copy(target);p.userData.placed=true;
     } else p.position.lerp(target,1-Math.exp(-dt*(grab===i?28:11)));
     p.visible=ease>.001;
     p.scale.setScalar(T.MathUtils.damp(p.scale.x>0.5?size:p.scale.x,size,12,dt));
     p.updateMatrixWorld(true);
     p.getWorldPosition(world[i]);
     // Raking light for inspection. In orbit the physical sun remains the only key.
     if(zoomIdx===i || grab===i){
       keyLight.subVectors(viewer,world[i]).normalize();
       tmp.set(0,1,0).cross(keyLight);
       keyLight.multiplyScalar(.75).addScaledVector(tmp,-1.3);
       keyLight.y+=.62;keyLight.add(world[i]);
       if(zoomIdx===i)keyLight.lerp(star,1-inspect);
       p.userData.update(time,keyLight);
     }else p.userData.update(time,star);
     shine.visible=zoomIdx!==i&&(highlight||l>.01);
     if(shine.visible){
       shine.position.copy(p.position);shine.scale.setScalar(p.scale.x*(i===5?10:6.5));
       shine.material.uniforms.strength.value=Math.max(highlight?.92:0,l);
     }
   }
 }
 return {system,star,world,planets,render,poke,reset,setFocus};
}
