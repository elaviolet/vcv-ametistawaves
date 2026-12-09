// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ametista · an ethereal shimmer reverb.
//
//   in -> DISTANCE (pre-delay) -> diffusion -> DAWN (long all-pass: slow onset)
//      -> GEODE: 8-line feedback delay network (Householder mixing, CLARITY damping,
//         GLOW decay, RADIANCE modulation, MIST all-pass diffusion inside every line)
//      -> stereo taps -> HAZE (slow three-voice ensemble on the tail) -> out
//   SHIMMER : part of the tail goes through pitch shifters (INTERVAL: octave, fifth,
//             octave + fifth, octave below) and back into the network.
//   CHIMES  : synthesised glass bells (pure partials 1, 2.01, 4.03), tuned to the notes
//             really present in the input (listened from C2 to B7 every 0.1 s, following its
//             tuning: 432, 440 or anything else; a single note gets its fifth when it
//             belongs to the key that has been playing, else its fourth).
//             Each event is a single bell, a cascade (a run across the found notes)
//             or a quick tinkle (short repeated bells).
//             REFRACTION spreads them across the stereo field; they are reverberated too.
//   CRYSTALLIZE (freeze): no input, no loss: the tail is held.
//
// Free of Rack. Pitch shifter: DaisySP (MIT).
#pragma once
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "Effects/pitchshifter.h"

namespace aw {

struct AmetistaParams {
	float geode = 0.6f;       // size: delay lengths ×0.35 ... ×2.0
	float glow = 0.5f;        // decay: RT60 0.6 s ... 40 s
	float distance = 0.1f;    // pre-delay 0 ... 500 ms
	float clarity = 0.6f;     // damping, dark ... bright (1.5 ... 16 kHz)
	float shimmer = 0.4f;     // how much of the tail climbs
	int interval = 0;         // 0 octave, 1 fifth, 2 octave + fifth, 3 octave below
	float bloom = 0.3f;       // DAWN: slow onset
	float drift = 0.3f;       // RADIANCE: movement in the tail
	float mist = 0.5f;        // density / diffusion of the tail (cloud)
	float haze = 0.4f;        // slow ensemble on the tail (width, softness)
	float chimes = 0.3f;      // glass bells: how often
	float chimeLevel = 0.5f;  // glass bells: how loud
	int chimeOct = -1;        // glass bells: register (-2 low, -1 middle, 0 high)
	float refraction = 0.7f;  // stereo spread of the bells
	bool crystallize = false; // freeze
};

struct SimpleDelay {
	std::vector<float> b;
	int w = 0, mask = 0;
	void init(int minSize) { int n = 1; while (n < minSize) n <<= 1; b.assign(n, 0.f); mask = n - 1; w = 0; }
	void write(float x) { b[w] = x; w = (w + 1) & mask; }
	float read(float d) const {   // d samples ago (d >= 1), linear interpolation
		float pos = (float) w - d;
		int i0 = (int) std::floor(pos);
		float fr = pos - (float) i0;
		return b[i0 & mask] * (1.f - fr) + b[(i0 + 1) & mask] * fr;
	}
	float readInt(int d) const { return b[(w - d) & mask]; }
};

struct Allpass {
	SimpleDelay d;
	int len = 1;
	void init(int maxLen) { d.init(maxLen + 2); }
	float process(float x, float g) {
		float y = d.readInt(len);
		float v = x + g * y;
		d.write(v);
		return y - g * v;
	}
};

// a glass bell: three pure partials that ring and fade, the higher ones faster
struct Chime {
	bool on = false;
	float re[3], im[3], cr[3], ci[3], amp[3], dec[3];
	float att = 0.f, attInc = 0.f;
	float gl = 0.7f, gr = 0.7f;
};

// a bell waiting for its turn (cascades and tinkles are scheduled ahead)
struct PendingBell {
	bool on = false;
	float wait = 0.f, freq = 1000.f, tau = 1.f, amp = 1.f, pan = 0.5f;
};

struct AmetistaReverb {
	static const int N = 8;
	static const int kChimes = 20;
	static const int kPending = 24;
	static const int kNotes = 72;    // analysis: C2 ... B7
	static const int kAna = 4096;    // analysis buffer: ~340 ms at 12 kHz
	float sr = 48000.f;

	SimpleDelay pre;
	Allpass diff[4], bloomAp[3], mistAp[N];
	SimpleDelay line[N];
	float lenNow[N], lenTarget[N], lp[N] = {};
	float lfo[N] = {}, rndNow[N] = {}, rndTarget[N] = {};
	daisysp::PitchShifter shiftA, shiftB;
	int lastInterval = -1;
	float shHp = 0.f, shLp = 0.f, dcIn = 0.f, dcOutL = 0.f, dcOutR = 0.f;
	float freezeMix = 0.f;
	bool frozen = false;
	float inHp1 = 0.f, inHp2 = 0.f, airL = 0.f, airR = 0.f, kInHp = 0.02f, kAir = 0.5f;

	// haze: three slowly moving voices on each side
	SimpleDelay hzL, hzR;
	float hzPh[3] = {0.f, 0.33f, 0.66f}, hzLpL = 0.f, hzLpR = 0.f;

	// chimes
	Chime chime[kChimes];
	PendingBell pending[kPending];
	uint32_t rng = 22222u;
	std::vector<float> ana, anaWin;
	int anaW = 0, anaDecim = 4, anaCount = 0, anaTimer = 0;
	float anaAcc = 0.f;
	float pcEnergy[12] = {};
	float keyMem[12] = {};    // the notes heard in the last seconds: the key we are in
	float tuneCents = 0.f;
	float inEnv = 0.f;

	// for the display
	float level = 0.f, shimLevel = 0.f;
	int chimeCount = 0;
	float lastChimePan = 0.5f;
	int lastPattern = 0;   // 0 single, 1 cascade, 2 tinkle

	// controls of the block
	float g[N] = {}, damp = 0.5f, inGain = 1.f, shimGain = 0.f, bloomG = 0.6f, bloomMix = 0.f;
	float modDepth = 0.f, modRate = 0.2f, preLen = 1.f, mistG = 0.f, diffG = 0.7f, hazeAmt = 0.f;
	float chimeRate = 0.f, chimeGain = 0.f, refraction = 0.7f;
	int chimeOct = -1;

	static constexpr float kBaseMs[N] = {37.1f, 41.9f, 47.3f, 53.7f, 59.3f, 67.1f, 73.9f, 83.3f};
	static constexpr float kMistMs[N] = {5.3f, 7.1f, 8.9f, 10.7f, 12.1f, 13.9f, 15.7f, 17.3f};

	float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / 16777216.f; }

	// (re)start everything in place: no big temporary copies (the shifters hold large buffers)
	void init(float sampleRate) {
		sr = sampleRate;
		shHp = shLp = dcIn = dcOutL = dcOutR = freezeMix = 0.f;
		inHp1 = inHp2 = airL = airR = 0.f;
		kInHp = 1.f - std::exp(-6.2831853f * 160.f / sr);
		kAir = 1.f - std::exp(-6.2831853f * 5000.f / sr);
		level = shimLevel = 0.f;
		hzLpL = hzLpR = 0.f;
		pre.init((int) (0.52f * sr));
		const float diffMs[4] = {4.8f, 3.6f, 12.7f, 9.3f};
		for (int i = 0; i < 4; i++) { diff[i].init((int) (diffMs[i] * 0.001f * sr) + 4); diff[i].len = (int) (diffMs[i] * 0.001f * sr); }
		const float bloomMs[3] = {61.f, 89.f, 127.f};
		for (int i = 0; i < 3; i++) { bloomAp[i].init((int) (bloomMs[i] * 0.001f * sr) + 4); bloomAp[i].len = (int) (bloomMs[i] * 0.001f * sr); }
		for (int i = 0; i < N; i++) {
			line[i].init((int) (0.190f * sr) + 8);
			lenNow[i] = lenTarget[i] = kBaseMs[i] * 0.001f * sr;
			lp[i] = 0.f;
			lfo[i] = i * 0.37f; rndNow[i] = rndTarget[i] = 0.f;
			mistAp[i].init((int) (kMistMs[i] * 0.001f * sr) + 4);
			mistAp[i].len = (int) (kMistMs[i] * 0.001f * sr);
		}
		// DaisySP's PitchShifter::Init() leaves some members unset (transpose_, the random
		// modulation, prev_phs_*) and reads transpose_ itself: on memory that is not zeroed
		// the output turned NaN. So zero it first, where it is (no temporary copy):
		// safe because it only holds numbers and arrays.
		std::memset((void*) &shiftA, 0, sizeof(shiftA)); shiftA.Init(sr); shiftA.SetFun(0.f);
		std::memset((void*) &shiftB, 0, sizeof(shiftB)); shiftB.Init(sr); shiftB.SetFun(0.f);
		lastInterval = -1;
		hzL.init((int) (0.05f * sr)); hzR.init((int) (0.05f * sr));
		for (Chime& c : chime) c.on = false;
		for (PendingBell& b : pending) b.on = false;
		anaDecim = std::max(1, (int) std::lround(sr / 12000.f));
		ana.assign(kAna, 0.f);
		anaWin.resize(kAna);
		for (int i = 0; i < kAna; i++) anaWin[i] = 0.5f - 0.5f * std::cos(6.2831853f * (i + 0.5f) / kAna);
		anaW = anaCount = anaTimer = 0; anaAcc = 0.f;
		for (float& e : pcEnergy) e = 0.f;
		for (float& e : keyMem) e = 0.f;
	}

	// once per block of n samples
	void setParams(const AmetistaParams& p, int n) {
		float sec = n / sr;
		float scale = 0.35f * std::pow(2.0f / 0.35f, p.geode);
		for (int i = 0; i < N; i++) lenTarget[i] = kBaseMs[i] * 0.001f * sr * scale;
		float rt60 = 0.6f * std::pow(40.f / 0.6f, p.glow);
		// crystallize gently (about a third of a second), so the tail is caught without a knock
		freezeMix += ((p.crystallize ? 1.f : 0.f) - freezeMix) * std::min(1.f, sec / 0.35f);
		frozen = p.crystallize;
		for (int i = 0; i < N; i++) {
			float gi = std::pow(10.f, -3.f * lenNow[i] / (rt60 * sr));
			g[i] = gi + (1.f - gi) * freezeMix;                       // frozen: no loss
		}
		float fc = 1500.f * std::pow(16000.f / 1500.f, p.clarity);
		float d = 1.f - std::exp(-6.2831853f * std::min(fc, 0.45f * sr) / sr);
		damp = d + (1.f - d) * freezeMix;
		inGain = 1.f - freezeMix;
		// with a very long tail the climb is gentler, so it never sings by itself
		shimGain = p.shimmer * (0.6f - 0.2f * p.glow) * (1.f - freezeMix);
		bloomG = 0.50f + 0.28f * p.bloom;
		bloomMix = p.bloom;
		modDepth = p.drift * 0.0025f * sr * (1.f - freezeMix);
		modRate = 0.08f + 0.45f * p.drift;
		preLen = std::max(1.f, p.distance * 0.5f * sr);
		mistG = 0.6f * p.mist;                // all-pass inside the lines: lossless, so freeze still holds
		diffG = 0.62f + 0.13f * p.mist;
		hazeAmt = p.haze;
		chimeRate = p.chimes * p.chimes * 3.f;   // events per second (an event can be several bells)
		chimeGain = 1.2f * p.chimeLevel;
		chimeOct = p.chimeOct;
		refraction = p.refraction;
		if (p.interval != lastInterval) {
			lastInterval = p.interval;
			const float a[4] = {12.f, 7.f, 12.f, -12.f};
			shiftA.SetTransposition(a[p.interval]);
			shiftB.SetTransposition(19.f);
		}
	}

	// -------------------------------------------------- which notes are coming in
	void analyse() {
		const float fs = sr / anaDecim;
		float best[3] = {0.f, 0.f, 0.f};
		float e12[12] = {};
		for (int det = 0; det < 3; det++) {
			float cents = tuneCents + (det - 1) * 6.f;
			for (int k = 0; k < kNotes; k++) {
				float f = 65.40639f * std::pow(2.f, (k + cents / 100.f) / 12.f);
				// a window long enough to keep the next semitone apart (low notes need longer),
				// shaped (Hann) so a note does not spill into its neighbours
				int M = (int) std::min((float) kAna, std::max(512.f, 3.f * fs / (f * 0.0594631f)));
				float wstep = (float) kAna / M;
				float w = 2.f * std::cos(6.2831853f * f / fs);
				float s1 = 0.f, s2 = 0.f;
				int start = anaW - M;
				for (int i = 0; i < M; i++) {
					float x = ana[(start + i) & (kAna - 1)] * anaWin[(int) (i * wstep)];
					float s0 = x + w * s1 - s2; s2 = s1; s1 = s0;
				}
				float pw = (s1 * s1 + s2 * s2 - w * s1 * s2) / ((float) M * M);
				if (det == 1) e12[k % 12] += pw;
				best[det] += pw;
			}
		}
		// follow the tuning of what comes in (432, 440 or anything else): the three listenings,
		// 6 cents apart, draw a curve whose top says how far off we are
		float curve = best[0] - 2.f * best[1] + best[2];
		if (curve < 0.f) {
			float off = 3.f * (best[0] - best[2]) / curve;   // cents, + = we are too low
			tuneCents += std::max(-3.f, std::min(3.f, 0.5f * off));
		}
		else if (best[0] > best[2]) tuneCents -= 3.f;
		else if (best[2] > best[0]) tuneCents += 3.f;
		// past half a semitone the nearest grid is the next one: move to it (and move what we
		// remember of the notes with it), so the tuning can follow any detune, slow glides too
		if (tuneCents > 50.f) {
			tuneCents -= 100.f;
			std::rotate(pcEnergy, pcEnergy + 11, pcEnergy + 12);
			std::rotate(keyMem, keyMem + 11, keyMem + 12);
		}
		else if (tuneCents < -50.f) {
			tuneCents += 100.f;
			std::rotate(pcEnergy, pcEnergy + 1, pcEnergy + 12);
			std::rotate(keyMem, keyMem + 1, keyMem + 12);
		}
		float tot = 1e-12f;
		for (int i = 0; i < 12; i++) tot += e12[i];
		if (tot > 1e-7f)
			for (int i = 0; i < 12; i++) pcEnergy[i] = 0.6f * pcEnergy[i] + 0.4f * e12[i] / tot;
		else
			for (int i = 0; i < 12; i++) pcEnergy[i] *= 0.6f;   // silence: the found notes fade
		// remember the notes that really sound (not the weaker harmonics of one note), for about
		// ten seconds: this is the key we are in, without having to name it
		float mx = 0.f;
		for (int i = 0; i < 12; i++) mx = std::max(mx, pcEnergy[i]);
		for (int i = 0; i < 12; i++) {
			keyMem[i] *= 0.99f;
			if (mx > 0.02f && pcEnergy[i] >= 0.35f * mx) keyMem[i] += 0.1f * pcEnergy[i];
		}
	}

	// is this note part of what has been playing lately? While fewer than three notes have
	// been heard there is no key yet, so nothing can clash: everything counts as in the key
	bool inKey(int pc) const {
		float mx = 0.f;
		for (int i = 0; i < 12; i++) mx = std::max(mx, keyMem[i]);
		if (mx <= 0.f) return true;
		int heard = 0;
		for (int i = 0; i < 12; i++) if (keyMem[i] >= 0.25f * mx) heard++;
		return heard < 3 || keyMem[pc] >= 0.25f * mx;
	}

	float noteHz(int pc, int oct) const { oct += chimeOct; return 440.f * std::pow(2.f, (12.f * (oct + 1) + pc + tuneCents / 100.f - 69.f) / 12.f); }

	// the notes really present: strong enough, and never a semitone next to a stronger one
	// (that would only be the stronger note spilling over). One note alone gets its fifth,
	// which is already inside it (third harmonic), but only if the fifth belongs to what has
	// been playing (on the 7th degree of a major scale it does not: B in C major would get F#);
	// otherwise its fourth, or nothing. Returns how many (0 = nothing to play).
	int pickNotes(int* out) const {
		int idx[12];
		for (int i = 0; i < 12; i++) idx[i] = i;
		std::sort(idx, idx + 12, [&](int a, int b) { return pcEnergy[a] > pcEnergy[b]; });
		float mx = pcEnergy[idx[0]];
		if (mx < 0.02f) return 0;
		int m = 0;
		for (int i = 0; i < 12 && m < 3; i++) {
			int pc = idx[i];
			if (pcEnergy[pc] < 0.06f * mx) break;   // energy: about a quarter of the loudness
			bool nextToStronger = false;
			for (int j = 0; j < m; j++) { int d = (pc - out[j] + 12) % 12; if (d == 1 || d == 11) nextToStronger = true; }
			if (!nextToStronger) out[m++] = pc;
		}
		// a weak fifth above the strongest note is its own third harmonic, not a second note:
		// keep it only if that note belongs to the key
		if (m == 2 && (out[1] - out[0] + 12) % 12 == 7 && pcEnergy[out[1]] < 0.35f * mx && !inKey(out[1])) m = 1;
		if (m == 1) {
			int fifth = (out[0] + 7) % 12, fourth = (out[0] + 5) % 12;
			if (inKey(fifth)) out[m++] = fifth;
			else if (inKey(fourth)) out[m++] = fourth;
		}
		return m;
	}

	void schedule(float wait, float freq, float tau, float amp, float pan) {
		for (PendingBell& b : pending) if (!b.on) { b.on = true; b.wait = wait; b.freq = freq; b.tau = tau; b.amp = amp; b.pan = pan; return; }
	}

	// one event: a single bell, a cascade across the found notes, or a quick tinkle
	void chimeEvent() {
		int notes[3];
		int m = pickNotes(notes);
		if (m == 0) return;
		float r = rnd();
		float centre = 0.5f + (rnd() - 0.5f) * refraction;
		if (r < 0.45f) {   // single bell
			lastPattern = 0;
			int pc = notes[(int) (rnd() * m) % m];
			schedule(0.f, noteHz(pc, rnd() < 0.6f ? 6 : 7), 0.6f + 1.0f * rnd(), 1.f, centre);
		}
		else if (r < 0.78f) {   // cascade: down (or up) through the found notes and two octaves
			lastPattern = 1;
			int count = 4 + (int) (rnd() * 4.f);
			bool down = rnd() < 0.7f;
			float step = (0.06f + 0.07f * rnd()) * sr;
			float pan0 = 0.5f - 0.5f * refraction, pan1 = 0.5f + 0.5f * refraction;
			if (rnd() < 0.5f) std::swap(pan0, pan1);
			int pcs[3] = {notes[0], notes[1 % m], notes[2 % m]};
			for (int i = 0; i < m; i++) for (int j = i + 1; j < m; j++) if (pcs[j] < pcs[i]) std::swap(pcs[i], pcs[j]);   // low to high
			for (int k = 0; k < count; k++) {
				int j = down ? (count - 1 - k) : k;         // position in the run, low to high
				int pc = pcs[j % m], oct = 6 + j / m;
				float t = count > 1 ? (float) k / (count - 1) : 0.f;
				schedule(k * step * (1.f + 0.15f * (rnd() - 0.5f)), noteHz(pc, std::min(oct, 7)), 0.5f + 0.7f * rnd(), 0.9f - 0.35f * t, pan0 + (pan1 - pan0) * t);
			}
		}
		else {   // tinkle: short bright bells, quickly repeated, one or two notes
			lastPattern = 2;
			int a = notes[0], b = m > 1 ? notes[1 + (int) (rnd() * (m - 1)) % (m - 1)] : notes[0];
			int count = 4 + (int) (rnd() * 5.f);
			float step = (0.045f + 0.03f * rnd()) * sr;
			for (int k = 0; k < count; k++) {
				int pc = (k & 1) ? b : a;
				float pan = std::min(1.f, std::max(0.f, centre + (rnd() - 0.5f) * 0.3f * refraction));
				schedule(k * step, noteHz(pc, 7), 0.15f + 0.15f * rnd(), 0.55f * (1.f - 0.08f * k), pan);
			}
		}
	}

	void startBell(const PendingBell& b) {
		for (Chime& c : chime) {
			if (c.on) continue;
			const float ratio[3] = {1.f, 2.01f, 4.03f}, amp[3] = {1.f, 0.26f, 0.06f}, decMul[3] = {1.f, 0.55f, 0.3f};
			float tau = b.tau * sr;
			for (int k = 0; k < 3; k++) {
				float fk = b.freq * ratio[k];
				float inc = 6.2831853f * std::min(fk, 0.45f * sr) / sr;
				c.re[k] = 1.f; c.im[k] = 0.f; c.cr[k] = std::cos(inc); c.ci[k] = std::sin(inc);
				c.amp[k] = fk < 0.45f * sr ? amp[k] * b.amp : 0.f;
				c.dec[k] = std::exp(-1.f / (tau * decMul[k]));
			}
			c.att = 0.f; c.attInc = 1.f / (0.004f * sr);   // soft 4 ms start: no click
			c.gl = std::cos(b.pan * 1.5707963f) * 1.41f; c.gr = std::sin(b.pan * 1.5707963f) * 1.41f;
			c.on = true;
			chimeCount++;
			lastChimePan = b.pan;
			return;
		}
	}

	void process(float inL, float inR, const AmetistaParams& p, float& outL, float& outR) {
		float x = 0.5f * (inL + inR);
		dcIn += 0.0005f * (x - dcIn);
		x -= dcIn;
		inEnv += (std::fabs(x) - inEnv) * 0.0005f;

		anaAcc += x;
		if (++anaCount >= anaDecim) { ana[anaW] = anaAcc / anaDecim; anaW = (anaW + 1) & (kAna - 1); anaAcc = 0.f; anaCount = 0; }
		if (++anaTimer >= (int) (0.1f * sr)) { anaTimer = 0; if (chimeRate > 0.f) analyse(); }

		// ---- chimes
		float chL = 0.f, chR = 0.f;
		if (chimeRate > 0.001f) {
			float activity = std::min(1.f, inEnv * 40.f + level * 3.f);   // only while something sounds
			if (rnd() < chimeRate * activity / sr) chimeEvent();
			for (PendingBell& b : pending) {
				if (!b.on) continue;
				b.wait -= 1.f;
				if (b.wait <= 0.f) { startBell(b); b.on = false; }
			}
			for (Chime& c : chime) {
				if (!c.on) continue;
				float v = 0.f;
				for (int k = 0; k < 3; k++) {
					float r = c.re[k] * c.cr[k] - c.im[k] * c.ci[k]; c.im[k] = c.re[k] * c.ci[k] + c.im[k] * c.cr[k]; c.re[k] = r;
					v += c.im[k] * c.amp[k];
					c.amp[k] *= c.dec[k];
				}
				if (c.att < 1.f) { c.att += c.attInc; v *= 0.5f - 0.5f * std::cos(3.1415926f * std::min(1.f, c.att)); }
				chL += v * c.gl * 0.11f; chR += v * c.gr * 0.11f;
				if (c.amp[0] < 0.0003f) c.on = false;
			}
			chL *= chimeGain; chR *= chimeGain;
		}

		// ---- into the geode
		float in = (x + 0.6f * (chL + chR)) * inGain;   // frozen: nothing new enters the tail
		// the lows stay out of the tail (two gentle high-passes near 160 Hz): clearer, less mud
		inHp1 += kInHp * (in - inHp1); in -= inHp1;
		inHp2 += kInHp * (in - inHp2); in -= inHp2;
		pre.write(in);
		in = pre.read(preLen);
		for (int i = 0; i < 4; i++) in = diff[i].process(in, diffG);
		float bl = in;
		for (int i = 0; i < 3; i++) bl = bloomAp[i].process(bl, bloomG);
		in = in + (bl - in) * bloomMix;

		float y[N];
		for (int i = 0; i < N; i++) {
			// frozen: the lengths glide to whole samples, so the held tail is read without loss
			lenNow[i] += ((frozen ? std::round(lenTarget[i]) : lenTarget[i]) - lenNow[i]) * 0.00005f;
			// drift: a slow sine plus a slow random wander (less regular, more like a cloud)
			lfo[i] += modRate * (0.7f + 0.09f * i) / sr;
			if (lfo[i] >= 1.f) { lfo[i] -= 1.f; rndTarget[i] = rnd() * 2.f - 1.f; }
			rndNow[i] += (rndTarget[i] - rndNow[i]) * (modRate * 2.f / sr);
			float m = modDepth * (0.6f * std::sin(6.2831853f * lfo[i]) + 0.4f * rndNow[i]);
			float yi = line[i].read(lenNow[i] + m + 2.f);
			lp[i] += damp * (yi - lp[i]);
			// mist: diffusion inside every line (lossless all-pass)
			float v = mistG > 0.001f ? mistAp[i].process(lp[i], mistG) : lp[i];
			y[i] = v * g[i];
		}
		float s = 0.5f * (y[0] - y[3] + y[5] - y[6]);
		shHp += 0.03f * (s - shHp);
		s -= shHp;
		float sh = p.interval == 2 ? 0.65f * shiftA.Process(s) + 0.45f * shiftB.Process(s) : shiftA.Process(s);
		shLp += 0.5f * (sh - shLp);
		sh = shLp * shimGain;
		shimLevel += (std::fabs(sh) - shimLevel) * 0.001f;

		float sum = 0.f;
		for (int i = 0; i < N; i++) sum += y[i];
		sum *= 2.f / N;
		for (int i = 0; i < N; i++) {
			float sign = (i & 1) ? -1.f : 1.f;
			float v = (y[i] - sum) + 0.35f * in + sign * 0.7f * sh;
			// soft limit only above 1: below it nothing is lost, so the freeze holds
			float av = std::fabs(v);
			if (av > 1.f) { float e = av - 1.f; v = (v > 0.f ? 1.f : -1.f) * (1.f + e / (1.f + e)); }
			line[i].write(v);
		}
		float wl = 0.5f * (y[0] - y[2] + y[4] + y[6]);
		float wr = 0.5f * (y[1] + y[3] - y[5] + y[7]);

		// ---- haze: three slowly moving copies of the tail on each side, a little softer
		if (hazeAmt > 0.001f) {
			hzL.write(wl); hzR.write(wr);
			float aL = 0.f, aR = 0.f;
			for (int k = 0; k < 3; k++) {
				hzPh[k] += (0.11f + 0.07f * k) / sr;
				if (hzPh[k] >= 1.f) hzPh[k] -= 1.f;
				float md = (0.012f + 0.004f * k + 0.004f * hazeAmt * std::sin(6.2831853f * hzPh[k])) * sr;
				float md2 = (0.012f + 0.004f * k + 0.004f * hazeAmt * std::cos(6.2831853f * hzPh[k])) * sr;
				aL += hzL.read(md); aR += hzR.read(md2);
			}
			aL *= 0.33f; aR *= 0.33f;
			hzLpL += 0.35f * (aL - hzLpL); hzLpR += 0.35f * (aR - hzLpR);
			// cross-feed a little: the cloud spreads over both sides
			float cL = hzLpL + 0.3f * hzLpR, cR = hzLpR + 0.3f * hzLpL;
			wl = wl * (1.f - 0.6f * hazeAmt) + cL * 0.9f * hazeAmt;
			wr = wr * (1.f - 0.6f * hazeAmt) + cR * 0.9f * hazeAmt;
		}
		dcOutL += 0.0005f * (wl - dcOutL); dcOutR += 0.0005f * (wr - dcOutR);
		// +5 dB so the space is clearly heard next to the dry sound; bells on top
		// a touch of air on the tail (above ~5 kHz), and more level: long tails sound quieter
		airL += kAir * ((wl - dcOutL) - airL); airR += kAir * ((wr - dcOutR) - airR);
		float el = (wl - dcOutL) + 0.35f * ((wl - dcOutL) - airL);
		float er = (wr - dcOutR) + 0.35f * ((wr - dcOutR) - airR);
		outL = el * 2.4f + chL * 0.7f;
		outR = er * 2.4f + chR * 0.7f;
		level += (std::fabs(wl) + std::fabs(wr) - level) * 0.0005f;
	}
};

constexpr float AmetistaReverb::kBaseMs[AmetistaReverb::N];
constexpr float AmetistaReverb::kMistMs[AmetistaReverb::N];

} // namespace aw