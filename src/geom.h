// Stick Measure: the maths. No game or Windows code in here, so it can be tested on its own.
// World axes: x and z are the ground plane, y is up. All metres.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace geom {
constexpr double kDeg = 57.29577951308232;
struct P { double x, z, y; };                             // y: the stick's height mark
struct Seg { double run, rise, along, pct, deg; };        // level distance, height change, distance on the slope

inline Seg Measure(const P& a, const P& b) {
    Seg s; s.run = std::hypot(b.x - a.x, b.z - a.z); s.rise = b.y - a.y; s.along = std::hypot(s.run, s.rise);
    s.pct = s.run > 1e-6 ? s.rise / s.run * 100 : 0;
    s.deg = s.run > 1e-6 ? std::atan2(s.rise, s.run) * kDeg : 0;
    return s;
}
// how far the line a-b-c turns at b, seen from above: 0 straight on, + right, - left, 180 back on itself
inline double Turn(const P& a, const P& b, const P& c) {
    double ax = b.x - a.x, az = b.z - a.z, bx = c.x - b.x, bz = c.z - b.z;
    if (std::hypot(ax, az) < 1e-6 || std::hypot(bx, bz) < 1e-6) return 0;
    return std::atan2(ax * bz - az * bx, ax * bx + az * bz) * kDeg;
}
// the outline of a pad: the outer sticks in order. Fewer than 3 come back when they all stand on one line.
inline std::vector<int> Hull(const std::vector<P>& p) {
    int n = (int)p.size(); std::vector<int> o(n), h;
    for (int i = 0; i < n; i++) o[i] = i;
    if (n < 3) return o;
    std::sort(o.begin(), o.end(), [&](int a, int b) { return p[a].x != p[b].x ? p[a].x < p[b].x : p[a].z < p[b].z; });
    auto cross = [&](int a, int b, int c) { return (p[b].x - p[a].x) * (p[c].z - p[a].z) - (p[b].z - p[a].z) * (p[c].x - p[a].x); };
    // a stick within 1 cm of the line between its neighbours does not make a corner
    auto drop = [&](int a, int b, int c) { return cross(a, b, c) <= 0.01 * std::hypot(p[c].x - p[a].x, p[c].z - p[a].z); };
    for (int pass = 0; pass < 2; pass++) {
        size_t base = h.size();
        for (int i : o) { while (h.size() >= base + 2 && drop(h[h.size() - 2], h.back(), i)) h.pop_back(); h.push_back(i); }
        h.pop_back(); std::reverse(o.begin(), o.end());
    }
    return h;
}
// sticks that stand on one line, in order along it
inline std::vector<int> Along(const std::vector<P>& p) {
    std::vector<int> o(p.size()); for (size_t i = 0; i < p.size(); i++) o[i] = (int)i;
    if (p.size() < 3) return o;
    size_t a = 0, b = 0; double best = -1;
    for (size_t i = 0; i < p.size(); i++) { double d = std::hypot(p[i].x - p[0].x, p[i].z - p[0].z); if (d > best) best = d, a = i; }
    best = -1;
    for (size_t i = 0; i < p.size(); i++) { double d = std::hypot(p[i].x - p[a].x, p[i].z - p[a].z); if (d > best) best = d, b = i; }
    double dx = p[b].x - p[a].x, dz = p[b].z - p[a].z;
    std::sort(o.begin(), o.end(), [&](int i, int j) { return p[i].x * dx + p[i].z * dz < p[j].x * dx + p[j].z * dz; });
    return o;
}
inline double Area(const std::vector<P>& p, const std::vector<int>& h) {   // seen from above
    double s = 0; for (size_t i = 0; i < h.size(); i++) { const P &a = p[h[i]], &b = p[h[(i + 1) % h.size()]]; s += a.x * b.z - b.x * a.z; }
    return std::fabs(s) / 2;
}
struct Plane { bool ok; double pct, deg, off; };          // the best flat plane: its fall, and the furthest mark off it
inline Plane Fit(const std::vector<P>& p) {
    Plane r{ false, 0, 0, 0 }; double n = (double)p.size(); if (n < 3) return r;
    double mx = 0, mz = 0, my = 0; for (auto& q : p) mx += q.x / n, mz += q.z / n, my += q.y / n;
    double xx = 0, xz = 0, zz = 0, xy = 0, zy = 0;
    for (auto& q : p) { double x = q.x - mx, z = q.z - mz, y = q.y - my; xx += x * x; xz += x * z; zz += z * z; xy += x * y; zy += z * y; }
    double det = xx * zz - xz * xz; if (det <= 1e-6 * (xx + zz) * (xx + zz)) return r;
    double a = (xy * zz - zy * xz) / det, b = (zy * xx - xy * xz) / det, g = std::hypot(a, b);
    r.ok = true; r.pct = g * 100; r.deg = std::atan(g) * kDeg;
    for (auto& q : p) r.off = std::max(r.off, std::fabs(q.y - my - a * (q.x - mx) - b * (q.z - mz)));
    return r;
}
// the game's camera: world point -> pixels. z is how far in front of the eye it is.
struct Cam { double e[3]; float f[3], fov; };
inline bool View(const Cam& c, const P& p, double v[3]) {
    double rx = -c.f[2], rz = c.f[0], l = std::hypot(rx, rz); if (l < 1e-6) return false; rx /= l; rz /= l;
    double ux = -c.f[1] * rz, uy = c.f[2] * rx * -1 + c.f[0] * rz, uz = c.f[1] * rx;
    // up = right x forward, pointing up
    double dx = p.x - c.e[0], dy = p.y - c.e[1], dz = p.z - c.e[2];
    v[0] = dx * rx + dz * rz; v[1] = dx * ux + dy * uy + dz * uz; v[2] = dx * c.f[0] + dy * c.f[1] + dz * c.f[2];
    return true;
}
inline void Screen(const Cam& c, const double v[3], float w, float h, float& x, float& y) {
    double t = std::tan(c.fov * 0.5 / kDeg);
    x = (float)((v[0] / v[2] / t / (w / h) + 1) * 0.5 * w); y = (float)((1 - v[1] / v[2] / t) * 0.5 * h);
}
}  // namespace geom
