// Run with Node 18+ after changing the procedural art in palm-universe.
// Retain the original typed arrays in place of creating Three.js GPU objects.
import { readFileSync, mkdirSync, writeFileSync } from 'node:fs';

const source = readFileSync(new URL('../planets.mjs', import.meta.url), 'utf8');
const shim = `const T = { DataTexture: class {
  constructor(bytes, w, h) { Object.assign(this, {bytes, w, h}); }
}};`;
const moduleText = source.replace("import * as T from 'three';", shim) +
  '\nexport { field, drawWorld, rings, random };';
const { field, drawWorld, rings, random } = await import(
  'data:text/javascript;base64,' + Buffer.from(moduleText).toString('base64'));

const noise = field();
const planets = Array.from({length: 8}, (_, i) => drawWorld(i, noise));
const rng = random(122);
const bytes = Uint8Array.from({length: 256*256}, () => rng()*256);
const n = (x,y) => {
  const u = Math.floor(x), v = Math.floor(y);
  const at = (a,b) => bytes[(a & 255) + (b & 255)*256] / 255;
  x -= u; y -= v;
  return ((1-x)*at(u,v)+x*at(u+1,v))*(1-y) + ((1-x)*at(u,v+1)+x*at(u+1,v+1))*y;
};
const layers = (x,y) => .5*n(x,y)+.26*n(2.02*x+.4,2.02*y+3.1)+
  .14*n(4.1*x,4.1*y)+.07*n(8.1*x,8.1*y)+.03*n(16.25*x,16.25*y);

// Bake the slowly varying Milky Way separately from the sharp twinkling stars.
function sky(w,h) {
  const rgb = new Uint8ClampedArray(w*h*3);
  for(let j=0; j<h; ++j) {
    const lat = Math.PI*((j+.5)/h-.5), y=Math.sin(lat);
    for(let i=0; i<w; ++i) {
      const lon = 2*Math.PI*(i+.5)/w;
      const x = -Math.cos(lon)*Math.cos(lat), z = Math.sin(lon)*Math.cos(lat);
      const lane = y-.29*x+.18-.21*z, u=x+.43*z, v=y-.72*z;
      const swirl=2*layers(u*2.7,v*2.7), dust=layers(4*u+swirl,4*v+swirl);
      const haze=layers(11*u+3*dust,11*v+3*dust);
      const gas=Math.exp(-Math.abs(lane+.18*(dust-.5))*6)*(.3+dust)*haze**1.58*1.95;
      const band=Math.exp(-Math.abs(lane+.18*(haze-.5))*18)*Math.max(0,dust-.35)*1.8;
      const a=Math.max(0,1-Math.abs(y)*1.6), grain=n(95*u,95*v)*haze;
      const t=Math.min(1,Math.max(0,(dust-.2)/.6)), k=t*t*(3-2*t);
      const b=(j*w+i)*3;
      rgb[b  ]=255*(.006+.013*a+(.12-.073*k)*gas+.23*band+.021*grain);
      rgb[b+1]=255*(.011+.032*a+(.055+.073*k)*gas+.152*band+.026*grain);
      rgb[b+2]=255*(.032+.072*a+(.116+.124*k)*gas+.116*band+.044*grain);
    }
  }
  return {w,h,bytes:rgb};
}

// Stream in order. Header is width, height and channels, each uint32 LE.
const assets=[...planets.map(p=>p.map), planets[2].clouds, rings(),
  {bytes, w:256, h:256}, sky(1024,512)];
const chunks=[];
for(const {bytes,w,h} of assets){
  const header=Buffer.alloc(12);
  header.writeUInt32LE(w,0);
  header.writeUInt32LE(h,4);
  header.writeUInt32LE(bytes.length/(w*h),8);
  chunks.push(header,Buffer.from(bytes));
}
mkdirSync(new URL('assets/',import.meta.url),{recursive:true});
writeFileSync(new URL('assets/solar.bin',import.meta.url), Buffer.concat(chunks));
