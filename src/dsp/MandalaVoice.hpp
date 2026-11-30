// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mandala synthesis: circles turning on circles (a spirograph) draw a mandala, and the
// mandala is the sound. Horizontal position -> left, vertical -> right.
// Every circle is a partial: radius = amplitude, speed = harmonic number.
// A mandala with N petals only holds the harmonics m = 1 + k*N (k = -6 ... +6):
// the symmetry chooses the timbre. Negative m = a circle turning backwards.
//
// Header only and free of Rack.
#pragma once
#include <cmath>
#include <algorithm>

namespace aw {

static const float kTau = 6.28318530718f;
static const int kRanks = 6;                 // circles from k = -6 to +6
static const int kCircles = 2 * kRanks + 1;

struct MandalaParams {
	int petals = 5;          // N, 2 ... 12
	float bloom = 0.55f;     // outer circles: 0 ... 0.95
	float spin = 0.f;        // -1 = only backward circles, 0 = both, +1 = only forward
	float drift = 0.f;       // 0 = closed mandala; otherwise the circles never meet again (bells)
	float soft = 0.4f;       // high circles quieter (amplitude / |m|^soft); stops the glassy shrill
	float breath = 0.3f;     // petals open and close (LFO 0.13 Hz on bloom)
	int view = 0;            // 0 TRACE, 1 SPIRO, 2 MANDALA: each view has its own sound
	float draw = 1.2f;       // SPIRO: seconds for all the circles to enter
	bool loop = false;       // SPIRO: draw again by itself
	float mirror = 0.7f;     // MANDALA: level of the mirrored twin
	float rings = 0.6f;      // MANDALA: octaves above and below
	float beatCents = 4.f;   // MANDALA: detune of the twin (slow swaying)
	float binauralHz = 0.f;  // binaural beat in Hz: the ears are detuned by ±half of it (headphones)
};

// SPIRO: the circle of rank r enters at r/6 of the draw time, with a small accent,
// so you hear the pen drawing from the centre outwards.
inline float drawGain(int r, float dt, float T) {
	if (r == 0) return 1.f;
	float ts = r * T / kRanks;
	if (dt < ts) return 0.f;
	float e = dt - ts;
	return std::min(1.f, e / 0.012f) * (1.f + 0.8f * std::exp(-e / std::max(0.05f, T / 4.f)));
}
inline float loopPeriod(float T) { return T + std::max(0.25f, T * 0.6f); }

// amplitude of circle k (before normalisation): shared by the sound and the display
inline float circleAmp(int k, float m, float bloomEff, float spin, float soft) {
	if (k == 0) return 1.f;
	float wf = std::min(1.f, 1.f + spin), wb = std::min(1.f, 1.f - spin);
	float a = (k > 0 ? wf : wb) * std::pow(bloomEff, (float) std::abs(k));
	return a * std::pow(std::max(1.f, std::fabs(m)), -soft);
}

struct Circle {
	int k = 0;
	float re = 1.f, im = 0.f, cr = 1.f, ci = 0.f;      // the circle (unit phasor + rotation per sample)
	float a = -1.f, at = 0.f;                           // amplitude now / target (-1 = jump to target)
	float sre = 1.f, sim = 0.f, scr = 1.f, sci = 0.f;  // MANDALA: same circle at half speed (octave below)
	float tre = 1.f, tim = 0.f, tcr = 1.f, tci = 0.f;  // MANDALA: twin, a few cents apart (mirrored on output)
	float up = 1.f;                                     // octave above allowed (no aliasing)
};

struct Bank {
	int petals = 5;
	Circle c[kCircles];
	Bank() { for (int j = 0; j < kCircles; j++) c[j].k = j - kRanks; }
};

struct MandalaVoice {
	Bank bank[2];
	int cur = 0;
	float xf = 1.f;            // crossfade to the current bank (a petal change would click if it jumped)
	float freq = 220.f, freqTarget = 220.f;
	float breathPhase = 0.f;
	float drawTime = 99.f;     // seconds since the drawing started (SPIRO)
	float mandalaMix = 0.f;    // fades the MANDALA extras in and out (~0.4 s)
	float gate = 0.f, env = 0.f;
	bool live = false;
	float binC = 1.f, binS = 0.f;   // binaural rotation of the right ear
	// controls of this block
	float gU = 0.f, gS = 0.f, gM = 0.f, comp = 1.f;
	bool ext = false;

	explicit MandalaVoice(float breathOffset = 0.f) { breathPhase = breathOffset; }

	void start(float f, int petals) {
		freq = freqTarget = f;
		Bank& b = bank[cur];
		b.petals = petals;
		xf = 1.f;
		for (Circle& c : b.c) { c.re = c.tre = 1.f; c.im = c.tim = 0.f; c.sre = 1.f; c.sim = 0.f; c.a = -1.f; }
		live = true;
	}
	void redraw() { drawTime = 0.f; }

	void prepBank(Bank& b, const MandalaParams& p, float bloomEff, float sr) {
		float sum = 0.f;
		float det = std::exp2(p.beatCents / 1200.f);
		for (Circle& c : b.c) {
			float m = 1.f + c.k * (b.petals + p.drift);
			float fr = m * freq, af = std::fabs(fr);
			float a = circleAmp(c.k, m, bloomEff, p.spin, p.soft);
			if (af > 0.42f * sr) a = 0.f;
			else if (af > 0.3f * sr) a *= (0.42f * sr - af) / (0.12f * sr);   // no aliasing
			sum += a;
			if (p.view == 1) a *= drawGain(std::abs(c.k), drawTime, p.draw);
			c.at = a;
			float inc = kTau * fr / sr;
			c.cr = std::cos(inc); c.ci = std::sin(inc);
			c.scr = std::cos(inc * 0.5f); c.sci = std::sin(inc * 0.5f);
			c.tcr = std::cos(inc * det); c.tci = std::sin(inc * det);
			c.up = 2.f * af > 0.42f * sr ? 0.f : 1.f;
		}
		// ^0.6 and not ^1: a full mandala stays a bit louder than a bare circle, as it looks
		float norm = 1.f / std::pow(std::max(sum, 1e-6f), 0.6f);
		for (Circle& c : b.c) { c.at *= norm; if (c.a < 0.f) c.a = c.at; }
	}

	// once every n samples (block); n * sampleTime = seconds of the block
	void prepBlock(const MandalaParams& p, float sr, int n) {
		if (!live) return;
		float sec = n / sr;
		if (xf >= 1.f && bank[cur].petals != p.petals) {
			// crossfade to a new bank, phases aligned to the base circle
			Bank& ob = bank[cur];
			Bank& nb = bank[1 - cur];
			const Circle& base = ob.c[kRanks];
			float ang = std::atan2(base.im, base.re);
			nb.petals = p.petals;
			for (Circle& c : nb.c) {
				float m = 1.f + c.k * (p.petals + p.drift);
				c.re = c.tre = std::cos(m * ang); c.im = c.tim = std::sin(m * ang);
				c.sre = std::cos(m * ang * 0.5f); c.sim = std::sin(m * ang * 0.5f);
				c.a = -1.f;
			}
			cur = 1 - cur;
			xf = 0.f;
		}
		freq += (freqTarget - freq) * 0.25f;
		breathPhase += kTau * 0.13f * sec;
		if (breathPhase > kTau) breathPhase -= kTau;
		drawTime += sec;
		if (p.view == 1 && p.loop) { float P = loopPeriod(p.draw); if (drawTime >= P) drawTime -= P; }
		float bloomEff = p.bloom * (1.f - p.breath * 0.55f * (0.5f + 0.5f * std::sin(breathPhase)));
		prepBank(bank[cur], p, bloomEff, sr);
		if (xf < 1.f) prepBank(bank[1 - cur], p, bloomEff, sr);
		// MANDALA view: fade its extra voices in ~0.4 s, never a jump
		mandalaMix += ((p.view == 2 ? 1.f : 0.f) - mandalaMix) * std::min(1.f, sec / 0.4f);
		ext = mandalaMix > 1e-4f;
		gU = mandalaMix * p.rings * 0.45f;
		gS = mandalaMix * p.rings * 0.6f;
		gM = mandalaMix * p.mirror * 0.8f;
		comp = 1.f / std::sqrt(1.f + 0.6f * (gU * gU + gS * gS + gM * gM));   // keeps the level about the same
		// keep the phasors on the unit circle
		for (int bi = 0; bi < 2; bi++) {
			if (bi == 1 && xf >= 1.f) break;
			Bank& b = bank[bi == 0 ? cur : 1 - cur];
			for (Circle& c : b.c) {
				float q = 1.5f - 0.5f * (c.re * c.re + c.im * c.im); c.re *= q; c.im *= q;
				q = 1.5f - 0.5f * (c.sre * c.sre + c.sim * c.sim); c.sre *= q; c.sim *= q;
				q = 1.5f - 0.5f * (c.tre * c.tre + c.tim * c.tim); c.tre *= q; c.tim *= q;
			}
		}
		float q = 1.5f - 0.5f * (binC * binC + binS * binS); binC *= q; binS *= q;
	}

	// one sample of one bank: the mandala, plus (MANDALA view) the octave above (each phasor
	// squared = twice as fast), the octave below (half-speed phasor) and the mirrored twin
	// (-conj: every circle turns the other way, left and right swap)
	void bankSample(Bank& b, float& zr, float& zi) {
		zr = 0.f; zi = 0.f;
		for (Circle& c : b.c) {
			c.a += (c.at - c.a) * 0.0015f;
			float r = c.re * c.cr - c.im * c.ci; c.im = c.re * c.ci + c.im * c.cr; c.re = r;
			zr += c.a * c.re; zi += c.a * c.im;
			if (ext) {
				r = c.sre * c.scr - c.sim * c.sci; c.sim = c.sre * c.sci + c.sim * c.scr; c.sre = r;
				r = c.tre * c.tcr - c.tim * c.tci; c.tim = c.tre * c.tci + c.tim * c.tcr; c.tre = r;
				float ua = c.a * gU * c.up;
				zr += ua * (c.re * c.re - c.im * c.im) + c.a * (gS * c.sre - gM * c.tre);
				zi += ua * (2.f * c.re * c.im) + c.a * (gS * c.sim + gM * c.tim);
			}
		}
	}

	// one sample: z = the mandala (x = real, y = imaginary), already with envelope;
	// zb = the same, turned by the binaural rotation (only the right ear uses it)
	void sample(float sr, float attackCoef, float releaseCoef, float binauralInc, float& zr, float& zi, float& br, float& bi) {
		env += (gate - env) * (gate > env ? attackCoef : releaseCoef);
		bankSample(bank[cur], zr, zi);
		if (xf < 1.f) {
			float yr, yi;
			float g1 = std::sin(xf * kTau * 0.25f), g0 = std::cos(xf * kTau * 0.25f);
			bankSample(bank[1 - cur], yr, yi);
			zr = zr * g1 + yr * g0; zi = zi * g1 + yi * g0;
			xf = std::min(1.f, xf + 1.f / (0.15f * sr));
		}
		float g = env * comp;
		zr *= g; zi *= g;
		// binaural: the two ears hear the mandala turned in opposite directions, half of
		// binauralInc each (left down, right up): every partial differs by the full beat
		// between the ears while the pitch in the middle stays where it is
		float c = std::cos(0.5f * binauralInc), s = std::sin(0.5f * binauralInc);
		float t = binC * c - binS * s; binS = binC * s + binS * c; binC = t;
		br = zr * binC - zi * binS; bi = zr * binS + zi * binC;
		float lr = zr * binC + zi * binS, li = zi * binC - zr * binS;
		zr = lr; zi = li;
		if (gate == 0.f && env < 1e-5f) live = false;
	}
};

// ORBIT: a voice as a sound source on a circle around your head
// (angle 0 = in front, then right, behind, left). Loudness, a tiny delay on the far ear,
// and a darker sound from behind. width 0 = the mandala's own stereo, 1 = a clear position.
struct Orbiter {
	float buf[2][64] = {};
	int w = 0;
	float lp[2] = {}, sh[2] = {};

	void process(float sr, float angle, float width, float zr, float zi, float br, float bi, float& outL, float& outR) {
		// each ear gets the voice as one source (cos + sin of the same circle never cancel);
		// the right ear's source is the binaural-turned mandala
		float ml = (zr + zi) * 0.7071f, mr = (br + bi) * 0.7071f;
		float sa = std::sin(angle), ca = std::cos(angle);
		float lat = width * sa;
		float gL = std::sqrt(1.f - lat), gR = std::sqrt(1.f + lat);   // constant power
		float rear = width * 0.5f * (1.f - ca);
		buf[0][w] = ml; buf[1][w] = mr;
		float itd = 0.00066f * sr * width;   // ~0.66 ms: the far ear hears it a bit later
		auto rd = [&](int ch, float d) {
			float pos = w - d + 64.f;
			int i0 = (int) pos; float fr = pos - i0;
			return buf[ch][i0 & 63] * (1.f - fr) + buf[ch][(i0 + 1) & 63] * fr;
		};
		float xl = rd(0, std::max(0.f, sa) * itd), xr = rd(1, std::max(0.f, -sa) * itd);
		w = (w + 1) & 63;
		// head shadow: the ear on the far side loses the highs (the head is in the way)
		float cShadow = 1.f - std::exp(-kTau * 1600.f / sr);
		sh[0] += (xl - sh[0]) * cShadow; sh[1] += (xr - sh[1]) * cShadow;
		float farL = width * std::max(0.f, sa), farR = width * std::max(0.f, -sa);
		xl += (sh[0] - xl) * farL * 0.7f; xr += (sh[1] - xr) * farR * 0.7f;
		// behind you a source sounds darker and a little softer
		float cLP = 1.f - std::exp(-kTau * 2200.f / sr);
		lp[0] += (xl - lp[0]) * cLP; lp[1] += (xr - lp[1]) * cLP;
		xl += (lp[0] - xl) * rear * 0.8f; xr += (lp[1] - xr) * rear * 0.8f;
		float back = 1.f - 0.25f * rear;
		outL = (1.f - width) * zr + width * gL * xl * back;
		outR = (1.f - width) * bi + width * gR * xr * back;
	}
};

} // namespace aw
