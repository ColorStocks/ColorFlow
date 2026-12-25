// 2D transforms used by Parent & Link and Camera Shake
#pragma once
#include <cmath>
#include "imgui.h"

namespace fx {
// x' = a*x + c*y + x0,  y' = b*x + d*y + y0
struct Aff { float a=1,b=0,c=0,d=1,x=0,y=0;
    ImVec2 operator()(ImVec2 p) const { return ImVec2(a*p.x+c*p.y+x, b*p.x+d*p.y+y); }
    ImVec2 dir(ImVec2 p) const { return ImVec2(a*p.x+c*p.y, b*p.x+d*p.y); } };

inline Aff mul(const Aff& m, const Aff& n) { // applies n first, then m
    ImVec2 o = m(ImVec2(n.x, n.y));
    return {m.a*n.a+m.c*n.b, m.b*n.a+m.d*n.b, m.a*n.c+m.c*n.d, m.b*n.c+m.d*n.d, o.x, o.y};
}
inline bool invertible(const Aff& m) { return std::fabs(m.a*m.d-m.b*m.c) > 1e-6f; }
inline Aff inverse(const Aff& m) {
    if (!invertible(m)) return {};
    float k = 1/(m.a*m.d-m.b*m.c);
    Aff r{m.d*k, -m.b*k, -m.c*k, m.a*k, 0, 0};
    ImVec2 o = r.dir(ImVec2(m.x, m.y)); r.x = -o.x; r.y = -o.y;
    return r;
}
inline Aff trs(float x, float y, float angle, float sx, float sy) { // scale, rotate, move
    float c = std::cos(angle), s = std::sin(angle);
    return {c*sx, s*sx, -s*sy, c*sy, x, y};
}
// Smooth repeatable noise in [-1,1], so preview and export shake the same way
inline float noise(float t, unsigned seed) {
    float i = std::floor(t), u = t - i; u = u*u*(3-2*u);
    auto h = [&](int n) { unsigned v = unsigned(n)*374761393u + seed*668265263u;
        v = (v ^ (v >> 13))*1274126177u; v ^= v >> 16; return float(v & 0xFFFF)/32767.5f - 1; };
    return h(int(i)) + (h(int(i)+1) - h(int(i)))*u;
}
}
