// Offline release: no imports, web fonts, analytics, or network requests at runtime.
import { readFileSync, writeFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
const require = createRequire(import.meta.url);
process.chdir(dirname(fileURLToPath(import.meta.url)));
const binary = process.env.ESBUILD_BINARY_PATH || (process.platform === 'win32'
  ? require.resolve('@esbuild/win32-' + process.arch + '/esbuild.exe')
  : require.resolve('esbuild/bin/esbuild'));
const license = readFileSync(join(dirname(require.resolve('three')), '..', 'LICENSE'), 'utf8');
const out = '掌中宇宙.html';
const bundle = execFileSync(binary, ['main.mjs', '--bundle', '--format=iife', '--minify', '--legal-comments=inline',
  '--target=chrome105,firefox108,safari16', '--charset=utf8'], { encoding: 'utf8', maxBuffer: 4 * 1024 * 1024 });
const html = readFileSync('shell.html','utf8').replace('<!-- APPLICATION -->', () =>
  '<!--\n' + license + '\n-->\n<script>' + bundle + '</script>');
writeFileSync(out, html);
console.log('Ready • '+out+' • ' + Math.round(Buffer.byteLength(html)/1024) + ' KiB');
