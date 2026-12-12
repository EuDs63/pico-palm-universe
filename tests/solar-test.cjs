// Smoke test for the offline release. Only the XR device is simulated. Chrome
// executes the real WebGL draws in two viewports using the app's own shaders.
// Run: node tests/solar-test.cjs [path/to/掌中宇宙.html]
const assert = require('node:assert/strict');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const {existsSync} = require('node:fs');
const {chromium} = require('playwright');
const file = path.resolve(process.argv[2] || path.join(__dirname, '..', '掌中宇宙.html'));
const chrome = process.env.CHROME_PATH || 'C:/Program Files/Google/Chrome/Application/chrome.exe';

function headset() {
  const size = 224;
  const trace = window.xrTrace = {
    mode: null, poses: 0, views: [0,0], frames: [], jointReads: {left:0, right:0},
    phases: [], desktopDraws: 0, ended: false, done: false, errors: []
  };
  const proto = WebGL2RenderingContext.prototype;
  proto.makeXRCompatible = async function() {};
  Object.defineProperty(window, 'XRWebGLBinding', {value: undefined});
  Object.defineProperty(window, 'XRWebGLLayer', {value: class {
    constructor(session, context) {
      this.framebuffer = null;
      this.framebufferWidth = size*2;
      this.framebufferHeight = size;
      this.context = context;
      this.fixedFoveation = 0;
    }
    getViewport(view) {
      const eye = view.eye === 'right' ? 1 : 0;
      trace.views[eye]++;
      return {x: eye*size, y: 0, width: size, height: size};
    }
  }});

  let counts;
  for (const name of ['drawArrays','drawElements','drawArraysInstanced','drawElementsInstanced']) {
    const draw = proto[name];
    proto[name] = function(...args) {
      if (this.canvas.id === 'universe') {
        if (counts) {
          const [x,y,w,h] = this.getParameter(this.VIEWPORT);
          if ((x === 0 || x === size) && !y && w===size && h===size) counts[x/size]++;
        } else if (trace.ended) trace.desktopDraws++;
      }
      return draw.apply(this, args);
    };
  }

  function inspect(gl, sample) {
    const pixels = new Uint8Array(size*size*8);
    gl.readPixels(0, 0, 2*size, size, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    const error = gl.getError();
    if (error) trace.errors.push('gl.getError = ' + error);
    const peak = [0,0], floor = [765,765];
    let changed=0, clear=0, solid=0;
    for (let y=0;y<size;y++) for (let x=0;x<size;x++) {
      const offset = 4*(2*size*y+x);
      let left;
      for (let e=0;e<2;e++) {
        const p = offset+4*e*size;
        const light = pixels[p]+pixels[p+1]+pixels[p+2];
        if (!e) left = light;
        else if (Math.abs(left-light)>6) changed++;
        if (pixels[p+3]<12) clear++;
        if (pixels[p+3]>64) solid++;
        peak[e]=Math.max(peak[e],light);
        floor[e]=Math.min(floor[e],light);
      }
    }
    return {sample, phase:document.body.dataset.phase, draws:counts, contrast:peak.map((v,i)=>v-floor[i]),
      changed, transparentPct:Math.round(100*clear/(2*size*size)), solid};
  }

  // The wrist points along -Z. Rotating 180° around Z puts the palms upward.
  function transform(x,y,z,palm=false) {
    const s = palm ? -1 : 1;
    return {position:{x,y,z,w:1}, orientation:{x:0,y:0,z:+palm,w:+!palm},
      matrix:Float32Array.of(s,0,0,0, 0,s,0,0, 0,0,1,0, x,y,z,1)};
  }
  function handSource(side) {
    const hand = new Map();
    const finger = (name, x, lengths) => {
      const bones = ['metacarpal','phalanx-proximal','phalanx-intermediate','phalanx-distal','tip'];
      if (name==='thumb') bones.splice(2,1);
      lengths.forEach((z,i)=>{
        const jointName=name+'-'+bones[i];
        hand.set(jointName,{side,jointName,x,z});
      });
    };
    hand.set('wrist',{side,jointName:'wrist',x:0,z:0});
    finger('thumb',          .060,[.022,.042,.069,.094]);
    finger('index-finger',   .026,[.040,.078,.119,.142,.161]);
    finger('middle-finger',  .000,[.038,.080,.127,.153,.173]);
    finger('ring-finger',   -.021,[.035,.077,.121,.144,.163]);
    finger('pinky-finger',  -.040,[.030,.067,.103,.122,.139]);
    return {hand, handedness:side, targetRayMode:'tracked-pointer', targetRaySpace:{},
      profiles:['generic-hand-select'], gamepad:null};
  }
  const leftHand=handSource('left'), rightHand=handSource('right');
  class Session extends EventTarget {
    constructor(mode) {
      super();
      this.renderState = {depthNear:.1, depthFar:1000};
      this.late=mode==='immersive-ar';
      this.inputSources = this.late?[]:[rightHand];
      this.trackedSources=[];
      this.enabledFeatures = ['local','viewer','hand-tracking'];
      this.environmentBlendMode = mode==='immersive-ar' ? 'alpha-blend' : 'opaque';
      this.visibilityState='visible';
      this.frameRate=90;
      this.supportedFrameRates=new Float32Array([90]);
      trace.blend=this.environmentBlendMode;
      this.start=performance.now();
      this.number=0;
      this.stage=0;
      this.age=0;
    }
    updateRenderState(next) { Object.assign(this.renderState,next); }
    async requestReferenceSpace(type) {
      trace.reference=type;
      return this.reference=new EventTarget();
    }
    requestAnimationFrame(callback) {
      if(trace.ended||trace.done)return 0;
      return requestAnimationFrame(()=>{
        if(trace.ended||trace.done)return;
        const time=this.start+120*(++this.number);
        const {depthNear:n,depthFar:f,baseLayer}=this.renderState;
        const projectionMatrix=Float32Array.of(
          1,0,0,0, 0,1,0,0, 0,0,(f+n)/(n-f),-1, 0,0,2*f*n/(n-f),0
        );
        const pose={transform:transform(0,0,0),views:['left','right'].map((eye,i)=>({
          eye, projectionMatrix, transform:transform(i===0?-.032:.032,0,0)
        }))};
        const a=this.age++;
        if(this.late&&this.stage===0&&a===88)this.trackedSources=[rightHand];
        if(this.stage===1 && !a){
          if(this.late)this.trackedSources=[rightHand,leftHand];
          else {
          this.inputSources=[rightHand,leftHand];
          this.dispatchEvent(Object.assign(new Event('inputsourceschange'),{added:[leftHand],removed:[]}));
          }
        }
        const half=[.075,.075+.155*Math.min(1,a/12),.230+.115*Math.min(1,Math.max(0,(a-4)/12)),.345][this.stage];
        const closing=this.stage===2;
        const frame={session:this,predictedDisplayTime:time,
          getViewerPose:ref=>{
            if(ref!==this.reference)throw Error('Wrong reference space');
            trace.poses++;
            return pose;
          },
          getPose:()=>null,
          getJointPose:joint=>{
            if(!joint)throw Error('Unknown WebXR hand joint');
            trace.jointReads[joint.side]++;
            const s=joint.side==='right'?1:-1;
            let {x,z}=joint;
            if(joint.jointName==='thumb-tip') {
              x=closing?.041:.068;
              z=closing?.161:.105;
            }
            return {transform:transform(s*(half+x),-.15,-.45-z,true),radius:.009};
          }
        };
        counts=[0,0];
        try {
          callback(time,frame);
          const phase=document.body.dataset.phase;
          if(phase!==trace.phases.at(-1))trace.phases.push(phase);
          const advance = [
            phase==='palm'&&a>=(this.late?104:12),
            phase==='system'&&a>=32,
            a>=22,
            a>=8
          ][this.stage];
          if(advance || a>=120) {
            const sample=['open palm','both hands spread','both pinches spread','release'][this.stage];
            trace.frames.push(inspect(baseLayer.context,sample));
            if(!advance)trace.errors.push('Gesture timed out: '+sample+', got phase '+phase);
            this.age=0;
            this.stage++;
            if(this.stage>=4 || !advance)trace.done=true;
          }
        } finally { counts=null; }
      });
    }
    cancelAnimationFrame(id) {cancelAnimationFrame(id);}
    async end() {
      if(trace.ended)return;
      trace.ended=true;
      this.dispatchEvent(new Event('end'));
    }
  }
  const xr = new EventTarget();
  xr.isSessionSupported=async mode=>['immersive-ar','immersive-vr'].includes(mode);
  xr.requestSession=async (mode,config={})=>{
    trace.mode=mode;
    trace.features=[...(config.requiredFeatures||[]),...(config.optionalFeatures||[])];
    trace.phases.push(document.body.dataset.phase);
    return window.emulatedSession=new Session(mode);
  };
  Object.defineProperty(navigator,'xr',{value:xr});
}

async function checkMode(browser,mode){
  const page=await browser.newPage({viewport:{width:800,height:500}});
  page.setDefaultTimeout(45000);
  const errors=[];
  page.on('pageerror',err=>errors.push(err.stack||err.message));
  page.on('console',msg=>{if(msg.type()==='error')errors.push(msg.text())});
  const size=()=>page.locator('#universe').evaluate(el=>[el.width,el.height]);
  try {
    await page.addInitScript(headset);
    await page.goto(pathToFileURL(file).href);
    const before=await size();
    await page.locator('#'+mode).click();
    await page.waitForFunction(()=>xrTrace.done||document.querySelector('dialog[open]'));
    const trace=await page.evaluate(()=>window.xrTrace);
    assert.equal(trace.mode,'immersive-'+mode);
    assert(trace.features.includes('hand-tracking'),'App must request articulated hands');
    assert(trace.poses>4 && trace.views.every(n=>n>4));
    assert(trace.jointReads.left>0 && trace.jointReads.right>0,'Both hands should be sampled');
    assert.deepEqual(trace.errors,[]);
    assert.equal(trace.frames.length,4);
    for(const shot of trace.frames) {
      assert(shot.draws.every(n=>n>0),'Both eyes must draw');
      assert(shot.contrast.every(n=>n>20),'The scene must be visible');
      assert(shot.changed>32,'Left and right pixels must differ');
      if(mode==='ar')assert(shot.transparentPct>1,'AR requires areas of clean transparency for passthrough');
    }
    assert(trace.phases.includes('palm')&&trace.phases.includes('system'));
    if(mode==='ar')assert(trace.phases.indexOf('system')<trace.phases.indexOf('palm'),'Late hand must recover after automatic expansion');
    await page.evaluate(()=>window.emulatedSession.end());
    await page.waitForFunction(()=>xrTrace.ended&&xrTrace.desktopDraws>0);
    assert.deepEqual(await size(),before,'Restore desktop canvas');
    assert.deepEqual(errors,[]);
    console.log(JSON.stringify({mock:'SwiftShader',...await page.evaluate(()=>window.xrTrace)}));
  } catch(error) {
    console.error({mode,errors,trace:JSON.stringify(await page.evaluate(()=>window.xrTrace).catch(()=>null))});
    throw error;
  } finally {await page.close();}
}

(async()=>{
  assert(existsSync(file),'Build the app first: '+file);
  const browser=await chromium.launch({
    executablePath:existsSync(chrome)?chrome:undefined,headless:true,
    args:['--disable-background-networking','--use-angle=swiftshader','--enable-unsafe-swiftshader']
  });
  try {for(const mode of ['ar','vr'])await checkMode(browser,mode);}
  finally {await browser.close();}
})().catch(error=>{console.error(error);process.exitCode=1});
