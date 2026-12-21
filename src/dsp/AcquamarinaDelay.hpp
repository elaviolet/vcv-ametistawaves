// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
// Acquamarina · a ping-pong delay over a breathing sea
// Header only, no Rack: the same engine can go into the firmware or a plugin.
//
// One sample at a time, signals around ±1:
//   the input (mono) is cut into drops (DROPS) and enters the left line; each line feeds the other,
//   so the echoes bounce left, right, left… The two lines can have different times (REFRACT),
//   each pass goes through a gentle low-pass (TONE) and a high-pass against rumble, a slow tide
//   sways both times (TIDE), and under the echoes a filtered noise rises and falls in long waves
//   (SEA), only while something is playing. FREEZE closes the input and keeps the echoes going round.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace aw {
namespace aqua {

static const double kTau = 6.283185307179586;
static const float kMaxSeconds = 4.f;          // longest echo (with the clock: up to a whole bar at 60 BPM)
// REFRACT: the left side gets longer and the right side shorter by the same amount, so a whole
// round (left + right) stays 2 × TIME and the ping-pong stays on the clock. At the top the two sides
// wait in the proportion 0.22 : 0.15.
static const float kRefractMax = (0.22f - 0.15f) / (0.22f + 0.15f);
static const float kTimeGlideS = 0.12f;        // how fast a new time is reached (like tape: a short glide in pitch)
// one drop: 1 ms in, open while the note is still growing (at least 8 ms, at most 150 ms), 30 ms out
static const float kDropHoldS = 0.008f, kDropMaxS = 0.15f, kDropAttackS = 0.001f, kDropFallS = 0.03f;
static const float kDropRise = 1.25f;          // a new note: the fast follower 25 % above the slow one
static const float kDropFloor = 0.0015f;       // below this (about −56 dB) nothing counts as a note
static const float kDropGapS = 0.025f;         // two notes can be this close and both make a drop
static const float kActiveLevel = 0.0005f;     // about −66 dB: below this nothing is playing
static const float kActiveReleaseS = 1.5f;     // the sea stays this long after the last sound
// the sea: three waves of different lengths, one more to the left, one more to the right, one in the middle
static const int kWaves = 3;
static const float kSeaWaveS[kWaves] = {18.f, 25.f, 11.f};
static const float kWavePan[kWaves] = {0.25f, 0.75f, 0.5f};      // 0 = left, 1 = right
static const float kWaveLevel[kWaves] = {1.f, 0.9f, 0.55f};
static const float kSeaRiseShare = 0.55f;      // the wave grows for 55 % of its time, then breaks and washes away
static const float kSeaCalmHz = 380.f, kSeaBreakHz = 3800.f;   // dark when calm, brighter when it breaks
static const float kSeaLowCutHz = 110.f;    // below this the sea is only mud: taken away (twice, 12 dB)
static const float kFoamHz = 3200.f;           // the foam: a soft hiss only at the top of the wave
static const float kTideHz[2] = {0.11f, 0.17f};

struct Line {
	std::vector<float> buf;
	int w = 0;
	void init(int n) { buf.assign((size_t) n, 0.f); w = 0; }
	void write(float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
	// d samples ago (d ≥ 1), with 4-point Hermite interpolation
	float read(float d) const {
		int n = (int) buf.size();
		d = std::min(std::max(d, 1.f), (float) (n - 3));
		float rp = (float) w - d;
		while (rp < 0.f) rp += (float) n;
		int i = (int) rp;
		float f = rp - (float) i;
		float xm1 = buf[(size_t) ((i - 1 + n) % n)], x0 = buf[(size_t) i], x1 = buf[(size_t) ((i + 1) % n)], x2 = buf[(size_t) ((i + 2) % n)];
		float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
		return ((c3 * f + c2) * f + c1) * f + x0;
	}
};

// gentle saturation in the loop: straight up to 0.8, then it bends (never above ~1.2), so a high
// FEEDBACK grows into a soft wall of echoes instead of exploding
inline float loopSat(float x) {
	float a = std::fabs(x);
	if (a <= 0.8f) return x;
	float y = 0.8f + 0.4f * std::tanh((a - 0.8f) / 0.4f);
	return x < 0.f ? -y : y;
}

struct Settings {
	float timeS = 0.22f;      // left echo time, seconds
	float refract = 0.f;      // −1…1: 0 = both sides alike; up = the left side longer, down = the right side longer
	float feedback = 0.45f;   // 0–1.05
	float drops = 0.f;        // 0 = the whole sound enters, 1 = only drops (the starts of the notes)
	float tone = 0.6f;        // 0 = dark, 1 = bright
	float tide = 0.f;         // 0–1
	float sea = 0.f;          // 0–1
	float mix = 0.4f;         // 0 = dry, 1 = only water
	bool freeze = false;
};

struct Engine {
	float sr = 48000.f;
	Line L, R;
	float dL = 0.f, dR = 0.f;               // current times in samples (gliding)
	float hpL = 0.f, hpR = 0.f, lpL = 0.f, lpR = 0.f;
	float frz = 0.f;                         // 0–1, slewed
	// DROPS: two followers find the start of a note, which opens a short gate (a drop)
	float fast = 0.f, slow = 0.f, gate = 0.f;
	int hold = 0, refractory = 0, open = 0;
	float lastFast = 0.f;
	// sea
	float active = 0.f, seaGate = 0.f;
	// pink noise (one per side), and for each wave a soft 12 dB low-pass whose opening follows the wave
	float pk[2][3] = {};
	struct Lp2 { float ic1 = 0.f, ic2 = 0.f, g = 0.1f, k = 1.2f;
		void set(float hz, float sr) { g = std::tan((float) kTau * 0.5f * std::min(hz, 0.45f * sr) / sr); }
		float lp(float x) { float a1 = 1.f / (1.f + g * (g + k)), v3 = x - ic2, v1 = a1 * ic1 + g * a1 * v3, v2 = ic2 + g * v1;
			ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2; return v2; } };
	Lp2 waveLp[kWaves][2];
	float foamHp[2] = {}, foamLp[2] = {}, mudA[2] = {}, mudB[2] = {};
	float kMud = 0.01f;
	float waveEnv[kWaves] = {};
	int seaCounter = 0;
	uint32_t rng = 22222u;
	double seaPh[kWaves] = {0.0, 0.31, 0.62}, tidePh[2] = {0.0, 0.43};
	// for the screen
	float lastIn = 0.f;        // what entered the lines (after DROPS), absolute
	float seaWave = 0.f;       // 0–1, the height of the waves now
	float wetLevel = 0.f;

	// one-pole coefficients, worked out once per sample rate
	float kFastUp, kFastDown, kSlowUp, kSlowDown, kAttack, kFall, kFrz, kGlide, kHp, kActive, kSeaUp, kSeaDown, kNlp, kNhp;
	float lastTone = -1.f, kLp = 1.f;
	float lastMix = -1.f, gDry = 1.f, gWet = 0.f;

	void init(float sampleRate) {
		sr = sampleRate;
		kFastUp = k(0.0005f); kFastDown = k(0.005f); kSlowUp = k(0.03f); kSlowDown = k(0.08f);
		kAttack = k(kDropAttackS); kFall = k(kDropFallS); kFrz = k(0.02f); kGlide = k(kTimeGlideS);
		kHp = k(1.f / ((float) kTau * 50.f)); kActive = k(kActiveReleaseS * 0.25f); kSeaUp = k(0.6f); kSeaDown = k(kActiveReleaseS);
		kNlp = 1.f - std::exp(-(float) kTau * 9000.f / sr); kNhp = 1.f - std::exp(-(float) kTau * kFoamHz / sr);
		seaCounter = 0;
		kMud = 1.f - std::exp(-(float) kTau * kSeaLowCutHz / sr);
		lastTone = -1.f; lastMix = -1.f;
		int n = (int) (sr * (kMaxSeconds * 1.05f)) + 16;
		L.init(n); R.init(n);
		dL = dR = 0.f;
	}

	float noise() {
		rng = rng * 1664525u + 1013904223u;
		return (float) ((int32_t) rng) * (1.f / 2147483648.f);
	}
	float k(float seconds) const { return 1.f - std::exp(-1.f / (seconds * sr)); }   // one-pole coefficient

	void process(const Settings& s, float inL, float inR, float& outL, float& outR) {
		float mono = 0.5f * (inL + inR);
		float a = std::fabs(mono);

		// ---- DROPS: a new note (the fast follower jumps over the slow one) opens a drop
		fast += (a - fast) * (a > fast ? kFastUp : kFastDown);
		slow += (a - slow) * (a > slow ? kSlowUp : kSlowDown);
		if (refractory > 0) refractory--;
		if (fast > slow * kDropRise + kDropFloor && refractory == 0) {
			hold = (int) (kDropHoldS * sr);
			open = (int) (kDropMaxS * sr);
			refractory = (int) (kDropGapS * sr);
		}
		// a note with a slow attack keeps the drop open until it has grown (no longer than 150 ms)
		if (open > 0) {
			open--;
			if (fast > lastFast * 1.0005f && hold < (int) (kDropHoldS * sr)) hold = (int) (kDropHoldS * sr);
		}
		lastFast = fast;
		if (hold > 0) { hold--; gate += (1.f - gate) * kAttack; }
		else gate -= gate * kFall;
		float dropGain = 1.f - s.drops + s.drops * gate;

		// ---- FREEZE: the input closes, the loop keeps everything (no filters, feedback 1)
		frz += ((s.freeze ? 1.f : 0.f) - frz) * kFrz;
		float in = mono * dropGain * (1.f - frz);
		lastIn = std::fabs(in);

		// ---- times: glide to the new ones; the tide sways them a little
		float bend = kRefractMax * std::min(std::max(s.refract, -1.f), 1.f);
		float t0 = std::min(std::max(s.timeS, 0.001f), kMaxSeconds / (1.f + std::fabs(bend))) * sr;
		float tL = t0 * (1.f + bend), tR = t0 * (1.f - bend);
		if (dL <= 0.f) { dL = tL; dR = tR; }
		dL += (tL - dL) * kGlide;
		dR += (tR - dR) * kGlide;
		for (int i = 0; i < 2; i++) {
			tidePh[i] += kTideHz[i] / sr;
			if (tidePh[i] >= 1.0) tidePh[i] -= 1.0;
		}
		float s0 = (float) std::sin(kTau * tidePh[0]), s1 = (float) std::sin(kTau * tidePh[1]);
		float s2 = (float) std::sin(kTau * tidePh[0] + 1.3);
		float depth = s.tide * (1.f - frz) * (0.0025f * sr + 0.006f * dL);   // a few ms, a little more on long echoes
		float yL = L.read(dL + depth * (s0 + 0.5f * s1));
		float yR = R.read(dR + depth * (s1 + 0.5f * s2));

		// ---- each line feeds the other: high-pass against rumble, low-pass (TONE), gentle saturation
		if (s.tone != lastTone) {
			lastTone = s.tone;
			float cut = 700.f * std::pow(2.f, 4.6f * s.tone);   // 700 Hz … about 17 kHz
			kLp = 1.f - std::exp(-(float) kTau * std::min(cut, 0.45f * sr) / sr);
		}
		const float hpk = kHp, lpk = kLp;
		auto shape = [&](float x, float& hp, float& lp) {
			hp += (x - hp) * hpk;            // low part
			float h = x - hp;                // without the rumble
			lp += (h - lp) * lpk;
			return lp + (x - lp) * frz;      // frozen: untouched
		};
		float fromR = shape(yR, hpL, lpL);
		float fromL = shape(yL, hpR, lpR);
		float fb = s.feedback + (1.f - s.feedback) * frz;
		L.write(in + fb * loopSat(fromR));
		R.write(fb * loopSat(fromL));

		// ---- the sea, only while playing: pink noise through a soft low-pass for each wave; the wave
		// grows slowly (the filter opens), breaks, and washes away (it closes again); at the top a little foam
		active = std::max(a, active - active * kActive);
		seaGate += ((active > kActiveLevel ? 1.f : 0.f) - seaGate) * (active > kActiveLevel ? kSeaUp : kSeaDown);
		if (seaCounter-- <= 0) {
			seaCounter = 15;
			float w = 0.f;
			for (int i = 0; i < kWaves; i++) {
				seaPh[i] += 16.0 / (kSeaWaveS[i] * sr);
				if (seaPh[i] >= 1.0) seaPh[i] -= 1.0;
				float ph = (float) seaPh[i];
				float e;
				if (ph < kSeaRiseShare) { float u = ph / kSeaRiseShare; e = u * u * (3.f - 2.f * u); }   // smooth rise
				else e = std::exp(-(ph - kSeaRiseShare) / (1.f - kSeaRiseShare) * 4.f);                 // it washes away
				waveEnv[i] = e;
				float hz = kSeaCalmHz + (kSeaBreakHz - kSeaCalmHz) * e * e;
				waveLp[i][0].set(hz, sr);
				waveLp[i][1].set(hz * 1.07f, sr);   // the two sides never quite the same
				w += kWaveLevel[i] * e / 2.45f;
			}
			seaWave = w;
		}
		float sea2[2] = {0.f, 0.f};
		for (int ch = 0; ch < 2; ch++) {
			// pink noise (Paul Kellet's economy filter): softer than white, like water
			float wn = noise();
			pk[ch][0] = 0.99765f * pk[ch][0] + wn * 0.0990460f;
			pk[ch][1] = 0.96300f * pk[ch][1] + wn * 0.2965164f;
			pk[ch][2] = 0.57000f * pk[ch][2] + wn * 1.0526913f;
			float pink = (pk[ch][0] + pk[ch][1] + pk[ch][2] + wn * 0.1848f) * 0.25f;
			float body = 0.f, foam = 0.f;
			for (int i = 0; i < kWaves; i++) {
				float pan = ch == 0 ? 1.f - kWavePan[i] : kWavePan[i];
				float lvl = kWaveLevel[i] * (0.35f + 0.65f * waveEnv[i]) * (0.4f + 1.2f * pan);
				body += lvl * waveLp[i][ch].lp(pink);
				foam += kWaveLevel[i] * waveEnv[i] * waveEnv[i] * waveEnv[i] * (0.4f + 1.2f * pan);
			}
			foamLp[ch] += (pink - foamLp[ch]) * kNlp;          // no harsh top
			foamHp[ch] += (foamLp[ch] - foamHp[ch]) * kNhp;     // only the hiss above ~3 kHz
			mudA[ch] += (body - mudA[ch]) * kMud;  body -= mudA[ch];
			mudB[ch] += (body - mudB[ch]) * kMud;  body -= mudB[ch];
			sea2[ch] = body + 0.6f * foam * (foamLp[ch] - foamHp[ch]);
		}
		float seaAmt = s.sea * 0.12f * seaGate;
		float wetL = yL + seaAmt * sea2[0], wetR = yR + seaAmt * sea2[1];
		wetLevel = std::max(std::fabs(yL), std::fabs(yR));

		// ---- mix (equal power)
		if (s.mix != lastMix) {
			lastMix = s.mix;
			float m = std::min(std::max(s.mix, 0.f), 1.f);
			gDry = std::cos(m * (float) kTau * 0.25f); gWet = std::sin(m * (float) kTau * 0.25f);
		}
		outL = gDry * inL + gWet * wetL;
		outR = gDry * inR + gWet * wetR;
	}
};

}   // namespace aqua
}   // namespace aw
