// node native/tests/depth_test.cjs
// Compile the GLES 3 shaders offline and render synthetic stereo depth layers.
// Requires Playwright and Chrome. No headset or captured depth data is used.
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright');
const chrome = process.env.CHROME_PATH || 'C:/Program Files/Google/Chrome/Application/chrome.exe';

function check([vertex,fragment]) {
    const canvas = document.createElement('canvas');
    canvas.width = canvas.height = 32;
    const gl = canvas.getContext('webgl2', {depth:true,antialias:false});
    if (!gl) throw Error('WebGL 2 unavailable');
    const program = gl.createProgram();
    function compile(type,source) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader,source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(program,shader);
    }
    compile(gl.VERTEX_SHADER,vertex);
    compile(gl.FRAGMENT_SHADER,fragment);
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    gl.enable(gl.DEPTH_TEST);
    const loc = name => gl.getUniformLocation(program,name);
    gl.uniform2i(loc('grid'),8,8);
    gl.uniform1i(loc('environment'),0);
    gl.uniform4f(loc('rotation'),0,0,0,1);
    gl.uniform4f(loc('fov'),-.6,-.6,.6,.6);
    // Camera at the origin, vertical and horizontal FOV 90 degrees, near plane 0.1 m.
    gl.uniformMatrix4fv(loc('viewProj'),false,new Float32Array([
        1,0,0,0, 0,1,0,0, 0,0,-1,-1, 0,0,-.2,0
    ]));
    const target = gl.TEXTURE_2D_ARRAY;
    gl.bindTexture(target,gl.createTexture());
    gl.texParameteri(target,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
    gl.texParameteri(target,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
    gl.texStorage3D(target,1,gl.DEPTH_COMPONENT16,8,8,2);
    const indices = [];
    for (let y=1;y<8;y++) for (let x=1;x<8;x++) {
        const tr = 8*y+x;
        indices.push(tr-9,tr-8,tr,tr-1,tr-9,tr);
    }
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,gl.createBuffer());
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint16Array(indices),gl.STATIC_DRAW);

    function draw(eye,x,occluded,label) {
        gl.uniform1i(loc('eye'),eye);
        gl.uniform3f(loc('origin'),x,0,0);
        // Start with a red pixel at 1 m. A closer sample must replace it.
        gl.clearDepth(.9);
        gl.clearColor(1,0,0,1);
        gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
        gl.drawElements(gl.TRIANGLES,indices.length,gl.UNSIGNED_SHORT,0);
        const pixel = new Uint8Array(4);
        gl.readPixels(16,16,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixel);
        const error=gl.getError();
        if (error || pixel[0] !== (occluded ? 0 : 255))
            throw Error(label+' GL error='+error+' red='+pixel[0]);
    }
    for (const farInv of [0,1/2.5]) {
        const data = new Uint16Array(128);
        const encode = z => Math.round(65535*(10-1/z)/(10-farInv));
        const upload = () => gl.texSubImage3D(target,0,0,0,0,8,8,2,gl.DEPTH_COMPONENT,gl.UNSIGNED_SHORT,data);
        data.fill(encode(.5),0,64);
        data.fill(encode(2),64);
        upload();
        gl.uniform2f(loc('inversePlanes'),10,farInv);
        draw(0,0,true,'near object, left eye');
        draw(1,0,false,'far object, right eye');
        draw(0,.6,false,'translated depth camera');
        data[3*8+3]=encode(2);
        upload();
        draw(0,0,false,'foreground silhouette');
        data.fill(0);
        upload();
        draw(0,0,false,'invalid depth');
    }
}

(async () => {
    const source=fs.readFileSync(path.join(__dirname,'../src/depth.cpp'),'utf8');
    const shaders=[...source.matchAll(/constexpr char (?:vertex|fragment)\[\]=R"\(([\s\S]*?)\)"/g)].map(m=>m[1]);
    if (shaders.length!==2) throw Error('Missing depth shaders');
    const browser=await chromium.launch({
        executablePath:fs.existsSync(chrome)?chrome:undefined,headless:true,
        args:['--disable-background-networking','--use-angle=swiftshader','--enable-unsafe-swiftshader']
    });
    try {
        const page=await browser.newPage();
        await page.evaluate(check,shaders);
        console.log('Depth reprojection PASS (two eyes, finite and infinite far, pose, discontinuity, invalid data)');
    } finally { await browser.close(); }
})().catch(err => {console.error(err); process.exitCode=1;});
