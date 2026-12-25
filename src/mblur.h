// Motion blur for footage: estimates how each block moved since the previous frame
// and smears every pixel along that direction (no ghost copies).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>

namespace mblur {
struct Gray { int w=0,h=0; std::vector<uint8_t> p; };
struct Vec { float x=0,y=0; };
constexpr int B = 8; // block size at every pyramid level

template<class F> void parallel(int n, F f) { // f(first, last)
    const int t = std::max(1, std::min(8, int(std::thread::hardware_concurrency())));
    std::vector<std::thread> th;
    for (int i = 1; i < t; i++) th.emplace_back(f, n*i/t, n*(i+1)/t);
    f(0, n/t); for (auto& x : th) x.join();
}
inline Gray half(const Gray& s) {
    Gray d; d.w = s.w/2; d.h = s.h/2; d.p.resize(size_t(d.w)*d.h);
    for (int y = 0; y < d.h; y++) for (int x = 0; x < d.w; x++) {
        const uint8_t* a = &s.p[size_t(y*2)*s.w + x*2];
        d.p[size_t(y)*d.w + x] = uint8_t((a[0] + a[1] + a[s.w] + a[s.w+1] + 2)/4); }
    return d;
}
inline Gray gray(const uint8_t* rgba, int w, int h) {
    Gray g{w, h, std::vector<uint8_t>(size_t(w)*h)};
    for (size_t i = 0; i < g.p.size(); i++) g.p[i] = uint8_t((77*rgba[i*4] + 150*rgba[i*4+1] + 29*rgba[i*4+2]) >> 8);
    return g;
}
// Sum of differences between a block of "cur" and the block of "prev" it may have come from
inline int sad(const Gray& cur, const Gray& prev, int x, int y, int bw, int bh, int vx, int vy) {
    if (x-vx < 0 || y-vy < 0 || x-vx+bw > prev.w || y-vy+bh > prev.h) return 1 << 28;
    int s = 0;
    for (int j = 0; j < bh; j++) { const uint8_t *a = &cur.p[size_t(y+j)*cur.w + x], *b = &prev.p[size_t(y-vy+j)*prev.w + x-vx];
        for (int i = 0; i < bw; i++) s += std::abs(a[i]-b[i]); }
    return s;
}
inline float median9(float* v) { std::nth_element(v, v+4, v+9); return v[4]; }

// Motion (in pixels of the full frame) of each block; gw x gh blocks of "cell" pixels
inline std::vector<Vec> flow(const uint8_t* prev, const uint8_t* cur, int w, int h, int& gw, int& gh, int& cell) {
    std::vector<Gray> a{half(gray(cur, w, h))}, b{half(gray(prev, w, h))};
    while (a.back().w > 160 && a.back().h > B*4) { a.push_back(half(a.back())); b.push_back(half(b.back())); }
    std::vector<Vec> field; int fw = 0, fh = 0;
    for (int l = int(a.size())-1; l >= 0; l--) {
        const Gray &c = a[l], &p = b[l];
        const int nw = std::max(1, c.w/B), nh = std::max(1, c.h/B), R = field.empty() ? 6 : 2;
        std::vector<Vec> next(size_t(nw)*nh);
        parallel(nh, [&](int y0, int y1) {
            for (int by = y0; by < y1; by++) for (int bx = 0; bx < nw; bx++) {
                const int x = bx*B, y = by*B, bw = std::min(B, c.w-x), bh = std::min(B, c.h-y);
                int px = 0, py = 0; // guess from the coarser level
                if (!field.empty()) { const Vec& v = field[size_t(std::min(fh-1, by/2))*fw + std::min(fw-1, bx/2)];
                    px = int(v.x)*2; py = int(v.y)*2; }
                const int zero = sad(c, p, x, y, bw, bh, 0, 0);
                int best = zero, vx = 0, vy = 0;
                for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) {
                    const int s = sad(c, p, x, y, bw, bh, px+dx, py+dy) + (std::abs(dx) + std::abs(dy))*bw/2;
                    if (s < best) { best = s; vx = px+dx; vy = py+dy; } }
                if (zero <= bw*bh*2) vx = vy = 0; // nothing changed here
                next[size_t(by)*nw + bx] = {float(vx), float(vy)};
            }
        });
        field.swap(next); fw = nw; fh = nh;
    }
    // drop isolated wrong vectors, then reject blocks that match nothing (scene cuts)
    std::vector<Vec> out(field.size());
    for (int y = 0; y < fh; y++) for (int x = 0; x < fw; x++) {
        float vx[9], vy[9]; int n = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++, n++) {
            const Vec& v = field[size_t(std::max(0, std::min(fh-1, y+j)))*fw + std::max(0, std::min(fw-1, x+i))];
            vx[n] = v.x; vy[n] = v.y; }
        const int mx = int(median9(vx)), my = int(median9(vy)), bw = std::min(B, a[0].w-x*B), bh = std::min(B, a[0].h-y*B);
        if (sad(a[0], b[0], x*B, y*B, bw, bh, mx, my) < bw*bh*40) out[size_t(y)*fw + x] = {mx*2.f, my*2.f};
    }
    gw = fw; gh = fh; cell = B*2;
    return out;
}

// shutter in degrees: 360 smears over the whole distance moved between two frames
inline void apply(const std::vector<uint8_t>& prev, const std::vector<uint8_t>& cur, std::vector<uint8_t>& out,
                  int w, int h, float shutter) {
    out = cur;
    if (prev.size() != cur.size() || cur.size() != size_t(w)*h*4 || shutter <= 0 || w < 32 || h < 32) return;
    int gw, gh, cell; const std::vector<Vec> f = flow(prev.data(), cur.data(), w, h, gw, gh, cell);
    const float k = shutter/360;
    parallel(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; y++) {
            const float fy = std::max(0.f, std::min(float(gh-1), (y+.5f)/cell - .5f));
            const int j = int(fy), j2 = std::min(gh-1, j+1); const float v = fy-j;
            for (int x = 0; x < w; x++) {
                const float fx = std::max(0.f, std::min(float(gw-1), (x+.5f)/cell - .5f));
                const int i = int(fx), i2 = std::min(gw-1, i+1); const float u = fx-i;
                auto mix = [&](float a, float b, float c, float d) { return (a + (b-a)*u)*(1-v) + (c + (d-c)*u)*v; };
                const Vec &a = f[size_t(j)*gw+i], &b = f[size_t(j)*gw+i2], &c = f[size_t(j2)*gw+i], &d = f[size_t(j2)*gw+i2];
                const float mx = mix(a.x, b.x, c.x, d.x)*k, my = mix(a.y, b.y, c.y, d.y)*k, len2 = mx*mx + my*my;
                if (len2 < 1) continue; // still areas stay sharp
                const int n = std::min(32, int(std::sqrt(len2)) + 2);
                int sum[3] = {}, alpha = 0;
                for (int s = 0; s < n; s++) {
                    const float t = float(s)/(n-1) - .5f;
                    const float sx = std::max(0.f, std::min(w-1.f, x + mx*t)), sy = std::max(0.f, std::min(h-1.f, y + my*t));
                    const int X = int(sx), Y = int(sy), dx = X < w-1 ? 4 : 0, dy = Y < h-1 ? w*4 : 0;
                    const int ax = int((sx-X)*16), ay = int((sy-Y)*16); // bilinear sample
                    const int q[4] = {(16-ax)*(16-ay), ax*(16-ay), (16-ax)*ay, ax*ay};
                    const uint8_t* p = &cur[(size_t(Y)*w + X)*4];
                    const uint8_t* at[4] = {p, p+dx, p+dy, p+dx+dy};
                    for (int m = 0; m < 4; m++) { const int wa = q[m]*at[m][3] >> 8; alpha += wa;
                        for (int ch = 0; ch < 3; ch++) sum[ch] += wa*at[m][ch]; }
                }
                if (!alpha) continue;
                uint8_t* o = &out[(size_t(y)*w + x)*4];
                for (int ch = 0; ch < 3; ch++) o[ch] = uint8_t((sum[ch] + alpha/2)/alpha);
            }
        }
    });
}
}
