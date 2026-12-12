#ifndef PALM_AUDIO_TEST
#include <aaudio/AAudio.h>
#include <android/log.h>
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace {
constexpr float E = 329.62756f;
constexpr float pi = 3.14159265f;
constexpr int glassRate = 24000, glassLength = glassRate * 4;
constexpr int waveSize = 4096;
constexpr float pitches[] = {3, 2.5f, 2.25f, 2, .75f, 5.f/6, 9.f/8, 1};
constexpr float drift[] = {1, 1.5f, 1.25f, 2.25f, 5.f/3, 1.5f, 9.f/8, .75f};
constexpr float intervals[] = {6.1f, 2.4f, 7.8f, 4.3f};

// A whole XR frame fits in one lock-free word. The audio thread never waits
// for the renderer and never sees one world's motion with another's position.
static_assert(std::atomic<uint32_t>::is_always_lock_free);
std::atomic<uint32_t> journey{0};
uint32_t encode(float v) {
    return std::isfinite(v) ? uint32_t(std::clamp(v, 0.f, 1.f) * 127 + .5f) : 0;
}
struct Atmosphere {
    float chord[4]; // ratios to E4, from the body of the sound to the upper air
    float cutoff, air, vibrato, gesturePitch;
};
constexpr Atmosphere atmospheres[] = {
    {{.50f, .75f, 1.5f, 3.f},       2350, .020f, .002f, 2},     // Mercury, metallic
    {{.25f, .625f, .75f, 1.25f},     580, .041f, .006f, 1.25f}, // Venus, dense clouds
    {{.50f, .75f, 1.125f, 1.5f},    1450, .026f, .012f, 1},     // Earth, aurora
    {{.375f, .5f, .75f, 1.125f},     810, .051f, .003f, .75f},  // Mars, blowing sand
    {{.25f, .375f, .5f, .751f},      275, .070f, .007f, .5f},   // Jupiter, heavy eddies
    {{.375f, .75f, 1.5f, 2.25f},    3250, .016f, .001f, 2},     // Saturn, ice
    {{.3125f, .625f, 1.25f, 1.5f},  1900, .024f, .004f, 1.5f},  // Uranus, tilted choir
    {{.25f, .50f, .751f, 1.f},       485, .058f, .010f, .75f},  // Neptune, deep swell
    {{.1875f, .25f, .375f, .5f},     215, .092f, .016f, .5f}    // Sun, plasma
};
struct Air {
    float upper = 0, lower = 0;
    float next(float noise, float alpha) {
        upper += alpha * (noise - upper);
        lower += (.19f * alpha) * (upper - lower);
        return upper - lower;
    }
};
struct Flight {
    int world = 2, entered = -1;
    float blend = 0, pull = 0, close = 0, motion = 0, pulse = 0;
    float phase[5]{}, amp[5]{}, wind = 0;
    float movement = 0, threshold = .085f;
    int64_t nextTouch = 0;
    uint32_t seed = 1876103;
    Air left, right;
    float random() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return float(seed >> 8) * (1.f / 16777216);
    }
};

// Generate the WebXR instrument once, before starting any real-time callbacks.
struct Tables {
    float glass[glassLength + 1]{}, sine[waveSize + 1]{};
    Tables() {
        struct Mode { double ratio, strength, decay, rise; };
        constexpr Mode modes[] = {
            {1, .56, .73, .012}, {1.0024, .225, .98, .033},
            {2.001, .155, .41, .009}, {2.716, .08, .14, .008},
            {3.997, .055, .25, .011}, {5.46, .023, .083, .005}
        };
        for (auto m : modes) {
            double angle = m.ratio * E * 2 * pi / glassRate;
            double step = 2 * std::cos(angle), prev = -std::sin(angle), value = 0;
            double fall = std::exp(-1 / (glassRate * m.decay));
            double rise = std::exp(-1 / (glassRate * m.rise)), attack = 1;
            for (int i = 0; i < glassLength; ++i) {
                glass[i] += float(value * m.strength * (1 - attack));
                double next = step * value - prev;
                prev = value;
                value = next;
                m.strength *= fall;
                attack *= rise;
            }
        }
        for (int i = 0; i < 2400; ++i) glass[glassLength - 1 - i] *= i / 2400.f;
        for (int i = 0; i < waveSize; ++i) sine[i] = sinf(2 * pi * i / waveSize);
    }
};

float sample(const float* table, float pos) {
    int i = int(pos);
    return table[i] + (table[i + 1] - table[i]) * (pos - i);
}
struct Voice {
    float pos = glassLength, step = 0, left = 0, right = 0;
    int wait = 0;
};
struct Tone {
    float ratio, gain, pan;
    float phase = 0, level = 0;
};
struct Echo {
    static constexpr int capacity = 26000;
    float data[capacity]{}, low = 0;
    int length = 1, index = 0;
    float tick(float dry, float coefficient) {
        const float delayed = data[index];
        low += coefficient * (dry * .26f + delayed * .48f - low);
        data[index] = low;
        if (++index == length) index = 0;
        return delayed;
    }
};

struct Mix {
    int rate = 48000, driftIndex = 0;
    int64_t frame = 0, nextDrift = 0, ready[12]{};
    float fade = 0, spread = 0, filter = 0;
    Voice voices[24];
    Tone tones[7] = {
        {.25f, .047f, 0}, {.375f, .035f, -.18f}, {.50f, .026f, .27f},
        {.5011f, .012f, -.55f}, {.625f, .013f, .68f},
        {5.f/6, .013f, -.7f}, {1.125f, .009f, .32f}
    };
    Echo left, right;
    Flight flight;

    void reset(int hz) {
        rate = hz;
        frame = driftIndex = 0;
        nextDrift = rate * 4;
        flight = {};
        fade = spread = 0;
        filter = 1 - expf(-2 * pi * 1840 / rate);
        for (auto& r : ready) r = 0;
        for (auto& v : voices) v = {};
        for (auto& t : tones) t.phase = t.level = 0;
        for (Echo* e : {&left, &right}) {
            e->low = 0;
            e->index = 0;
            e->length = std::min(Echo::capacity, int(rate * (e == &left ? .343f : .514f)));
            std::fill_n(e->data, e->length, 0.f);
        }
    }

    void strike(float ratio, float gain, float pan, float delay = 0) {
        for (auto& v : voices) if (v.pos >= glassLength) {
            v = {0, ratio * glassRate / rate, gain * sqrtf(.5f - .5f * pan),
                 gain * sqrtf(.5f + .5f * pan), int(delay * rate)};
            return;
        }
    }

    void play(int n) {
        if (frame < ready[n]) return;
        ready[n] = frame + int(rate * (n < 8 ? .24f : n < 10 ? 1.35f : .14f));
        if (n < 8) {
            float p = pitches[n], pan = (n - 3.5f) * .09f;
            strike(p, .172f / powf(p, .22f), pan);
            strike(p * .5f, .045f, pan * .45f, .055f);
        } else if (n == 8) {
            strike(.5f, .16f, 0);
            strike(1.5f, .084f, -.21f, .095f);
            strike(2, .066f, .24f, .32f);
        } else if (n == 9) {
            spread = 1;
            constexpr float chord[] = {1, 1.25f, 1.5f, 2.25f, 3};
            for (int i = 0; i < 5; ++i)
                strike(chord[i], .105f - .012f * i, (i - 2) * .34f, i * .13f + i * i * .013f);
        } else if (n == 10) {
            strike(2.25f, .054f, -.12f);
        } else {
            strike(1.5f, .042f, .12f);
        }
    }

    void travel(float dt) {
        auto& f = flight;
        uint32_t input = journey.load(std::memory_order_relaxed);
        int world = int(input & 15) - 1;
        auto smooth = [input, dt](float& x, int shift, float speed) {
            float goal = ((input >> shift) & 127) / 127.f;
            x += (goal - x) * std::min(1.f, dt * speed);
        };
        smooth(f.blend, 4, 22);
        smooth(f.pull, 11, 20);
        smooth(f.close, 18, 18);
        smooth(f.motion, 25, 13);
        f.pulse *= std::max(0.f, 1 - dt * 2.8f);
        if (world >= 0) f.world = world;
        if (f.entered < 0 && world >= 0 && f.blend > .38f) {
            f.entered = world;
            f.pulse = 1;
            f.movement = 0;
            f.threshold = .08f;
            f.nextTouch = frame + int(.5f * rate);
            // The crossing resolves into each destination's own chord.
            auto& a = atmospheres[world];
            strike(a.chord[1], .075f, -.18f);
            strike(a.chord[3], .043f, .42f, .17f);
            if (world == 5) strike(3.f, .040f, -.64f, .38f);
        } else if (f.entered >= 0 && f.blend < .30f) {
            strike(1.5f, .047f, .28f);
            strike(1.f, .065f, -.17f, .14f);
            f.entered = -1;
            f.pulse = 0;
            nextDrift = frame + 4 * rate;
        }
        if (f.blend < .80f || f.close > .15f || f.motion < .14f) return;
        // Accumulate motion so a sweep can pluck multiple notes. Vary both
        // distance and spacing to avoid a steady metronome on long sweeps.
        f.movement += dt * (f.motion - .14f);
        if (frame < f.nextTouch || f.movement < f.threshold) return;
        f.movement = 0;
        bool ice = f.world == 5;
        f.threshold = (ice ? .095f : .21f) + f.random() * .16f;
        f.nextTouch = frame + int(rate * ((ice ? .29f : .63f) + f.random() * .37f));
        float pan = (f.random() - .5f) * 1.5f;
        if (f.world == 8) {
            f.pulse = .40f + f.motion * .35f;
        } else {
            constexpr float scale[] = {.75f, 1, 1.125f, 1.25f, 1.5f};
            float pitch = atmospheres[f.world].gesturePitch * scale[int(f.random()*5)];
            float gain = (ice ? .054f : .033f) * (.55f + .45f * f.motion);
            strike(pitch, gain, pan);
            if (ice) strike(pitch * 1.5f, gain * .47f, -pan, .06f + f.random() * .16f);
        }
    }

    void atmosphere(const Tables& tables, float* out, int count) {
        auto& f = flight;
        if (f.blend + f.pull + f.close < .0001f && f.wind < .00001f &&
            f.amp[0] + f.amp[4] < .00001f) return;
        auto& a = atmospheres[f.world];
        bool sun = f.world == 8, earth = f.world == 2;
        float t = float(frame) / rate;
        float sweep = 4 * f.blend * (1 - f.blend);
        float gate = sweep + (f.pull + f.close) * .65f;
        float breath = .72f + .18f * sinf(t * .62f) + .10f * sinf(t * 1.07f);
        float energy = f.blend * (breath + .34f * f.motion);
        float cutoff = a.cutoff * (.72f + .58f * f.motion + .46f * f.pulse) + 950 * gate;
        float alpha = 1 - expf(-2 * pi * cutoff / rate);
        float wind = a.air * (energy + (sun ? .8f : .18f) * f.pulse) + .041f * gate;
        for (int j = 0; j < count; ++j) {
            f.wind += (wind - f.wind) * (24.f / rate);
            out[2*j] += f.left.next(f.random() * 2 - 1, alpha) * f.wind;
            out[2*j+1] += f.right.next(f.random() * 2 - 1, alpha) * f.wind;
        }
        // On Earth the upper partials ripple like curtains. At the Sun the
        // lower pair bend down after a flare. The fifth tone follows the gate.
        constexpr float levels[] = {.027f, .017f, .012f, .008f};
        for (int i = 0; i < 5; ++i) {
            float wave = sinf(t * (.32f + i * .13f) + i * 2.35f);
            float ratio, target, pan;
            if (i == 4) {
                ratio = .5f * (1 + f.pull + f.blend) / (1 + f.close);
                target = .015f * gate;
                pan = .23f * wave;
            } else {
                ratio = a.chord[i] * (1 + wave * a.vibrato);
                target = levels[i] * energy * (.84f + .16f * wave);
                pan = (i & 1 ? 1.f : -1.f) * (.10f + .16f * i);
                if (earth && i >= 2) {
                    target *= 1 + .65f * wave + .48f * f.motion;
                    pan = .77f * wave;
                }
                if (sun && i < 2) {
                    ratio *= 1 + .44f * f.pulse;
                    target += levels[i] * 1.35f * f.pulse * f.blend;
                }
            }
            float step = waveSize * E * ratio / rate;
            float l = sqrtf(.5f - .5f * pan), r = sqrtf(.5f + .5f * pan);
            for (int j = 0; j < count; ++j) {
                f.amp[i] += (target - f.amp[i]) * (28.f / rate);
                float value = f.amp[i] * sample(tables.sine, f.phase[i]);
                out[2*j] += value * l;
                out[2*j+1] += value * r;
                f.phase[i] += step;
                if (f.phase[i] >= waveSize) f.phase[i] -= waveSize;
            }
        }
    }

    void render(const Tables& tables, float* out, int count) {
        travel(float(count) / rate);
        if (frame >= nextDrift && flight.blend < .05f && flight.pull < .05f) {
            int i = driftIndex;
            strike(drift[i], .021f + .014f * spread, .65f * sinf(i * 2.1f));
            nextDrift = frame + int(rate * (intervals[i % 4] + 3.2f * (1 - spread)));
            driftIndex = (i + 1) % 8;
        }
        std::fill_n(out, count * 2, 0.f);
        for (auto& v : voices) {
            if (v.pos >= glassLength) continue;
            int first = std::min(count, v.wait);
            v.wait -= first;
            for (int j = first; j < count && v.pos < glassLength; ++j) {
                float value = sample(tables.glass, v.pos);
                out[2*j] += v.left * value;
                out[2*j+1] += v.right * value;
                v.pos += v.step;
            }
        }
        for (int j = 0; j < count; ++j) {
            float mono = .5f * (out[2*j] + out[2*j+1]);
            out[2*j] += left.tick(mono, filter);
            out[2*j+1] += right.tick(mono, filter);
        }
        atmosphere(tables, out, count);
        // Slowly evolving E/B drone. Smooth the gain between buffer boundaries.
        for (int i = 0; i < 7; ++i) {
            auto& t = tones[i];
            float motion = .79f + .21f * cosf(float(frame) / rate * (.19f + .031f * i) + 2.17f*i);
            float target = t.gain * motion * (i < 4 ? .38f : .11f + .4f * spread) *
                           (1 - .82f * flight.blend);
            float step = waveSize * E * t.ratio / rate;
            float l = sqrtf(.5f - .5f * t.pan), r = sqrtf(.5f + .5f * t.pan);
            for (int j = 0; j < count; ++j) {
                t.level += (target - t.level) * (4.f / rate);
                float value = t.level * sample(tables.sine, t.phase);
                out[2*j] += value * l;
                out[2*j+1] += value * r;
                t.phase += step;
                if (t.phase >= waveSize) t.phase -= waveSize;
            }
        }
        for (int j = 0; j < count; ++j) {
            fade += (1 - fade) * (45.f / rate);
            for (int k = 0; k < 2; ++k) {
                float x = out[2*j+k] * fade * .69f;
                out[2*j+k] = x / sqrtf(1 + 9*x*x);
            }
        }
        frame += count;
    }
};
} // namespace

void journeyAudio(int world, float blend, float pull, float close, float motion) {
    bool active = world >= 0 && world <= 8;
    auto packed = active ? uint32_t(world + 1) | (encode(blend) << 4) |
                           (encode(close) << 18) | (encode(motion) << 25) : 0u;
    journey.store(packed | (encode(pull) << 11), std::memory_order_relaxed);
}

#ifndef PALM_AUDIO_TEST
namespace {
// One bit per note coalesces repeated input within a single audio buffer.
std::atomic<uint32_t> pending{0}, disconnected{0};
AAudioStream* stream = nullptr;
Mix mix;
aaudio_data_callback_result_t onData(AAudioStream*, void* user, void* buffer, int32_t count) {
    uint32_t bits = pending.exchange(0, std::memory_order_relaxed);
    for (int i = 0; i < 12; ++i) if (bits & (1u << i)) mix.play(i);
    mix.render(*static_cast<const Tables*>(user), static_cast<float*>(buffer), count);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void onError(AAudioStream*, void*, aaudio_result_t) {
    // AAudio forbids closing streams on its error callback thread.
    disconnected.store(1);
}
} // namespace

void sound(int note) {
    if (note >= 0 && note < 12) pending.fetch_or(1u << note, std::memory_order_relaxed);
}

// Both lifecycle functions run on the application's XR thread.
void stopAudio() {
    if (!stream) return;
    AAudioStream_requestStop(stream);
    AAudioStream_close(stream);
    stream = nullptr;
}

void startAudio() {
    if (stream && !disconnected.load()) return;
    stopAudio();
    static Tables tables;
    pending.store(0);
    journey.store(0);
    disconnected.store(0);
    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result == AAUDIO_OK) {
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(builder, 2);
        AAudioStreamBuilder_setSampleRate(builder, 48000);
        AAudioStreamBuilder_setDataCallback(builder, onData, &tables);
        AAudioStreamBuilder_setErrorCallback(builder, onError, nullptr);
        result = AAudioStreamBuilder_openStream(builder, &stream);
        AAudioStreamBuilder_delete(builder);
    }
    if (result == AAUDIO_OK) {
        mix.reset(AAudioStream_getSampleRate(stream));
        result = AAudioStream_requestStart(stream);
    }
    if (result != AAUDIO_OK) {
        __android_log_print(ANDROID_LOG_WARN, "PalmAudio", "AAudio: %s", AAudio_convertResultToText(result));
        stopAudio();
    }
}
#endif
