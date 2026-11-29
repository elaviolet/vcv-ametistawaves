// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Alchemy: the colour stage of NUUT as a filter (one channel).
//   1. crystal modal resonator: 6 modes at ratios 1, 1.498, 2.01, 2.72, 3.87, 5.12 of FREQ,
//      each drifting slowly (firmware nuut/resonator.h);
//   2. comb with a very slowly modulated delay (600 Hz ±40 %, LFO 0.14 Hz) and darkened
//      feedback (firmware nuut/ether.h, ProcessColor);
//   3. "air": a gentle band of high shelf, added after the comb.
// The ALCHEMY knob does what the fader does on the Touch: UP = comb, echo of the modes,
// resonance; DOWN (below about 2/3) = brightness, the air comes in.
//
// Port notes ("vcv:"): 48 kHz per-sample coefficients converted for any rate; the resonance
// (pole radius 0.97 at 48 kHz in the firmware) and the drift speed are knobs here.
#pragma once
#include <cmath>
#include <algorithm>

namespace aw {

struct AlchemyFilter {
	static const int kModes = 6;
	static const int kCombSize = 8192;   // 600 Hz * 1.4 at 192 kHz fits easily

	float sr = 48000.f, rate = 1.f;
	// resonator
	float y1[kModes] = {}, y2[kModes] = {}, phase[kModes] = {};
	float cA[kModes] = {}, cB[kModes] = {}, cIn[kModes] = {}, gain[kModes] = {};
	float energy[kModes] = {};   // for the display
	int update = 0;
	// comb
	float comb[kCombSize] = {};
	int w = 0;
	float combPhase = 0.f, combLfo = 0.f, combLfoStep = 0.f;
	float combDamp = 0.f, combLow = 0.f;
	// air
	float air = 0.f, airBand = 0.f;
	unsigned counter = 0;
	float kCombDamp, kCombLow, kAir, kAirBand;

	float k(float c) const { return 1.f - std::pow(1.f - c, rate); }

	void init(float sampleRate, float phaseOffset) {
		sr = sampleRate; rate = 48000.f / sr;
		kCombDamp = k(0.45f); kCombLow = k(0.03f); kAir = k(0.30f); kAirBand = k(0.55f);
		combPhase = phaseOffset;
		for (int i = 0; i < kModes; i++) phase[i] = phaseOffset * 6.2831853f * (i + 1);
	}

	static float sin01(float p) {
		const float x = 2.f * p - 1.f;
		float y = 4.f * x * (1.f - std::fabs(x));
		y = 0.225f * (y * std::fabs(y) - y) + y;
		return -y;
	}

	// freq: resonator base (Hz); alchemy 0..1 (1 = comb and resonance, 0 = air);
	// reso: 0..1 (how long the modes ring); modes: how much of the resonator (0..1.5);
	// drift: speed of the slow movements (0.25 ... 4 = times the firmware speed)
	float process(float in, float freq, float alchemyKnob, float reso, float modes, float drift) {
		static const float kRatio[kModes] = {1.f, 1.498f, 2.01f, 2.72f, 3.87f, 5.12f};
		static const float kDrift[kModes] = {0.0010f, 0.0018f, 0.0013f, 0.0022f, 0.0016f, 0.0025f};
		static const float kSpeed[kModes] = {0.035f, 0.047f, 0.029f, 0.041f, 0.025f, 0.053f};
		static const float kWBase[kModes] = {1.00f, 0.80f, 0.60f, 0.42f, 0.28f, 0.18f};
		static const float kWSlope[kModes] = {0.00f, 0.20f, 0.40f, 0.48f, 0.52f, 0.57f};

		// the fader of the Touch: Alchemy = 0.2 + 0.8·fader; brightness below 65 %
		const float alchemy = 0.2f + 0.8f * alchemyKnob;
		float b = 1.f - std::min(1.f, alchemyKnob / 0.65f);
		b = b * b * (3.f - 2.f * b);                       // smoothstep
		const float brightGain = b * b * 0.45f;

		// ---- 1. resonator (coefficients every 64 samples)
		if (update == 0) {
			// vcv: RESO sets the pole radius (firmware: 0.97 at 48 kHz = reso 0.5)
			const float r48 = 0.94f + 0.055f * reso;
			const float radius = std::pow(r48, rate);
			const float damping = 1.f - radius;
			const float inputCoeff = damping * damping;
			for (int i = 0; i < kModes; i++) {
				float f = std::max(20.f, std::min(sr * 0.42f, std::max(20.f, freq) * kRatio[i] * (1.f + std::sin(phase[i]) * kDrift[i])));
				const float om = 6.2831853f * f / sr;
				cA[i] = 2.f * radius * std::cos(om);
				cB[i] = -radius * radius;
				// a low resonance gets taller (about 1 / sin(omega)): scaled so the peak stays the same
				const float om48 = 6.2831853f * f / 48000.f;
				cIn[i] = inputCoeff * (om48 < 0.0393f ? std::sin(om48) / 0.0393f : 1.f);
				gain[i] = 0.12f * (kWBase[i] + kWSlope[i] * alchemy);
				phase[i] += 6.2831853f * kSpeed[i] * drift / sr * 64.f;
				if (phase[i] >= 6.2831853f) phase[i] -= 6.2831853f;
			}
		}
		update = (update + 1) & 63;
		float modal = 0.f;
		for (int i = 0; i < kModes; i++) {
			const float y = cIn[i] * in + cA[i] * y1[i] + cB[i] * y2[i];
			y2[i] = y1[i]; y1[i] = y;
			modal += y * gain[i];
			energy[i] += 0.0005f * (std::fabs(y) * gain[i] - energy[i]);
		}
		const float x = in + modal * 0.65f * modes;

		// ---- 2. comb, LFO refreshed every 8 samples and reached in 8 steps
		if ((counter & 7u) == 7u) {
			combPhase += 0.14f * drift / sr * 8.f;
			if (combPhase >= 1.f) combPhase -= 1.f;
			combLfoStep = (sin01(combPhase) - combLfo) * 0.125f;
		}
		combLfo += combLfoStep;
		++counter;
		// ---- 3. air (only when the knob goes down)
		float airOut = 0.f;
		if (brightGain > 0.003f) {
			air += kAir * (x - air);
			airBand += kAirBand * ((x - air) - airBand);   // stops at about 6 kHz
			airOut = airBand * brightGain;
		}
		const float delay = sr / 600.f * (1.f - 0.40f * combLfo);
		float pos = (float) w - delay;
		while (pos < 0.f) pos += kCombSize;
		const int i0 = (int) pos; const float fr = pos - i0;
		const float d = comb[i0 % kCombSize] * (1.f - fr) + comb[(i0 + 1) % kCombSize] * fr;
		combDamp += kCombDamp * (d - combDamp);
		combLow += kCombLow * (combDamp - combLow);   // no hum piling up
		const float combFeedback = 0.35f + alchemy * 0.25f;
		comb[w] = x * 0.5f + (combDamp - combLow) * combFeedback;
		w = (w + 1) % kCombSize;
		// with the knob down the comb steps back a little: the air is the colour there
		const float combMix = alchemy * 0.45f * (1.f - 0.8f * (brightGain / 0.45f));
		combLfoOut = combLfo;
		brightOut = brightGain / 0.45f;
		// vcv: the comb line holds half the signal, so mixing it in lowers the level: made up here
		const float makeup = 1.f / (1.f - 0.5f * combMix);
		return (x + (d - x) * combMix) * makeup + airOut;
	}
	// for the display
	float combLfoOut = 0.f, brightOut = 0.f;
};

} // namespace aw
