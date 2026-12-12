import * as T from 'three';

// Maps are drawn once at startup. On the headset each fragment only needs
// a filtered texture lookup, phase lighting, and (on Earth) moving clouds.
const PI = Math.PI, TAU = PI * 2;
const { sin, cos, sqrt, abs, floor, min, max, exp } = Math;
const sat = x => min(1, max(0, x));
const mix = (a, b, f) => a + (b - a) * f;
function smooth(a, b, x) {
  const f = sat((x - a) / (b - a));
  return f * f * (3 - 2 * f);
}
function random(seed) {
  return () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296);
}
function field() {
  const rng = random(592723);
  const data = Float32Array.from({length: 256 * 256}, () => rng() - .5);
  return (u, v, w, h = w / 2) => {
    const x = u * w, y = v * h;
    const ix = floor(x), iy = floor(y);
    const u0 = ix & (w - 1) & 255, u1 = (ix + 1) & (w - 1) & 255;
    const v0 = (iy & 255) * 256, v1 = ((iy + 1) & 255) * 256;
    let a = x - ix, b = y - iy;
    a *= a * (3 - 2 * a);
    b *= b * (3 - 2 * b);
    return mix(mix(data[u0 + v0], data[u1 + v0], a), mix(data[u0 + v1], data[u1 + v1], a), b);
  };
}

function mapTexture(data, w, h, mono = false) {
  const map = new T.DataTexture(data, w, h, mono ? T.RedFormat : T.RGBAFormat);
  map.wrapS = T.RepeatWrapping;
  map.wrapT = T.ClampToEdgeWrapping;
  map.magFilter = T.LinearFilter;
  map.minFilter = T.LinearMipmapLinearFilter;
  map.generateMipmaps = true;
  if (!mono) map.colorSpace = T.SRGBColorSpace;
  map.needsUpdate = true;
  return map;
}

// Simplified coastlines in longitude/latitude. Broken into separate paths at
// the antimeridian. A roughness field introduces inlets between the vertices.
const continents = [
  [-17,14,-16,22,-5,36,10,37,12,33,20,32,31,31,36,22,44,11,51,12,49,5,42,-2,39,-12,35,-23,30,-32,18,-35,12,-21,13,-11,8,1,5,5,-8,5],
  [-10,36,-9,43,-2,44,-5,48,4,51,9,55,21,54,26,59,22,64,15,56,6,59,15,67,28,71,43,68,43,64,57,69,70,70,84,74,105,77,119,72,138,72,145,69,163,69,180,66,180,62,164,61,158,52,154,50,157,61,141,55,136,49,130,43,129,34,125,38,121,37,122,31,115,23,108,21,109,12,105,9,100,14,103,2,99,6,94,17,89,22,82,16,77,7,71,20,67,24,58,26,52,28,57,22,49,16,44,13,38,22,35,31,28,37,31,42,22,40,24,36,19,40,14,45,17,38,13,38,8,44,3,43,0,38],
  [-168,66,-159,71,-144,70,-130,71,-116,68,-106,70,-88,69,-94,62,-96,56,-81,51,-78,57,-77,63,-62,57,-56,51,-67,47,-70,42,-75,36,-80,32,-81,24,-85,29,-93,29,-98,22,-92,18,-87,22,-87,15,-80,9,-77,9,-80,6,-84,9,-90,14,-100,17,-106,22,-113,31,-116,29,-122,38,-124,42,-124,49,-131,54,-143,60,-153,58,-161,56,-170,61],
  [-81,9,-74,12,-68,11,-61,10,-49,1,-35,-6,-41,-21,-49,-27,-57,-33,-66,-48,-67,-55,-74,-52,-75,-42,-71,-30,-71,-19,-81,-6],
  [-73,79,-53,83,-30,83,-13,80,-23,70,-41,60,-47,61,-53,68,-60,76],
  [-83,74,-87,79,-67,82,-63,76,-75,73,-63,70,-69,63,-83,68],
  [-8,50,-5,55,-7,58,-3,59,2,52],[-11,52,-9,55,-6,55,-6,52],
  [-25,64,-15,67,-13,64,-19,63],[44,-13,50,-12,49,-22,44,-26],
  [130,31,134,33,141,41,146,44,142,37,138,34],
  [95,6,103,1,108,-6,102,-5],[108,2,117,7,118,-3,112,-4,108,-1],
  [106,-6,115,-7,114,-9,106,-8],[120,18,124,16,126,7,122,9],
  [131,-1,142,-2,151,-8,141,-9,136,-5],
  [112,-23,115,-19,123,-16,129,-12,137,-13,139,-17,143,-11,146,-17,153,-26,150,-36,144,-39,134,-34,127,-32,115,-35],
  [166,-46,173,-40,178,-38,175,-42,169,-47],
  [-180,-71,-144,-74,-105,-73,-83,-74,-63,-63,-58,-66,-61,-74,-24,-76,-10,-70,23,-70,60,-66,94,-66,120,-67,166,-72,175,-78,180,-78,180,-90,-180,-90],
];
function continentMask(w, h) {
  const mask = new Uint8Array(w*h);
  for (const points of continents) {
    for (let y = 0; y < h; y++) {
      const lat = 180 * ((y + .5) / h - .5), edges = [];
      for (let i = 0, j = points.length - 2; i < points.length; j = i, i += 2) {
        if ((points[i+1] > lat) === (points[j+1] > lat)) continue;
        const lon = mix(points[i], points[j], (lat - points[i+1]) / (points[j+1] - points[i+1]));
        edges.push(Math.round((lon / 360 + .5) * w));
      }
      edges.sort((a,b) => a-b);
      for (let i=0; i<edges.length; i+=2) mask.fill(1, y*w+edges[i], y*w+edges[i+1]);
    }
  }
  return mask;
}

// Stamp impact basins with a sunward rim and recessed floor.
function craterField(w,h,count){
  const rng = random(52);
  const height = new Float32Array(w*h);
  for (let i=0;i<count;i++) {
    const v=.035+.93*rng(), x0=w*rng(), y0=v*h;
    const k=max(.2,sin(PI*v)), r=1+.041*h*rng()**5;
    for(let y=max(0,floor(y0-r*1.3));y<min(h,y0+r*1.3);y++) {
      for(let x=floor(x0-r*1.3/k);x<x0+r*1.3/k;x++) {
        const dx=(x-x0)*k/r, dy=(y-y0)/r, d=dx*dx+dy*dy;
        if(d>1.65)continue;
        const a=exp(-10*(d-1)*(d-1));
        height[(x&(w-1))+y*w]+=a*(.35-.78*dy+.52*dx) - (1-smooth(.52,1,d))*(.22-.36*dy);
      }
    }
  }
  return height;
}

function drawWorld(kind, noise){
  const w = [256,256,512,256,512,512,256,256][kind], h=w/2;
  const rgb=new Uint8ClampedArray(w*h*4);
  const climate=kind===2?continentMask(w,h):null;
  const vapor=kind===2?new Uint8ClampedArray(w*h):null;
  const craters=(kind===0 || kind===3)?craterField(w,h,kind===0?460:115):null;
  const rng=random(kind+3721);
  for(let y=0;y<h;y++){
    const v=(y+.5)/h, lat=(v-.5)*PI, pole=abs(lat);
    for(let x=0;x<w;x++){
      const u=(x+.5)/w, i=y*w+x;
      const n1=noise(u,v,8), n2=noise(u-.057*n1,v+.079*n1,16);
      const n3=noise(u+.018*n2,v-.03*n2,32);
      const n4=noise(u,v,64), n5=noise(u,v,128);
      const n=n1+.58*n2+.35*n3+.21*n4+.12*n5;
      const grain=(rng()-.5)*.15;
      let r,g,b,a=255;
      if(kind===0) {
        const c=148+64*n+79*craters[i]+46*n5+122*grain;
        r=c+7;g=c;b=c-6-22*n2;
      }else if(kind===1) {
        const m=v+n1*.08+n2*.028+n3*.015+.05*sin(u*TAU*2+v*6);
        const f=.47+.6*noise(u,m,8,32)+.27*noise(u,m,16,72)+.28*n+.04*sin(m*145);
        r=203+66*f;g=122+104*f;b=58+93*f;
      }else if(kind===2){
        const ix=(x+Math.round(3*n3+2*n4+n5))&(w-1);
        const iy=min(h-1,max(0,y+Math.round(3*n4+1.5*n5)));
        const land=climate[ix+iy*w];
        const frost=smooth(1.08,1.32,pole+.18*n);
        if(land){
          const desert=(1-smooth(.08,.25,abs(pole-.44+.11*n2)))*(.36+.64*smooth(.19,.51,u));
          const mtn=smooth(.18,.68,n2+n3*.5+.7*n4);
          const dry=sat(desert+.31*mtn+.19*n);
          r=65+dry*151+29*n5;g=118+dry*62+28*n+20*n5;b=64+dry*42+36*mtn+8*n;
          // Store sparse night lights in alpha; suppress them under ice caps.
          const city=noise(u,v,64)+.34*n4+.16*n5;
          a=150+104*smooth(.08,.36,city)*rng()**3*(1-frost);
        }else{
          const shelf=climate[(ix+2)%w+iy*w]||climate[(ix+w-2)%w+iy*w]||
            climate[ix+min(h-1,iy+2)*w]||climate[ix+max(0,iy-2)*w];
          const wave=.5+.65*n+.14*n4;
          r=10+wave*11;g=48+wave*51+47*shelf;b=104+wave*66+24*shelf;
          a=0;
        }
        r=mix(r,228,frost);g=mix(g,242,frost);b=mix(b,250,frost);
        if(frost>.5)a=150;
        const cu=u+.041*n2+.018*n3, cv=v+.12*n1+.04*n2;
        const clouds=.79*noise(cu,cv,16,21)+.36*noise(cu,cv,64,48)+.21*n5+grain;
        vapor[i]=242*smooth(.004,.45,clouds+.14*frost);
      }else if(kind===3){
        const basin=smooth(.08,.49,n1+n3*.46-.36*n2);
        const fault=lat+.218+.097*n3+.049*n4+.053*sin(42*u);
        const canyon=(1-smooth(.018,.065,abs(fault)))*(1-smooth(.042,.113,abs(u-.326)));
        const m=.56+.74*n+.28*n4+.34*craters[i]+grain-.62*basin-.47*canyon;
        const ice=smooth(1.13,1.37,pole+.22*n);
        r=mix(134+119*m,238,ice);g=mix(59+80*m,216,ice);b=mix(39+56*m,202,ice);
      }else if(kind===4){
        // Stretched turbulent belts deflect around the Red Spot.
        const dx=(u-.51)*TAU*.94, dy=lat+.36;
        const q=sqrt((dx/.295)**2+(dy/.148)**2);
        const dev=dy*exp(-q*q*.43)*1.95;
        const wavy=lat+.041*n1+.026*n2+.019*n3+.008*n4+dev;
        const latNoise=noise(u,wavy,8,14)+.3*noise(u,wavy,64,55);
        const bands=.37*sin(21*wavy-.4)+.24*cos(43*wavy)+.19*sin(65*wavy+.5)+
          .105*sin(127*wavy+1.7*n2)+.47*latNoise;
        const belt= .78*exp(-270*(wavy-.18)**2)+.77*exp(-190*(wavy+.26)**2);
        const f=sat(.72+.48*bands-.62*belt+.08*n4+.18*grain-.47*smooth(.5,1.55,pole));
        r=151+106*f;g=76+156*f;b=49+154*f;
        if(q<1.65){
          const spiral=q+.064*sin(1.7*Math.atan2(dy,dx)+9*q)+.078*n4;
          const spot=1-smooth(.89,1.02,spiral);
          const halo=1-smooth(.94,1.41,q);
          const stria=11*sin(spiral*28)+8*n3;
          r=mix(mix(r,255,halo),202+stria,spot);
          g=mix(mix(g,218,halo),78+stria+31*q,spot);
          b=mix(mix(b,180,halo),42+stria+32*q,spot);
        }
      }else if(kind===5){
        const f= .52+.22*cos(17*lat+.09*n1)+.13*sin(42*lat)+.05*sin(126*lat)+
          .08*n3+.12*n1-.6*smooth(.2,1.44,pole);
        r=213+42*f;g=169+60*f;b=114+68*f;
      }else if(kind===6){
        const f=.64+.045*cos(32*lat)+.17*n1+.032*n4-.54*smooth(.0,1.5,pole);
        r=92+69*f;g=175+56*f;b=186+58*f;
      }else{
        const p=lat+.06*n1+.016*n2;
        const spot=exp(-((u-.52)**2*1850+(p+.32)**2*117));
        const streak=smooth(.82,1,cos(32*p)) * smooth(.11,.41,n2);
        const f=.53+.11*cos(21*p)+.2*sin(7*p)+.081*n+.05*n4-.43*spot;
        r=29+42*f+65*streak;g=57+103*f+86*streak;b=164+100*f+39*streak;
      }
      const j=i*4;rgb[j]=r;rgb[j+1]=g;rgb[j+2]=b;rgb[j+3]=a;
    }
  }
  return {map:mapTexture(new Uint8Array(rgb.buffer),w,h),
    clouds:vapor?mapTexture(new Uint8Array(vapor.buffer),w,h,true):null};
}

const vertexShader = `
uniform vec3 sun;
varying vec3 normalW,eyeW,sunW,axisW;
varying vec2 coords;
void main(){
  vec4 loc = modelMatrix * vec4(position, 1.);
  normalW = mat3(modelMatrix)*normal;
  axisW = normalize(modelMatrix[1].xyz);
  vec3 delta = sun-modelMatrix[3].xyz;
  sunW = dot(delta,delta)<1.e-10 ? vec3(.5,.5,.7) : normalize(delta);
  eyeW = cameraPosition-loc.xyz;
  coords=uv;
  gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
}
`;
const baseFragment = `
varying vec3 normalW,eyeW,sunW,axisW;
varying vec2 coords;
uniform vec3 air;
uniform float density;
`;
const sphereFragment = baseFragment + `
uniform sampler2D surfaceMap,cloudMap,ringMap;
uniform int kind;
uniform float cloudShift;
void main(){
  vec3 N=normalize(normalW),V=normalize(eyeW),L=normalize(sunW);
  float d=dot(L,N);
  float rim=pow(1.-max(.0,dot(N,V)),3.);
  float lambert=smoothstep(-.17,.34,d)*(.24+.94*max(.0,d));
  vec4 base=texture2D(surfaceMap,coords);
  vec3 albedo=base.rgb;
  vec3 accent=vec3(0.);
  if(kind==2){
    vec2 cuv=coords+vec2(cloudShift,0.);
    float cloud=texture2D(cloudMap,cuv).r;
    float shadow=texture2D(cloudMap,cuv+vec2(.002,.0017)).r;
    albedo=mix(albedo*(1.-.41*shadow),vec3(1.,.975,.97),cloud);
    float glitter=pow(max(dot(reflect(-L,N),V),.0),54.);
    float sea=1.-step(.25,base.a);
    float lights=smoothstep(.688,.976,base.a)*(1.-smoothstep(-.4,.0,d));
    accent+=vec3(1.,.56,.21)*lights*.94*(1.-cloud);
    accent+=vec3(1.,.94,.73)*glitter*lambert*sea*(1.-cloud)*.51;
  } else if(kind==5) {
    float den=dot(L,axisW);
    float t=-dot(N,axisW)/(abs(den)<.001 ? .001 : den);
    float radius=length(N+L*t);
    if(t>0. && radius>1.17 && radius<2.25) {
      float occlusion=texture2D(ringMap,vec2((radius-1.17)/1.08,.5)).a;
      lambert*=1.-.64*occlusion;
    }
  }
  // A dim blue fill preserves the silhouette during crescent phases.
  float fill=.058+.086*max(0.,dot(N,vec3(-.25,.8,.54)));
  vec3 col=albedo*(fill*vec3(.78,.89,1.12)+lambert*vec3(1.09,1.02,.96))+accent;
  col+=air*density*rim*(.19+.93*smoothstep(-.54,.41,d));
  col+=vec3(1.,.81,.54)*rim*max(.0,d)*.21;
  gl_FragColor=vec4(col,1.);
  #include <colorspace_fragment>
}
`;
const airFragment=baseFragment+`
void main(){
  vec3 N=normalize(normalW), V=normalize(eyeW);
  float height=smoothstep(.0,.37,max(0.,-dot(N,V)));
  float dawn=smoothstep(-.65,.55,dot(N,sunW));
  gl_FragColor=vec4(air,density*height*height*(.17+.67*dawn));
  #include <colorspace_fragment>
}
`;

function rings(){
  const size=512, rgba=new Uint8ClampedArray(4*size), rng=random(852);
  for(let i=0;i<size;i++){
    const t=(i+.5)/size;
    const f=.65+.24*sin(22*t)+.087*sin(254*t)+.044*sin(137*t)+.2*(rng()-.5);
    const cassini=smooth(.685,.692,t)*(1-smooth(.735,.747,t));
    const encke=smooth(.903,.91,t)*(1-smooth(.913,.917,t));
    const gap=(1-.97*cassini)*(1-.9*encke);
    const a=smooth(.0,.07,t)*(1-smooth(.95,1.,t))*(.37+.59*smooth(.21,.27,t));
    rgba.set([176+82*f,134+94*f,96+106*f,255*a*gap*(.55+.48*f)],i*4);
  }
  const ring=mapTexture(new Uint8Array(rgba.buffer),size,1);
  ring.wrapS=T.ClampToEdgeWrapping;
  return ring;
}
const ringVertex=`
uniform vec3 sun;
varying vec3 lightLocal,p;
void main(){
  p=position;
  lightLocal=normalize((sun-modelMatrix[3].xyz)*mat3(modelMatrix)+vec3(1.e-8));
  gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
}
`;
const ringFragment=`
uniform sampler2D ringMap;
varying vec3 lightLocal,p;
void main(){
  float t=(length(p.xy)-1.17)/1.08;
  vec4 ring=texture2D(ringMap,vec2(t,.5));
  float axis=dot(p,lightLocal);
  float light=smoothstep(.89,1.13,length(p-min(0.,axis)*lightLocal));
  ring.rgb*=(.21+.84*light)*(.77+.44*abs(lightLocal.z));
  gl_FragColor=ring;
  #include <colorspace_fragment>
}
`;

const config = [
  // name, atmosphere color, strength, axial tilt, initial spin, rotation rate
  ['水星',0xc2d3ec,.08, .04, .54,.086],
  ['金星',0xffd386,.51,-.04,-1.4,-.033],
  ['地球',0x6bcaff,.84,-.40,-1.86,.131],
  ['火星',0xff945b,.21,-.43,-.66,.112],
  ['木星',0xffddc3,.24,-.07,-1.61,.104],
  ['土星',0xffda98,.27,-.39,-.75,.097],
  ['天王星',0xafffff,.44,1.71,.0,-.072],
  ['海王星',0x68abff,.55,-.50,-1.65,.095],
];

export function createPlanets(){
  const noise=field();
  const globe=new T.SphereGeometry(1,48,32);
  const airShell=new T.SphereGeometry(1.065,40,24);
  const ring=rings();
  return config.map(([name,air,density,tilt,start,speed],kind)=>{
    const group=new T.Group(), pivot=new T.Group();
    group.name=name;
    pivot.rotation.set(kind===5?.33:.035,0,tilt);
    group.add(pivot);
    const {map,clouds}=drawWorld(kind,noise);
    const uniforms={
      kind:{value:kind},density:{value:density},air:{value:new T.Color(air)},
      surfaceMap:{value:map},cloudMap:{value:clouds||map},ringMap:{value:ring},
      sun:{value:new T.Vector3()},cloudShift:{value:0},
    };
    const sphere=new T.Mesh(globe,new T.ShaderMaterial({
      uniforms,vertexShader,fragmentShader:sphereFragment,toneMapped:false,
    }));
    sphere.name=name;
    sphere.rotation.y=start;
    pivot.add(sphere);
    if(density>.2){
      const air=new T.Mesh(airShell,new T.ShaderMaterial({
        uniforms,vertexShader,fragmentShader:airFragment,transparent:true,
        side:T.BackSide,depthWrite:false,toneMapped:false,
      }));
      air.raycast=()=>{};
      pivot.add(air);
    }
    if(kind===5){
      const belt=new T.Mesh(new T.RingGeometry(1.17,2.25,112),new T.ShaderMaterial({
        uniforms,vertexShader:ringVertex,fragmentShader:ringFragment,
        transparent:true,side:T.DoubleSide,depthWrite:false,toneMapped:false,
        forceSinglePass:true,
      }));
      belt.rotation.x=-PI/2;
      pivot.add(belt);
    }
    group.userData.update=(timeSeconds,sunWorldPositionVector3)=>{
      uniforms.sun.value.copy(sunWorldPositionVector3);
      sphere.rotation.y=start+timeSeconds*speed;
      uniforms.cloudShift.value=(timeSeconds*.0023)%1;
    };
    return group;
  });
}
