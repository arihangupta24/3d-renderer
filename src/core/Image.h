#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <limits>

struct RGB { uint8_t r=255,g=255,b=255; };

struct Image {
    int w=0, h=0;
    std::vector<uint8_t> data;  // RGB8, row-major
    std::vector<float>   zbuf;  // depth buffer (smaller is nearer)

    Image() = default;
    Image(int W, int H) { resize(W, H); }

    void resize(int W, int H) {
        w = W; h = H;
        data.assign(size_t(w) * size_t(h) * 3u, 0);
        zbuf.assign(size_t(w) * size_t(h), std::numeric_limits<float>::infinity());
    }

    void clear(uint8_t r, uint8_t g, uint8_t b) {
        for (size_t i = 0, n = data.size(); i < n; i += 3) {
            data[i+0] = r; data[i+1] = g; data[i+2] = b;
        }
    }
    void clearDepth(float z = std::numeric_limits<float>::infinity()) {
        std::fill(zbuf.begin(), zbuf.end(), z);
    }
    void beginFrame(uint8_t r, uint8_t g, uint8_t b, float z = std::numeric_limits<float>::infinity()){
        clear(r,g,b); clearDepth(z);
    }

    inline void put(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        size_t idx = (size_t(y) * size_t(w) + size_t(x)) * 3u;
        data[idx+0] = r; data[idx+1] = g; data[idx+2] = b;
    }
    inline bool ztestAndPut(int x, int y, float z, uint8_t r, uint8_t g, uint8_t b) {
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        size_t p = size_t(y) * size_t(w) + size_t(x);
        if (z < zbuf[p]) {
            zbuf[p] = z;
            size_t idx = p * 3u;
            data[idx+0] = r; data[idx+1] = g; data[idx+2] = b;
            return true;
        }
        return false;
    }
};

void drawLine(Image& im, int x0, int y0, int x1, int y1,
              uint8_t r, uint8_t g, uint8_t b);

void drawLineGZ(Image& im,
                int x0, int y0, float z0,
                int x1, int y1, float z1,
                RGB c0, RGB c1);

bool savePNG(const std::string& path, const Image& img);
inline bool saveImage(const std::string& path, const Image& img) { return savePNG(path, img); }
