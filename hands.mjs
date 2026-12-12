import * as T from 'three';
import {names} from './cosmos.mjs';
const V=()=>new T.Vector3(), clamp=T.MathUtils.clamp;
const joints=['wrist','thumb-metacarpal','thumb-phalanx-proximal','thumb-phalanx-distal','thumb-tip'];
for(const finger of ['index','middle','ring','pinky']){
 for(const part of ['metacarpal','phalanx-proximal','phalanx-intermediate','phalanx-distal','tip'])joints.push(finger+'-finger-'+part);
}
const segment=[];
for(let start of [1,5,10,15,20]){
  segment.push(0,start);
  for(let i=start;i<start+(start===1?3:4);i++)segment.push(i,i+1);
}
function buildHand(scene){
 const group=new T.Group();scene.add(group);
 const g=new T.BufferGeometry(),coords=new Float32Array(75);
 g.setAttribute('position',new T.BufferAttribute(coords,3));g.setIndex(segment);
 const lines=new T.LineSegments(g,new T.LineBasicMaterial({color:0xffd89c,transparent:true,opacity:.55,depthWrite:false}));
 lines.frustumCulled=false;
 const beads=new T.InstancedMesh(new T.SphereGeometry(.0036,8,6),new T.MeshBasicMaterial({color:0xffe0af}),25);
 beads.frustumCulled=false;
 const tip=new T.Mesh(new T.SphereGeometry(.007,16,12),new T.MeshBasicMaterial({color:0xffcb69}));
 group.add(lines,beads,tip);
 group.visible=false;
 const m=new T.Matrix4(),js=joints.map(V),valid=[],palm=V(),pinch=V(),up=V(),velocity=V(),last=V();
 let prev=false;
 const hand={group,palm,pinch,tip:js[9],up,velocity,active:false,closed:false,down:false,open:false};
 hand.sample=(frame,ref,source,dt,mr)=>{
   const src=source?.hand;
   const lost=()=>{prev=hand.active=hand.closed=hand.down=hand.open=group.visible=false};
   if(!src||!frame.getJointPose)return lost();
   for(let i=0;i<25;i++){
     const space=src.get(joints[i]);
     const pose=space&&frame.getJointPose(space,ref);
     valid[i]=!!pose;
     if(pose){
       js[i].copy(pose.transform.position);
       if(i===0)up.set(0,-1,0).applyQuaternion(pose.transform.orientation);
     }
   }
   if(!valid[0]||!valid[9]||!valid[4]||!valid[11])return lost();
   velocity.copy(js[9]).sub(last).multiplyScalar(prev?1/Math.max(.007,dt):0).clampLength(0,2.8);
   last.copy(js[9]);prev=true;
   palm.lerpVectors(js[0],js[11],.59);
   pinch.lerpVectors(js[4],js[9],.5);
   const width=js[9].distanceTo(js[4]);
   const closed=width<(hand.closed?.041:.026);
   hand.down=!hand.closed&&closed;
   hand.closed=closed;
   hand.active=true;
   hand.open=!closed&&(js[9].distanceTo(js[0])>.106||valid[14]&&js[14].distanceTo(js[0])>.12);
   group.visible=true;
   lines.visible=beads.visible=!mr;
   tip.material.color.setHex(closed?0x8effed:0xffcb69);
   tip.position.copy(closed?pinch:js[9]);tip.scale.setScalar(closed?1.38:1.);
   if(!mr){
     for(let i=0;i<25;i++){
       const p=valid[i]?js[i]:palm;p.toArray(coords,i*3);
       beads.setMatrixAt(i,m.makeTranslation(p.x,p.y,p.z));
     }
     g.attributes.position.needsUpdate=beads.instanceMatrix.needsUpdate=true;
   }
 };
 return hand;
}
function buildCaption(scene){
 const canvas=document.createElement('canvas');canvas.width=1152;canvas.height=138;
 const context=canvas.getContext('2d'),map=new T.CanvasTexture(canvas);map.colorSpace=T.SRGBColorSpace;
 const panel=new T.Mesh(new T.PlaneGeometry(.57,.068),new T.MeshBasicMaterial({map,transparent:true,depthWrite:false,depthTest:false}));
 scene.add(panel);panel.visible=false;panel.renderOrder=99;
 let current='';
 return {panel,set(text){
   if(!text){panel.visible=false;return}
   panel.visible=true;
   if(text===current)return;
   current=text;
   context.clearRect(0,0,1152,138);context.font='500 43px "Microsoft YaHei",sans-serif';
   const w=Math.min(1150,context.measureText(text).width+106);
   context.fillStyle='rgba(6,12,27,.78)';context.beginPath();context.roundRect(576-w*.5,11,w,116,58);context.fill();
   context.textAlign='center';context.textBaseline='middle';context.fillStyle='#ffe9c4';context.fillText(text,576,70,1050);map.needsUpdate=true;
 }};
}
export function createHands(scene,cosmos,voice,report){
 const hands=[buildHand(scene),buildHand(scene)],label=buildCaption(scene);
 const head=V(),front=V(),facing=V(),mid=V(),system=cosmos.system,to=V(),pointer=V();
 const base=V(),prevMid=V(),follow=V(),hold=V(),direction=V(),hintOffset=V(),v=V(),spin=V(),rot=new T.Quaternion();
 let stage,t,age,heat,spread,anchor,igniteTimer,pairTimer,lastSeen,sunCooldown,grab,owner;
 let resizing,baseline,startSize,desired,selected,notice,until,hitCooldown,activated,waitTogether,latePalm;
 const state={spread:0,heat:0,hover:-1,grab:-1,hold,viewer:head};
 function phase(p){
   stage=p;document.body.dataset.phase=p;age=0;
 }
 function begin(){
   t=age=heat=spread=igniteTimer=pairTimer=lastSeen=sunCooldown=hitCooldown=0;
   waitTogether=latePalm=false;
   owner=grab=anchor=-1;selected=-1;notice='';until=0;activated=false;
   resizing=false;desired=.31;system.scale.setScalar(.31);
   system.rotation.set(0,0,0);cosmos.reset();phase('seed');
 }
 function end(){
   for(const h of hands)h.group.visible=false;
   label.panel.visible=false;document.body.dataset.phase='desktop';
 }
 function tell(s,n=2){notice=s;until=t+n}
 function open(){
   phase('system');desired=.335;grab=owner=-1;resizing=false;sunCooldown=t+1.15;
   if(hands.every(h=>h.active)){
     to.copy(mid).addScaledVector(facing,.095);
     to.y+=.105;
   }else{to.copy(head).addScaledVector(facing,.56);to.y-=.105}
   cosmos.poke(-1);voice.play(9);report('expanded');
 }
 function strike(i,k){
   if(i<0||t<hitCooldown)return;
   hitCooldown=t+.32;selected=i;voice.play(i);cosmos.poke(i,k);report('touch');tell(names[i]+'   ·   捏住它，拿近看',1.55);
 }
 function choose(source,frame,ref){
   report('select');
   if(!activated||source?.hand&&t-lastSeen<.23||hands.some(h=>h.active))return;
   if(stage!=='system'){open();return}
   const ray=source?.targetRaySpace&&frame?.getPose(source.targetRaySpace,ref);
   if(ray){pointer.copy(ray.transform.position);direction.set(0,0,-1).applyQuaternion(ray.transform.orientation)}
   else {pointer.copy(head);direction.copy(front)}
   let best=.13,index=-1;
   cosmos.world.forEach((p,i)=>{
     v.copy(p).sub(pointer);
     const d=v.length();if(d<.001)return;
     const score=1-direction.dot(v.normalize());
     if(score<best){best=score;index=i}
   });
   if(index>=0)strike(index,1);
 }
 function update(frame,ref,pose,dt,mr){
   t+=dt;age+=dt;
   const p=pose.transform;
   head.copy(p.position);rot.copy(p.orientation);
   front.set(0,0,-1).applyQuaternion(rot);
   if(!activated){
     facing.copy(front).setY(0).normalize();if(!facing.lengthSq())facing.set(0,0,-1);
     to.copy(head).addScaledVector(facing,.52);to.y-=.11;
     system.position.copy(to);activated=true;
     system.rotation.set(.175,Math.atan2(-facing.x,-facing.z),0,'YXZ');
   }
   const sources=frame.session.inputSources;
   let right=null,left=null;
   for(const src of sources)if(src.hand){if(src.handedness==='left')left=src;else right=src}
   // Some runtimes place idle hands here and expose only pinches via inputSources.
   if(frame.session.trackedSources)for(const src of frame.session.trackedSources){
     if(src.hand){if(src.handedness==='left')left=src;else right=src}
   }
   hands[0].sample(frame,ref,left,dt,mr);hands[1].sample(frame,ref,right,dt,mr);
   const both=hands.every(h=>h.active);
   const any=both||hands[0].active||hands[1].active;
   if(any){lastSeen=t;report('hands')}
   const h0=hands[0],h1=hands[1];
   if(h0.closed||h1.closed)report('pinch');
   if(both)mid.lerpVectors(h0.palm,h1.palm,.5);
   if(stage==='seed'||latePalm){
     const idx=hands.findIndex(h=>h.open);
     igniteTimer=idx>=0?igniteTimer+dt:0;
     if(latePalm&&(h0.closed||h1.closed||age>16))latePalm=false;
     if((stage==='seed'||latePalm)&&idx>=0&&igniteTimer>(latePalm?.44:.17)){
        latePalm=false;anchor=idx;phase('palm');voice.play(8);cosmos.poke(-1);report('ignition');
     }else if(stage==='seed'&&t-lastSeen>10){
        open();latePalm=true;
     }else if(stage==='seed'&&age>1.3&&(h0.down||h1.down)){
        anchor=h0.down?0:1;phase('palm');voice.play(8);cosmos.poke(-1);report('ignition');
     }
   }
   if(stage==='palm'){
     if(!hands[anchor]?.active&&any)anchor=h0.active?0:1;
     const h=hands[anchor];
     if(h?.active){
       to.copy(h.palm).addScaledVector(h.up,.012);to.y+=.087;
     }
     if(!both||h0.palm.distanceTo(h1.palm)<.24)waitTogether=false;
     if(both&&!waitTogether){
       const d=h0.palm.distanceTo(h1.palm);
       pairTimer=d>.29?pairTimer+dt:0;
       if(pairTimer>.31&&age>.65)open();
     }else pairTimer=0;
     if(stage==='palm'&&(h?.down&&age>.78||t-lastSeen>4.5))open();
   }
   state.hover=-1;
   if(stage==='system'){
     const bothPinch=both&&h0.closed&&h1.closed;
     if(bothPinch&&age>.5){
       const d=h0.pinch.distanceTo(h1.pinch);
       follow.lerpVectors(h0.pinch,h1.pinch,.5);
       if(!resizing){
         resizing=true;baseline=Math.max(.09,d);startSize=desired;
         base.copy(to);prevMid.copy(follow);grab=owner=-1;
       }
       desired=clamp(startSize*d/baseline,.16,1.5);
       if(Math.abs(d-baseline)>.03)report('resize');
       to.copy(base).add(follow).sub(prevMid);
       sunCooldown=t+.6;
     }else{
       if(resizing){resizing=false;sunCooldown=t+.6;tell('松开双手，星系留在这里',1.4)}
       if(grab>=0){
         const h=hands[owner];
         if(!h.active||!h.closed){
           cosmos.poke(grab,.4);report('return');grab=owner=-1;hitCooldown=t+.4;
         }else hold.copy(h.pinch);
       }
       if(grab===-1&&age>.75){
         for(let side=0;side<2;side++){
           const h=hands[side];if(!h.active)continue;
           pointer.copy(h.closed?h.pinch:h.tip);
           let closest=Infinity,index=-1;
           cosmos.world.forEach((pos,i)=>{
             const dist=pointer.distanceTo(pos)-cosmos.planets[i].scale.x*system.scale.x;
             if(dist<closest){closest=dist;index=i}
           });
           const solarDist=pointer.distanceTo(system.position);
           if(h.down&&solarDist<system.scale.x*.10+.029&&t>sunCooldown&&closest>.012){
             anchor=side;phase('palm');pairTimer=0;lastSeen=t;desired=.31;voice.play(8);waitTogether=both;
             tell('合拢双手，再慢慢拉开',1.6);sunCooldown=t+1;break;
           }
           if(closest<.05){
             state.hover=index;
             if(h.down){
               grab=index;owner=side;hold.copy(pointer);
               voice.play(index);report('grab');break;
             }
             if(!h.closed&&closest<.018&&t>=hitCooldown){
                spin.copy(cosmos.world[index]).sub(system.position).normalize();
                const speed=h.velocity.z*spin.x-h.velocity.x*spin.z;
                if(selected!==index||Math.abs(speed)>.16){
                  strike(index,clamp(speed*3.1,-2,2)||.25);
                }
             }
           }
         }
       }
     }
   }
   // The last valid position survives optical tracking loss.
   const gain=1-Math.exp(-dt*(stage==='palm'?16:10));
   if(to.distanceTo(head)<.25){
     v.subVectors(to,head);
     if(v.lengthSq()<1e-6)v.copy(facing);
     to.copy(head).addScaledVector(v.normalize(),.25);
   }
   system.position.lerp(to,gain);
   system.scale.setScalar(T.MathUtils.damp(system.scale.x,desired,9,dt));
   heat=T.MathUtils.damp(heat,stage==='seed'?.06:1,5,dt);
   spread=T.MathUtils.damp(spread,stage==='system'?1:0,3.8,dt);
   state.spread=spread;state.heat=heat;state.grab=grab;
   if(spread>.9&&pose.views.length===2)report('stereo-solar');
   let text='';
   if(stage==='seed')text=age>5?'伸出手，或轻轻捏合一次':'摊开手掌，托起一颗太阳';
   else if(stage==='palm')text=waitTogether?'合拢双手，再慢慢拉开':age<4?'双手慢慢分开，展开星系':'也可以单手捏合，展开星系';
   else if(resizing)text='双手捏合，拉伸或移动星系';
   else if(grab>=0)text=names[grab]+'   ·   松手放回轨道';
   else if(until>t)text=notice;
   else if(state.hover>=0)text=names[state.hover]+'   ·   捏住近观';
   else if(age<4.8)text='指尖轻碰行星，捏住可以拿起';
   else if(age<9.5)text='双手同时捏合，缩放或移动星系';
   else if(age<13)text='捏住太阳，收回掌心';
   label.set(text);
   if(text){
     hintOffset.set(0,-.32,-.91).applyQuaternion(rot).add(head);
     label.panel.position.copy(hintOffset);label.panel.quaternion.copy(rot);
     label.panel.rotateX(-.31);
   }
   return state;
 }
 return {begin,end,update,choose};
}
