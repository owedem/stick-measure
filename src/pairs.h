// Stick Measure: the pairs you fix by hand. A pair is kept by where its two sticks stand, so it comes back with the site,
// and followed by the sticks' own numbers while you play, so it holds when you move one. Kept in a small text file of the mod's own.
#pragma once
#include "geom.h"
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

namespace hand {
struct Pair { double ax, az, bx, bz; int group = -1; uint32_t a = 0, b = 0; };   // group -1: its sticks have not been seen yet
struct Book {
    std::vector<Pair> all; bool dirty = false;
    static bool Here(const geom::P& p, double x, double z) { return std::fabs(p.x - x) < 0.02 && std::fabs(p.z - z) < 0.02; }
    void Forget() { for (Pair& q : all) q.group = -1; }    // another site: numbers mean nothing there, only places
    // the pairs of this colour, as places in p. Follows a stick you moved; one that is gone leaves its pair waiting
    std::vector<std::pair<int, int>> Of(int group, const std::vector<geom::P>& p, const std::vector<uint32_t>& id) {
        std::vector<std::pair<int, int>> out; std::vector<char> in(p.size(), 0);
        for (int pass = 0; pass < 2; pass++) for (Pair& q : all) {      // the ones being followed first, then any found by place
            if (pass ? q.group >= 0 : q.group != group) continue;
            int a = -1, b = -1;
            for (int i = 0; i < (int)p.size(); i++) if (pass) { if (Here(p[i], q.ax, q.az)) a = i; else if (Here(p[i], q.bx, q.bz)) b = i; } else { if (id[i] == q.a) a = i; if (id[i] == q.b) b = i; }
            if (!pass && a >= 0 && b >= 0 && !Here(p[a], q.ax, q.az) && !Here(p[b], q.bx, q.bz)) a = -1;    // nobody moves two at once: these are other sticks
            if (a < 0 || b < 0 || in[a] || in[b]) { if (!pass) q.group = -1; continue; }
            in[a] = in[b] = 1; if (pass) q.group = group, q.a = id[a], q.b = id[b];
            if (q.ax != p[a].x || q.az != p[a].z || q.bx != p[b].x || q.bz != p[b].z) { if (!pass) dirty = true; q.ax = p[a].x; q.az = p[a].z; q.bx = p[b].x; q.bz = p[b].z; }
            out.push_back({ a, b });
        }
        return out;
    }
    bool Drop(int group, uint32_t a, uint32_t b) { size_t n = all.size(); std::erase_if(all, [&](const Pair& q) { return q.group == group && (q.a == a || q.b == a || q.a == b || q.b == b); }); return n != all.size(); }
    // pairs two sticks. Two already paired by hand go back to Auto (false)
    bool Join(int group, const geom::P& p, uint32_t a, const geom::P& r, uint32_t b) {
        bool was = false; for (Pair& q : all) if (q.group == group && ((q.a == a && q.b == b) || (q.a == b && q.b == a))) was = true;
        Drop(group, a, b); dirty = true; if (was) return false;
        all.push_back({ p.x, p.z, r.x, r.z, group, a, b }); if (all.size() > 4000) all.erase(all.begin()); return true;
    }
    int Clear(int group) { return (int)std::erase_if(all, [&](const Pair& q) { return q.group == group; }) ? (dirty = true, 1) : 0; }
    std::string Text() const { std::string t = "# Stick Measure: the stick pairs you fixed by hand (x z x z). Delete this file to forget them all.\n"; char s[128]; for (const Pair& q : all) { snprintf(s, sizeof s, "%.3f %.3f %.3f %.3f\n", q.ax, q.az, q.bx, q.bz); t += s; } return t; }
    void Read(const std::string& t) {
        all.clear(); size_t i = 0;
        while (i < t.size() && all.size() < 4000) { size_t e = t.find('\n', i); if (e == std::string::npos) e = t.size(); std::string l = t.substr(i, e - i); Pair q{}; q.group = -1;
            if (l.size() && l[0] != '#' && sscanf(l.c_str(), "%lf %lf %lf %lf", &q.ax, &q.az, &q.bx, &q.bz) == 4 && std::fabs(q.ax) < 1e5 && std::fabs(q.az) < 1e5 && std::fabs(q.bx) < 1e5 && std::fabs(q.bz) < 1e5) all.push_back(q); i = e + 1; }
    }
};
}  // namespace hand
