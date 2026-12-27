// Stick Measure for Dirt Town. Reads the grade sticks and draws what lies between them. READ ONLY: nothing here
// writes to the game. All game memory is copied out with ReadProcessMemory, which fails instead of crashing.
#include "paper.h"
#include "geom.h"
#include "survey.h"
#include "target.h"
#include "pairs.h"
#include "imgui_internal.h"
#include <cstdint>
#include <cstdlib>
#include <string>

static const char* const MOD = "stick_measure";
static const char* const BUILD = "8bc760ee0dcf";
static const MLApi* ml = nullptr;

// ---- the game's stick groups on 8bc760ee0dcf, read off its own sticks.toml writer
// kOrder: each road as the game lays it out, stick indices in order
constexpr uintptr_t kPointed = 0x1B1C;                      // the stick you point at, else the one by you: group and id
constexpr uintptr_t kMinTall = 0x1AC0;                      // how tall the game draws a stick at least
constexpr uintptr_t kTool = 0xA88;                         // the tool in your hand: 1 the grade sticks
constexpr uintptr_t kAreas = 0x1650, kOrder = 0x1798, kOrderStep = 0x60, kSelected = 0x1A58, kOpenArea = 0x1B24, kOpenId = 0x1B28;   // the stick in height mode: its group (-1 none) and id
#pragma pack(push, 1)
struct RawArea { uint8_t road, pad[3]; uint32_t nextId; uint64_t data, count, cap; };
struct RawStick { float x, z, mark, foot; int32_t steps; uint32_t id; };
#pragma pack(pop)
static_assert(sizeof(RawArea) == 0x20 && sizeof(RawStick) == 0x18, "layout");

struct Group { bool ok = false, road = true, linked = true; std::vector<geom::P> p; std::vector<float> foot; std::vector<uint32_t> id; };
static const char* const kNames[8] = { "Red", "Blue", "Yellow", "Green", "Black", "Purple", "Pink", "Cyan" };
static const ImU32 kCols[8] = { IM_COL32(205, 58, 44, 255), IM_COL32(48, 104, 196, 255), IM_COL32(222, 170, 24, 255), IM_COL32(56, 142, 66, 255),
                                IM_COL32(40, 40, 40, 255), IM_COL32(126, 70, 170, 255), IM_COL32(222, 104, 158, 255), IM_COL32(30, 160, 172, 255) };

static bool Copy(uintptr_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at > 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)at, to, n, &got) && got == n;
}
// false when anything looks unlike sticks: then nothing is shown for that group rather than a wrong number
static bool ReadGroup(uintptr_t site, int i, Group& g) {
    g.ok = false; g.linked = true; g.p.clear(); g.foot.clear(); g.id.clear();
    RawArea a;
    if (!Copy(site + kAreas + (uintptr_t)i * sizeof a, &a, sizeof a) || a.road > 1 || a.count > 256 || a.cap < a.count) return false;
    g.road = a.road != 0;
    if (!a.count) return g.ok = true;
    static RawStick s[256];
    if (!Copy((uintptr_t)a.data, s, (size_t)a.count * sizeof s[0])) return false;
    for (uint64_t k = 0; k < a.count; k++) {
        const RawStick& r = s[k];
        if (!r.id || r.id >= a.nextId || r.steps < -100000 || r.steps > 100000 ||
            !(std::fabs(r.x) <= 1e5f) || !(std::fabs(r.z) <= 1e5f) || !(std::fabs(r.mark) <= 1e5f) || !(std::fabs(r.foot) <= 1e5f)) { g.p.clear(); return false; }
        g.p.push_back({ r.x, r.z, r.mark }); g.foot.push_back(r.foot); g.id.push_back(r.id);
    }
    // A road runs in the game's own order, not the order the sticks were placed in: one put between two others joins
    // between them. Sticks are kept (and numbered) along the road. No complete order: no lines, never guessed ones.
    size_t n = g.p.size();
    if (g.road && n > 1) {
        struct { uint64_t data, count; } o; static int32_t ix[256]; bool seen[256] = {};
        g.linked = Copy(site + kOrder + (uintptr_t)i * kOrderStep, &o, sizeof o) && o.count == n && Copy((uintptr_t)o.data, ix, n * sizeof ix[0]);
        for (size_t k = 0; g.linked && k < n; k++) { if (ix[k] < 0 || ix[k] >= (int32_t)n || seen[ix[k]]) g.linked = false; else seen[ix[k]] = true; }
        if (g.linked) {
            Group t = g;
            for (size_t k = 0; k < n; k++) { g.p[k] = t.p[ix[k]]; g.foot[k] = t.foot[ix[k]]; g.id[k] = t.id[ix[k]]; }
        }
    }
    return g.ok = true;
}

// ---- the game's camera, handed over by the loader's camera event: eye +0x4C0 (3 doubles), yaw, pitch and field of view
// +0x4E0 (3 floats, radians or degrees). The layout was learnt from Road Works
// (github.com/my-name-is-samael/dirttown-roadworks, GPL-3.0); none of its code is used here.
static volatile uintptr_t g_cam = 0; static volatile ULONGLONG g_camSeen = 0; static bool g_camEvent = false;
static void OnCamera(uintptr_t cam) { g_cam = cam; g_camSeen = GetTickCount64(); }
static bool Camera(uintptr_t site, geom::Cam& cam) {
    static int said = 0;
    uintptr_t at = g_cam; double e[3]; float a[3];
    if (!at || GetTickCount64() - g_camSeen > 1000) {      // no news for a second: not in a site any more
        if (!said) { said = 1; ml->Log(MOD, "camera: the loader has not handed one over (%s)", g_camEvent ? "event in, nothing seen yet" : "no camera event"); }
        return false;
    }
    bool ok = Copy(at + 0x4C0, e, sizeof e) && Copy(at + 0x4E0, a, sizeof a);
    if (ok) {
        ok = std::isfinite(e[0]) && std::isfinite(e[1]) && std::isfinite(e[2]) && std::fabs(e[0]) < 1e5 && std::fabs(e[1]) < 1e4 && std::fabs(e[2]) < 1e5 &&
             std::isfinite(a[0]) && std::isfinite(a[1]) && std::fabs(a[1]) < 1.7f && std::isfinite(a[2]) && a[2] > 0.3f && a[2] < 160;
    } else e[0] = e[1] = e[2] = a[0] = a[1] = a[2] = 0;
    if (said < 2 || (said == 3 && ok)) {
        double me[3] = {}; bool known = ml->PlayerPos(site, me) != 0; said = ok ? 2 : 3;
        ml->Log(MOD, "camera: eye %.1f %.1f %.1f, yaw %.3f, pitch %.3f, view angle %.3f, %.1f m from you%s (%s)", e[0], e[1], e[2], a[0], a[1], a[2],
                std::sqrt((e[0] - me[0]) * (e[0] - me[0]) + (e[1] - me[1]) * (e[1] - me[1]) + (e[2] - me[2]) * (e[2] - me[2])), known ? "" : " (your place unknown)", ok ? "ok" : "not usable");
    }
    if (!ok) return false;
    memcpy(cam.e, e, sizeof e); cam.fov = a[2] < 3.2f ? (float)(a[2] * geom::kDeg) : a[2];
    float cp = std::cos(a[1]); cam.f[0] = std::sin(a[0]) * cp; cam.f[1] = std::sin(a[1]); cam.f[2] = -std::cos(a[0]) * cp;
    return true;
}

// ---- settings (read twice a second: the loader follows the file live)
static struct { bool level = true; int target = 0; double grade = 8; int padView = 0; bool panel = true, labels = true, feet = false, left = false, boxes = true; double nearBy = 40, amber = 10, red = 15, reach = 120, top = 22, size = 1; } S;
static double Num(const char* name, double def, double lo, double hi) {
    char t[64] = ""; ml->Setting(MOD, name, t, sizeof t); char* e = t; double v = strtod(t, &e);
    return e == t || !std::isfinite(v) ? def : v < lo ? lo : v > hi ? hi : v;
}
static bool Starts(const char* name, char c) { char t[64] = ""; ml->Setting(MOD, name, t, sizeof t); return (t[0] | 32) == c; }
static bool g_busy = false;                                // a value is being held or typed: the file must not pull it back
static void Settings() {
    if (g_busy) return;
    static ULONGLONG next = 0; ULONGLONG now = GetTickCount64(); if (now < next) return; next = now + 500;
    S.padView = Starts("pad view", 'r') ? 1 : Starts("pad view", 'f') || Starts("pad view", 'y') ? 2 : 0;
    S.target = Starts("target grade", 's') ? target::Steady : Starts("target grade", 'c') ? target::Set : target::Off; S.grade = Num("target slope", 8, 0, 100); S.level = !Starts("crossfall", 'm');
    S.panel = !Starts("panel", 'f'); S.labels = !Starts("labels", 'f'); S.feet = Starts("units", 'f'); S.left = Starts("panel side", 'l'); S.boxes = !Starts("height boxes", 'f'); S.nearBy = Num("height box distance", 40, 5, 500);
    S.amber = Num("steep warning", 10, 0.1, 1000); S.red = Num("too steep", 15, 0.1, 1000); if (S.red < S.amber) S.red = S.amber;
    S.reach = Num("label distance", 120, 10, 500); S.top = Num("panel top", 22, 0, 80); S.size = Num("panel size", 1, 0.7, 1.6);
}

// ---- text
using Str = std::string;
static Str Fmt(const char* f, double v) { char t[48]; snprintf(t, sizeof t, f, v); if (!strncmp(t, "-0.0", 4) && strtod(t, nullptr) == 0) return t + 1; return t; }
static Str Len(double m) { return S.feet ? Fmt("%.1f ft", m * 3.280839895) : Fmt("%.1f m", m); }
static Str High(double m) {                                // a height change, always with its sign
    double v = S.feet ? m * 3.280839895 : m; if (std::fabs(v) < 0.005) v = 0;
    return Fmt(v == 0 ? "%.2f" : "%+.2f", v) + (S.feet ? " ft" : " m");
}
static Str Pct(double v) { if (std::fabs(v) < 0.05) v = 0; return Fmt(v == 0 ? "%.1f%%" : "%+.1f%%", v); }
static Str TurnText(double t) { double a = std::fabs(t); return a < 0.5 ? Str("straight") : Fmt("%.0f\xC2\xB0", a) + (t > 0 ? " right" : " left"); }
static int Level(double pct) { double a = std::fabs(pct); return a > S.red ? 2 : a > S.amber ? 1 : 0; }
constexpr ImU32 kAmber = IM_COL32(150, 84, 0, 255), kUp = IM_COL32(22, 104, 48, 255), kDown = paper::kRed;
constexpr double kNotch = 0.02;                            // one click of the wheel moves a stick's mark this far
static bool Done(const target::Goal& g) { return std::fabs(g.move) < kNotch; }
static ImU32 MoveCol(const target::Goal& g) { return g.fixed || Done(g) ? paper::kInk : g.move > 0 ? kUp : kDown; }
static Str MoveText(const target::Goal& g, bool full) {    // the words say it too, not the colour alone
    if (g.fixed) return "Keep"; if (Done(g)) return full ? "On target" : "OK";
    return (g.move > 0 ? "Raise " : "Lower ") + Fmt("%.2f", std::fabs(g.move) * (S.feet ? 3.280839895 : 1)) + (S.feet ? " ft" : " m");
}
static ImU32 LevelCol(int l) { return l == 2 ? paper::kRed : l == 1 ? kAmber : paper::kInk; }

// ---- one group worked out: the lines between its sticks, in order
struct Row { int a, b; geom::Seg s; bool hasTurn; double turn; };   // turn: at stick b (a pad: the angle inside the corner)
struct Work { target::Line goal; int byHand = 0; bool road = false, cant = false; survey::Plan plan; survey::Result sv; std::vector<Row> rows; double run = 0, along = 0, area = 0; int steep = -1, over = 0; bool pad = false; geom::Plane plane{}; };
static Work Solve(const Group& g) {
    Work w; std::vector<int> o; bool ring = false;
    if (!g.linked) return w;
    if (g.road) for (size_t i = 0; i < g.p.size(); i++) o.push_back((int)i);
    else { o = geom::Hull(g.p); ring = o.size() >= 3; if (!ring) o = geom::Along(g.p); w.pad = ring; }
    size_t n = o.size(), m = ring ? n : n ? n - 1 : 0;
    for (size_t i = 0; i < m; i++) {
        int a = o[i], b = o[(i + 1) % n]; Row r{ a, b, geom::Measure(g.p[a], g.p[b]), ring || i + 1 < m, 0 };
        if (r.hasTurn) { r.turn = geom::Turn(g.p[a], g.p[b], g.p[o[(i + 2) % n]]); if (ring) r.turn = 180 - std::fabs(r.turn); }
        w.run += r.s.run; w.along += r.s.along; if (Level(r.s.pct)) w.over++;
        if (w.steep < 0 || std::fabs(r.s.pct) > std::fabs(w.rows[w.steep].s.pct)) w.steep = (int)i;
        w.rows.push_back(r);
    }
    if (ring) { w.area = geom::Area(g.p, o); w.plane = geom::Fit(g.p); }
    return w;
}

// ---- drawing
static float K() { return paper::S(); }
static ImVec2 TextSize(ImFont* f, float size, const char* t) { return f->CalcTextSizeA(size * K(), FLT_MAX, 0, t); }
static void Text(ImDrawList* dl, ImFont* f, float size, float x, float y, ImU32 c, const char* t) { dl->AddText(f, size * K(), ImVec2(std::floor(x), std::floor(y)), c, t); }

static std::vector<Str> Wrap(const Str& t, float size, float width) {   // whole words
    std::vector<Str> out(1); size_t i = 0;
    while (i < t.size()) {
        size_t e = t.find(' ', i); if (e == Str::npos) e = t.size();
        Str word = t.substr(i, e - i), line = out.back().empty() ? word : out.back() + " " + word;
        if (!out.back().empty() && TextSize(paper::fLabel, size, line.c_str()).x > width) out.push_back(word); else out.back() = line;
        i = e + 1;
    }
    return out;
}

struct Label { float x, y; double dist; int group, level; Str a, b; bool focus = true, tail = false; ImU32 ca = 0; };   // x, y: what it sits above
struct Open { int group = -1, stick = -1; };              // the stick in height mode
// a pad laid out as a road. Who faces whom is worked out again only when a stick is placed, moved or taken; heights are live
static hand::Book g_book;
static void Survey(const Group& g, int which, Work& w) {
    static std::vector<double> key[8]; static survey::Plan plans[8];
    if (g.road || g.p.size() < 4 || S.padView == 2) { w.cant = !g.road && S.padView == 1 && g.p.size() >= 2; return; }
    std::vector<double> k; for (auto& p : g.p) { k.push_back(p.x); k.push_back(p.z); }
    auto fixed = g_book.Of(which, g.p, g.id); w.byHand = (int)fixed.size(); for (auto& q : fixed) { k.push_back(q.first); k.push_back(q.second); }
    if (k != key[which]) { key[which] = k; plans[which] = survey::Find(g.p, fixed); }
    w.plan = plans[which]; w.sv = survey::Measure(g.p, w.plan);
    bool can = w.sv.at.size() >= 2 && w.sv.wavg > 0.3; w.road = can && (S.padView == 1 || w.byHand || survey::RoadLike(w.plan, w.sv, g.p.size())); w.cant = S.padView == 1 && !can;
}
static void Target(const Group& g, Work& w) {
    if (S.target == target::Off) return;
    if (w.road) w.goal = target::Pad(g.p, w.plan, w.sv, S.target, S.grade, S.level);
    else if (g.road && g.linked) w.goal = target::Road(g.p, S.target, S.grade);
}
static int PairOf(const Work& w, int stick) {              // the pair a stick stands in
    if (w.road && stick >= 0) for (size_t i = 0; i < w.plan.pairs.size(); i++) { auto& q = w.plan.pairs[i]; if ((q.l.a == stick && q.l.b == stick) || (q.r.a == stick && q.r.b == stick)) return (int)i; }
    return -1;
}
static Str Cross(double pct) { return std::fabs(pct) < 0.25 ? Str("level") : Fmt("%.1f%%", std::fabs(pct)) + (pct > 0 ? " left" : " right"); }   // the side it falls to

constexpr float kFade = 0.42f;                             // what is not joined to the chosen stick
static float g_minTall = 1.2f;
// the top of a stick as the game draws it: 10 cm over its mark, and never shorter than its least height
static geom::P Top(const Group& g, int i) { geom::P p = g.p[i]; p.y = std::max(p.y + 0.1, (double)g.foot[i] + g_minTall); return p; }
static ImU32 A(ImU32 c, float a) { return paper::Col(c, a); }

static void Labels(const std::vector<Group>& gs, const std::vector<Work>& ws, const geom::Cam& cam, ImVec2 org, ImVec2 disp, ImVec2 avoidA, ImVec2 avoidB, Open open, int only, int focus) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); std::vector<Label> out; const float k = K();
    if (only < 0) only = open.group;
    if (only < 0) return;
    const Group& g = gs[only]; const Work& w = ws[only]; const ImU32 gc = kCols[only];
    auto dist = [&](const geom::P& p) { return std::sqrt((p.x - cam.e[0]) * (p.x - cam.e[0]) + (p.z - cam.e[2]) * (p.z - cam.e[2]) + (p.y - cam.e[1]) * (p.y - cam.e[1])); };
    auto at = [&](const geom::P& p, float& x, float& y) {
        double v[3]; if (!geom::View(cam, p, v) || v[2] < 0.5) return false;
        geom::Screen(cam, v, disp.x, disp.y, x, y); x += org.x; y += org.y; return x > org.x && y > org.y && x < org.x + disp.x && y < org.y + disp.y;
    };
    // who gets room first: the chosen stick 3, its measurements 2, the sticks it joins 1, the rest 0 (faded)
    const int fp = PairOf(w, focus);
    auto joined = [&](int i) { if (i == focus) return 3; if (w.road) { int q = PairOf(w, i); return q >= 0 && fp >= 0 && std::abs(q - fp) <= 1 ? 1 : 0; } for (const Row& r : w.rows) if ((r.a == focus && r.b == i) || (r.b == focus && r.a == i)) return 1; return 0; };
    auto put = [&](const geom::P& p, int level, Str a, Str b, int first, bool tail, ImU32 ca = 0) {
        double d = dist(p); float x, y; if ((d > S.reach && !first) || !at(p, x, y)) return;
        out.push_back({ x, y, d - first * 1e6, only, level, std::move(a), std::move(b), first > 0, tail, ca });
    };
    auto boxed = [&](int i) { return open.group == only && i != open.stick && std::hypot(g.p[i].x - g.p[open.stick].x, g.p[i].z - g.p[open.stick].z) <= S.nearBy; };
    const bool aim = S.labels && w.goal.ok; auto aimed = [&](int i) { return aim && w.goal.has[i]; };
    auto clicks = [&](int i) { const target::Goal& q = w.goal.goal[i]; int n = (int)std::lround(std::fabs(q.move) / kNotch); return q.fixed ? Str(i ? "This end stays put" : "The start stays put") : Done(q) ? Str("Nothing to do") : std::to_string(n) + (n == 1 ? " scroll click" : " scroll clicks"); };
    if (open.group == only) for (int i = 0; i < (int)g.p.size(); i++) if (boxed(i) && !aimed(i)) {      // height mode: how each stick near compares
        double d = g.p[i].y - g.p[open.stick].y, up = g.p[i].y - g.foot[i], unit = S.feet ? 3.280839895 : 1; const char* u = S.feet ? " ft" : " m";
        put(Top(g, i), 0, std::fabs(d * unit) < 0.005 ? Str("Same height") : Fmt("%.2f", std::fabs(d) * unit) + u + (d > 0 ? " higher" : " lower"),
            std::fabs(up * unit) < 0.005 ? Str("Mark at ground level") : "Mark " + Fmt("%.2f", std::fabs(up) * unit) + u + (up < 0 ? " below ground" : " above ground"), joined(i), true);
    }
    if (aim) for (int i = 0; i < (int)g.p.size(); i++) if (w.goal.has[i]) {               // the target: what each stick needs
        const target::Goal& q = w.goal.goal[i]; double d = open.group == only ? g.p[i].y - g.p[open.stick].y : 0; Str low = "Stick " + std::to_string(i + 1); int j = joined(i);
        if (boxed(i)) low += Str("  |  ") + (std::fabs(d) < 0.005 ? Str("Same height") : Fmt("%.2f", std::fabs(d) * (S.feet ? 3.280839895 : 1)) + (S.feet ? " ft" : " m") + (d > 0 ? " higher" : " lower")); else if (j == 3) low += "  |  " + clicks(i);
        put(Top(g, i), 0, MoveText(q, true), low, j == 3 ? 3 : j == 1 ? 2 : j, true, MoveCol(q));
    }
    if (S.labels && w.road) {                              // the pad as a road: its middle, its edges and the ties across
        auto line = [&](const geom::P& a, const geom::P& b, float wide, float f) {
            double va[3], vb[3]; if (!geom::View(cam, a, va) || !geom::View(cam, b, vb) || (va[2] <= 0.5 && vb[2] <= 0.5)) return;
            double *lo = va[2] < vb[2] ? va : vb, *hi = lo == va ? vb : va; if (lo[2] < 0.5) { double t = (0.5 - lo[2]) / (hi[2] - lo[2]); for (int i = 0; i < 3; i++) lo[i] += (hi[i] - lo[i]) * t; }
            float x0, y0, x1, y1; geom::Screen(cam, va, disp.x, disp.y, x0, y0); geom::Screen(cam, vb, disp.x, disp.y, x1, y1); ImVec2 p0(org.x + x0, org.y + y0), p1(org.x + x1, org.y + y1);
            dl->AddLine(p0, p1, A(IM_COL32(20, 16, 8, 150), f), (wide + 2.5f) * k); dl->AddLine(p0, p1, A(gc, f), wide * k);
        };
        const auto& at = w.sv.at; const Str dh = paper::fBold->IsGlyphInFont((ImWchar)0x394) ? "\xCE\x94 Height: " : "Height change: ";
        for (int i = 0; i < (int)at.size(); i++) {
            const bool me = i == fp, by = fp >= 0 && std::abs(i - fp) == 1; const double far_ = dist(at[i].c); if (far_ > S.reach && !me) continue;
            line(at[i].l, at[i].r, me ? 3.5f : 1.5f, me ? 1 : kFade);
            if (i + 1 < (int)at.size()) {
                const bool hot = fp >= 0 && (i == fp || i + 1 == fp); line(at[i].c, at[i + 1].c, hot ? 3.5f : 2, hot ? 1 : kFade); line(at[i].l, at[i + 1].l, 1, kFade); line(at[i].r, at[i + 1].r, 1, kFade);
                if (hot) { const geom::Seg& s = w.sv.to[i]; int lv = Level(s.pct); geom::P mid{ (at[i].c.x + at[i + 1].c.x) / 2, (at[i].c.z + at[i + 1].c.z) / 2, (at[i].c.y + at[i + 1].c.y) / 2 };
                    put(mid, lv, "Distance: " + Len(s.run) + "  |  " + dh + High(s.rise), "Slope: " + Pct(s.pct) + (lv == 2 ? "  |  Very steep" : lv ? "  |  Steep" : ""), 2, false); }
            }
            if ((open.group == only || aim) && !me) continue;       // height mode: the boxes over the sticks have the room
            Str name = "Pair " + std::to_string(i + 1), wide = Len(at[i].width);
            if (me) put(at[i].c, 0, name + "  |  Width: " + wide, "Crossfall: " + (std::fabs(at[i].cross) < 0.25 ? Str("level") : Fmt("%.1f%%", std::fabs(at[i].cross)) + ", " + (at[i].fall > 0 ? "left " : "right ") + High(std::fabs(at[i].fall)).substr(1) + " lower") + (std::fabs(at[i].turn) >= 3 ? "  |  Bends " + TurnText(at[i].turn) : ""), 3, false);
            else put(at[i].c, 0, name, wide + " wide", by ? 1 : 0, false);
        }
    }
    const bool lines = S.labels && !w.road;
    const Str dh = paper::fBold->IsGlyphInFont((ImWchar)0x394) ? "\xCE\x94 Height: " : "Height change: ";
    if (lines) for (const Row& r : w.rows) {
        const geom::P &a = g.p[r.a], &b = g.p[r.b]; bool hot = r.a == focus || r.b == focus;
        geom::P mid{ (a.x + b.x) / 2, (a.z + b.z) / 2, (a.y + b.y) / 2 }; if (std::min(dist(mid), std::min(dist(a), dist(b))) > S.reach) continue;
        double va[3], vb[3];
        if (geom::View(cam, a, va) && geom::View(cam, b, vb) && (va[2] > 0.5 || vb[2] > 0.5)) {
            double *lo = va[2] < vb[2] ? va : vb, *hi = lo == va ? vb : va;    // the part in front of the camera
            if (lo[2] < 0.5) { double t = (0.5 - lo[2]) / (hi[2] - lo[2]); for (int i = 0; i < 3; i++) lo[i] += (hi[i] - lo[i]) * t; }
            float x0, y0, x1, y1; geom::Screen(cam, va, disp.x, disp.y, x0, y0); geom::Screen(cam, vb, disp.x, disp.y, x1, y1);
            ImVec2 p0(org.x + x0, org.y + y0), p1(org.x + x1, org.y + y1); float f = hot ? 1 : kFade;
            dl->AddLine(p0, p1, A(IM_COL32(20, 16, 8, 150), f), (hot ? 6 : 3) * k); dl->AddLine(p0, p1, A(gc, f), (hot ? 3.5f : 1.5f) * k);
        }
        int lv = Level(r.s.pct);
        if (hot || !aim) put(mid, lv, "Distance: " + Len(r.s.run) + "  |  " + dh + High(r.s.rise), "Slope: " + Pct(r.s.pct) + (lv == 2 ? "  |  Very steep" : lv ? "  |  Steep" : ""), hot ? 2 : 0, false);
        if (r.hasTurn && !boxed(r.b) && !aim) put(Top(g, r.b), 0, "Stick " + std::to_string(r.b + 1), w.pad ? "Corner: " + Fmt("%.0f\xC2\xB0", r.turn) : r.turn > -0.5 && r.turn < 0.5 ? Str("Straight on") : "Turn: " + TurnText(r.turn), joined(r.b), true);
    }
    if (lines && !w.pad && !aim && !w.rows.empty()) {
        int a = w.rows.front().a, b = w.rows.back().b;
        if (!boxed(a)) put(Top(g, a), 0, "Stick " + std::to_string(a + 1), "Start", joined(a), true);
        if (!boxed(b)) put(Top(g, b), 0, "Stick " + std::to_string(b + 1), "End", joined(b), true);
    }
    if (aim) {                                             // the road it would make: dashed, with how far each mark is off it
        auto seg = [&](const geom::P& a, const geom::P& b, ImU32 c, float wide) {
            double va[3], vb[3]; if (!geom::View(cam, a, va) || !geom::View(cam, b, vb) || (va[2] <= 0.5 && vb[2] <= 0.5)) return;
            double *lo = va[2] < vb[2] ? va : vb, *hi = lo == va ? vb : va; if (lo[2] < 0.5) { double t = (0.5 - lo[2]) / (hi[2] - lo[2]); for (int i = 0; i < 3; i++) lo[i] += (hi[i] - lo[i]) * t; }
            float x0, y0, x1, y1; geom::Screen(cam, va, disp.x, disp.y, x0, y0); geom::Screen(cam, vb, disp.x, disp.y, x1, y1); ImVec2 p0(org.x + x0, org.y + y0), p1(org.x + x1, org.y + y1);
            dl->AddLine(p0, p1, IM_COL32(20, 16, 8, 200), (wide + 3) * k); dl->AddLine(p0, p1, c, wide * k);
        };
        double left = 0; bool on = true;                   // dashes of 1 m and gaps of 0.7 m on the ground, carried over each stick
        for (size_t i = 0; i + 1 < w.goal.mid.size(); i++) {
            const geom::P &a = w.goal.mid[i], &b = w.goal.mid[i + 1]; double L = std::hypot(b.x - a.x, b.z - a.z), s = 0; if (L < 1e-6) continue;
            const bool far_ = std::min(dist(a), dist(b)) > S.reach; if (left <= 0) left = 1;
            while (s < L) { double e = std::min(L, s + left); if (on && !far_) { auto on_ = [&](double q) { return geom::P{ a.x + (b.x - a.x) * q / L, a.z + (b.z - a.z) * q / L, a.y + (b.y - a.y) * q / L }; }; seg(on_(s), on_(e), IM_COL32(255, 250, 232, 255), 3.5f); } left -= e - s; s = e; if (left <= 1e-9) on = !on, left = on ? 1 : 0.7; }
        }
        for (size_t i = 0; i < g.p.size(); i++) if (w.goal.has[i] && !w.goal.goal[i].fixed && !Done(w.goal.goal[i]) && dist(g.p[i]) <= S.reach) {
            const target::Goal& q = w.goal.goal[i]; geom::P to = g.p[i]; to.y = q.y; const ImU32 c = q.move > 0 ? IM_COL32(74, 190, 96, 255) : IM_COL32(232, 88, 66, 255); seg(g.p[i], to, c, 3);
            float tx, ty; if (at(to, tx, ty)) { float r = 5 * k, s = q.move > 0 ? -r : r; ImVec2 v[3] = { { tx - r, ty - s }, { tx + r, ty - s }, { tx, ty + s } };   // an arrow head, up or down
                dl->AddTriangleFilled(ImVec2(tx - r * 1.5f, ty - s * 1.35f), ImVec2(tx + r * 1.5f, ty - s * 1.35f), ImVec2(tx, ty + s * 1.6f), IM_COL32(20, 16, 8, 200)); dl->AddTriangleFilled(v[0], v[1], v[2], c); }
        }
    }
    float rx = 0, ry = 0; const bool ring = focus >= 0 && at(Top(g, focus), rx, ry);
    std::sort(out.begin(), out.end(), [](const Label& a, const Label& b) { return a.dist < b.dist; });
    std::vector<ImVec4> used{ ImVec4(avoidA.x, avoidA.y, avoidB.x, avoidB.y) };     // the chosen stick's labels win the room, then the nearest
    for (ImGuiWindow* win : ImGui::GetCurrentContext()->Windows)       // the game's own HUD, and any other mod's window
        if (win->WasActive && !win->Hidden && !(win->Flags & ImGuiWindowFlags_ChildWindow) && (strncmp(win->Name, "##stick_measure", 15) || !strcmp(win->Name, "##stick_measure_menu")) && strncmp(win->Name, "Debug##", 7) &&
            win->Size.x > 4 && win->Size.y > 4 && (win->Size.x < disp.x * 0.6f || win->Size.y < disp.y * 0.35f)) used.push_back(ImVec4(win->Pos.x, win->Pos.y, win->Pos.x + win->Size.x, win->Pos.y + win->Size.y));
    if (ring) used.push_back(ImVec4(rx - 9 * k, ry - 9 * k, rx + 9 * k, ry + 9 * k));
    struct Box { const Label* l; ImVec2 p, q; float ah; }; std::vector<Box> boxes;
    for (const Label& l : out) {
        ImVec2 a = TextSize(paper::fBold, 16, l.a.c_str()), b = TextSize(paper::fLabel, 15, l.b.c_str());
        float px = 10 * k, py = 6 * k, bar = 5 * k, wd = std::max(a.x, b.x) + px * 2 + bar, h = a.y + b.y + py * 2 + 2 * k, gap = (l.tail ? 16 : 12) * k;
        // straight above first, then beside, then higher up; a measurement may also go under its line, a stick's label never
        const float side = wd / 2 + 16 * k, up = h + 6 * k, down = h + gap * 2;
        const float tryAt[][2] = { { 0, 0 }, { -side, 0 }, { side, 0 }, { 0, down }, { -side, down }, { side, down }, { 0, -up }, { -side, -up }, { side, -up }, { 0, -up * 2 }, { -side, -up * 2 }, { side, -up * 2 } };
        for (int o = 0; o < (l.focus ? 12 : 1); o++) {
            const int c = aim && !l.tail && o < 6 ? (o + 3) % 6 : o;     // under the line, clear of the dashes
            if (l.tail && tryAt[c][1] > 0) continue;
            ImVec2 p(std::floor(l.x - wd / 2 + tryAt[c][0]), std::floor(l.y - gap - h + tryAt[c][1])), q(p.x + wd, p.y + h);
            bool room = p.y > org.y + 4 * k && q.y < org.y + disp.y - 4 * k && (c == 0 || (p.x > org.x + 4 * k && q.x < org.x + disp.x - 4 * k));
            for (size_t u = 0; room && u < used.size(); u++) if (p.x < used[u].z + 3 * k && q.x > used[u].x - 3 * k && p.y < used[u].w + 3 * k && q.y > used[u].y - 3 * k) room = false;
            if (room) { used.push_back(ImVec4(p.x, p.y, q.x, q.y)); boxes.push_back({ &l, p, q, a.y }); break; }
        }
    }
    for (int pass = 0; pass < 2; pass++) for (const Box& o : boxes) {      // every pointer first, so none runs over a label
        const Label& l = *o.l; ImVec2 p = o.p, q = o.q; float f = l.focus ? 1 : kFade, px = 10 * k, py = 6 * k, bar = 5 * k;
        if (!pass) {
            ImVec2 from(std::min(std::max(l.x, p.x + 8 * k), q.x - 8 * k), l.y < p.y ? p.y : q.y), to(l.x, l.y);
            dl->AddLine(from, to, A(IM_COL32(20, 16, 8, 130), f), 4 * k); dl->AddLine(from, to, A(gc, f), 2 * k); continue;
        }
        dl->AddRectFilled(ImVec2(p.x + 1, p.y + 2 * k), ImVec2(q.x + 1, q.y + 2 * k), A(IM_COL32(0, 0, 0, 60), f), 3 * k);
        dl->AddRectFilled(p, q, A(IM_COL32(240, 226, 176, 242), l.ca && !l.focus ? 0.8f : f), 3 * k);
        dl->AddRectFilled(p, ImVec2(p.x + bar, q.y), A(gc, f), 3 * k, ImDrawFlags_RoundCornersLeft);
        float tf = l.focus ? 1 : 0.8f;                     // faded, but still readable up close
        Text(dl, paper::fBold, 16, p.x + bar + px, p.y + py, A(l.ca ? l.ca : paper::kInk, l.ca ? 1 : tf), l.a.c_str());
        Text(dl, paper::fLabel, 15, p.x + bar + px, p.y + py + o.ah + 2 * k, A(LevelCol(l.level), tf), l.b.c_str());
    }
    if (ring) {                                            // the chosen stick: a ring on its top
        dl->AddCircle(ImVec2(rx, ry), 9 * k, IM_COL32(20, 16, 8, 170), 0, 5 * k); dl->AddCircle(ImVec2(rx, ry), 9 * k, paper::kPaper, 0, 2.5f * k); dl->AddCircleFilled(ImVec2(rx, ry), 4 * k, gc);
    }
}

struct Cell { Str t; ImU32 c = paper::kInk; bool bold = false; };
struct Table { std::vector<Str> head; std::vector<float> at; std::vector<std::vector<Cell>> rows; std::vector<char> hot; Str unit; std::vector<std::pair<Str, Cell>> sum; };
// what the target comes to
static void Aim(const Group& g, const Work& w, Table& t) {
    if (S.target == target::Off) return;
    if (!w.goal.ok) { t.sum.push_back({ "Target grade", { "roads only", paper::kMuted } }); return; }
    int todo = 0, most = -1; for (int i = 0; i < (int)g.p.size(); i++) if (w.goal.has[i] && !w.goal.goal[i].fixed && !Done(w.goal.goal[i])) { todo++; if (most < 0 || std::fabs(w.goal.goal[i].move) > std::fabs(w.goal.goal[most].move)) most = i; }
    t.sum.push_back({ S.target == target::Steady ? "Target, both ends kept" : "Target, start kept", { Pct(w.goal.slope), paper::kInk } });
    t.sum.push_back({ "Sticks to move", { todo ? std::to_string(todo) : Str("none, all on target"), todo ? paper::kInk : kUp } });
    if (most >= 0) t.sum.push_back({ "Biggest move (stick " + std::to_string(most + 1) + ")", { MoveText(w.goal.goal[most], true), MoveCol(w.goal.goal[most]) } });
    if (S.target == target::Set) { double o = w.goal.endOff; t.sum.push_back({ "Far end would sit", { std::fabs(o) < kNotch ? Str("where it is now") : High(std::fabs(o)).substr(1) + (o > 0 ? " higher" : " lower"), paper::kInk } }); }
}
static Table Tabulate(const Group& g, const Work& w, int focus) {
    Table t; auto n = [](int i) { return std::to_string(i + 1); };
    const bool aim = w.goal.ok; auto cell = [&](int i) { return i >= 0 && w.goal.has[i] ? Cell{ MoveText(w.goal.goal[i], false), w.goal.goal[i].fixed ? paper::kMuted : MoveCol(w.goal.goal[i]), !w.goal.goal[i].fixed && !Done(w.goal.goal[i]) } : Cell{ "-", paper::kMuted }; };
    if (w.road) {                                          // the pad as a road, pair by pair along its middle
        const auto& v = w.sv; const int m = (int)v.at.size(), fp = PairOf(w, focus); t.head = { "Pair", "Width", "Crossfall", "To next", "Height", "Slope" }; t.at = { 98, 186, 256, 330, 398 }; t.unit = "pairs"; int over = 0;
        if (aim) t.head = { "Pair", "Left stick", "Right stick", "To next", "Slope now" }, t.at = { 146, 254, 326, 398 };
        for (int i = 0; i < m; i++) {
            std::vector<Cell> r{ { n(i), paper::kInk, true }, { Len(v.at[i].width) }, { Cross(v.at[i].cross) } };
            if (aim) { auto& q = w.plan.pairs[i]; r = { r[0], cell(q.l.a == q.l.b ? q.l.a : -1), cell(q.r.a == q.r.b ? q.r.a : -1) }; if (i + 1 < m) { int lv = Level(v.to[i].pct); over += lv > 0; r.push_back({ Len(v.to[i].run) }); r.push_back({ Pct(v.to[i].pct), LevelCol(lv), lv > 0 }); } else { r.push_back({ "end", paper::kMuted }); r.push_back({ "" }); } }
            else if (i + 1 < m) { int lv = Level(v.to[i].pct); over += lv > 0; r.push_back({ Len(v.to[i].run) }); r.push_back({ High(v.to[i].rise) }); r.push_back({ Pct(v.to[i].pct), LevelCol(lv), lv > 0 }); } else { r.push_back({ "end", paper::kMuted }); r.push_back({ "" }); r.push_back({ "" }); }
            t.rows.push_back(r); t.hot.push_back(i == fp);
        }
        const geom::Seg& s = v.to[v.steep]; double avg = v.run > 0 ? v.rise / v.run * 100 : 0;
        t.sum = { { "Road length, down the middle", { Len(v.run) } }, { "Start to end", { High(v.rise) + "  " + Pct(avg) } }, { "Steepest (" + n(v.steep) + " to " + n(v.steep + 1) + ")", { Pct(s.pct), LevelCol(Level(s.pct)) } },
                  { "Width", { Fmt("%.1f", v.wmin * (S.feet ? 3.280839895 : 1)) + " to " + Len(v.wmax) } }, { "Most crossfall (pair " + n(v.tilt) + ")", { Cross(v.at[v.tilt].cross) } } };
        if (over) t.sum.push_back({ Fmt("Sections over %g%%", S.amber), { std::to_string(over), LevelCol(Level(s.pct)) } });
        if (w.plan.lone) t.sum.push_back({ "Sticks with no partner", { std::to_string(w.plan.lone), kAmber } });
        if (w.byHand) t.sum.push_back({ "Pairs you set by hand", { std::to_string(w.byHand) } });
        Aim(g, w, t);
        return t;
    }
    if (w.rows.empty()) return t;
    t.head = { "Sticks", "Distance", "Height", "Slope", w.pad ? "Corner" : "Turn" }; t.at = { 150, 232, 304, 398 }; t.unit = "sections";
    if (aim) {                                             // stick by stick: what to do, and the slope as it is now
        t.head = { "Stick", "Target", "To next", "Height", "Slope now" }; t.at = { 156, 236, 312, 398 }; t.unit = "sticks";
        for (int i = 0; i < (int)g.p.size(); i++) {
            std::vector<Cell> r{ { n(i), paper::kInk, true }, cell(i) };
            if (i < (int)w.rows.size()) { const geom::Seg& q = w.rows[i].s; int lv = Level(q.pct); r.push_back({ Len(q.run) }); r.push_back({ High(q.rise) }); r.push_back({ Pct(q.pct), LevelCol(lv), lv > 0 }); } else { r.push_back({ "end", paper::kMuted }); r.push_back({ "" }); r.push_back({ "" }); }
            t.rows.push_back(r); t.hot.push_back(i == focus);
        }
    } else for (const Row& r : w.rows) {
        int lv = Level(r.s.pct); t.hot.push_back(r.a == focus || r.b == focus);
        t.rows.push_back({ { n(r.a) + " to " + n(r.b), paper::kInk, true }, { Len(r.s.run) }, { High(r.s.rise) }, { Pct(r.s.pct), LevelCol(lv), lv > 0 },
                           { !r.hasTurn ? Str("end") : w.pad ? Fmt("%.0f\xC2\xB0", r.turn) : TurnText(r.turn), r.hasTurn ? paper::kInk : paper::kMuted } });
    }
    const Row& s = w.rows[w.steep]; t.sum.push_back({ w.pad ? "Distance round the edge" : "Total distance", { Len(w.run) } });
    if (w.pad) {
        t.sum.push_back({ "Area", { S.feet ? Fmt("%.0f sq ft", w.area * 10.763910417) : Fmt("%.1f m\xC2\xB2", w.area) } });
        if (w.plane.ok) { t.sum.push_back({ "Overall fall", { Fmt("%.1f%%", w.plane.pct), LevelCol(Level(w.plane.pct)) } });
                          t.sum.push_back({ "Furthest mark off a flat plane", { High(w.plane.off).substr(w.plane.off >= (S.feet ? 0.0016 : 0.005) ? 1 : 0) } }); }
    } else {
        const Row &f = w.rows.front(), &l = w.rows.back(); double rise = g.p[l.b].y - g.p[f.a].y;
        t.sum.push_back({ "Total along the slope", { Len(w.along) } }); t.sum.push_back({ "Start to end", { High(rise) + "  " + Pct(w.run > 0 ? rise / w.run * 100 : 0) } });
    }
    t.sum.push_back({ "Steepest (" + n(s.a) + " to " + n(s.b) + ")", { Pct(s.s.pct), LevelCol(Level(s.s.pct)) } });
    if (w.over) t.sum.push_back({ Fmt("Sections over %g%%", S.amber), { std::to_string(w.over), LevelCol(Level(s.s.pct)) } });
    Aim(g, w, t);
    return t;
}
static void Panel(const std::vector<Group>& gs, const std::vector<Work>& ws, int sel, bool bad, bool haveCam, ImVec2 org, ImVec2 disp, ImVec2& boxA, ImVec2& boxB, int focus) {
    const float k = K(), pad = 16 * k, W = 430 * k, rh = 23 * k; constexpr int MAX = 12;
    const Group* g = sel >= 0 ? &gs[sel] : nullptr; const Work* w = sel >= 0 ? &ws[sel] : nullptr;
    Table t; if (g && !bad) t = Tabulate(*g, *w, focus);
    int n = (int)t.rows.size(), from = 0;
    if (n > MAX) { int at = 0; for (int i = 0; i < n; i++) if (t.hot[i]) { at = i; break; } from = std::min(std::max(at - MAX / 2 + 1, 0), n - MAX); }   // a long road: the rows round the chosen stick
    int show = std::min(n, MAX); Str note;
    if (bad) note = "The stick data doesn't look right, so nothing is shown. Restart the game, and if it stays, send Claude mods\\modloader.log.";
    else if (!g) note = "No grade sticks yet. Get out, take out the grade sticks and place two.";
    else if (g->p.empty()) note = Str("No ") + (char)(kNames[sel][0] + 32) + (kNames[sel] + 1) + " sticks yet. Place two to measure between them.";
    else if (!g->linked) note = "Waiting for the game to lay out this road. If this stays, move or add a stick.";
    else if (!n) note = "One stick so far. Place another in this colour to measure between them.";
    else if (w->cant) note = "Can't pair these up as a road yet. Place at least two sticks along each edge.";
    char key[24] = ""; ml->KeyName(MOD, "menu key", key, sizeof key); Str keys = Str(key) + " for the menu";
    std::vector<Str> lines; if (!note.empty()) lines = Wrap(note, 15, W - pad * 2);
    float noteH = lines.empty() ? 0 : lines.size() * 20 * k + 6 * k;
    float H = pad + 34 * k + (n ? 24 * k + show * rh + (n > MAX ? 20 * k : 0) + 14 * k + t.sum.size() * rh : 0) + noteH + (S.labels && !haveCam ? 20 * k : 0) + 30 * k + pad * 0.6f;
    float m = 18 * k, x = org.x + (S.left ? m : disp.x - W - m), y = org.y + disp.y * (float)S.top / 100;
    y = std::max(org.y + 30 * k, std::min(y, org.y + disp.y - H - m)); x = std::floor(x); y = std::floor(y);
    boxA = ImVec2(x, y - 24 * k); boxB = ImVec2(x + W, y + H);
    ImGui::SetNextWindowPos(ImVec2(x, y)); ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = ImGui::Begin("##stick_measure", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    if (open) {
        paper::Sheet(); ImDrawList* dl = ImGui::GetWindowDrawList(); float cy = y + pad;
        auto right = [&](ImFont* f, float size, float xr, float yy, ImU32 c, const Str& s) { Text(dl, f, size, xr - TextSize(f, size, s.c_str()).x, yy, c, s.c_str()); };
        Text(dl, paper::fBlack, 22, x + pad, cy, paper::kInk, w && w->road ? "Road survey" : "Stick Measure");
        if (g) {
            Str s = Str(kNames[sel]) + (g->road ? " road" : " pad"); float tw = TextSize(paper::fBold, 16, s.c_str()).x;
            Text(dl, paper::fBold, 16, x + W - pad - tw, cy + 5 * k, paper::kInk, s.c_str());
            dl->AddRectFilled(ImVec2(x + W - pad - tw - 20 * k, cy + 7 * k), ImVec2(x + W - pad - tw - 7 * k, cy + 20 * k), kCols[sel], 2 * k);
        }
        cy += 34 * k;
        for (size_t i = 0; i < lines.size(); i++) Text(dl, paper::fLabel, 15, x + pad, cy + i * 20 * k, paper::kInk, lines[i].c_str());
        cy += noteH;
        if (n) {
            Text(dl, paper::fLabel, 13, x + pad, cy, paper::kMuted, t.head[0].c_str());
            for (size_t i = 0; i < t.at.size(); i++) right(paper::fLabel, 13, x + pad + t.at[i] * k, cy, paper::kMuted, t.head[i + 1]);
            cy += 20 * k; dl->AddRectFilled(ImVec2(x + pad, cy), ImVec2(x + W - pad, cy + paper::Px(1.5f)), paper::kInk); cy += 4 * k;
            for (int i = from; i < from + show; i++) {
                float ty = cy + 3 * k;
                if (t.hot[i]) {                            // joined to the chosen stick
                    dl->AddRectFilled(ImVec2(x + pad - 7 * k, cy), ImVec2(x + W - pad + 7 * k, cy + rh), A(kCols[sel], 0.20f)); dl->AddRectFilled(ImVec2(x + pad - 7 * k, cy), ImVec2(x + pad - 3 * k, cy + rh), kCols[sel]);
                } else if ((i - from) & 1) dl->AddRectFilled(ImVec2(x + pad - 5 * k, cy), ImVec2(x + W - pad + 5 * k, cy + rh), IM_COL32(120, 96, 30, 22), 3 * k);
                const auto& r = t.rows[i]; Text(dl, paper::fBold, 15, x + pad, ty, r[0].c, r[0].t.c_str());
                for (size_t q = 1; q < r.size(); q++) right(r[q].bold ? paper::fBold : paper::fLabel, 15, x + pad + t.at[q - 1] * k, ty, r[q].c, r[q].t);
                cy += rh;
            }
            if (n > MAX) { Str s = "Showing " + std::to_string(from + 1) + " to " + std::to_string(from + show) + " of " + std::to_string(n) + " " + t.unit; Text(dl, paper::fLabel, 13, x + pad, cy + 3 * k, paper::kMuted, s.c_str()); cy += 20 * k; }
            cy += 7 * k; dl->AddRectFilled(ImVec2(x + pad, cy), ImVec2(x + W - pad, cy + 1), paper::kRule); cy += 7 * k;
            for (auto& l : t.sum) { Text(dl, paper::fLabel, 15, x + pad, cy + 3 * k, paper::kInk, l.first.c_str()); right(paper::fBold, 15, x + W - pad, cy + 3 * k, l.second.c, l.second.t); cy += rh; }
        }
        if (S.labels && !haveCam) { Text(dl, paper::fLabel, 13, x + pad, cy + 3 * k, paper::kMuted, "Floating labels are waiting for the camera"); cy += 20 * k; }
        Text(dl, paper::fLabel, 13, x + pad, cy + 12 * k, paper::kMuted, keys.c_str());
    }
    ImGui::End();
}

// ---- are the grade sticks in your hand? The tool stays picked while you drive, so the game's own "on foot" test (it only
// reads) is asked as well, once its first bytes are checked. The same test Road Works uses.
static bool Holding(uintptr_t site) {
    static int state = 0; static int (*onFoot)(uintptr_t) = nullptr;
    if (!state) {
        static const uint8_t want[14] = { 0x48, 0x83, 0xEC, 0x38, 0x49, 0x89, 0xCA, 0x83, 0xB9, 0x60, 0x5B, 0x01, 0x00, 0x02 }; uint8_t got[14] = {};
        uintptr_t at = (uintptr_t)ml->game + 0xD14640; bool ok = ml->game && Copy(at, got, sizeof got) && !memcmp(got, want, sizeof want);
        state = ok ? 1 : -1; if (ok) onFoot = (int (*)(uintptr_t))at; else ml->Log(MOD, "the on-foot test is not where it was: going by the tool alone");
    }
    int32_t tool = 0; if (!Copy(site + kTool, &tool, 4) || tool != 1) return false;
    return !onFoot || (onFoot(site) & 0xFF) != 0;
}

// ---- the menu (F4): every choice in one place, saved as soon as it is clicked
static bool g_menu = false, g_mouse = false;             // out, and the mouse is ours (else it is the game's: look and walk)
static void Mouse(bool on) { if (g_mouse != on) { g_mouse = on; ml->FreeMouse(MOD, on ? 1 : 0); ml->Log(MOD, "mouse %s", on ? "to the panel" : "back to the game"); } }
static void Menu(bool on) { if (g_menu != on) { g_menu = on; Mouse(on); ml->Log(MOD, "menu %s", on ? "opened" : "closed"); } }
static void Save(const char* name, const Str& v) { if (!ml->SetSetting(MOD, name, v.c_str())) ml->Toast("Stick Measure couldn't save that. It lasts until you quit."); }
// the paper look of the loader's own buttons, in sentence case
static bool Btn(const char* t, ImVec2 size, bool chosen, float font, float h) {
    ImVec2 a = ImGui::GetCursorScreenPos(); a = ImVec2(std::floor(a.x), std::floor(a.y)); size.x = std::floor(size.x); h = std::floor(h); ImGui::SetCursorScreenPos(a);
    ImVec2 b(a.x + size.x, a.y + h), ts = TextSize(paper::fBold, font, t);
    bool hit = ImGui::InvisibleButton(t, ImVec2(size.x, h)), ink = chosen || ImGui::IsItemActive(); ImDrawList* dl = ImGui::GetWindowDrawList();
    if (ink) dl->AddRectFilled(a, b, paper::kInk);
    else { if (ImGui::IsItemHovered()) dl->AddRectFilled(a, b, paper::Col(paper::kInk, 0.11f)); paper::Frame(dl, a, b, paper::Px(2), paper::kInk); }
    Text(dl, paper::fBold, font, a.x + (size.x - ts.x) / 2, a.y + (h - ts.y) / 2, ink ? paper::kPaper : paper::kInk, t);
    return hit;
}
// a row: what it is on the left, its two choices on the right with the current one filled in. True when it changed.
static bool Choice(const char* what, const char* a, const char* b, bool& first) {
    const float k = K(), bw = 104 * k, bh = 38 * k, full = ImGui::GetContentRegionAvail().x; bool was = first;
    ImGui::PushID(what); ImVec2 p = ImGui::GetCursorScreenPos();
    Text(ImGui::GetWindowDrawList(), paper::fLabel, 16, p.x, p.y + (bh - 16 * k) / 2 - k, paper::kInk, what);
    ImGui::SetCursorScreenPos(ImVec2(p.x + full - bw * 2 - 6 * k, p.y)); if (Btn(a, ImVec2(bw, 0), first, 14, bh)) first = true;
    ImGui::SetCursorScreenPos(ImVec2(p.x + full - bw, p.y)); if (Btn(b, ImVec2(bw, 0), !first, 14, bh)) first = false;
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::Dummy(ImVec2(0, 0)); ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::PopID();
    return was != first;
}
static bool Wide(const char* what, const char* t, bool on, const char* why) {   // one button, or why it can't be used
    const float k = K(), bh = 38 * k, bw = 214 * k, full = ImGui::GetContentRegionAvail().x; bool hit = false; ImGui::PushID(what); ImVec2 p = ImGui::GetCursorScreenPos();
    Text(ImGui::GetWindowDrawList(), paper::fLabel, 16, p.x, p.y + (bh - 16 * k) / 2 - k, paper::kInk, what); ImGui::SetCursorScreenPos(ImVec2(p.x + full - bw, p.y));
    if (on) hit = Btn(t, ImVec2(bw, 0), false, 14, bh); else { float w = TextSize(paper::fLabel, 14, why).x; Text(ImGui::GetWindowDrawList(), paper::fLabel, 14, p.x + full - w, p.y + (bh - 14 * k) / 2, paper::kMuted, why); }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::Dummy(ImVec2(0, 0)); ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::PopID(); return hit;
}
static bool Choice3(const char* what, const char* const (&o)[3], int& now) {
    const float k = K(), bw = 67.3f * k, bh = 38 * k, full = ImGui::GetContentRegionAvail().x; int was = now;
    ImGui::PushID(what); ImVec2 p = ImGui::GetCursorScreenPos(); Text(ImGui::GetWindowDrawList(), paper::fLabel, 16, p.x, p.y + (bh - 16 * k) / 2 - k, paper::kInk, what);
    for (int i = 0; i < 3; i++) { ImGui::SetCursorScreenPos(ImVec2(p.x + full - 214 * k + i * (bw + 6 * k), p.y)); if (Btn(o[i], ImVec2(bw, 0), now == i, 14, bh)) now = i; }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::Dummy(ImVec2(0, 0)); ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::PopID();
    return was != now;
}
// - and + step once, and keep going faster while held. Click the number to type one. 0 nothing, 1 moving, 2 settled: save it
static ImGuiID g_typing = 0; static char g_typed[8] = ""; static bool g_fresh = false, g_keep = false;   // g_keep: F4 while typing keeps the number, as Enter does
static int Step(const char* what, double& v, double lo, double hi, double by = 1) {
    const float k = K(), bw = 52 * k, bh = 38 * k, full = ImGui::GetContentRegionAvail().x; int out = 0; static double heldFor = 0, next = 0; static bool moved = false;
    ImGui::PushID(what); const ImGuiID id = ImGui::GetID("value"); ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); const float left = p.x + full - 214 * k;
    Text(dl, paper::fLabel, 16, p.x, p.y + (bh - 16 * k) / 2 - k, paper::kInk, what);
    auto finish = [&](bool keep) { char* e = g_typed; double n = strtod(g_typed, &e); if (keep && !g_fresh && e != g_typed) { n = std::round(std::min(hi, std::max(lo, n)) * 100) / 100; if (n != v) v = n, out = 2; } g_typing = 0; g_busy = false; };
    for (int way = -1; way <= 1; way += 2) {
        ImGui::SetCursorScreenPos(ImVec2(way < 0 ? left : p.x + full - bw, p.y)); Btn(way < 0 ? "-" : "+", ImVec2(bw, 0), false, 18, bh);
        auto go = [&](double b) { double was = v; v = way < 0 ? std::max(lo, (std::ceil(v / b - 1e-9) - 1) * b) : std::min(hi, (std::floor(v / b + 1e-9) + 1) * b); if (v != was) moved = true, out = std::max(out, 1); };
        if (ImGui::IsItemActivated()) { if (g_typing == id) finish(true); heldFor = 0; next = 0.35; moved = false; g_busy = true; go(by); }
        else if (ImGui::IsItemActive()) { heldFor += std::min(0.1f, ImGui::GetIO().DeltaTime); if (heldFor >= next) { next = heldFor + 0.06; go(heldFor > 2.5 ? by * 4 : heldFor > 1.2 ? by * 2 : by); } }
        if (ImGui::IsItemDeactivated()) { g_busy = false; if (moved) out = 2; moved = false; }
    }
    ImVec2 a(std::floor(left + bw + 6 * k), std::floor(p.y)), b(std::floor(p.x + full - bw - 6 * k), std::floor(p.y + bh)); ImGui::SetCursorScreenPos(a); bool hit = ImGui::InvisibleButton("value", ImVec2(b.x - a.x, b.y - a.y)), hov = ImGui::IsItemHovered(); if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
    if (hit && g_typing != id) { g_typing = id; g_fresh = true; snprintf(g_typed, sizeof g_typed, "%g", v); }
    else if (g_typing == id && ImGui::IsMouseClicked(0) && !hov) finish(true);
    if (g_typing == id) {
        g_busy = true; { ImGuiPlatformImeData& im = ImGui::GetCurrentContext()->PlatformImeData; im.WantTextInput = true; im.InputPos = a; im.InputLineHeight = b.y - a.y; im.ViewportId = ImGui::GetWindowViewport()->ID; }      // the game leaves its own keys alone while a number is typed
        auto type = [&](char c) { if (g_fresh) g_typed[0] = 0, g_fresh = false; size_t n = strlen(g_typed); if (n < 5 && (c != '.' || !strchr(g_typed, '.'))) g_typed[n] = c, g_typed[n + 1] = 0; };
        for (int i = 0; i < 10; i++) if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_0 + i), false) || ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_Keypad0 + i), false)) type((char)('0' + i));
        if (ImGui::IsKeyPressed(ImGuiKey_Period, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadDecimal, false) || ImGui::IsKeyPressed(ImGuiKey_Comma, false)) type('.');
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) { if (g_fresh) g_typed[0] = 0, g_fresh = false; else if (size_t n = strlen(g_typed)) g_typed[n - 1] = 0; }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || g_keep) finish(true);
    }
    const bool typing = g_typing == id; Str t = typing ? Str(g_typed) : Fmt("%g%%", v); ImVec2 ts = TextSize(paper::fBold, 17, t.c_str()); float tx = std::floor((a.x + b.x - ts.x) / 2), ty = p.y + (bh - ts.y) / 2;
    if (typing) { dl->AddRectFilled(a, b, IM_COL32(255, 250, 232, 255)); paper::Frame(dl, a, b, paper::Px(2), paper::kInk); if (g_fresh) dl->AddRectFilled(ImVec2(tx - 2 * k, ty), ImVec2(tx + ts.x + 2 * k, ty + ts.y), IM_COL32(120, 160, 220, 130)); else if (std::fmod(ImGui::GetTime(), 1.0) < 0.55) dl->AddRectFilled(ImVec2(tx + ts.x + k, ty), ImVec2(tx + ts.x + 2.5f * k, ty + ts.y), paper::kInk); }
    else { if (hov) dl->AddRectFilled(a, b, paper::Col(paper::kInk, 0.11f)); paper::Frame(dl, a, b, paper::Px(1), paper::kRule); }
    Text(dl, paper::fBold, 17, tx, ty, paper::kInk, t.c_str());
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::Dummy(ImVec2(0, 0)); ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::PopID();
    return out;
}
static bool g_fix = false; static int g_first = -1; static uint32_t g_firstId = 0;   // fixing pairs: on, and the stick picked so far
// a value that is worked out, not set: no box and no buttons, so it doesn't look like something to click
static void Shown(const char* what, const Str& v, const char* why) {
    const float k = K(), bh = 38 * k, full = ImGui::GetContentRegionAvail().x; ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); Text(dl, paper::fLabel, 16, p.x, p.y + (bh - 16 * k) / 2 - k, paper::kInk, what);
    float right = p.x + full; ImVec2 w = TextSize(paper::fLabel, 14, why); Text(dl, paper::fLabel, 14, right - w.x, p.y + (bh - w.y) / 2, paper::kMuted, why);
    if (!v.empty()) { ImVec2 t = TextSize(paper::fBold, 17, v.c_str()); Text(dl, paper::fBold, 17, p.x + full - 107 * k - t.x / 2 - 60 * k, p.y + (bh - t.y) / 2, paper::kInk, v.c_str()); }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k)); ImGui::Dummy(ImVec2(0, 0)); ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + bh + 8 * k));
}
static bool g_more = false;
// a small panel beside the measurements, never over the middle of the screen. a, b: where the measurements are (b.x < a.x: hidden)
static void DrawMenu(ImVec2 org, ImVec2 disp, bool canFix, const target::Line& goal, bool yard, bool pad, ImVec2 a, ImVec2 b) {
    const float k = K(), W = 424 * k, H = ((g_more ? 666 : 298) + (S.target == target::Off ? -46 : pad ? 46 : 0)) * k, m = 18 * k; const bool beside = b.x > a.x + 1;
    if (g_mouse) {                                         // clicks outside are caught, so none of them places a stick
        ImGui::SetNextWindowPos(org); ImGui::SetNextWindowSize(disp); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        if (ImGui::Begin("##stick_measure_outside", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing)) ImGui::InvisibleButton("##outside", disp);
        ImGui::End(); ImGui::PopStyleVar();
    }
    float x = S.left ? (beside ? b.x + 12 * k : org.x + m) : (beside ? a.x - W - 12 * k : org.x + disp.x - W - m), y = beside ? a.y + 24 * k * 1.1f : org.y + disp.y * (float)S.top / 100; y = std::max(org.y + 30 * k, std::min(y, org.y + disp.y - H - m));
    ImVec2 at(std::floor(std::max(org.x, std::min(x, org.x + disp.x - W))), std::floor(y));
    static bool outside = false; const ImVec2 mp = ImGui::GetIO().MousePos; const bool in = mp.x >= at.x && mp.y >= at.y - 24 * k && mp.x < at.x + W && mp.y < at.y + H;
    if (!g_mouse) outside = false; else if (ImGui::IsMouseClicked(0)) outside = !in; const bool leave = g_mouse && outside && ImGui::IsMouseReleased(0);     // on letting go, so the game never sees the click
    ImGui::SetNextWindowPos(at); ImGui::SetNextWindowSize(ImVec2(W, H)); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * k, 18 * k));
    bool open = ImGui::Begin("##stick_measure_menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | (g_mouse ? 0 : ImGuiWindowFlags_NoInputs));
    ImGui::PopStyleVar(); bool close = false;
    if (open) {
        paper::Sheet(); char key[24] = ""; ml->KeyName(MOD, "menu key", key, sizeof key);
        ImVec2 p = ImGui::GetCursorScreenPos(); float full = ImGui::GetContentRegionAvail().x;
        Text(ImGui::GetWindowDrawList(), paper::fBlack, 24, p.x, p.y + 4 * k, paper::kInk, "Stick Measure");
        Str c = Str("Close (") + key + ")"; float cw = 128 * k;
        ImGui::SetCursorScreenPos(ImVec2(p.x + full - cw, p.y)); close = Btn(c.c_str(), ImVec2(cw, 0), false, 14, 36 * k);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 50 * k));
        if (Choice3("Target grade", { "Off", "Steady", "Set %" }, S.target)) Save("target grade", S.target == target::Steady ? "steady" : S.target == target::Set ? "custom" : "off");
        // Off: no row. Steady: what the two ends work out to. Set %: your own number, which the other modes never touch
        if (S.target == target::Set) { if (Step("Target slope", S.grade, 0, 100, 0.5) == 2) Save("target slope", Fmt("%g", S.grade)); }
        else if (S.target == target::Steady) Shown("Target slope", goal.ok ? Pct(goal.slope) : "", goal.ok ? "from your two ends" : yard ? "Roads only, this is a yard" : "Needs a road of 2 or more sticks");
        if (S.target != target::Off && pad && Choice("Crossfall", "Level", "Match ends", S.level)) Save("crossfall", S.level ? "level" : "match");   // a line of road sticks has no sides to lean
        if (Wide("Stick pairs", "Fix pairs by hand", canFix, "Needs a pad with 4 or more sticks")) { g_fix = true; g_first = -1; g_typing = 0; g_busy = false; if (S.padView == 2) { S.padView = 1; Save("pad view", "road"); } }
        ImVec2 q = ImGui::GetCursorScreenPos(); if (Btn(g_more ? "Fewer settings" : "More settings", ImVec2(full, 0), false, 14, 38 * k)) g_more = !g_more; ImGui::SetCursorScreenPos(ImVec2(q.x, q.y + 46 * k));
        if (g_more) {
            if (Choice("Measurements panel", "Show", "Hide", S.panel)) Save("panel", S.panel ? "true" : "false");
            if (Choice("Floating labels", "Show", "Hide", S.labels)) Save("labels", S.labels ? "true" : "false");
            if (Choice("Height boxes (F)", "Show", "Hide", S.boxes)) Save("height boxes", S.boxes ? "true" : "false");
            if (Choice3("Measure pads as", { "Auto", "Road", "Yard" }, S.padView)) Save("pad view", S.padView == 1 ? "road" : S.padView == 2 ? "yard" : "auto");
            bool metres = !S.feet; if (Choice("Units", "Metres", "Feet", metres)) { S.feet = !metres; Save("units", S.feet ? "feet" : "metres"); }
            if (Choice("Panel side", "Left", "Right", S.left)) Save("panel side", S.left ? "left" : "right");
            if (int c = Step("Slopes turn amber over", S.amber, 1, 99)) { if (S.red < S.amber) S.red = S.amber; if (c == 2) Save("steep warning", Fmt("%g", S.amber)), Save("too steep", Fmt("%g", S.red)); }
            if (int c = Step("Slopes turn red over", S.red, 1, 100)) { if (S.amber > S.red) S.amber = S.red; if (c == 2) Save("too steep", Fmt("%g", S.red)), Save("steep warning", Fmt("%g", S.amber)); }
        }
        ImVec2 e = ImGui::GetCursorScreenPos(); Str tip = g_mouse ? Str("Click outside this panel to look and walk") : Str(key) + " to use this panel"; Text(ImGui::GetWindowDrawList(), g_mouse ? paper::fLabel : paper::fBold, 14, e.x, e.y + 2 * k, g_mouse ? paper::kMuted : paper::kInk, tip.c_str());
        ImGui::Dummy(ImVec2(1, 1));
    }
    ImGui::End();
    if (leave) outside = false, Mouse(false);
    if (!g_mouse) g_typing = 0, g_busy = false;            // looking round again: nothing is held or typed any more
    if (close) Menu(false);
}

// ---- fixing pairs by hand: click a stick, then the one across the road from it. The sticks themselves are never touched
static Str BookPath() { char t[MAX_PATH] = ""; DWORD n = GetModuleFileNameA(nullptr, t, sizeof t); if (!n || n >= sizeof t) return ""; Str s = t; size_t c = s.find_last_of("\\/"); return c == Str::npos ? "" : s.substr(0, c) + "\\mod_configs\\stick_measure_pairs.txt"; }
static void LoadBook() { FILE* f = fopen(BookPath().c_str(), "rb"); if (!f) return; Str t(400000, 0); t.resize(fread(t.data(), 1, t.size(), f)); fclose(f); g_book.Read(t); ml->Log(MOD, "%d stick pair(s) set by hand read back", (int)g_book.all.size()); }
static void SaveBook(bool now) {                           // a stick on the move changes every frame: wait until it rests
    static ULONGLONG since = 0; static Str last; if (!g_book.dirty) { since = 0; return; }
    Str t = g_book.Text(); ULONGLONG tick = GetTickCount64(); if (t != last || !since) last = t, since = tick; if (!now && tick - since < 1000) return;
    g_book.dirty = false; since = 0; Str path = BookPath(), tmp = path + ".new"; FILE* f = fopen(tmp.c_str(), "wb"); bool ok = f && fwrite(t.data(), 1, t.size(), f) == t.size(); if (f) ok = fclose(f) == 0 && ok;
    if (!ok || !MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { ml->Toast("Stick Measure couldn't save your stick pairs. They last until you quit."); ml->Log(MOD, "could not write %s", path.c_str()); }
}
static void DrawFix(const Group& g, const Work& w, int group, const geom::Cam& cam, bool haveCam, ImVec2 org, ImVec2 disp) {
    const float k = K(); static std::vector<hand::Pair> undo; static bool canUndo = false; static Str said; static int joinA = -1, joinB = -1; static ULONGLONG joinAt = 0; static int was = -1;
    if (was != group) was = group, canUndo = false, said.clear(), g_first = -1; if (g_first >= 0 && (g_first >= (int)g.id.size() || g.id[g_first] != g_firstId)) g_first = -1;
    ImGui::SetNextWindowPos(org); ImGui::SetNextWindowSize(disp); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool shown = ImGui::Begin("##stick_measure_pairs", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | (g_mouse ? 0 : ImGuiWindowFlags_NoInputs)); ImGui::PopStyleVar();
    if (shown) {
        ImDrawList* dl = ImGui::GetWindowDrawList(); int n = (int)g.p.size(); std::vector<ImVec2> at(n); std::vector<char> see(n, 0), mine(n, 0);
        for (int i = 0; haveCam && i < n; i++) { double v[3]; geom::P t = Top(g, i); if (!geom::View(cam, t, v) || v[2] < 0.5 || v[2] > S.reach) continue; float x, y; geom::Screen(cam, v, disp.x, disp.y, x, y); at[i] = ImVec2(org.x + x, org.y + y); see[i] = x > 0 && y > 0 && x < disp.x && y < disp.y; }
        auto fixed = g_book.Of(group, g.p, g.id); for (auto& q : fixed) mine[q.first] = mine[q.second] = 1;
        const float bw = 640 * k, bh = 112 * k; ImVec2 b0(std::floor(org.x + (disp.x - bw) / 2), std::floor(org.y + 54 * k)), b1(b0.x + bw, b0.y + bh); ImVec2 m = ImGui::GetIO().MousePos; bool over = m.x >= b0.x && m.x <= b1.x && m.y >= b0.y && m.y <= b1.y;
        int hov = -1; float best = 34 * k; if (!over && g_mouse) for (int i = 0; i < n; i++) if (see[i]) { float d = std::hypot(at[i].x - m.x, at[i].y - m.y); if (d < best) best = d, hov = i; }   // a big target round each stick
        for (auto& q : w.plan.pairs) if (q.l.a == q.l.b && q.r.a == q.r.b && see[q.l.a] && see[q.r.a]) {
            bool h = mine[q.l.a] && mine[q.r.a], fresh = joinAt && GetTickCount64() - joinAt < 900 && ((q.l.a == joinA && q.r.a == joinB) || (q.l.a == joinB && q.r.a == joinA));
            dl->AddLine(at[q.l.a], at[q.r.a], IM_COL32(20, 16, 8, 170), (h ? 8 : 5) * k); dl->AddLine(at[q.l.a], at[q.r.a], fresh ? IM_COL32(74, 190, 96, 255) : h ? paper::kPaper : kCols[group], (h ? 5 : 2.5f) * k);
        }
        if (g_first >= 0 && see[g_first] && !over && g_mouse) dl->AddLine(at[g_first], hov >= 0 ? at[hov] : m, paper::kPaper, 2.5f * k);
        for (int i = 0; i < n; i++) if (see[i]) {
            bool on = i == g_first, h = i == hov; float r = (on || h ? 17 : 14) * k; dl->AddCircleFilled(at[i], r + 2 * k, IM_COL32(20, 16, 8, 200)); dl->AddCircleFilled(at[i], r, on ? paper::kInk : paper::kPaper); dl->AddCircle(at[i], r - 1.5f * k, h || on ? paper::kPaper : kCols[group], 0, 3 * k); if (h && !on) dl->AddCircle(at[i], r - 1.5f * k, paper::kInk, 0, 3 * k);
            Str t = std::to_string(i + 1); ImVec2 z = TextSize(paper::fBold, 14, t.c_str()); Text(dl, paper::fBold, 14, at[i].x - z.x / 2, at[i].y - z.y / 2, on ? paper::kPaper : paper::kInk, t.c_str());
        }
        dl->AddRectFilled(ImVec2(b0.x + 2, b0.y + 4 * k), ImVec2(b1.x + 2, b1.y + 4 * k), IM_COL32(0, 0, 0, 70), 3 * k); dl->AddRectFilled(b0, b1, IM_COL32(240, 226, 176, 255), 3 * k); dl->AddRectFilled(b0, ImVec2(b0.x + 5 * k, b1.y), kCols[group], 3 * k, ImDrawFlags_RoundCornersLeft);
        Str head = g_first >= 0 ? "Stick " + std::to_string(g_first + 1) + " picked. Now click its partner across the road." : !said.empty() ? said : Str("Click a stick, then its partner across the road."); char key[24] = ""; ml->KeyName(MOD, "menu key", key, sizeof key); if (!g_mouse) head = "Look and walk to the pair, then press " + Str(key) + " to click its sticks."; int seen = 0; for (char c : see) seen += c;
        Str low = !haveCam ? "Waiting for the camera." : !seen ? "No " + Str(kNames[group]) + " sticks in view. Press " + key + " to look and walk." : fixed.empty() ? "Thin lines are Auto's pairs. " + Str(key) + " switches between clicking and walking." : "Thick lines are yours (" + std::to_string(fixed.size()) + "). Click both sticks again to hand a pair back to Auto.";
        Text(dl, paper::fBold, 18, b0.x + 20 * k, b0.y + 12 * k, paper::kInk, head.c_str()); Text(dl, paper::fLabel, 14, b0.x + 20 * k, b0.y + 38 * k, paper::kMuted, low.c_str());
        ImGui::SetCursorScreenPos(ImVec2(b0.x + 20 * k, b0.y + 64 * k)); bool done = false;
        if (canUndo && Btn("Undo", ImVec2(110 * k, 0), false, 14, 38 * k)) { g_book.all = undo; g_book.dirty = true; canUndo = false; g_first = -1; said = "Undone."; }
        ImGui::SetCursorScreenPos(ImVec2(b0.x + 138 * k, b0.y + 64 * k)); if (!fixed.empty() && Btn("Give all back to Auto", ImVec2(210 * k, 0), false, 14, 38 * k)) { undo = g_book.all; canUndo = true; g_book.Clear(group); g_first = -1; said = "Auto pairs them all again."; }
        ImGui::SetCursorScreenPos(ImVec2(b1.x - 150 * k, b0.y + 64 * k)); done = Btn("Done", ImVec2(130 * k, 0), true, 14, 38 * k);
        ImGui::SetCursorScreenPos(org); ImGui::SetNextItemAllowOverlap(); ImGui::InvisibleButton("##sticks", disp);
        if (!over && ImGui::IsItemClicked(0)) {
            if (hov < 0 || hov == g_first) g_first = -1; else if (g_first < 0) g_first = hov, g_firstId = g.id[hov], said.clear();
            else { undo = g_book.all; canUndo = true; bool j = g_book.Join(group, g.p[g_first], g.id[g_first], g.p[hov], g.id[hov]); said = j ? "Paired " + std::to_string(g_first + 1) + " with " + std::to_string(hov + 1) + "." : "Auto decides that pair again."; joinA = g_first; joinB = hov; joinAt = j ? GetTickCount64() : 0; ml->Log(MOD, "%s by hand: %s, sticks %d and %d", j ? "paired" : "unpaired", kNames[group], g_first + 1, hov + 1); g_first = -1; }
        }
        if (done) { g_fix = false; g_first = -1; SaveBook(true); }
    }
    ImGui::End();
}

static void OnFrame(uintptr_t site) {
    static uintptr_t lastSite = 0; static bool read = false; if (!read) read = true, LoadBook();
    if (site != lastSite) lastSite = site, g_book.Forget(), g_first = -1;
    if (!site) { SaveBook(true); g_fix = false; Menu(false); return; }
    SaveBook(false);
    Settings();
    static bool later = false; const bool f9 = ml->KeyPressed(MOD, "menu key") || later; later = f9 && g_typing && !g_keep; g_keep = later;
    if (f9 && !later) { g_typing = 0; g_busy = false; if (g_fix) Mouse(!g_mouse); else if (g_menu && !g_mouse) Mouse(true); else Menu(!g_menu); }
    int32_t oa = -1; uint32_t oid = 0;                     // height boxes come up by themselves when a stick's height is open
    bool height = S.boxes && Copy(site + kOpenArea, &oa, 4) && oa >= 0 && oa <= 7 && Copy(site + kOpenId, &oid, 4) && oid;
    bool held = Holding(site); static int was = -1;
    if (was != (int)held) { was = held; ml->Log(MOD, "grade sticks %s", held ? "in hand: showing their colour" : "put away: hidden"); }
    if (!height && !g_menu && !(held && (S.panel || S.labels))) return;
    MLImGui ig; if (!ml->ImGui(&ig)) { g_fix = false; Menu(false); return; }
    paper::Begin(ig); paper::g_k *= (float)S.size;
    if (!paper::fBold || !paper::fLabel || !paper::fBlack) { g_fix = false; Menu(false); return; }

    static std::vector<Group> gs(8); std::vector<Work> ws(8); int badN = 0, total = 0;
    for (int i = 0; i < 8; i++) { if (!ReadGroup(site, i, gs[i])) badN++; total += (int)gs[i].p.size(); ws[i] = Solve(gs[i]); }
    static int lastTotal = -1, lastBad = -1;
    if (total != lastTotal || badN != lastBad) {           // for finding faults: what was read, once per change
        lastTotal = total; lastBad = badN; ml->Log(MOD, "%d stick(s) read, %d group(s) unreadable", total, badN);
        for (int i = 0; i < 8; i++) if (!gs[i].p.empty()) { auto& p = gs[i].p.back(); ml->Log(MOD, "  %s %s: %d, the last at x %.2f z %.2f, mark %.3f%s", kNames[i], gs[i].road ? "road" : "pad", (int)gs[i].p.size(), p.x, p.z, p.y, gs[i].linked ? "" : ", road order not readable"); }
    }
    Open open;
    if (height) for (size_t i = 0; i < gs[oa].id.size(); i++) if (gs[oa].id[i] == oid) open = { oa, (int)i };
    if (open.group < 0 && !g_menu && !held) return;
    geom::Cam cam{}; bool haveCam = Camera(site, cam);
    int32_t sel = -1; if (!Copy(site + kSelected, &sel, 4) || sel < 0 || sel > 7) sel = -1;
    if (open.group >= 0) sel = open.group;                 // only ever one colour: the stick you have open, else the one in your hand
    else if (!held && (sel < 0 || gs[sel].p.empty())) {    // the menu without sticks in hand: something to look at while choosing
        double best = 1e30;
        for (int i = 0; i < 8; i++) for (auto& p : gs[i].p) { double d = haveCam ? std::hypot(p.x - cam.e[0], p.z - cam.e[2]) : 0; if (d < best) best = d, sel = i; }
    }
    bool show = held || g_menu || open.group >= 0;
    // the chosen stick: the one whose height is open, else the one the game says you point at or stand by, else the nearest
    float tall = 0; g_minTall = Copy(site + kMinTall, &tall, 4) && tall > 0.2f && tall < 5 ? tall : 1.2f;
    int focus = open.stick; int32_t pt[2] = { -1, 0 };
    if (focus < 0 && sel >= 0 && Copy(site + kPointed, pt, sizeof pt) && pt[0] == sel) for (size_t i = 0; i < gs[sel].id.size(); i++) if ((int32_t)gs[sel].id[i] == pt[1]) focus = (int)i;
    if (focus < 0 && sel >= 0 && haveCam) { double best = 1e30; for (size_t i = 0; i < gs[sel].p.size(); i++) { double d = std::hypot(gs[sel].p[i].x - cam.e[0], gs[sel].p[i].z - cam.e[2]); if (d < best) best = d, focus = (int)i; } }
    if (sel >= 0) {
        Survey(gs[sel], sel, ws[sel]); Target(gs[sel], ws[sel]); static int last = -1; int now = ws[sel].road ? sel * 1000 + (int)ws[sel].sv.at.size() : -1;
        if (now != last) { last = now; if (now >= 0) ml->Log(MOD, "road survey: %s, %d pairs, %d alone, %.1f m long, %.1f to %.1f m wide", kNames[sel], (int)ws[sel].sv.at.size(), ws[sel].plan.lone, ws[sel].sv.run, ws[sel].sv.wmin, ws[sel].sv.wmax); }
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport(); ImVec2 a(-9, -9), b(-9, -9); const float scale = paper::g_k;
    const bool canFix = sel >= 0 && gs[sel].ok && !gs[sel].road && gs[sel].p.size() >= 4; if (!canFix || !g_menu) g_fix = false;
    if (g_fix) { DrawFix(gs[sel], ws[sel], sel, cam, haveCam, vp->Pos, vp->Size); return; }
    paper::g_k = scale * 1.1f;                             // a touch bigger than the loader's own paper
    if (S.panel && show) Panel(gs, ws, sel, badN > 0 && !total, haveCam, vp->Pos, vp->Size, a, b, focus);
    if (haveCam && show && ((S.labels && sel >= 0) || open.group >= 0)) Labels(gs, ws, cam, vp->Pos, vp->Size, a, b, open, sel, focus);
    paper::g_k = scale;
    if (g_menu) DrawMenu(vp->Pos, vp->Size, canFix, sel >= 0 ? ws[sel].goal : target::Line{}, sel >= 0 && !gs[sel].road && !ws[sel].road && gs[sel].p.size() >= 3, sel >= 0 && ws[sel].road, a, b);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    if (!(ml = MLBind())) return TRUE;
    if (ml->version < 3 || !ml->game_id || strncmp(ml->game_id, BUILD, 12)) { ml->Log(MOD, "off: made for game build %s, this is %s", BUILD, ml->version >= 3 && ml->game_id ? ml->game_id : "unknown"); return TRUE; }
    g_camEvent = ml->Subscribe(MOD, ML_CAMERA, (void*)&OnCamera) != 0;
    if (ml->Subscribe(MOD, ML_FRAME, (void*)&OnFrame)) ml->Log(MOD, "ready 0.9.6: F4 opens the menu, height mode shows the sticks nearby (read only), camera event %s", g_camEvent ? "in" : "NOT in: no floating labels");
    else ml->Log(MOD, "off: the frame event is not available");
    return TRUE;
}
