// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The three crystals of NUUT (firmware nuut/crystals.cpp, 28/11/2026), for any sample rate.
//   AMETISTA    : octave shimmer inside the feedback loop, wide and spatial
//   ACQUAMARINA : nautical ping-pong delay with a sea of filtered noise underneath
//   OSSIDIANA   : dark, resonant, slowly sweeping
// Mono in, stereo out; the output already contains the input (blend with MIX outside).
//
// Port notes ("vcv:"):
// - the firmware runs at 48 kHz with per-sample coefficients; here every one-pole
//   coefficient c is converted with k(c) = 1 - (1 - c)^(48000 / sr): same times at any rate;
// - delay lines are long enough for 96 kHz; the shimmer runs at about 12 kHz at every rate;
// - "movement" ducking (Origin / Kosmos on the Touch) is not needed here.
#pragma once
#include <cmath>
#include <algorithm>
#include "Utility/delayline.h"
#include "Filters/svf.h"
#include "Effects/pitchshifter.h"

namespace aw {

enum CrystalMode { CRYSTAL_ACQUAMARINA = 0, CRYSTAL_AMETISTA = 1, CRYSTAL_OSSIDIANA = 2 };   // order of the switch, top to bottom (as on the Touch)

struct Crystals {
	static const size_t kLineSize = 65536;   // 0.68 s at 96 kHz (the firmware needs 0.58 s)
	daisysp::DelayLine<float, kLineSize> lineL, lineR;
	daisysp::PitchShifter shifter;
	daisysp::Svf darkFilter;

	float sr = 48000.f, invSr = 1.f / 48000.f, rate = 1.f;   // rate = 48000 / sr
	int decimate = 4;

	// converted coefficients
	float kAlch, kSlew, kShimDamp, kShimLow, kGateUp, kGateDown, kDamp, kHp, kInLpAq, kPingSmooth, pingDecay, kLoopDamp, kInLpOb, kHpOb;

	float delayL = 14400.f, delayR = 14400.f;
	float lfoA = 0.f, lfoB = 0.37f;
	float modA = 0.f, modB = 0.f;
	float shimmerDamp = 0.f, shimmerLow = 0.f;
	float shifterAccum = 0.f, shifterPrev = 0.f, shifterCur = 0.f;
	int shifterPhase = 0;
	float dampL = 0.f, dampR = 0.f, hpL = 0.f, hpR = 0.f, loopDamp = 0.f, inLp = 0.f;
	float alchemySmooth = 0.f;
	float waveA = 0.f, waveB = 0.41f, swellL = 0.f, swellR = 0.f, waveK = 0.05f, waveGain = 1.f, waveGate = 0.f, waveLp1 = 0.f, waveLp2 = 0.f;
	unsigned waveRng = 12345u;
	float pingCount = 0.f, pingEnv = 0.f, pingSmooth = 0.f, pingLp = 0.f;
	unsigned counter = 0;

	float k(float c) const { return 1.f - std::pow(1.f - c, rate); }

	void init(float sampleRate) {
		sr = sampleRate; invSr = 1.f / sr; rate = 48000.f / sr;
		lineL.Init(); lineR.Init();
		decimate = std::max(1, (int) std::lround(sr / 12000.f));
		shifter.Init(sr / decimate);
		shifter.SetFun(0.f);
		shifter.SetTransposition(12.f);
		darkFilter.Init(sr);
		darkFilter.SetFreq(450.f);
		darkFilter.SetRes(0.4f);
		delayL = delayR = 0.30f * sr;
		kAlch = k(0.0004f); kSlew = k(0.0003f);
		kShimDamp = k(0.40f); kShimLow = k(0.02f);
		kGateUp = k(0.00008f); kGateDown = k(0.00001f);
		kDamp = k(0.50f); kHp = k(0.06f); kInLpAq = k(0.35f); kPingSmooth = k(0.004f); pingDecay = std::pow(0.99975f, rate);
		kLoopDamp = k(0.07f); kInLpOb = k(0.12f); kHpOb = k(0.015f);
	}

	static float fastSin01(float phase) {
		const float x = 2.f * phase - 1.f;
		float y = 4.f * x * (1.f - std::fabs(x));
		y = 0.225f * (y * std::fabs(y) - y) + y;
		return -y;
	}
	static void advance(float& p, float inc) { p += inc; if (p >= 1.f) p -= 1.f; }
	static float clampDelay(float s, float maxS) { return s < 2.f ? 2.f : (s > maxS ? maxS : s); }
	// one sea wave: builds up slowly, breaks, then the foam fades for a long time
	static float waveShape(float p) {
		if (p < 0.38f) { float x = p / 0.38f; return x * x * (3.f - 2.f * x); }
		float y = 1.f - (p - 0.38f) / 0.62f;
		return y * y * y;
	}
	static float noise(unsigned& s) { s = s * 1664525u + 1013904223u; return (float) (int) s * 4.6566129e-10f; }

	// refraction, radiance, alchemy: 0..1. active: something is playing (the sea only rolls then).
	void process(float input, int mode, float refraction, float radiance, float alchemy, bool active, float& outL, float& outR) {
		alchemySmooth += kAlch * (std::min(1.f, std::max(0.f, alchemy)) - alchemySmooth);
		const float a = alchemySmooth;
		const float maxDelay = std::min((float) (kLineSize - 2), 0.62f * sr);
		const float width = 0.30f + 0.70f * radiance;   // never fully centred
		++counter;
		float L = input, R = input;

		if (mode == CRYSTAL_AMETISTA) {
			// the wobbles are very slow: refreshed every 8 samples
			if ((counter & 7u) == 0u) {
				advance(lfoA, (0.17f + a * 0.20f) * invSr * 8.f);
				advance(lfoB, (0.23f + a * 0.25f) * invSr * 8.f);
				modA = fastSin01(lfoA); modB = fastSin01(lfoB);
			}
			delayL += (0.29f * sr - delayL) * kSlew;
			delayR += (0.41f * sr - delayR) * kSlew;
			const float wobble = (0.0007f + a * 0.0015f) * sr;
			const float tapL = lineL.Read(clampDelay(delayL + modA * wobble, maxDelay));
			const float tapR = lineR.Read(clampDelay(delayR + modB * wobble, maxDelay));
			// refraction: the light bounces more inside the crystal (loop gain stays below 0.8)
			const float feedback = 0.20f + refraction * 0.42f + a * 0.16f;
			const float fbMono = (tapL + tapR) * 0.5f;
			shifterAccum += input * 0.6f + fbMono * feedback;
			if (++shifterPhase >= decimate) {
				shifterPhase = 0;
				shifterPrev = shifterCur;
				shifterCur = shifter.Process(shifterAccum / (float) decimate);
				shifterAccum = 0.f;
			}
			const float shifted = shifterPrev + (shifterCur - shifterPrev) * ((float) shifterPhase / (float) decimate);
			shimmerDamp += kShimDamp * (shifted - shimmerDamp);
			shimmerLow += kShimLow * (shimmerDamp - shimmerLow);   // no rumble piling up in the loop
			const float clean = shimmerDamp - shimmerLow;
			lineL.Write(clean);
			lineR.Write(clean);
			const float halo = clean * (0.10f + refraction * 0.55f + a * 0.10f);
			const float tails = 0.45f + refraction * 0.25f + a * 0.08f;
			// the halo stays in the middle, the echoes land on one side and then the other
			L = input + halo * (1.f - 0.5f * width) + tapL * tails * (0.8f + 0.5f * width);
			R = input + halo * (1.f - 0.5f * width) + tapR * tails * (0.8f + 0.5f * width);
		}
		else if (mode == CRYSTAL_ACQUAMARINA) {
			advance(lfoA, (0.30f + a * 0.25f) * invSr);
			const float sway = fastSin01(lfoA);
			// sea waves (about 18 s and 25 s); the right side gets them a little later
			if ((counter & 15u) == 0u) {
				advance(waveA, 0.055f * invSr * 16.f);
				advance(waveB, 0.040f * invSr * 16.f);
				float aR = waveA + 0.30f; if (aR >= 1.f) aR -= 1.f;
				float bR = waveB + 0.55f; if (bR >= 1.f) bR -= 1.f;
				swellL = 0.60f * waveShape(waveA) + 0.50f * waveShape(waveB);
				swellR = 0.60f * waveShape(aR) + 0.50f * waveShape(bR);
			}
			if ((counter & 31u) == 0u) {
				const float fc = 90.f + 420.f * 0.5f * (swellL + swellR);   // brighter at the crest
				waveK = 1.f - std::exp(-6.2831853f * fc * invSr);
				waveGain = 0.75f / std::sqrt(waveK * rate + 0.01f);   // vcv: level as at 48 kHz
			}
			waveGate += (active ? kGateUp : kGateDown) * ((active ? 1.f : 0.f) - waveGate);
			waveLp1 += waveK * (noise(waveRng) - waveLp1);
			waveLp2 += waveK * (waveLp1 - waveLp2);
			const float seaLevel = (0.09f + a * 0.08f) * waveGate;
			const float seaL = waveLp2 * waveGain * seaLevel * swellL;
			const float seaR = waveLp2 * waveGain * seaLevel * swellR;

			// ping-pong: refraction makes the bounces faster (0.22 s -> 0.15 s)
			const float pingTime = 0.22f - 0.07f * refraction;
			delayL += (pingTime * sr - delayL) * kSlew;
			delayR += (pingTime * sr - delayR) * kSlew;
			const float swaySamples = sway * (0.005f + a * 0.008f) * sr;
			const float tapL = lineL.Read(clampDelay(delayL + swaySamples, maxDelay));
			const float tapR = lineR.Read(clampDelay(delayR - swaySamples, maxDelay));
			const float feedback = 0.54f + refraction * 0.20f + a * 0.06f;
			// every bounce loses highs and lows, like sound through water
			dampL += kDamp * (tapL - dampL); dampR += kDamp * (tapR - dampR);
			hpL += kHp * (dampL - hpL); hpR += kHp * (dampR - hpR);
			inLp += kInLpAq * (input - inLp);
			// the sound is cut into short pings (one every two bounces) before the echoes
			pingCount += 1.f;
			if (pingCount >= 2.f * delayL) { pingCount = 0.f; pingEnv = 1.f; }
			pingEnv *= pingDecay;
			pingSmooth += kPingSmooth * (pingEnv - pingSmooth);
			pingLp += k(0.15f + 0.22f * pingEnv * pingEnv) * (inLp * pingSmooth * 1.7f - pingLp);
			const float inL = pingLp + (dampR - hpR) * feedback;
			const float inR = (dampL - hpL) * feedback;
			lineL.Write(inL / (1.f + 0.35f * std::fabs(inL)));
			lineR.Write(inR / (1.f + 0.35f * std::fabs(inR)));
			const float cross = 0.04f * (1.f - width);
			L = input * 0.80f + tapL * 0.85f + tapR * cross + seaL;
			R = input * 0.80f + tapR * 0.85f + tapL * cross + seaR;
		}
		else {   // OSSIDIANA
			advance(lfoA, (0.07f + a * 0.10f) * invSr);
			advance(lfoB, 0.11f * invSr);
			const float sweep = 0.5f + 0.5f * fastSin01(lfoA);
			const float mB = fastSin01(lfoB);
			delayL += (0.37f * sr - delayL) * kSlew;
			delayR += (0.53f * sr - delayR) * kSlew;
			const float wobble = 0.002f * sr;
			const float tapL = lineL.Read(clampDelay(delayL + mB * wobble, maxDelay));
			const float tapR = lineR.Read(clampDelay(delayR - mB * wobble, maxDelay));
			const float fbMono = (tapL + tapR) * 0.5f;
			const float feedback = 0.42f + refraction * 0.14f + radiance * 0.12f + a * 0.10f;
			loopDamp += kLoopDamp * (fbMono - loopDamp);
			inLp += kInLpOb * (input - inLp);
			hpL += kHpOb * (loopDamp - hpL);
			const float x = inLp + (loopDamp - hpL) * feedback;
			lineL.Write(x);
			lineR.Write(x);
			if ((counter & 31u) == 0u) {
				darkFilter.SetFreq(300.f + sweep * (420.f + refraction * 700.f + a * 500.f));
				darkFilter.SetRes(0.35f + refraction * 0.30f + radiance * 0.15f + a * 0.10f);
			}
			darkFilter.Process(input + fbMono * (0.40f + radiance * 0.15f));
			const float dark = darkFilter.Low();
			const float body = 0.35f + refraction * 0.45f;
			const float echo = 0.22f + 0.22f * width + refraction * 0.22f;
			L = input * 0.60f + dark * body + tapL * echo;
			R = input * 0.60f + dark * body + tapR * echo;
		}
		// gentle soft limiter
		outL = L / (1.f + 0.60f * std::fabs(L));
		outR = R / (1.f + 0.60f * std::fabs(R));
	}
};

} // namespace aw
