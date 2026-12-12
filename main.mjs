import * as T from 'three';
import {createCosmos,names,latin} from './cosmos.mjs';
import {OrbitSound} from './voice.mjs';
import {createHands} from './hands.mjs';
const $=id=>document.getElementById(id);
const canvas=$('universe'),sound=new OrbitSound(),body=document.body;
const monitoring=location.hostname==='localhost'&&new URLSearchParams(location.search).has('check');
const sent=new Set();
function report(stage){
  if(!monitoring||sent.has(stage))return;
  sent.add(stage);
  fetch('/check?stage='+stage,{credentials:'omit',cache:'no-store'}).catch(()=>{});
}
report('boot');window.addEventListener('error',()=>report('error'));
function dialog(title,msg){
 $('loading').hidden=true;
 $('info').querySelector('h2').textContent=title;
 $('message').textContent=msg;
 if(!$('info').open)$('info').showModal();
}
$('help').onclick=()=>dialog('交互指南','在头显里\n伸出一只手，掌心朝上。恒星出现后，双手分开至肩宽。用指尖碰行星让它奏响，靠近后捏住可拿起，松手归位。双手同时捏合可以移动和缩放。捏住太阳可收回。\n\n在屏幕上\n拖动旋转，滚轮或双指缩放。选中下方星球近观，再点一次归位。空格暂停公转，M 控制声音。\n\n星体、距离和速度采用艺术化比例。');
$('device').onclick=()=>dialog('在 PICO 上体验','电脑上双击「启动掌中宇宙.cmd」，保持头显的 USB 调试连接。浏览器会自动打开作品，也可以在头显浏览器访问 http://localhost:8766/ 。\n\n如果浏览器支持透视，选择「房间 MR」。选择「星空 VR」可在星海中体验。');
const colors=['#aca595','linear-gradient(155deg,#c98e55,#ffd699,#cc8641)','radial-gradient(ellipse at 33% 31%,#cbdab4 6%,#589786 25%,#4187bd 36%,#195cb3 66%)','#e47848','repeating-linear-gradient(173deg,#d9a274 0px,#f2dbb4 3px,#ad6747 5px,#e4c8a5 7px)','#dbbd80','#97d8dc','#497ade'];
function main(){
 const renderer=new T.WebGLRenderer({canvas,alpha:true,antialias:true,powerPreference:'high-performance'});
 renderer.debug.onShaderError=(gl,p,v,f)=>{
   console.error('Shader failure',gl.getProgramInfoLog(p),gl.getShaderInfoLog(v),gl.getShaderInfoLog(f));report('shader-error')
 };
 report('webgl');renderer.setClearColor(0x000000,0);
 renderer.xr.enabled=true;renderer.xr.setReferenceSpaceType('local');
 renderer.xr.setFramebufferScaleFactor(.86);renderer.xr.setFoveation(.42);
 const cam=new T.PerspectiveCamera(40,1,.022,95);
 const scene=new T.Scene(),cosmos=createCosmos(scene),hands=createHands(scene,cosmos,sound,report);
 const V=()=>new T.Vector3(),inspect=V(),temp=V();
 const clamp=T.MathUtils.clamp,damp=T.MathUtils.damp;
 let inXR=false,asking=false,mr=false,paused=false,quiet=false,audible=false,hidden=false;
 let scale=1,spin=0,tilt=.435,time=0,prev=0,birth=-1,highlight=-1,hover=-1;
 let dist=3.4,narrow=false,focal=700,frameCount=0,sceneReady=false;
 const buttons=[];
 function audioOn(){
   audible=true;
   sound.start().catch(()=>{report('audio-error');audible=false;updateSound()});
   updateSound();
 }
 function updateSound(){
   sound.setMuted(quiet);
   const off=!audible||quiet;
   $('mute').dataset.off=String(off);
   $('mute').title=off?'开启声音 (M)':'静音 (M)';
   $('mute').setAttribute('aria-label',off?'开启声音':'静音');
 }
 $('mute').onclick=()=>{if(!audible){quiet=false;audioOn()}else{quiet=!quiet;updateSound()}};
 function focus(i){
   highlight=i;cosmos.setFocus(i);
   $('detail').hidden=i<0;
   if(i>=0){
     $('detail').querySelector('strong').textContent=names[i];
     $('detail').querySelector('span').textContent=latin[i];
     if(!audible)audioOn();
     sound.play(i);cosmos.poke(i,0);
   }
   buttons.forEach((b,j)=>b.setAttribute('aria-pressed',String(j===i)));
 }
 function select(i){
   birth=-1;focus(highlight===i?-1:i);
 }
 for(let i=0;i<8;i++){
   const b=document.createElement('button');
   b.setAttribute('aria-pressed','false');b.title='近观'+names[i];
   const orb=document.createElement('span');orb.className='orb';orb.style.setProperty('--tone',colors[i]);
   b.append(orb,document.createTextNode(names[i]));$('dock').append(b);buttons.push(b);
   b.onclick=()=>select(i);b.onpointerenter=()=>hover=i;b.onpointerleave=()=>hover=-1;
 }
 $('back').onclick=()=>focus(-1);
 function motion(state){
   paused=state;$('motion').dataset.off=String(paused);
   $('motion').querySelector('span').textContent=paused?'继续公转':'暂停公转';
 }
 function reset(){
   scale=1;tilt=.435;spin=0;birth=-1;cosmos.reset();motion(false);
   cosmos.system.rotation.set(.435,0,.125,'ZXY');focus(-1);body.dataset.phase='desktop';
 }
 $('reset').onclick=reset;
 $('motion').onclick=()=>motion(!paused);
 $('preview').onclick=()=>{
   if(!audible)audioOn();reset();birth=0;sound.play(8);cosmos.poke(-1);
 };
 $('full').hidden=!document.fullscreenEnabled;
 $('full').onclick=async()=>{
   try{if(document.fullscreenElement)await document.exitFullscreen();else await document.documentElement.requestFullscreen()}
   catch{dialog('全屏不可用','可以改用浏览器的全屏菜单。')}
 };
 document.addEventListener('keydown',e=>{
   if(inXR||e.repeat||$('info').open)return;
   if(e.code==='Space'){e.preventDefault();motion(!paused)}
   if(e.code==='KeyM')$('mute').click();
   if(e.key==='Escape')focus(-1);
   if(e.code.startsWith('Digit')&&+e.key>0&&+e.key<9)select(+e.key-1);
 });
 function resize(){
   if(inXR||renderer.xr.isPresenting)return;
   const ratio=innerWidth/Math.max(innerHeight,1);
   narrow=ratio<=1;
   cam.aspect=ratio;
   renderer.setPixelRatio(Math.min(devicePixelRatio||1,1.7,2090/Math.max(innerWidth,innerHeight)));
   renderer.setSize(innerWidth,innerHeight,false);
   cam.near=.022;cam.far=95;cam.fov=40;
   cam.updateProjectionMatrix();focal=canvas.height*cam.projectionMatrix.elements[5]*.5;
   dist=(narrow?1.27:1.59)/Math.tan(Math.PI/9)/ratio;
   dist=Math.max(2.71,dist);
   cam.position.set(0,0,dist);cam.quaternion.identity();
   cam.updateMatrixWorld();
 }
 window.addEventListener('resize',resize);
 reset();resize();
 const touches=new Map();
 let downX=0,downY=0,pastGap=0,moved=false;
 function nearest(e){
   let dist=Infinity,idx=-1;
   const w=innerWidth,h=innerHeight;
   for(let i=0;i<8;i++){
     temp.copy(cosmos.world[i]).project(cam);
     const d=Math.hypot((temp.x+1)*w*.5-e.clientX,(1-temp.y)*h*.5-e.clientY);
     const hit=Math.max(18,cosmos.planets[i].scale.x*cosmos.system.scale.x*h*cam.projectionMatrix.elements[5]*.62/cosmos.world[i].distanceTo(cam.position));
     if(d<dist&&d<hit){idx=i;dist=d}
   }
   return idx;
 }
 canvas.onpointerdown=e=>{
   canvas.setPointerCapture(e.pointerId);touches.set(e.pointerId,new T.Vector2(e.clientX,e.clientY));
   moved=touches.size>1;downX=e.clientX;downY=e.clientY;pastGap=0;
   if(!audible)audioOn();
 };
 canvas.onpointermove=e=>{
   const old=touches.get(e.pointerId);
   if(!old){hover=nearest(e);canvas.style.cursor=hover>=0?'pointer':'grab';return}
   const dx=e.clientX-old.x,dy=e.clientY-old.y;
   old.set(e.clientX,e.clientY);
   if(Math.hypot(downX-e.clientX,downY-e.clientY)>5)moved=true;
   if(touches.size>=2){
     const [a,b]=touches.values(),gap=a.distanceTo(b);
     if(pastGap>5)scale=clamp(scale*gap/pastGap,.48,2.25);
     pastGap=gap;
   }else{
     spin-=dx*.008;tilt=clamp(tilt+dy*.006,-1.42,1.5);
     if(highlight>=0)cosmos.planets[highlight].rotation.y+=dx*.021;
   }
 };
 canvas.onpointerup=e=>{
   if(!moved){
     const idx=nearest(e);
     if(idx>=0)select(idx);
     else if(highlight>=0)focus(-1);
     else{cosmos.poke(-1);sound.play(8)}
   }
   touches.delete(e.pointerId);
 };
 canvas.onpointercancel=e=>touches.delete(e.pointerId);
 canvas.onpointerleave=()=>hover=-1;
 canvas.onwheel=e=>{e.preventDefault();scale=clamp(scale*Math.exp(-e.deltaY*.001),.48,2.25)};
 const supported={vr:false,ar:false};
 for(const mode of ['ar','vr']){
   const button=$(mode);
   button.onclick=()=>enter(mode);
   const respond=ok=>{
     supported[mode]=ok;button.hidden=!ok;
     $('device').hidden=supported.ar||supported.vr;
     $('vr').classList.toggle('primary',!supported.ar);
     report(mode+(ok?'-ready':'-none'));
   };
   if(navigator.xr&&window.isSecureContext)navigator.xr.isSessionSupported('immersive-'+mode).then(respond).catch(()=>respond(false));
   else respond(false);
 }
 function visibility(off){
    hidden=off;prev=0;
    if(!audible)return;
    if(off)sound.pause();else sound.resume().catch(()=>report('audio-error'));
 }
 document.addEventListener('visibilitychange',()=>{if(!inXR&&!asking)visibility(document.hidden)});
 canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();report('context-lost')});
 canvas.addEventListener('webglcontextrestored',()=>location.reload());
 async function enter(mode){
   if(inXR||asking)return;
   asking=true;let session;
   try{
     const promise=navigator.xr.requestSession('immersive-'+mode,{optionalFeatures:['hand-tracking','tracked-sources']});
     audioOn();
     session=await promise;
     mr=mode==='ar'&&session.environmentBlendMode!=='opaque';
     if(mode==='ar'&&!mr){
       await session.end();session=null;
       dialog('本次会话没有房间透视','头显返回了不透明画面。请改用「星空 VR」体验，或检查浏览器的混合现实权限。');return;
     }
     session.addEventListener('visibilitychange',()=>visibility(session.visibilityState==='hidden'));
     session.addEventListener('select',e=>{if(inXR)hands.choose(e.inputSource,e.frame,renderer.xr.getReferenceSpace())});
     await renderer.xr.setSession(session);
     inXR=true;prev=0;frameCount=0;hidden=false;paused=false;
     sent.clear();
     renderer.setClearColor(0x000000,mr?0:1);
     hands.begin();report(mode);report(session.environmentBlendMode);report('immersive');
   }catch(e){
     report('failed');console.warn(e);
     if(session)await session.end().catch(()=>{});
     dialog('未能进入'+(mode==='ar'?'房间 MR':'星空 VR'),'请确认头显已佩戴，并允许浏览器访问沉浸式内容。'+(mode==='ar'?'也可以尝试「星空 VR」。':'')+'\n\n'+e.message);
   }finally{asking=false}
 }
 renderer.xr.addEventListener('sessionend',()=>{
   inXR=hidden=mr=false;prev=0;hands.end();renderer.setClearColor(0x000000,0);
   resize();reset();report('ended');
 });
 const desktop={viewer:cam.position,inspectAt:inspect,grab:-1,desktop:true};
 function loop(now,frame){
   if(hidden||inXR&&!frame)return;
   const dt=prev?clamp((now-prev)*.001,0,.125):0;prev=now;time+=dt;
   let state,fx=focal;
   if(inXR){
     const ref=renderer.xr.getReferenceSpace(),pose=frame.getViewerPose(ref);
     if(!pose)return;
     state=hands.update(frame,ref,pose,dt,mr);
     const eye=renderer.xr.getCamera().cameras[0];
     if(eye)fx=Math.abs(eye.projectionMatrix.elements[5])*eye.viewport.w*.5;
     if(pose.views.length===2&&++frameCount===5)report('stereo');
   }else{
     const g=cosmos.system;
     const width=2*dist/cam.projectionMatrix.elements[0],height=width/cam.aspect;
     g.position.set(narrow?0:width*.115,narrow?-.012*height:.022*height,0);
     g.scale.setScalar(damp(g.scale.x,scale,11,dt));
     g.rotation.set(damp(g.rotation.x,tilt,15,dt),damp(g.rotation.y,spin,14,dt),.125,'ZXY');
     inspect.set(narrow?0:width*.077,height*.015,dist*.42);
     let heat=1,spread=1;
     if(birth>=0){
       const last=birth;birth+=dt;
       heat=T.MathUtils.smoothstep(birth,0,1.55);
       spread=T.MathUtils.smoothstep(birth,1.25,4.62);
       if(last<1.6&&birth>=1.6){cosmos.poke(-1);sound.play(9)}
       if(birth>5)birth=-1;
     }
     desktop.heat=heat;desktop.spread=spread;desktop.hover=hover;state=desktop;
   }
   cosmos.render({...state,dt,time,mr,frozen:paused,focalLength:fx});
   if(audible){
     const pan=state.grab>=0?cosmos.world[state.grab].x-state.viewer.x:cosmos.star.x-state.viewer.x;
     sound.update({time,expansion:state.spread,heat:state.heat,pan:clamp(pan,-1,1)});
   }
   renderer.render(scene,cam);
   if(!sceneReady){$('loading').hidden=true;report('scene');sceneReady=true}
 }
 renderer.setAnimationLoop((now,frame)=>{
   try{loop(now,frame)}
   catch(e){
     report(inXR?'xr-error':'error');
     console.error(e);
     if(inXR)renderer.xr.getSession()?.end().catch(()=>{});
     else renderer.setAnimationLoop(null);
     dialog('场景中断',e.message);
   }
 });
}
try{main()}catch(e){console.error(e);report('error');dialog('场景未能启动','请使用支持 WebGL 2 的浏览器并启用硬件加速。\n\n'+e.message)}
