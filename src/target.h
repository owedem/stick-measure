// Stick Measure: the target grade. Only sums: what height each stick would need, never a change to one.
#pragma once
#include "survey.h"

namespace target {
enum { Off, Steady, Set };
struct Goal { double y, move; bool fixed; };              // the height to reach, how far from the mark now (+ raise), an end that stays put
struct Line { bool ok = false; double slope = 0, endOff = 0; std::vector<geom::P> mid; std::vector<Goal> goal; std::vector<char> has; };   // endOff: how far the far end lands from where it is

inline double Way(double rise, double pct) { return (rise < 0 ? -1 : 1) * std::fabs(pct) / 100; }   // a typed slope runs the way the road already does
// steady: one even slope between two ends that stay. set: the start stays and the slope is the one asked for
inline Line Road(const std::vector<geom::P>& p, int mode, double pct) {
    Line t; int n = (int)p.size(); if (mode == Off || n < 2) return t;
    std::vector<double> d(n, 0); for (int i = 1; i < n; i++) d[i] = d[i - 1] + std::hypot(p[i].x - p[i - 1].x, p[i].z - p[i - 1].z);
    if (d[n - 1] < 1e-6) return t;
    double rise = p[n - 1].y - p[0].y, g = mode == Steady ? rise / d[n - 1] : Way(rise, pct);
    t.ok = true; t.slope = g * 100; t.has.assign(n, 1);
    for (int i = 0; i < n; i++) { double y = p[0].y + g * d[i]; bool f = !i || (mode == Steady && i == n - 1); if (f) y = p[i].y; t.goal.push_back({ y, y - p[i].y, f }); t.mid.push_back({ p[i].x, p[i].z, y }); }
    t.endOff = p[0].y + g * d[n - 1] - p[n - 1].y; return t;
}
// a pad laid out as a road: the middle runs even. Steady: the lean goes evenly from the start's to the end's.
// Set: the start's lean is kept, because an end that is itself on the move can't be measured against
// Level: flat from side to side. In each end pair the stick placed first is the one to match and never moves, so no
// number here depends on a stick you are being asked to move: they hold still while you work
inline Line Pad(const std::vector<geom::P>& p, const survey::Plan& plan, const survey::Result& r, int mode, double pct, bool level) {
    Line t; int n = (int)r.at.size(); if (mode == Off || n < 2 || r.run < 1e-6) return t;
    auto along = [&](int i, double& tx, double& tz) {      // the road's direction at a pair
        tx = tz = 0; for (int k : { i - 1, i }) if (k >= 0 && k + 1 < n && r.to[k].run > 1e-6) { tx += (r.at[k + 1].c.x - r.at[k].c.x) / r.to[k].run; tz += (r.at[k + 1].c.z - r.at[k].c.z) / r.to[k].run; }
        double L = std::hypot(tx, tz); if (L > 1e-9) tx /= L, tz /= L;
    };
    auto on = [&](int i, const geom::P& m) { double tx, tz; along(i, tx, tz); return (m.x - r.at[i].c.x) * tx + (m.z - r.at[i].c.z) * tz; };
    auto first = [&](int i) { const auto& q = plan.pairs[i]; int a = q.l.a == q.l.b ? q.l.a : -1, b = q.r.a == q.r.b ? q.r.a : -1; return a < 0 ? b : b < 0 ? a : std::min(a, b); };
    const int k0 = level ? first(0) : -1, k1 = level ? first(n - 1) : -1; if (k0 < 0 || k1 < 0) level = false;
    double g = mode == Steady ? r.rise / r.run : Way(r.rise, pct), d = 0, y0 = r.at[0].c.y;
    if (level) { double o0 = on(0, p[k0]), o1 = on(n - 1, p[k1]), run = r.run + o1 - o0, rise = p[k1].y - p[k0].y; if (run < 1e-6) return t; g = mode == Steady ? rise / run : Way(rise, pct); y0 = p[k0].y - g * o0; }
     t.ok = true; t.slope = g * 100; t.goal.assign(p.size(), { 0, 0, false }); t.has.assign(p.size(), 0);
    for (int i = 0; i < n; i++) {
        const auto& a = r.at[i]; if (i) d += r.to[i - 1].run;
        double f = d / r.run, y = y0 + g * d, lean = level ? 0 : r.at[0].fall + (mode == Steady ? (r.at[n - 1].fall - r.at[0].fall) * f : 0);
        t.mid.push_back({ a.c.x, a.c.z, y });
        for (int s = 0; s < 2; s++) {
            const survey::Side& q = s ? plan.pairs[i].r : plan.pairs[i].l; if (q.a != q.b) continue;
            const geom::P& m = p[q.a]; double want = y + (s ? lean : -lean) / 2 + g * on(i, m); bool end = (!i || (mode == Steady && i == n - 1)) && (!level || q.a == (i ? k1 : k0));
            if (end) want = m.y;
            t.goal[q.a] = { want, want - m.y, end }; t.has[q.a] = 1;
        }
    }
    t.endOff = y0 + g * r.run - r.at[n - 1].c.y; return t;
}
}  // namespace target
