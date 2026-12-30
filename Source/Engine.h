#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Granular "mangle smear" engine. Plain C++, no JUCE, so it can be tested alone.
struct Settings {
    float sizeMs = 120, density = 4, stretch = 0.5f, smear = 0.5f, mangle = 0.25f,
          pitch = 0, feedback = 0.3f, tone = 9000, mix = 0.5f, outDb = 0;
    bool freeze = false;
    bool sync = true;
    float beats = 0.5f;    // grain length in beats when synced
    double ppq = -1;       // host song position in quarter notes, -1 when stopped
};

class Engine {
public:
    void prepare(double sampleRate) {
        sr = sampleRate;
        for (auto& b : buf) b.assign((size_t)(sr * 8.0), 0.0f);
        const double ms[2][3] = {{7.1, 11.3, 17.9}, {8.3, 12.7, 19.7}};
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 3; ++i) ap[c][i].assign((size_t)(sr * ms[c][i] / 1000), 0.0f);
        reset();
    }
    void reset() {
        for (auto& b : buf) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& c : ap) for (auto& a : c) std::fill(a.begin(), a.end(), 0.0f);
        for (auto& g : grains) g.active = false;
        for (auto& p : apPos) for (auto& v : p) v = 0;
        lp[0] = lp[1] = fb[0] = fb[1] = 0;
        w = 0; untilNext = 0; songPos = 0; lastStep = -1; mixNow = -1; gainNow = 1;
    }
    void process(float* left, float* right, int n, const Settings& s, double bpm) {
        const int size = (int)buf[0].size();
        const double barLen = sr * 240.0 / std::clamp(bpm, 40.0, 300.0);
        const float lpCoef = 1.0f - std::exp(-6.2831853f * std::min(s.tone, (float)sr * 0.45f) / (float)sr);
        const float gainTarget = std::pow(10.0f, s.outDb / 20.0f);
        const float norm = 2.3f / std::sqrt(std::max(2.0f, s.density));
        const float slew = 1.0f - std::exp(-1.0f / (0.02f * (float)sr));
        if (mixNow < 0) { mixNow = s.mix; gainNow = gainTarget; }

        const double beatLen = barLen / 4.0;
        const double len = std::min(sr * 1.5, s.sync ? s.beats * beatLen : sr * s.sizeMs / 1000.0);
        const double step = len / std::max(1.0, std::round((double)s.density));
        if (s.ppq >= 0) songPos = s.ppq * beatLen;   // lock to the project grid

        for (int i = 0; i < n; ++i) {
            const float dry[2] = {left[i], right[i]};
            if (!s.freeze) {
                for (int c = 0; c < 2; ++c)
                    buf[c][(size_t)w] = std::tanh(dry[c] + fb[c] * s.feedback);
                w = (w + 1) % size;
            }
            const double barPos = std::fmod(songPos, barLen);
            if (s.sync) {
                const auto now = (long long)std::floor((songPos + 0.5) / step);
                if (now != lastStep) { lastStep = now; spawn(s, len, barPos); }
            } else if (--untilNext <= 0) {
                spawn(s, len, barPos);
                untilNext = std::max(16.0, step * (1.0 + (rnd() - 0.5) * s.smear * 0.6));
            }
            float wet[2] = {0, 0};
            for (auto& g : grains) {
                if (!g.active) continue;
                const float win = 0.5f - 0.5f * std::cos(6.2831853f * (float)g.age / (float)g.len);
                const int a = (int)g.pos % size;
                const float frac = (float)(g.pos - (int)g.pos);
                for (int c = 0; c < 2; ++c) {
                    const float x = buf[c][(size_t)a], y = buf[c][(size_t)((a + 1) % size)];
                    wet[c] += (x + (y - x) * frac) * win * g.gain[c];
                }
                g.pos += g.rate;
                if (g.pos >= size) g.pos -= size;
                if (g.pos < 0) g.pos += size;
                if (++g.age >= g.len) g.active = false;
            }
            mixNow += (s.mix - mixNow) * slew;
            gainNow += (gainTarget - gainNow) * slew;
            for (int c = 0; c < 2; ++c) {
                float v = wet[c] * norm;
                // All-pass diffusion blurs transients: the "smear" tail.
                float d = v;
                for (int k = 0; k < 3; ++k) {
                    float& z = ap[c][k][(size_t)apPos[c][k]];
                    const float out = z - 0.65f * d;
                    z = d + 0.65f * out;
                    d = out;
                    apPos[c][k] = (apPos[c][k] + 1) % (int)ap[c][k].size();
                }
                v += (d - v) * s.smear;
                lp[c] += (v - lp[c]) * lpCoef;
                fb[c] = lp[c];
                (c == 0 ? left : right)[i] = (dry[c] * (1 - mixNow) + lp[c] * mixNow) * gainNow;
            }
            songPos += 1;
        }
    }
private:
    struct Grain { bool active = false; double pos = 0, rate = 1; int age = 0, len = 1; float gain[2] = {1, 1}; };
    void spawn(const Settings& s, double len, double barPos) {
        for (auto& g : grains) {
            if (g.active) continue;
            const int size = (int)buf[0].size();
            g.len = std::max(64, (int)len);
            float semis = s.pitch;
            bool reverse = false;
            if (rnd() < s.mangle) {
                const float jumps[4] = {12, -12, 7, -5};   // octaves and fifths
                if (rnd() < 0.6f) semis += jumps[(int)(rnd() * 3.999f)];
                reverse = rnd() < 0.5f;
            }
            const double rate = std::pow(2.0, semis / 12.0);
            // Stretch: the read head lags further behind, then re-syncs each bar.
            double delay = rate * g.len + 8 + s.stretch * barPos + rnd() * s.smear * sr * 0.18;
            delay = std::min(delay, (double)size - g.len * (rate + 1) - 8);
            g.pos = std::fmod(w - delay + 2.0 * size, (double)size);
            g.rate = reverse ? -rate : rate;
            const float pan = (rnd() - 0.5f) * s.smear;
            g.gain[0] = 1.0f - pan;
            g.gain[1] = 1.0f + pan;
            g.age = 0;
            g.active = true;
            return;
        }
    }
    float rnd() {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float)(seed >> 8) / 16777216.0f;
    }
    double sr = 48000, untilNext = 0, songPos = 0;
    long long lastStep = -1;
    std::vector<float> buf[2], ap[2][3];
    int apPos[2][3] = {}, w = 0;
    Grain grains[64];
    float lp[2] = {}, fb[2] = {}, mixNow = -1, gainNow = 1;
    uint32_t seed = 2463534242u;
};
