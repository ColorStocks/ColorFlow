// Speed curves. Points are (source time, speed), so trimming and splitting keep the curve.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct SpeedPt { float s, v; };

namespace spd {
constexpr int STEPS = 16; // linear pieces used to smooth each segment

// Time needed to cover ds of source while the speed goes linearly from va to vb
inline double span(double ds, double va, double vb) {
    return std::fabs(vb - va) < 1e-5 ? ds / va : ds * std::log(vb / va) / (vb - va);
}
inline void piece(const SpeedPt& a, const SpeedPt& b, int i, double& s, double& v) {
    double u = double(i) / STEPS;
    s = a.s + (b.s - a.s) * u;
    v = a.v + (b.v - a.v) * u * u * (3 - 2 * u);
}
inline double speedAt(const std::vector<SpeedPt>& c, double s) {
    if (c.empty()) return 1;
    if (s <= c.front().s) return c.front().v;
    for (size_t i = 0; i + 1 < c.size(); i++)
        if (s < c[i+1].s) {
            double u = (s - c[i].s) / (c[i+1].s - c[i].s);
            return c[i].v + (c[i+1].v - c[i].v) * u * u * (3 - 2 * u);
        }
    return c.back().v;
}
// Source time -> play time (speed 1x)
inline double toPlay(const std::vector<SpeedPt>& c, double s) {
    if (c.empty()) return s;
    if (s <= c.front().s) return c.front().s + (s - c.front().s) / c.front().v;
    double t = c.front().s;
    for (size_t k = 0; k + 1 < c.size(); k++)
        for (int i = 0; i < STEPS; i++) {
            double a, va, b, vb;
            piece(c[k], c[k+1], i, a, va); piece(c[k], c[k+1], i + 1, b, vb);
            if (s < b) return t + span(s - a, va, va + (vb - va) * (s - a) / (b - a));
            t += span(b - a, va, vb);
        }
    return t + (s - c.back().s) / c.back().v;
}
// Play time -> source time (exact inverse of toPlay)
inline double toSource(const std::vector<SpeedPt>& c, double p) {
    if (c.empty()) return p;
    if (p <= c.front().s) return c.front().s + (p - c.front().s) * c.front().v;
    double t = c.front().s;
    for (size_t k = 0; k + 1 < c.size(); k++)
        for (int i = 0; i < STEPS; i++) {
            double a, va, b, vb;
            piece(c[k], c[k+1], i, a, va); piece(c[k], c[k+1], i + 1, b, vb);
            double d = span(b - a, va, vb);
            if (p < t + d) {
                double m = (vb - va) / (b - a);
                return std::fabs(m) < 1e-6 ? a + (p - t) * va : a + va * (std::exp(m * (p - t)) - 1) / m;
            }
            t += d;
        }
    return c.back().s + (p - t) * c.back().v;
}
}
