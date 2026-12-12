// A pentatonic instrument in E. Every planet is consonant with the star's fifth.
const E = 329.62756;
const PLANETS = [3, 2.5, 2.25, 2, .75, 5/6, 9/8, 1];
const DRIFT = [1, 1.5, 1.25, 2.25, 5/3, 1.5, 9/8, .75];
const clamp = (v, min = 0) => Number.isFinite(v) ? Math.max(min, Math.min(1, v)) : 0;
const glide = (param, value, now, lag) => param.setTargetAtTime(value, now, lag);

function gain(ctx, destination, level) {
  const node = ctx.createGain();
  node.gain.value = level;
  node.connect(destination);
  return node;
}

// Render one struck glass resonator at startup. The higher modes decay first.
// Every subsequent strike needs just a buffer source, pan and level.
function glass(ctx) {
  const rate = 24000;
  const sample = ctx.createBuffer(1, rate * 4, rate);
  const data = sample.getChannelData(0);
  // Relative frequency, strength, decay and rise time in seconds.
  for (const [ratio, strength, decay, rise] of [
    [1, .56, .73, .012], [1.0024, .225, .98, .033],
    [2.001, .155, .41, .009], [2.716, .08, .14, .008],
    [3.997, .055, .25, .011], [5.46, .023, .083, .005]
  ]) {
    const angle = ratio * E * Math.PI * 2 / rate;
    const step = 2 * Math.cos(angle);
    const fall = Math.exp(-1 / (rate * decay));
    const attack = Math.exp(-1 / (rate * rise));
    let prev = -Math.sin(angle), value = 0, level = strength, swell = 1;
    for (let i = 0; i < data.length; i++) {
      data[i] += value * level * (1 - swell);
      const next = step * value - prev;
      prev = value;
      value = next;
      level *= fall;
      swell *= attack;
    }
  }
  for (let i = 0; i < 2400; i++) data[data.length - 1 - i] *= i / 2400;
  return sample;
}

export class OrbitSound {
  constructor() {
    this.ctx = null;
    this.muted = false;
    this.paused = false;
  }

  // Call synchronously inside the gesture that requests XR, before awaiting it.
  async start() {
    if (this.ctx) return this.resume();
    const Audio = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!Audio) return;
    const ctx = this.ctx = new Audio({latencyHint: 'interactive'});
    const unlocked = ctx.resume();
    this.paused = false;
    this.lastUpdate = -1;
    this.lastTouch = new Float64Array(10).fill(-Infinity);
    this.nextDrift = 4;
    this.driftIndex = 0;
    this.time = this.pan = this.heat = this.expansion = 0;
    this.output = gain(ctx, ctx.destination, 0);
    const guard = ctx.createDynamicsCompressor();
    guard.threshold.value = -13;
    guard.knee.value = 9;
    guard.ratio.value = 5;
    guard.attack.value = .003;
    guard.release.value = .26;
    guard.connect(this.output);
    this.strikes = gain(ctx, guard, 1);
    this.glass = glass(ctx);
    this.voices = new Set();

    // Two unequal, darkening echoes leave the first attack clear in the centre.
    const stereo = ctx.createChannelMerger(2);
    stereo.connect(guard);
    for (const [ear, seconds] of [.343, .514].entries()) {
      const delay = ctx.createDelay(1);
      delay.delayTime.value = seconds;
      delay.channelCount = 1;
      delay.channelCountMode = 'explicit';
      const shade = ctx.createBiquadFilter();
      shade.frequency.value = 1840;
      shade.Q.value = .35;
      this.strikes.connect(gain(ctx, shade, .33));
      shade.connect(delay);
      delay.connect(gain(ctx, shade, .52));
      delay.connect(stereo, 0, ear);
    }

    // The low E and B occupy the centre while the overtones drift to either side.
    this.field = ctx.createStereoPanner();
    this.field.connect(guard);
    this.pad = [
      [.25, .047, 0], [.375, .035, -.18], [.50, .026, .27],
      [.5011, .012, -.55], [.625, .013, .68], [.833333, .013, -.7],
      [1.125, .009, .32]
    ].map(([ratio, strength, position]) => {
      const side = ctx.createStereoPanner();
      side.pan.value = position;
      side.connect(this.field);
      const level = gain(ctx, side, strength * .26);
      const osc = ctx.createOscillator();
      osc.frequency.value = E * ratio;
      osc.connect(level);
      osc.start();
      return {level: level.gain, strength};
    });
    this._volume(.095);
    await unlocked;
  }

  _volume(lag) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    this.output.gain.cancelScheduledValues(now);
    glide(this.output.gain, this.paused || this.muted ? 0 : .72, now, lag);
  }

  _strike(ratio, level, pan, offset = 0) {
    const ctx = this.ctx;
    const voices = this.voices;
    if (voices.size >= 24) return;
    const source = ctx.createBufferSource();
    source.buffer = this.glass;
    source.playbackRate.value = ratio;
    const side = ctx.createStereoPanner();
    side.pan.value = clamp(pan, -1);
    const volume = gain(ctx, this.strikes, level);
    source.connect(side).connect(volume);
    voices.add(source);
    source.onended = () => {
      voices.delete(source);
      source.disconnect();
      side.disconnect();
      volume.disconnect();
    };
    source.start(ctx.currentTime + offset);
  }

  update({time = 0, expansion = 0, heat = 0, pan = 0} = {}) {
    if (!this.ctx || this.paused || !Number.isFinite(time)) return;
    const now = this.ctx.currentTime;
    this.pan = clamp(pan, -1);
    this.heat = clamp(heat);
    this.expansion = clamp(expansion);
    if (now - this.lastUpdate < .045) return;
    this.lastUpdate = now;
    const spread = this.expansion;
    glide(this.field.pan, this.pan * .42, now, .12);
    this.pad.forEach(({level, strength}, i) => {
      const slow = .5 + .5 * Math.cos(time * (.19 + i * .031) + i * 2.17);
      const dynamics = i < 4 ? .32 + .46 * this.heat + .19 * spread :
        .06 + spread * (.58 + .34 * Math.sin(time * .2 + i * 2));
      glide(level, strength * dynamics * (.58 + .42 * slow), now, .27);
    });
    if (time < this.time - .3) this.nextDrift = time + 4;
    this.time = time;
    if (time >= this.nextDrift) {
      const i = this.driftIndex++ % DRIFT.length;
      if (!this.muted && this.heat + spread > .24) {
        this._strike(DRIFT[i], .027 + .022 * spread, .65 * Math.sin(i * 2.1));
      }
      this.nextDrift = time + [6.1, 2.4, 7.8, 4.3][i % 4] + 3.2 * (1 - spread);
    }
  }

  play(index) {
    if (!this.ctx || this.muted || this.paused || !Number.isInteger(index)
        || index < 0 || index > 9) return;
    const now = this.ctx.currentTime;
    if (now - this.lastTouch[index] < (index < 8 ? .24 : 1.35)) return;
    this.lastTouch[index] = now;
    const p = this.pan * .7;
    if (index < 8) {
      const pitch = PLANETS[index];
      this._strike(pitch, .205 / Math.pow(pitch, .22), p);
      this._strike(pitch * .5, .054, p * .45, .055);
    } else if (index === 8) {
      this._strike(.5, .19, p);
      this._strike(1.5, .10, p - .21, .095);
      this._strike(2, .08, p + .24, .32);
    } else {
      for (const [i, pitch] of [1, 1.25, 1.5, 2.25, 3].entries()) {
        this._strike(pitch, .122 - .014 * i, (i - 2) * .34, i * .13 + i * i * .013);
      }
    }
  }

  setMuted(muted) {
    this.muted = !!muted;
    this._volume(.024);
  }

  pause() {
    if (!this.ctx || this.paused) return;
    this.paused = true;
    this._volume(.015);
    this.timer = setTimeout(() => {
      if (this.ctx && this.paused) this.ctx.suspend().catch(() => {});
    }, 110);
  }

  async resume() {
    clearTimeout(this.timer);
    if (!this.ctx) return;
    this.paused = false;
    this._volume(.06);
    await this.ctx.resume();
  }

  dispose() {
    if (!this.ctx) return;
    const ctx = this.ctx;
    clearTimeout(this.timer);
    this.paused = true;
    this._volume(.015);
    this.ctx = this.output = this.glass = this.strikes = this.field = this.pad = null;
    this.voices.clear();
    setTimeout(() => ctx.close().catch(() => {}), 110);
  }
}
