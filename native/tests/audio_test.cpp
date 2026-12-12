// g++ -std=c++17 -O2 -Wall -Wextra -Werror audio_test.cpp -o .build/audio_test
#define PALM_AUDIO_TEST
#include "../src/audio.cpp"
#include <cassert>
#include <cstdio>

int main() {
    static Tables tables;
    static Mix mix;
    float buffer[2*1024]{};
    double brightness[9]{};
    for (int world = 0; world <= 9; ++world) {
        bool stress = world == 9;
        mix.reset(48000);
        float peak = 0, diff = 0, previous = 0;
        double sum = 0, delta = 0;
        int samples = 0, plucks = 0;
        for (int i = 0; mix.frame < 48000 * 16; ++i) {
            int count = i % 2 ? 192 : 256;
            float t = float(mix.frame) / 48000;
            float blend = std::clamp(std::min(t-1, 14-t), 0.f, 1.f);
            float pull = t < 1 ? t : 0;
            float close = t > 12 && t < 13 ? t - 12 : 0;
            float motion = t > 7 && t < 12 ? .85f : 0;
            if (stress) {
                for (int n=0; n<12; ++n) mix.play(n);
                journeyAudio(i%12 - 1, i%3 ? 2 : NAN, -1, INFINITY, 1);
            } else {
                journeyAudio(blend > 0 ? world : -1, blend, pull, close, motion);
            }
            int64_t last = mix.flight.nextTouch;
            mix.render(tables, buffer, count);
            if (last != mix.flight.nextTouch && t > 7) ++plucks;
            for (int j=0; j<count; ++j) {
                float x = buffer[2*j], y = buffer[2*j+1];
                assert(std::isfinite(x) && std::isfinite(y));
                peak = std::max(peak, std::max(fabsf(x),fabsf(y)));
                float dx = x-previous;
                diff = std::max(diff, fabsf(dx));
                previous = x;
                if (t > 4 && t < 12) {
                    sum += x*x;
                    delta += dx*dx;
                    ++samples;
                }
            }
        }
        double rms = std::sqrt(sum / samples);
        assert(peak <= .334f && rms > .001 && rms < .070);
        if (!stress) {
            assert(diff < .075f && mix.flight.entered == -1);
            assert(plucks > 0 && plucks < 18);
            brightness[world] = std::sqrt(delta / sum);
        }
        std::fprintf(stderr, "%d peak %.4f RMS %.4f max step %.4f gestures %d brightness %.3f\n",
                     world, peak, rms, diff, plucks, std::sqrt(delta / sum));
    }
    assert(brightness[5] > brightness[2] && brightness[2] > brightness[8]);
}
