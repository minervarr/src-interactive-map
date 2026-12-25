#pragma once
// Tiny image output for headless probes and the app's --headless mode.

#include <cstdint>
#include <cstdio>

// 8-bit RGB PPM from tightly packed RGBA or BGRA pixels, top row first.
inline bool write_ppm(const char* path, const uint8_t* pixels,
                      uint32_t width, uint32_t height, bool bgra = false) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%u %u\n255\n", width, height);
    for (uint32_t i = 0; i < width * height; ++i) {
        const uint8_t* p = pixels + std::size_t(i) * 4;
        const uint8_t rgb[3] = { p[bgra ? 2 : 0], p[1], p[bgra ? 0 : 2] };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
}
