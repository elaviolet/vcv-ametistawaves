// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sacred geometry figures as sound (used by Merkaba).
// Every figure is built from lines and circles, split at every crossing, and walked
// in ONE unbroken path (an Eulerian circuit, Hierholzer's method): a jump in the path
// would sound like a harsh buzz. Where some point meets an odd number of lines the path
// cannot close, so every line is walked twice (the Tree of life, some solids).
// The path is then resampled at constant speed into a table of kTable points (x, y, z):
// one turn of the table = one period of the note.
// Walking the lines of a shape to make a waveform is polygonal synthesis
// (Chapman and Grierson 2014; Hohnerlein, Rest and Smith 2016).
#pragma once
#include <vector>
#include <map>
#include <set>
#include <string>
#include <cmath>
#include <algorithm>
#include <functional>
#include <cstdio>

namespace aw {
namespace sacred {

static const int kTable = 4096;          // points per figure (one period of the note)
static const double kTau = 6.283185307179586;
static const double kPhi = 1.618033988749895;

struct V3 { double x = 0, y = 0, z = 0; };
inline V3 v3(double x, double y, double z = 0) { V3 v; v.x = x; v.y = y; v.z = z; return v; }
inline V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(V3 a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 unit(V3 a) { return a * (1.0 / len(a)); }

// ---------------------------------------------------------------- graph and Eulerian circuit

// a piece of a figure between two crossings: a straight segment, or an arc of a circle in space
struct Piece {
	int u = 0, v = 0;           // the two crossing points it joins
	bool arc = false;
	V3 a, b;                    // segment from a to b
	V3 c, eu, ev; double r = 0, t0 = 0, t1 = 0;   // arc: centre + r (cos t eu + sin t ev), t0 → t1
	V3 at(double s) const {     // s from 0 (at u) to 1 (at v)
		if (!arc) return a + (b - a) * s;
		double t = t0 + (t1 - t0) * s;
		return c + (eu * std::cos(t) + ev * std::sin(t)) * r;
	}
};

struct Path {
	std::vector<V3> pts;
	bool doubled = false;   // every line walked twice
};

inline Path walk(int nNodes, std::vector<Piece> E) {
	Path out;
	std::vector<int> deg(nNodes, 0);
	for (const Piece& e : E) { deg[e.u]++; deg[e.v]++; }
	for (int d : deg) if (d % 2) out.doubled = true;
	if (out.doubled) { size_t n = E.size(); for (size_t i = 0; i < n; i++) E.push_back(E[i]); }
	if (E.empty()) return out;
	std::vector<std::vector<int>> adj(nNodes);
	for (size_t k = 0; k < E.size(); k++) { adj[E[k].u].push_back((int) k); adj[E[k].v].push_back((int) k); }
	std::vector<char> used(E.size(), 0);
	std::vector<size_t> ptr(nNodes, 0);
	struct St { int node, edge, dir; };
	std::vector<St> st{{E[0].u, -1, 1}}, circ;
	while (!st.empty()) {
		int u = st.back().node;
		while (ptr[u] < adj[u].size() && used[adj[u][ptr[u]]]) ptr[u]++;
		if (ptr[u] == adj[u].size()) { circ.push_back(st.back()); st.pop_back(); }
		else {
			int k = adj[u][ptr[u]];
			used[k] = 1;
			int dir = E[k].u == u ? 1 : -1;
			st.push_back({dir > 0 ? E[k].v : E[k].u, k, dir});
		}
	}
	std::reverse(circ.begin(), circ.end());
	for (const St& s : circ) {
		if (s.edge < 0) continue;
		const Piece& e = E[s.edge];
		int n = e.arc ? std::max(4, (int) std::ceil(std::fabs(e.t1 - e.t0) / 0.02)) : 1;
		for (int k = 0; k <= n; k++) {
			double q = (double) k / n;
			out.pts.push_back(e.at(s.dir > 0 ? q : 1.0 - q));
		}
	}
	return out;
}

// crossing points get one number each (points closer than about 1e-4 are the same point)
struct NodeIds {
	std::map<std::string, int> ids;
	int count = 0;
	double grid;
	explicit NodeIds(double g) : grid(g) {}
	int id(V3 p) {
		char key[96];
		snprintf(key, sizeof(key), "%ld,%ld,%ld", std::lround(p.x / grid), std::lround(p.y / grid), std::lround(p.z / grid));
		auto it = ids.find(key);
		if (it != ids.end()) return it->second;
		ids[key] = count;
		return count++;
	}
};

inline double wrap(double a) { a = std::fmod(a, kTau); return a < 0 ? a + kTau : a; }

// sorted, de-duplicated values
inline std::vector<double> uniq(std::vector<double> v, double eps) {
	std::sort(v.begin(), v.end());
	std::vector<double> o;
	for (double x : v) if (o.empty() || x - o.back() > eps) o.push_back(x);
	return o;
}

// ---------------------------------------------------------------- flat figures: lines and circles

struct Shape { bool circle; V3 a, b; double r; };   // line a→b, or circle centre a, radius r
inline Shape line(V3 a, V3 b) { return {false, a, b, 0}; }
inline Shape circle(V3 c, double r) { return {true, c, V3(), r}; }

inline Path flat(const std::vector<Shape>& sh) {
	std::vector<std::vector<double>> prm(sh.size());
	for (size_t i = 0; i < sh.size(); i++) if (!sh[i].circle) prm[i] = {0.0, 1.0};
	auto ang = [](const Shape& c, double x, double y) { return std::atan2(y - c.a.y, x - c.a.x); };
	for (size_t i = 0; i < sh.size(); i++) for (size_t j = i + 1; j < sh.size(); j++) {
		const Shape& A = sh[i]; const Shape& B = sh[j];
		if (!A.circle && !B.circle) {
			double d1x = A.b.x - A.a.x, d1y = A.b.y - A.a.y, d2x = B.b.x - B.a.x, d2y = B.b.y - B.a.y;
			double den = d1x * d2y - d1y * d2x;
			if (std::fabs(den) < 1e-9) continue;
			double wx = B.a.x - A.a.x, wy = B.a.y - A.a.y;
			double s = (wx * d2y - wy * d2x) / den, u = (wx * d1y - wy * d1x) / den;
			if (s > -1e-9 && s < 1 + 1e-9 && u > -1e-9 && u < 1 + 1e-9) { prm[i].push_back(s); prm[j].push_back(u); }
		}
		else if (A.circle && B.circle) {
			double dx = B.a.x - A.a.x, dy = B.a.y - A.a.y, d = std::hypot(dx, dy);
			if (d < 1e-9 || d > A.r + B.r + 1e-6 || d < std::fabs(A.r - B.r) - 1e-6) continue;
			double a = (A.r * A.r - B.r * B.r + d * d) / (2 * d), h2 = A.r * A.r - a * a, h = h2 > 0 ? std::sqrt(h2) : 0;
			double px = A.a.x + a * dx / d, py = A.a.y + a * dy / d;
			int n = h < 1e-6 ? 1 : 2;
			for (int k = 0; k < n; k++) {
				double sg = k == 0 ? 1 : -1;
				double x = px + sg * h * dy / d, y = py - sg * h * dx / d;
				prm[i].push_back(ang(A, x, y)); prm[j].push_back(ang(B, x, y));
			}
		}
		else {
			size_t li = A.circle ? j : i, ci = A.circle ? i : j;
			const Shape& L = sh[li]; const Shape& C = sh[ci];
			double dx = L.b.x - L.a.x, dy = L.b.y - L.a.y, fx = L.a.x - C.a.x, fy = L.a.y - C.a.y;
			double a = dx * dx + dy * dy, b = 2 * (fx * dx + fy * dy), c = fx * fx + fy * fy - C.r * C.r, D = b * b - 4 * a * c;
			if (D < -1e-9) continue;
			double sq = std::sqrt(std::max(0.0, D));
			for (double s : {(-b - sq) / (2 * a), (-b + sq) / (2 * a)}) {
				if (s > -1e-9 && s < 1 + 1e-9) {
					prm[li].push_back(s);
					prm[ci].push_back(ang(C, L.a.x + dx * s, L.a.y + dy * s));
				}
			}
		}
	}
	NodeIds nodes(1e-4);
	std::vector<Piece> E;
	for (size_t i = 0; i < sh.size(); i++) {
		const Shape& s = sh[i];
		if (!s.circle) {
			std::vector<double> ps;
			for (double v : prm[i]) ps.push_back(std::min(1.0, std::max(0.0, v)));
			ps = uniq(ps, 1e-6);
			for (size_t k = 0; k + 1 < ps.size(); k++) {
				Piece p;
				p.a = s.a + (s.b - s.a) * ps[k];
				p.b = s.a + (s.b - s.a) * ps[k + 1];
				p.u = nodes.id(p.a); p.v = nodes.id(p.b);
				E.push_back(p);
			}
		}
		else {
			std::vector<double> an;
			for (double v : prm[i]) an.push_back(wrap(v));
			an = uniq(an, 1e-6);
			if (an.empty()) an.push_back(0);
			for (size_t k = 0; k < an.size(); k++) {
				Piece p;
				p.arc = true; p.c = s.a; p.r = s.r; p.eu = v3(1, 0); p.ev = v3(0, 1);
				p.t0 = an[k]; p.t1 = k + 1 < an.size() ? an[k + 1] : an[0] + kTau;
				p.u = nodes.id(p.at(0)); p.v = nodes.id(p.at(1));
				E.push_back(p);
			}
		}
	}
	return walk(nodes.count, E);
}

// ---------------------------------------------------------------- solids: straight edges between the nearest corners

inline Path solid(const std::vector<V3>& v, std::vector<std::pair<int, int>> edges = {}) {
	if (edges.empty()) {
		double d = 1e9;
		for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++) d = std::min(d, len(v[i] - v[j]));
		for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++)
			if (std::fabs(len(v[i] - v[j]) - d) < 1e-4) edges.push_back({(int) i, (int) j});
	}
	std::vector<Piece> E;
	for (auto& e : edges) { Piece p; p.u = e.first; p.v = e.second; p.a = v[e.first]; p.b = v[e.second]; E.push_back(p); }
	return walk((int) v.size(), E);
}

// ---------------------------------------------------------------- circles in space (rings)

struct Ring { V3 c, n, u, v; double r; std::vector<double> cut; };
inline Ring ring(V3 c, double r, V3 n) {
	Ring k; k.c = c; k.r = r; k.n = unit(n);
	V3 t = std::fabs(k.n.x) < 0.9 ? v3(1, 0, 0) : v3(0, 1, 0);
	k.u = unit(cross(k.n, t)); k.v = cross(k.n, k.u);
	return k;
}
inline V3 ringAt(const Ring& k, double t) { return k.c + (k.u * std::cos(t) + k.v * std::sin(t)) * k.r; }

// crossings: walk round each ring and look where it passes through the other ring's plane, on that ring
inline Path rings(std::vector<Ring> C) {
	const int M = 2048;
	for (size_t i = 0; i < C.size(); i++) for (size_t j = i + 1; j < C.size(); j++) {
		Ring& A = C[i]; Ring& B = C[j];
		auto plane = [&](double t) { return dot(ringAt(A, t) - B.c, B.n); };
		double prevT = 0, prevP = plane(0);
		for (int m = 1; m <= M; m++) {
			double t = kTau * m / M, p = plane(t);
			if ((p > 0) != (prevP > 0)) {
				double lo = prevT, hi = t;
				for (int it = 0; it < 50; it++) { double mid = 0.5 * (lo + hi); if ((plane(mid) > 0) == (plane(lo) > 0)) lo = mid; else hi = mid; }
				V3 q = ringAt(A, lo), w = q - B.c;
				if (std::fabs(len(w) - B.r) < 1e-4) {
					A.cut.push_back(lo);
					B.cut.push_back(std::atan2(dot(w, B.v), dot(w, B.u)));
				}
			}
			prevT = t; prevP = p;
		}
	}
	NodeIds nodes(1e-3);
	std::vector<Piece> E;
	for (Ring& k : C) {
		std::vector<double> an;
		for (double v : k.cut) an.push_back(wrap(v));
		an = uniq(an, 1e-3);
		if (an.empty()) an.push_back(0);
		for (size_t m = 0; m < an.size(); m++) {
			Piece p;
			p.arc = true; p.c = k.c; p.r = k.r; p.eu = k.u; p.ev = k.v;
			p.t0 = an[m]; p.t1 = m + 1 < an.size() ? an[m + 1] : an[0] + kTau;
			p.u = nodes.id(p.at(0)); p.v = nodes.id(p.at(1));
			E.push_back(p);
		}
	}
	return walk(nodes.count, E);
}

// rings that all pass through the centre (they only touch there): go round each one from the centre
inline Path loopsThroughCentre(const std::vector<std::pair<V3, V3>>& list) {   // (ring centre, plane normal)
	Path out;
	for (auto& cn : list) {
		V3 c = cn.first;
		double r = len(c);
		V3 u = c * (-1.0 / r), v = cross(unit(cn.second), u);
		for (int s = 0; s <= 300; s++) { double t = kTau * s / 300; out.pts.push_back(c + (u * std::cos(t) + v * std::sin(t)) * r); }
	}
	return out;
}

// open curves (spirals): out and back again, so the path closes
inline Path outAndBack(std::vector<V3> p) {
	Path out; out.doubled = true; out.pts = p;
	for (int i = (int) p.size() - 2; i >= 0; i--) out.pts.push_back(p[i]);
	return out;
}

// ---------------------------------------------------------------- building blocks

inline std::vector<V3> ringOf(double r, int n, double off = kTau / 4) {
	std::vector<V3> o;
	for (int i = 0; i < n; i++) { double a = off + i * kTau / n; o.push_back(v3(r * std::cos(a), r * std::sin(a))); }
	return o;
}
// a figure with n-fold symmetry walked in order, like the hands of a clock: one unit (an open piece of path
// that starts at P and ends at P turned by 1/n of a circle) repeated n times, each copy turned a little more.
// Every unit takes the same share of the note, so NUMBER turns each copy by the same step:
// the rosette comes out regular instead of lopsided.
inline void arcPts(std::vector<V3>& pts, V3 c, double r, double t0, double t1) {
	int n = std::max(4, (int) std::ceil(std::fabs(t1 - t0) / 0.02));
	for (int k = (pts.empty() ? 0 : 1); k <= n; k++) {
		double t = t0 + (t1 - t0) * k / n;
		pts.push_back(c + v3(std::cos(t), std::sin(t)) * r);
	}
}
inline Path turned(const std::vector<V3>& unitPts, int n) {
	Path out;
	for (int k = 0; k < n; k++) {
		double a = kTau * k / n, ca = std::cos(a), sa = std::sin(a);
		for (size_t i = (k == 0 ? 0 : 1); i < unitPts.size(); i++) {
			const V3& q = unitPts[i];
			out.pts.push_back(v3(q.x * ca - q.y * sa, q.x * sa + q.y * ca, q.z));
		}
	}
	return out;
}
// Seed of life in order: a sixth of the middle circle, from one petal centre to the next, then the whole
// petal around the first of them (it passes through the next centre, where the next sixth begins)
inline Path seedInOrder() {
	const double a0 = kTau / 4, a1 = a0 + kTau / 6;
	V3 c0 = v3(std::cos(a0), std::sin(a0)), c1 = v3(std::cos(a1), std::sin(a1));
	std::vector<V3> u;
	arcPts(u, v3(0, 0), 1, a0, a1);
	double s = std::atan2(c1.y - c0.y, c1.x - c0.x);
	arcPts(u, c0, 1, s, s + kTau);
	return turned(u, 6);
}

inline std::vector<Shape> starLines(int n, int q) {
	std::vector<V3> v = ringOf(1, n);
	std::vector<Shape> s;
	for (int i = 0; i < n; i++) s.push_back(line(v[(i * q) % n], v[((i + 1) * q) % n]));
	return s;
}
inline std::vector<V3> metatronCentres() {
	std::vector<V3> v{v3(0, 0)};
	for (V3 p : ringOf(1, 6)) v.push_back(p);
	for (V3 p : ringOf(2, 6)) v.push_back(p);
	return v;
}
inline std::vector<Shape> metatronLines() {
	std::vector<V3> v = metatronCentres();
	std::vector<Shape> s;
	for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++) s.push_back(line(v[i], v[j]));
	return s;
}

inline std::vector<V3> tetra() { return {v3(1, 1, 1), v3(1, -1, -1), v3(-1, 1, -1), v3(-1, -1, 1)}; }

// ---------------------------------------------------------------- the figures

struct Figure { const char* name; const char* group; std::function<Path()> build; };

inline std::vector<Figure> figures() {
	std::vector<Figure> F;
	// circles
	F.push_back({"Vesica piscis", "CIRCLES", [] { return flat({circle(v3(-0.5, 0), 1), circle(v3(0.5, 0), 1)}); }});
	F.push_back({"Seed of life", "CIRCLES", [] { return seedInOrder(); }});   // walked in order (regular with NUMBER)
	F.push_back({"Egg of life", "CIRCLES", [] { std::vector<Shape> s{circle(v3(0, 0), 1)}; for (V3 c : ringOf(2, 6)) s.push_back(circle(c, 1)); return flat(s); }});
	F.push_back({"Flower of life", "CIRCLES", [] {
		std::vector<Shape> s;
		for (int a = -3; a <= 3; a++) for (int b = -3; b <= 3; b++) {
			double x = a + b * 0.5, y = b * std::sqrt(3.0) / 2;
			if (std::hypot(x, y) < 2.01) s.push_back(circle(v3(x, y), 1));
		}
		s.push_back(circle(v3(0, 0), 3));
		return flat(s);
	}});
	F.push_back({"Fruit of life", "CIRCLES", [] { std::vector<Shape> s; for (V3 c : metatronCentres()) s.push_back(circle(c, 0.5)); return flat(s); }});
	F.push_back({"Germ of life", "CIRCLES", [] { std::vector<Shape> s; for (V3 c : ringOf(1, 6)) s.push_back(circle(c, 1)); s.push_back(circle(v3(0, 0), 2)); return flat(s); }});
	F.push_back({"Lotus of life", "CIRCLES", [] { std::vector<Shape> s; for (V3 c : ringOf(1, 12)) s.push_back(circle(c, 1)); s.push_back(circle(v3(0, 0), 2)); return flat(s); }});
	// stars and lines
	F.push_back({"Hexagram", "STARS", [] {
		std::vector<V3> up = ringOf(1, 3), down = ringOf(1, 3, -kTau / 4);
		std::vector<Shape> s;
		for (int i = 0; i < 3; i++) { s.push_back(line(up[i], up[(i + 1) % 3])); s.push_back(line(down[i], down[(i + 1) % 3])); }
		return flat(s);
	}});
	F.push_back({"Pentagram", "STARS", [] { return flat(starLines(5, 2)); }});
	F.push_back({"Heptagram", "STARS", [] { return flat(starLines(7, 3)); }});
	F.push_back({"Enneagram", "STARS", [] { return flat(starLines(9, 4)); }});
	F.push_back({"Metatron's cube", "STARS", [] { return flat(metatronLines()); }});
	F.push_back({"Metatron, circles", "STARS", [] { std::vector<Shape> s = metatronLines(); for (V3 c : metatronCentres()) s.push_back(circle(c, 0.5)); return flat(s); }});
	F.push_back({"Tree of life", "STARS", [] {
		// the ten sephirot and the 22 paths (Kircher's tree)
		std::map<std::string, V3> P{{"Ke", v3(0, 8)}, {"Ch", v3(2, 7)}, {"Bi", v3(-2, 7)}, {"He", v3(2, 5)}, {"Ge", v3(-2, 5)},
			{"Ti", v3(0, 4)}, {"Ne", v3(2, 2)}, {"Ho", v3(-2, 2)}, {"Ye", v3(0, 1)}, {"Ma", v3(0, -1)}};
		const char* paths[22][2] = {{"Ke", "Ch"}, {"Ke", "Bi"}, {"Ke", "Ti"}, {"Ch", "Bi"}, {"Ch", "Ti"}, {"Ch", "He"}, {"Bi", "Ti"}, {"Bi", "Ge"},
			{"He", "Ge"}, {"He", "Ti"}, {"He", "Ne"}, {"Ge", "Ti"}, {"Ge", "Ho"}, {"Ti", "Ne"}, {"Ti", "Ho"}, {"Ti", "Ye"},
			{"Ne", "Ho"}, {"Ne", "Ye"}, {"Ne", "Ma"}, {"Ho", "Ye"}, {"Ho", "Ma"}, {"Ye", "Ma"}};
		std::vector<Shape> s;
		for (auto& p : paths) s.push_back(line(P[p[0]], P[p[1]]));
		return flat(s);
	}});
	// spirals
	F.push_back({"Golden spiral", "SPIRALS", [] {
		std::vector<V3> p;
		double b = std::log(kPhi) / (kTau / 4);   // grows by phi every quarter turn
		for (double t = -2 * kTau; t <= kTau; t += 0.02) { double r = std::exp(b * t); p.push_back(v3(r * std::cos(t), r * std::sin(t))); }
		return outAndBack(p);
	}});
	F.push_back({"Fibonacci spiral", "SPIRALS", [] {
		// quarter circles of radius 1, 1, 2, 3, 5, 8, 13, each starting where the last one ended
		const double fib[7] = {1, 1, 2, 3, 5, 8, 13};
		std::vector<V3> p;
		double px = 1, py = 0;
		for (int i = 0; i < 7; i++) {
			double r = fib[i], a0 = i * kTau / 4, cx = px - r * std::cos(a0), cy = py - r * std::sin(a0);
			for (int s = 0; s <= 24; s++) { double t = a0 + s / 24.0 * kTau / 4; p.push_back(v3(cx + r * std::cos(t), cy + r * std::sin(t))); }
			px = p.back().x; py = p.back().y;
		}
		return outAndBack(p);
	}});
	F.push_back({"Triple spiral", "SPIRALS", [] {
		// three spiral arms from the centre, each walked out and back
		Path out; out.doubled = true;
		for (int k = 0; k < 3; k++) {
			double off = k * kTau / 3;
			std::vector<V3> arm;
			for (double t = 0; t <= 1.5 * kTau; t += 0.03) {
				double r = 0.12 + t / (1.5 * kTau) * 0.88;
				arm.push_back(v3(r * std::cos(t + off) * 0.5 + 0.5 * std::cos(off), r * std::sin(t + off) * 0.5 + 0.5 * std::sin(off)));
			}
			out.pts.push_back(v3(0, 0));
			for (int i = (int) arm.size() - 1; i >= 0; i--) out.pts.push_back(arm[i]);
			for (V3 q : arm) out.pts.push_back(q);
			out.pts.push_back(v3(0, 0));
		}
		return out;
	}});
	// solids
	F.push_back({"Merkaba", "SOLIDS", [] {
		// two interlaced tetrahedra, joined by a thread through the centre so the path never jumps
		std::vector<V3> v{v3(0, 0, 0)};
		for (V3 p : tetra()) v.push_back(p);
		for (V3 p : tetra()) v.push_back(p * -1.0);
		std::vector<std::pair<int, int>> e;
		for (int i = 1; i <= 4; i++) for (int j = i + 1; j <= 4; j++) { e.push_back({i, j}); e.push_back({i + 4, j + 4}); }
		e.push_back({0, 1}); e.push_back({0, 5});
		return solid(v, e);
	}});
	F.push_back({"Tetrahedron", "SOLIDS", [] { return solid(tetra()); }});
	F.push_back({"Octahedron", "SOLIDS", [] { return solid({v3(1, 0, 0), v3(-1, 0, 0), v3(0, 1, 0), v3(0, -1, 0), v3(0, 0, 1), v3(0, 0, -1)}); }});
	F.push_back({"Icosahedron", "SOLIDS", [] {
		std::vector<V3> v;
		for (int a : {-1, 1}) for (int b : {-1, 1}) { v.push_back(v3(0, a, b * kPhi)); v.push_back(v3(a, b * kPhi, 0)); v.push_back(v3(b * kPhi, 0, a)); }
		return solid(v);
	}});
	F.push_back({"Dodecahedron", "SOLIDS", [] {
		std::vector<V3> v;
		for (int x : {-1, 1}) for (int y : {-1, 1}) for (int z : {-1, 1}) v.push_back(v3(x, y, z));
		for (int a : {-1, 1}) for (int b : {-1, 1}) { v.push_back(v3(0, a / kPhi, b * kPhi)); v.push_back(v3(a / kPhi, b * kPhi, 0)); v.push_back(v3(b * kPhi, 0, a / kPhi)); }
		return solid(v);
	}});
	F.push_back({"Vector equilibrium", "SOLIDS", [] {
		std::vector<V3> v;
		for (int a : {-1, 1}) for (int b : {-1, 1}) { v.push_back(v3(a, b, 0)); v.push_back(v3(a, 0, b)); v.push_back(v3(0, a, b)); }
		return solid(v);
	}});
	F.push_back({"64 tetrahedron", "SOLIDS", [] {
		// the vector equilibrium of frequency 2 in the isotropic vector matrix (eight star tetrahedra)
		std::vector<V3> v;
		for (int x = -2; x <= 2; x++) for (int y = -2; y <= 2; y++) for (int z = -2; z <= 2; z++)
			if (((x + y + z) % 2 == 0) && std::abs(x) + std::abs(y) <= 4 && std::abs(y) + std::abs(z) <= 4 && std::abs(x) + std::abs(z) <= 4)
				v.push_back(v3(x, y, z));
		return solid(v);
	}});
	// rings in space
	F.push_back({"Genesa", "RINGS", [] {
		// four great circles: the cuboctahedron on a sphere (Derald Langham)
		return rings({ring(v3(0, 0, 0), 1, v3(1, 1, 1)), ring(v3(0, 0, 0), 1, v3(1, 1, -1)), ring(v3(0, 0, 0), 1, v3(1, -1, 1)), ring(v3(0, 0, 0), 1, v3(-1, 1, 1))});
	}});
	F.push_back({"Pentasfera", "RINGS", [] {
		// six great circles, square to the six five-fold axes (the icosidodecahedron on a sphere)
		std::vector<Ring> R;
		for (V3 n : {v3(0, 1, kPhi), v3(0, -1, kPhi), v3(1, kPhi, 0), v3(-1, kPhi, 0), v3(kPhi, 0, 1), v3(kPhi, 0, -1)}) R.push_back(ring(v3(0, 0, 0), 1, n));
		return rings(R);
	}});
	F.push_back({"Torus", "RINGS", [] {
		std::vector<std::pair<V3, V3>> L;
		for (int i = 0; i < 16; i++) { double a = i * kTau / 16; V3 d = v3(std::cos(a), 0, std::sin(a)); L.push_back({d, cross(d, v3(0, 1, 0))}); }
		return loopsThroughCentre(L);
	}});
	F.push_back({"Seed of life, 3 planes", "RINGS", [] {
		std::vector<std::pair<V3, V3>> L;
		for (V3 n : {v3(0, 0, 1), v3(1, 0, 0), v3(0, 1, 0)}) {
			Ring k = ring(v3(0, 0, 0), 1, n);
			for (int i = 0; i < 6; i++) { double a = i * kTau / 6; L.push_back({k.u * std::cos(a) + k.v * std::sin(a), n}); }
		}
		return loopsThroughCentre(L);
	}});
	return F;
}

// the Genesis sequence: each figure grows into the next
static const char* const kGenesis[7] = {"Vesica piscis", "Seed of life", "Egg of life", "Flower of life", "Fruit of life", "Metatron's cube", "Merkaba"};

// ---------------------------------------------------------------- tables

// path → kTable points at constant speed, centred, largest radius 1;
// plus running sums, so SMOOTH can average any window in constant time
struct Table {
	std::string name, group;
	bool doubled = false;
	std::vector<float> xyz;      // kTable * 3
	std::vector<double> sum;     // (kTable + 1) * 3, sum[i] = sum of the first i points
	double total[3] = {0, 0, 0};
};

inline Table makeTable(const Figure& f) {
	Table T;
	T.name = f.name; T.group = f.group;
	Path p = f.build();
	T.doubled = p.doubled;
	const std::vector<V3>& P = p.pts;
	std::vector<double> L(P.size(), 0.0);
	for (size_t i = 1; i < P.size(); i++) L[i] = L[i - 1] + len(P[i] - P[i - 1]);
	double total = L.back();
	std::vector<V3> o(kTable);
	size_t k = 0;
	for (int i = 0; i < kTable; i++) {
		double s = total * i / kTable;
		while (k + 2 < P.size() && L[k + 1] < s) k++;
		double seg = L[k + 1] - L[k];
		double f2 = seg > 0 ? (s - L[k]) / seg : 0;
		o[i] = P[k] + (P[k + 1] - P[k]) * f2;
	}
	V3 m;
	for (V3 q : o) m = m + q * (1.0 / kTable);
	double mx = 1e-9;
	for (V3& q : o) { q = q - m; mx = std::max(mx, len(q)); }
	T.xyz.resize(kTable * 3);
	T.sum.assign((kTable + 1) * 3, 0.0);
	for (int i = 0; i < kTable; i++) {
		double c[3] = {o[i].x / mx, o[i].y / mx, o[i].z / mx};
		for (int d = 0; d < 3; d++) {
			T.xyz[i * 3 + d] = (float) c[d];
			T.sum[(i + 1) * 3 + d] = T.sum[i * 3 + d] + c[d];
		}
	}
	for (int d = 0; d < 3; d++) T.total[d] = T.sum[kTable * 3 + d];
	return T;
}

// all the figures, built once and shared by every Merkaba in the patch
struct Library {
	std::vector<Table> tables;
	int genesis[7];
	Library() {
		for (const Figure& f : figures()) tables.push_back(makeTable(f));
		for (int i = 0; i < 7; i++) {
			genesis[i] = 0;
			for (size_t k = 0; k < tables.size(); k++) if (tables[k].name == kGenesis[i]) genesis[i] = (int) k;
		}
	}
	static const Library& get() { static Library lib; return lib; }   // built on first use, thread-safe
};

// sum of points [0, n) on the endless loop of the table
inline double loopSum(const Table& T, long n, int d) {
	long q = n >= 0 ? n / kTable : -((-n + kTable - 1) / kTable);
	long r = n - q * kTable;
	return q * T.total[d] + T.sum[r * 3 + d];
}

// one point of the figure at phase 0…1, averaged over 2w + 1 neighbours (SMOOTH rounds the corners)
inline void point(const Table& T, double phase, int w, float out[3]) {
	double x = phase * kTable;
	long i = (long) std::floor(x);
	double fr = x - i;
	for (int d = 0; d < 3; d++) {
		double a, b;
		if (w <= 0) {
			long i0 = ((i % kTable) + kTable) % kTable, i1 = (i0 + 1) % kTable;
			a = T.xyz[i0 * 3 + d]; b = T.xyz[i1 * 3 + d];
		}
		else {
			double n = 2.0 * w + 1.0;
			a = (loopSum(T, i + w + 1, d) - loopSum(T, i - w, d)) / n;
			b = (loopSum(T, i + w + 2, d) - loopSum(T, i - w + 1, d)) / n;
		}
		out[d] = (float) (a + (b - a) * fr);
	}
}

} // namespace sacred
} // namespace aw
