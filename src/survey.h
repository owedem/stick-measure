// Stick Measure: a pad laid out as a road. Finds the two edges from where the sticks stand (not from the order they were
// placed in), pairs them across the road and measures along the middle. No game code in here, so it can be tested alone.
#pragma once
#include "geom.h"

namespace survey {
using geom::P;
struct Side { int a, b; double t; };                      // a stick (a == b), or a point t of the way from stick a to b
struct Pair { Side l, r; };                               // l, r: left and right looking from the start to the end
struct Plan { std::vector<Pair> pairs; int lone = 0; };   // who faces whom; lone: sticks past the ends with nobody opposite
struct At { P l, r, c; double width, fall, cross, turn, grade; };
// width: square across the road. fall: how much higher the right edge is, the road's own climb taken out. cross: fall in % of width
struct Result { std::vector<At> at; std::vector<geom::Seg> to; double run = 0, along = 0, rise = 0, wmin = 0, wmax = 0, wavg = 0; int steep = -1, tilt = -1; };

inline double D(const P& a, const P& b) { return std::hypot(a.x - b.x, a.z - b.z); }
inline P Where(const std::vector<P>& p, const Side& s) { const P &a = p[s.a], &b = p[s.b]; return { a.x + (b.x - a.x) * s.t, a.z + (b.z - a.z) * s.t, a.y + (b.y - a.y) * s.t }; }

// The shortest loop through every stick. Round a road that is up one edge and back down the other.
inline std::vector<int> Loop(const std::vector<P>& p, int start) {
    int n = (int)p.size(); std::vector<int> t = geom::Hull(p); if (n < 4 || t.size() < 3) return {};
    if (start) {                                           // 1: up one edge and back; 2: left, right, left, right; 3: left, right, right, left
        t.clear(); auto going = [&](int i) { return start == 1 || (start == 2 ? i % 2 == 0 : i % 4 == 0 || i % 4 == 3); };
        for (int i = 0; i < n; i++) if (going(i)) t.push_back(i);
        for (int i = n; i--;) if (!going(i)) t.push_back(i);
    }
    std::vector<char> in(n, 0); for (int i : t) in[i] = 1;
    while ((int)t.size() < n) {                            // from the outline, the cheapest stick to add each time
        double best = 1e300; int who = -1, where = 0;
        for (int i = 0; i < n; i++) if (!in[i]) {
            double b = 1e300; int w = 0;
            for (size_t k = 0; k < t.size(); k++) { const P &u = p[t[k]], &v = p[t[(k + 1) % t.size()]]; double c = D(u, p[i]) + D(p[i], v) - D(u, v); if (c < b) b = c, w = (int)k + 1; }
            if (b < best) best = b, who = i, where = w;
        }
        t.insert(t.begin() + where, who); in[who] = 1;
    }
    for (int round = 0, better = 1; better && round < 60; round++) {
        better = 0;
        for (int i = 0; i < n - 1; i++) for (int j = i + 2; j < n; j++) {     // uncross
            if (i == 0 && j == n - 1) continue;
            const P &a = p[t[i]], &b = p[t[i + 1]], &c = p[t[j]], &d = p[t[(j + 1) % n]];
            if (D(a, c) + D(b, d) < D(a, b) + D(c, d) - 1e-9) { std::reverse(t.begin() + i + 1, t.begin() + j + 1); better = 1; }
        }
        for (int len = 1; len <= 3 && len < n - 2; len++) for (int i = 0; i < n; i++) {   // move a short run elsewhere
            std::rotate(t.begin(), t.begin() + i, t.end());
            double cut = D(p[t[n - 1]], p[t[0]]) + D(p[t[len - 1]], p[t[len]]) - D(p[t[n - 1]], p[t[len]]), best = cut - 1e-9; int k0 = -1; bool flip = false;
            for (int k = len; k < n - 1; k++) {
                double e = D(p[t[k]], p[t[k + 1]]), f = D(p[t[k]], p[t[0]]) + D(p[t[len - 1]], p[t[k + 1]]) - e, r = D(p[t[k]], p[t[len - 1]]) + D(p[t[0]], p[t[k + 1]]) - e;
                if (f < best) best = f, k0 = k, flip = false;
                if (r < best) best = r, k0 = k, flip = true;
            }
            if (k0 >= 0) { if (flip) std::reverse(t.begin(), t.begin() + len); std::rotate(t.begin(), t.begin() + len, t.begin() + k0 + 1); better = 1; }
        }
    }
    return t;
}

inline std::vector<int> Loop(const std::vector<P>& p) {    // from the outline, then from the ways people place them: the shortest
    std::vector<int> best; double b = 1e300;
    for (int k = 0; k < 4; k++) { std::vector<int> t = Loop(p, k); double s = 0; for (size_t i = 0; i < t.size(); i++) s += D(p[t[i]], p[t[(i + 1) % t.size()]]); if (!t.empty() && s < b - 1e-9) b = s, best = t; }
    return best;
}

// Walk both edges together. Each stick takes the one opposite: the one about as far off as the road is wide, not simply the
// nearest, or on a wide road the last stick would pair with the next one along its own edge. One left over takes the
// point across from it.
inline double Match(const std::vector<P>& p, const std::vector<int>& a, const std::vector<int>& b, double wide, const std::vector<int>& told, std::vector<std::pair<int, int>>* out) {
    // told: the partner the player gave a stick by hand (-1 none). Breaking one costs more than any road could.
    auto pays = [&](int u, int v) { return told[u] == v && told[v] == u ? 0.0 : told[u] >= 0 || told[v] >= 0 ? 1e6 : 2 * (wide + std::fabs(D(p[u], p[v]) - wide)); };
    int n = (int)a.size(), m = (int)b.size(); std::vector<double> c((n + 1) * (m + 1), 1e300); std::vector<char> how((n + 1) * (m + 1), 0);
    auto id = [&](int i, int j) { return i * (m + 1) + j; }; c[0] = 0; const double skip = wide * 1.6;
    for (int i = 0; i <= n; i++) for (int j = 0; j <= m; j++) {
        double& v = c[id(i, j)];
        if (i && j) { double x = c[id(i - 1, j - 1)] + pays(a[i - 1], b[j - 1]); if (x < v) v = x, how[id(i, j)] = 1; }
        if (i) { double x = c[id(i - 1, j)] + (told[a[i - 1]] >= 0 ? 1e6 : skip); if (x < v) v = x, how[id(i, j)] = 2; }
        if (j) { double x = c[id(i, j - 1)] + (told[b[j - 1]] >= 0 ? 1e6 : skip); if (x < v) v = x, how[id(i, j)] = 3; }
    }
    if (out) { out->clear(); for (int i = n, j = m; i || j;) { char h = how[id(i, j)]; if (h == 1) out->push_back({ --i, --j }); else if (h == 2) out->push_back({ --i, -1 }); else out->push_back({ -1, --j }); } std::reverse(out->begin(), out->end());
        for (size_t k = 0; k + 1 < out->size(); k++) { auto &u = (*out)[k], &v = (*out)[k + 1]; if ((u.first < 0) != (v.first < 0) && (u.second < 0) != (v.second < 0)) { u = { std::max(u.first, v.first), std::max(u.second, v.second) }; out->erase(out->begin() + k + 1); } } }
    return c[id(n, m)] / (n + m);
}

// The pairs are known but no loop fits them: string them along the shortest way through their middles.
inline Plan String(const std::vector<P>& p, std::vector<std::pair<int, int>> q, int lone) {
    Plan plan; plan.lone = lone; int n = (int)q.size(); if (n < 2) return plan;
    std::vector<P> c; for (auto& k : q) c.push_back({ (p[k.first].x + p[k.second].x) / 2, (p[k.first].z + p[k.second].z) / 2, 0 });
    std::vector<int> best; double bl = 1e300;
    for (int s = 0; s < n; s++) {
        std::vector<int> o{ s }; std::vector<char> in(n, 0); in[s] = 1;
        while ((int)o.size() < n) { int w = -1; for (int i = 0; i < n; i++) if (!in[i] && (w < 0 || D(c[o.back()], c[i]) < D(c[o.back()], c[w]))) w = i; o.push_back(w); in[w] = 1; }
        for (int go = 1; go;) { go = 0; for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) { double was = (i ? D(c[o[i - 1]], c[o[i]]) : 0) + (j + 1 < n ? D(c[o[j]], c[o[j + 1]]) : 0), now = (i ? D(c[o[i - 1]], c[o[j]]) : 0) + (j + 1 < n ? D(c[o[i]], c[o[j + 1]]) : 0); if (now < was - 1e-9) std::reverse(o.begin() + i, o.begin() + j + 1), go = 1; } }
        double l = 0; for (int i = 0; i + 1 < n; i++) l += D(c[o[i]], c[o[i + 1]]);
        if (l < bl - 1e-9) bl = l, best = o;
    }
    auto low = [&](int k) { return std::min(q[k].first, q[k].second); }; if (low(best.back()) < low(best[0])) std::reverse(best.begin(), best.end());
    for (int i = 0; i < n; i++) {                          // each pair's own left and right, from the way the road runs there
        const P &u = c[best[i ? i - 1 : 0]], &v = c[best[i + 1 < n ? i + 1 : i]]; int a = q[best[i]].first, b = q[best[i]].second;
        if ((p[b].x - p[a].x) * -(v.z - u.z) + (p[b].z - p[a].z) * (v.x - u.x) < 0) std::swap(a, b);
        plan.pairs.push_back({ { a, a, 0 }, { b, b, 0 } });
    }
    return plan;
}

inline Plan Find(const std::vector<P>& p, const std::vector<std::pair<int, int>>& hand = {}) {
    std::vector<int> told(p.size(), -1); for (auto& h : hand) if (h.first != h.second) told[h.first] = h.second, told[h.second] = h.first;
    if (p.size() < 4) return hand.size() == 2 ? String(p, hand, 0) : Plan{};
    Plan plan; int n = (int)p.size(); std::vector<int> t = Loop(p); if (t.empty()) return String(p, hand, 0);
    std::vector<double> s(n * 2 + 1, 0); for (int i = 0; i < n * 2; i++) s[i + 1] = s[i] + D(p[t[i % n]], p[t[(i + 1) % n]]);
    auto along = [&](int from, double d) {                 // the point d metres on from loop place `from`
        double w = s[from] + d; int k = (int)(std::upper_bound(s.begin() + from, s.end(), w) - s.begin()) - 1; k = std::min(std::max(k, from), n * 2 - 1);
        double g = s[k + 1] - s[k], f = g > 1e-9 ? std::min(1.0, (w - s[k]) / g) : 0; const P &u = p[t[k % n]], &v = p[t[(k + 1) % n]]; return P{ u.x + (v.x - u.x) * f, u.z + (v.z - u.z) * f, 0 };
    };
    struct Cut { double cost, wide; int i, j; }; std::vector<Cut> cuts;   // one edge is loop places i..j-1, the other j..i-1
    for (int i = 0; i < n; i++) for (int j = i + 2; j < n && j - i <= n - 2; j++) {
        double la = s[j - 1] - s[i], lb = s[i + n - 1] - s[j]; if (la > lb * 2 || lb > la * 2) continue;
        double sum = 0, each[13]; for (int q = 0; q <= 12; q++) { P u = along(i, la * q / 12), v = along(j, lb * (12 - q) / 12); sum += each[q] = std::hypot(u.x - v.x, u.z - v.z); }
        std::nth_element(each, each + 6, each + 13); cuts.push_back({ sum / 13, each[6], i, j });
    }
    if (cuts.empty()) return plan;
    size_t keep = std::min<size_t>(cuts.size(), 40); std::partial_sort(cuts.begin(), cuts.begin() + keep, cuts.end(), [](const Cut& a, const Cut& b) { return a.cost < b.cost; });
    double best = 1e300; std::vector<int> A, B; std::vector<std::pair<int, int>> m;
    double wide = cuts[0].wide;                            // how wide the road is, judged once and the same for every way to cut it
    auto fit = [&](int i, int j, std::vector<int>& a, std::vector<int>& b, std::vector<std::pair<int, int>>& r) {     // how well the two edges face each other when cut there
        if (i > j) std::swap(i, j);
        if (j - i < 2 || j - i > n - 2) return 1e300;
        a.clear(); b.clear(); for (int k = i; k < j; k++) a.push_back(t[k]); for (int k = i + n - 1; k >= j; k--) b.push_back(t[k % n]);
        return Match(p, a, b, wide, told, &r);
    };
    int bi = 0, bj = 0; std::vector<int> a, b; std::vector<std::pair<int, int>> r;
    for (int again = 0; again < 3; again++) {              // the first guess drifts on bends: take it from the pairs themselves
        fit(cuts[0].i, cuts[0].j, a, b, r); std::vector<double> d; for (auto& q : r) if (q.first >= 0 && q.second >= 0) d.push_back(D(p[a[q.first]], p[b[q.second]]));
        if (d.empty()) break;
        std::nth_element(d.begin(), d.begin() + d.size() / 2, d.end()); wide = d[d.size() / 2];
    }
    for (size_t c = 0; c < keep; c++) { double v = fit(cuts[c].i, cuts[c].j, a, b, r); if (v < best - 1e-9) best = v, A = a, B = b, m = r, bi = cuts[c].i, bj = cuts[c].j; }
    for (int go = 1, round = 0; go && round < 40; round++) {   // on a long bendy road the ends may be a stick or two out: nudge them while it helps
        go = 0; const int ci = bi, cj = bj;
        for (int x = -2; x <= 2; x++) for (int y = -2; y <= 2; y++) if (x || y) { int i = (ci + x + n) % n, j = (cj + y + n) % n; double v = fit(i, j, a, b, r); if (v < best - 1e-9) best = v, A = a, B = b, m = r, bi = std::min(i, j), bj = std::max(i, j), go = 1; }
    }
    bool kept = true; if (!hand.empty()) { std::vector<char> ok(n, 0); for (auto& q : m) if (q.first >= 0 && q.second >= 0 && told[A[q.first]] == B[q.second]) ok[A[q.first]] = ok[B[q.second]] = 1; for (int i = 0; i < n; i++) if (told[i] >= 0 && !ok[i]) kept = false; }
    if (!kept) {                                           // the loop put them on the same edge: keep theirs, keep what else still holds, pair up what that sets free
        std::vector<char> in(n, 0); std::vector<std::pair<int, int>> q; auto add = [&](int a, int b) { q.push_back({ a, b }); in[a] = in[b] = 1; };
        for (int i = 0; i < n; i++) if (told[i] > i && told[told[i]] == i) add(i, told[i]);
        for (auto& k : m) if (k.first >= 0 && k.second >= 0 && !in[A[k.first]] && !in[B[k.second]]) add(A[k.first], B[k.second]);
        for (;;) { double d = wide * 0.75; int u = -1, v = -1; for (int i = 0; i < n; i++) if (!in[i]) for (int j = i + 1; j < n; j++) if (!in[j] && std::fabs(D(p[i], p[j]) - wide) < d) d = std::fabs(D(p[i], p[j]) - wide), u = i, v = j; if (u < 0) break; add(u, v); }
        int lone = 0; for (char c : in) lone += !c;
        return String(p, q, lone);
    }
    int lowF = n, lowB = n;                                // the road starts at the end you placed first
    for (size_t k = 0; k < m.size() && k < 1; k++) for (int x : { m[k].first >= 0 ? A[m[k].first] : n, m[k].second >= 0 ? B[m[k].second] : n, m[m.size() - 1 - k].first >= 0 ? A[m[m.size() - 1 - k].first] + n * 2 : n * 4, m[m.size() - 1 - k].second >= 0 ? B[m[m.size() - 1 - k].second] + n * 2 : n * 4 }) { if (x < n) lowF = std::min(lowF, x); else if (x >= n * 2 && x < n * 4) lowB = std::min(lowB, x - n * 2); }
    if (lowB < lowF) { std::reverse(A.begin(), A.end()); std::reverse(B.begin(), B.end()); std::reverse(m.begin(), m.end()); for (auto& q : m) { if (q.first >= 0) q.first = (int)A.size() - 1 - q.first; if (q.second >= 0) q.second = (int)B.size() - 1 - q.second; } }
    auto across = [&](const std::vector<int>& e, int lo, int hi, const P& q, Side& out) {   // the nearest point of edge e between places lo and hi
        double d = 1e300; for (int k = std::max(lo, 0); k < hi; k++) { const P &u = p[e[k]], &v = p[e[k + 1]]; double L = D(u, v), f = L > 1e-9 ? ((q.x - u.x) * (v.x - u.x) + (q.z - u.z) * (v.z - u.z)) / (L * L) : 0; f = std::min(1.0, std::max(0.0, f)); double w = std::hypot(u.x + (v.x - u.x) * f - q.x, u.z + (v.z - u.z) * f - q.z); if (w < d) d = w, out = { e[k], e[k + 1], f }; }
        return d < 1e299;
    };
    for (size_t k = 0; k < m.size(); k++) {
        if (m[k].first >= 0 && m[k].second >= 0) { int a = A[m[k].first], b = B[m[k].second]; plan.pairs.push_back({ { a, a, 0 }, { b, b, 0 } }); continue; }
        bool onA = m[k].first >= 0; int lo = -1, hi = -1;  // between the matched ones either side
        for (size_t q = k; q-- > 0;) if (m[q].first >= 0 && m[q].second >= 0) { lo = onA ? m[q].second : m[q].first; break; }
        for (size_t q = k + 1; q < m.size(); q++) if (m[q].first >= 0 && m[q].second >= 0) { hi = onA ? m[q].second : m[q].first; break; }
        int me = onA ? A[m[k].first] : B[m[k].second]; Side o{};
        if (lo < 0 || hi < 0 || !across(onA ? B : A, lo, hi, p[me], o)) { plan.lone++; continue; }
        plan.pairs.push_back(onA ? Pair{ { me, me, 0 }, o } : Pair{ o, { me, me, 0 } });
    }
    if (plan.pairs.size() >= 2) {                          // which edge is on the right, over the whole road
        double v = 0; for (size_t k = 0; k + 1 < plan.pairs.size(); k++) { P l = Where(p, plan.pairs[k].l), r = Where(p, plan.pairs[k].r), l2 = Where(p, plan.pairs[k + 1].l), r2 = Where(p, plan.pairs[k + 1].r);
            double tx = l2.x + r2.x - l.x - r.x, tz = l2.z + r2.z - l.z - r.z; v += (r.x - l.x) * -tz + (r.z - l.z) * tx; }
        if (v < 0) for (auto& q : plan.pairs) std::swap(q.l, q.r);
    }
    return plan;
}

inline Result Measure(const std::vector<P>& p, const Plan& plan) {
    Result r; for (const Pair& q : plan.pairs) { At a{}; a.l = Where(p, q.l); a.r = Where(p, q.r); a.c = { (a.l.x + a.r.x) / 2, (a.l.z + a.r.z) / 2, (a.l.y + a.r.y) / 2 }; r.at.push_back(a); }
    size_t n = r.at.size(); if (n < 2) return r;
    for (size_t i = 0; i + 1 < n; i++) { geom::Seg s = geom::Measure(r.at[i].c, r.at[i + 1].c); r.run += s.run; r.along += s.along; r.to.push_back(s); if (r.steep < 0 || std::fabs(s.pct) > std::fabs(r.to[r.steep].pct)) r.steep = (int)i; }
    r.rise = r.at.back().c.y - r.at[0].c.y; r.wmin = 1e300;
    for (size_t i = 0; i < n; i++) {
        At& a = r.at[i]; const P &u = r.at[i ? i - 1 : 0].c, &v = r.at[i + 1 < n ? i + 1 : i].c; double tx = 0, tz = 0;   // the road's direction here: between the sections that meet
        for (int k : { (int)i - 1, (int)i }) if (k >= 0 && k + 1 < (int)n && r.to[k].run > 1e-6) { tx += (r.at[k + 1].c.x - r.at[k].c.x) / r.to[k].run; tz += (r.at[k + 1].c.z - r.at[k].c.z) / r.to[k].run; }
        double L = std::hypot(tx, tz), run = (i ? r.to[i - 1].run : 0) + (i + 1 < n ? r.to[i].run : 0); if (L < 1e-9) L = 1, tx = 1; tx /= L; tz /= L;
        a.grade = run > 1e-6 ? (v.y - u.y) / run : 0; double dx = a.r.x - a.l.x, dz = a.r.z - a.l.z, on = dx * tx + dz * tz;
        a.width = std::fabs(dx * -tz + dz * tx); a.fall = a.r.y - a.l.y - a.grade * on; a.cross = a.width > 0.1 ? a.fall / a.width * 100 : 0;
        a.turn = i && i + 1 < n ? geom::Turn(u, a.c, v) : 0;
        r.wmin = std::min(r.wmin, a.width); r.wmax = std::max(r.wmax, a.width); r.wavg += a.width / n; if (r.tilt < 0 || std::fabs(a.cross) > std::fabs(r.at[r.tilt].cross)) r.tilt = (int)i;
    }
    return r;
}
// long and even enough across to be a road rather than a yard
inline bool RoadLike(const Plan& plan, const Result& r, size_t sticks) {
    if (r.at.size() < 2 || r.wavg < 0.5 || r.run < 2.5 * r.wavg || (size_t)plan.lone * 5 > sticks) return false;
    double bend = 0; for (auto& a : r.at) { bend += std::fabs(a.turn); if (std::fabs(a.turn) > 75) return false; }
    if (bend > 28 * r.run / r.wavg) return false;          // a yard with sticks in the middle: the "road" would zigzag to reach them
    double v = 0; for (auto& a : r.at) v += (a.width - r.wavg) * (a.width - r.wavg) / r.at.size(); return std::sqrt(v) < 0.4 * r.wavg;
}
}  // namespace survey
