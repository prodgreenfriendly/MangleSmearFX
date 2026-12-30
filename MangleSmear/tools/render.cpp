// Offline test: raw float32 stereo 48 kHz in, processed raw out.
#include "../Source/Engine.h"
#include <cstdio>
int main(int argc, char** argv) {
    if (argc < 3) return 1;
    FILE *in = std::fopen(argv[1], "rb"), *out = std::fopen(argv[2], "wb");
    if (!in || !out) return 1;
    Engine e; e.prepare(48000);
    Settings s; s.beats = 0.5f; s.density = 4; s.stretch = 0.5f; s.smear = 0.7f;
    s.mangle = 0.3f; s.feedback = 0.35f; s.mix = 0.65f;
    float io[1024], l[512], r[512]; size_t n;
    while ((n = std::fread(io, 2 * sizeof(float), 512, in)) > 0) {
        for (size_t i = 0; i < n; ++i) { l[i] = io[2 * i]; r[i] = io[2 * i + 1]; }
        e.process(l, r, (int)n, s, 124.0);
        for (size_t i = 0; i < n; ++i) { io[2 * i] = l[i]; io[2 * i + 1] = r[i]; }
        std::fwrite(io, 2 * sizeof(float), n, out);
    }
    std::fclose(in); std::fclose(out);
}
