import { createServer } from 'node:http';
import { existsSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';

const args = process.argv.slice(2);
const pico = args.includes('--pico');
const check = args.includes('--check');
const autoOpen = args.includes('--open');
const title = '掌中宇宙';
let opened = false;
const stages = new Set(['boot', 'webgl', 'error', 'ready', 'unsupported', 'immersive', 'stereo',
  'ended', 'failed', 'select', 'hands', 'ar-ready', 'ar-none', 'vr-ready', 'vr-none', 'scene',
  'ar', 'vr', 'alpha-blend', 'opaque', 'additive', 'ignition', 'expanded', 'resize', 'touch', 'grab',
  'return', 'pinch', 'stereo-solar', 'shader-error', 'xr-error', 'context-lost', 'audio-error']);
const port = args.includes('--port') ? Number(args[args.indexOf('--port') + 1]) : 8766;
if (!Number.isInteger(port) || port < 1 || port > 65535) throw new Error('无效的端口号');
const url = `http://localhost:${port}/`;
const page = new URL('./掌中宇宙.html', import.meta.url);
const tag = createHash('sha256').update(page.href).digest('hex').slice(0, 20);
const server = createServer(async (req, res) => {
  if (!['localhost', '127.0.0.1'].includes(req.headers.host?.split(':')[0])) {
    return res.writeHead(403).end();
  }
  if (!['GET', 'HEAD'].includes(req.method)) return res.writeHead(405).end();
  res.setHeader('Cache-Control', 'no-store');
  const [path, query] = req.url.split('?');
  if (check && path === '/check' && req.method === 'GET') {
    const stage = new URLSearchParams(query).get('stage');
    if (!stages.has(stage)) return res.writeHead(400).end();
    console.log(new Date().toISOString(), stage);
    return res.writeHead(204).end();
  }
  if (path !== '/') return res.writeHead(404).end();
  // Keep the original launcher handshake so an already-running instance is reusable.
  res.setHeader('X-Whale-Id', tag);
  res.setHeader('X-Whale-Pico', String(pico));
  res.setHeader('X-Whale-Check', String(check));
  try {
    const html = await readFile(page);
    res.writeHead(200, {'Content-Type': 'text/html; charset=utf-8'}).end(html);
  } catch {
    res.writeHead(503, {'Content-Type': 'text/plain; charset=utf-8'})
       .end('尚未找到'+ title +'.html。请在掌中宇宙目录运行 npm install 和 npm run build，再刷新页面。');
  }
});

async function existingServer() {
  try {
    const response = await fetch(`http://127.0.0.1:${port}/`, {
      method: 'HEAD', redirect: 'error', signal: AbortSignal.timeout(1500)
    });
    if (response.headers.get('x-whale-id') === tag) return {
      pico: response.headers.get('x-whale-pico') === 'true',
      check: response.headers.get('x-whale-check') === 'true'
    };
  } catch { /* No matching HTTP server. */ }
}

const sharedAdb = fileURLToPath(new URL('../.tools/platform-tools/adb.exe', import.meta.url));
const adbPath = existsSync(sharedAdb) ? sharedAdb : 'adb';
const run = promisify(execFile);
async function adb(...command) {
  const {stdout} = await run(adbPath, command, {
    timeout: 6000, windowsHide: true, encoding: 'utf8'
  });
  return stdout;
}

// Trust only explicit PICO identifiers in adb metadata, never a serial alone.
function picoSerials(list) {
  return list.split(/\r?\n/).flatMap(line => {
    const [serial, status, ...fields] = line.trim().split(/\s+/);
    if (status !== 'device' || !/^[a-z0-9_][a-z0-9_-]*$/i.test(serial)) return [];
    // PICO Space Pro reports its hardware codename rather than its brand.
    if (['product:swan', 'model:B3110', 'device:swan'].every(f => fields.includes(f))) return [serial];
    const match = fields.some(field => {
      if (!/^(product|model|device):/i.test(field)) return false;
      const id = field.split(':')[1].replace(/[_-]/g, '');
      return /^pico(?:spacepro|swan|neo\d|[a-z]\d|\d)/i.test(id);
    });
    return match ? [serial] : [];
  });
}

async function connect() {
  const list = await adb('devices', '-l');
  const targets = picoSerials(list);
  if (targets.length > 1) return '检测到多台 PICO。请只连接一台目标头显。';
  if (!targets.length) {
    if (/\sunauthorized\b/.test(list)) return '请在已连接的 PICO 中允许本机 USB 调试。';
    return '等待识别 PICO。请开启 USB 调试，用数据线连接并在头显中允许连接。';
  }
  const device = ['-s', targets[0], 'reverse'];
  const endpoint = `tcp:${port}`;
  const routes = (await adb(...device, '--list')).split(/\r?\n/)
    .map(line => line.trim().split(/\s+/).slice(-2));
  const current = routes.find(([remote]) => remote === endpoint);
  if (!current) {
    await adb(...device, '--no-rebind', endpoint, endpoint);
  } else if (current[1] !== endpoint) {
    return `头显端口 ${port} 已被其他转发占用，已保留原配置。`;
  }
  if(autoOpen&&!opened){
    opened=true;
    try {
      const output = await adb('-s', targets[0], 'shell', 'am', 'start', '-a', 'android.intent.action.VIEW',
        '-d', url+(check?'?check':''), '-p', 'com.picoxr.browser');
      if (!/Error:/i.test(output)) return '已向头显发送打开页面的请求。请在浏览器选择沉浸模式。';
    } catch { /* Manual navigation is also supported. */ }
  }
  return `PICO 已连接。请在头显浏览器中打开 ${url} 选择沉浸模式。保持数据线连接。`;
}

async function main() {
  try {
    await new Promise((resolve, reject) => {
      server.once('error', reject);
      server.listen(port, '127.0.0.1', resolve);
    });
    console.log(`${title} · 电脑预览 ${url}  保持本窗口打开，按 Ctrl+C 停止。`);
  } catch (error) {
    if (error.code !== 'EADDRINUSE') throw error;
    const mode = await existingServer();
    if (!mode) throw new Error(`端口 ${port} 已被其他服务占用，请关闭占用程序或使用 --port 指定其他端口。`);
    if (check && !mode.check) throw new Error('当前服务未开启 --check，请先停止原服务再启动测试。');
    console.log(`${title}已启动，复用 ${url}`);
    if (mode.pico) {
      if(autoOpen) console.log(await connect());
      return;
    }
  }
  if (!pico) return;
  let previous;
  for (;;) {
    let message;
    try {
      if (!server.listening && !(await existingServer())) {
        throw new Error('原有服务已退出。请重新启动'+title+'。');
      }
      message = await connect();
    } catch (error) {
      if (error.code === 'ENOENT') throw new Error('未找到 ADB。请将 Android SDK Platform-Tools 加入 PATH 后再次启动。');
      if (!error.cmd) throw error;
      message = '暂时无法与 ADB 通信，请检查连接。正在自动重试。';
    }
    if (message !== previous) console.log(message);
    previous = message;
    await sleep(5000);
  }
}

main().catch(error => {
  console.error(error.message);
  if (server.listening) server.close();
  process.exitCode = 1;
});
