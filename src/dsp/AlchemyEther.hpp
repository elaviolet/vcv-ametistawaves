#pragma once
// Alchemy: warm drive, classic morphing state-variable filter, then the
// ethereal colour stage (modulated comb, slowly sweeping low-pass, air shelf,
// two-tap stereo echo). Portable: no Rack dependency. Signals are normalised
// (about +-1); the module scales from/to volts.
#include <cmath>
#include <vector>
#include <algorithm>

namespace aw {

struct AlchemyParams {
	float cutoffHz = 20000.f; // final cutoff, CV already applied
	float res = 0.f;          // 0..1
	float morph = 0.f;        // 0 LP, 0.5 BP, 1 HP
	float ignis = 0.f;        // drive
	float luna = 0.f;         // comb
	float sol = 0.f;          // sweeping low-pass
	float aether = 0.f;       // air
	float ouroboros = 0.f;    // echo
	float elixir = 0.f;       // macro
};

// sine of a phase in [0,1)
inline float awSin01(float ph) { return std::sin(6.2831853f * ph); }

// one-pole coefficient defined at 48 kHz, converted to any sample rate
inline float awCoef48(float c, float sr) { return 1.f - std::pow(1.f - c, 48000.f / sr); }

struct FracDelay {
	std::vector<float> buf;
	int w = 0;
	void init(int size) { buf.assign(size, 0.f); w = 0; }
	void write(float x) { buf[w] = x; if (++w >= (int)buf.size()) w = 0; }
	// d in samples, >= 1 (linear interpolation)
	float read(float d) const {
		int n = (int)buf.size();
		d = std::min(std::max(d, 1.f), (float)(n - 2));
		float rp = (float)w - d;
		while (rp < 0.f) rp += (float)n;
		int i0 = (int)rp; float fr = rp - (float)i0;
		int i1 = i0 + 1; if (i1 >= n) i1 = 0;
		return buf[i0] + (buf[i1] - buf[i0]) * fr;
	}
};

// Zero-delay-feedback state-variable filter (trapezoidal integration).
struct ZdfSvf {
	float ic1 = 0.f, ic2 = 0.f;
	float g = 0.1f, k = 1.4f, a1 = 0.f, a2 = 0.f, a3 = 0.f;
	void reset() { ic1 = ic2 = 0.f; }
	void set(float fc, float sr, float kk) {
		fc = std::min(std::max(fc, 10.f), 0.45f * sr);
		g = std::tan(3.14159265f * fc / sr);
		k = kk;
		a1 = 1.f / (1.f + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}
	void process(float v0, float& lp, float& bp, float& hp) {
		float v3 = v0 - ic2;
		float v1 = a1 * ic1 + a2 * v3;
		float v2 = ic2 + a2 * ic1 + a3 * v3;
		ic1 = 2.f * v1 - ic1;
		ic2 = 2.f * v2 - ic2;
		lp = v2; bp = v1; hp = v0 - k * v1 - v2;
	}
};

class AlchemyEther {
public:
	void init(float sr) {
		sr_ = sr;
		invSr_ = 1.f / sr;
		for (int c = 0; c < 2; c++) {
			comb_[c].init((int)(sr / kCombHz * (1.f + kCombDepthMax)) + 8);
			combDamp_[c] = combLow_[c] = 0.f;
			filt_[c].reset();
			sol_[c].reset();
			air_[c] = airBand_[c] = 0.f;
			dc_[c] = 0.f;
		}
		for (int c = 0; c < 2; c++) {
			echo_[c].init((int)(sr * (kEchoR + kEchoModMax)) + 8);
			echoDamp_[c] = echoLow_[c] = 0.f;
		}
		combPh_ = 0.f; solPh_ = 0.25f; echoPh_ = 0.6f;
		kCombDamp_ = awCoef48(0.45f, sr);
		kCombLow_ = awCoef48(0.03f, sr);
		kAir_ = awCoef48(0.30f, sr);
		kAirBand_ = awCoef48(0.55f, sr);
		kEchoDamp_ = awCoef48(0.30f, sr);
		kEchoLow_ = awCoef48(0.02f, sr);
		kDc_ = awCoef48(0.0015f, sr);
		counter_ = 0;
	}

	// Recompute block-rate values. Call every few samples.
	void setParams(const AlchemyParams& p) {
		const float e = clamp01(p.elixir);
		// the elixir transmutes everything at once: every colour rises, the movements speed
		// up, a little warmth is added and the serpent's tail grows longer
		const float luna = clamp01(p.luna + 0.8f * e);
		const float sol = clamp01(p.sol + 0.8f * e);
		const float aeth = clamp01(p.aether + 0.6f * e);
		const float ouro = clamp01(p.ouroboros + 0.6f * e);
		elixir_ = e;

		drive_ = clamp01(p.ignis + 0.25f * e);
		driveK_ = 1.f + 6.f * drive_ * drive_;
		driveNorm_ = 1.f / std::tanh(driveK_);

		const float res = clamp01(p.res);
		svfK_ = 2.f - 1.96f * std::sqrt(res);
		cutoff_ = p.cutoffHz;
		morph_ = clamp01(p.morph);
		for (int c = 0; c < 2; c++) filt_[c].set(cutoff_, sr_, svfK_);

		// the further a colour is turned, the wider its movement; the elixir also speeds them up
		rate_ = 1.f + 3.f * e;
		combDepth_ = 0.4f + 0.3f * luna;
		solOct_ = 0.55f + 1.45f * sol;
		echoModS_ = 0.006f + 0.014f * ouro;
		combMix_ = 0.6f * luna;
		combFb_ = std::min(0.35f + 0.25f * luna + 0.15f * e, 0.75f);
		solMix_ = 0.75f * sol;
		solK_ = 2.f - 0.9f * sol;          // gentle peak, never sharp
		airGain_ = 0.5f * aeth * aeth;
		echoSend_ = 0.75f * ouro;
		echoFb_ = 0.45f + 0.35f * ouro + 0.1f * e;   // up to 0.9: the loop is limited inside
	}

	void process(float inL, float inR, float& outL, float& outR) {
		// slow LFOs, refreshed every 8 samples and glided
		if ((counter_ & 7u) == 0u) {
			const float dt = 8.f * invSr_ * rate_;
			combPh_ += kCombLfo * dt; if (combPh_ >= 1.f) combPh_ -= 1.f;
			solPh_ += kSolLfo * dt; if (solPh_ >= 1.f) solPh_ -= 1.f;
			echoPh_ += kEchoLfo * dt; if (echoPh_ >= 1.f) echoPh_ -= 1.f;
			for (int c = 0; c < 2; c++) {
				const float off = c ? 0.25f : 0.f;   // right side a quarter cycle later
				float ph = combPh_ + off; if (ph >= 1.f) ph -= 1.f;
				combLfoStep_[c] = (awSin01(ph) - combLfo_[c]) * 0.125f;
				ph = solPh_ + off; if (ph >= 1.f) ph -= 1.f;
				const float fc = kSolHz * std::exp2(solOct_ * awSin01(ph));
				sol_[c].set(fc, sr_, solK_);
				solFc_[c] = fc;
			}
			echoModStep_ = (awSin01(echoPh_) * echoModS_ * sr_ - echoMod_) * 0.125f;
		}
		counter_++;

		float x[2] = {inL, inR};
		float y[2];
		for (int c = 0; c < 2; c++) {
			float s = x[c];
			// IGNIS: tanh drive, crossfaded from clean
			if (drive_ > 0.f) {
				float h = std::tanh(driveK_ * (s + 0.08f * drive_)) * driveNorm_;
				dc_[c] += kDc_ * (h - dc_[c]);   // removes the offset that adds even harmonics
				h -= dc_[c];
				s += drive_ * (h - s);
			}
			// classic filter with continuous LP -> BP -> HP morph
			float lp, bp, hp;
			filt_[c].process(s, lp, bp, hp);
			bp *= std::sqrt(svfK_);
			if (morph_ < 0.5f) s = lp + (bp - lp) * (morph_ * 2.f);
			else s = bp + (hp - bp) * ((morph_ - 0.5f) * 2.f);

			// LUNA: comb with slowly moving fractional delay
			combLfo_[c] += combLfoStep_[c];
			const float d = comb_[c].read(sr_ / kCombHz * (1.f - combDepth_ * combLfo_[c]));
			combDamp_[c] += kCombDamp_ * (d - combDamp_[c]);
			combLow_[c] += kCombLow_ * (combDamp_[c] - combLow_[c]);
			comb_[c].write(s * 0.5f + (combDamp_[c] - combLow_[c]) * combFb_);
			s += (2.4f * d - s) * combMix_;   // comb output is about -5 dB: made up

			// SOL: slowly sweeping low-pass, soft resonance
			if (solMix_ > 0.f) {
				float l2, b2, h2;
				sol_[c].process(s, l2, b2, h2);
				s += (l2 - s) * solMix_;
			}

			// AETHER: high shelf from a band that stops near 6 kHz (no resonance)
			air_[c] += kAir_ * (s - air_[c]);
			airBand_[c] += kAirBand_ * ((s - air_[c]) - airBand_[c]);
			s += airBand_[c] * airGain_;
			y[c] = s;
		}

		// OUROBOROS: the serpent. Each side echoes what came from that side (positions are
		// kept), then every repeat crosses to the other side, so the echoes circle around;
		// each turn is darker and wavers like tape, and the loop eats its own tail softly
		echoMod_ += echoModStep_;
		const float tL = echo_[0].read(kEchoL * sr_ + echoMod_);
		const float tR = echo_[1].read(kEchoR * sr_ - echoMod_);
		const float t[2] = {tL, tR};
		for (int c = 0; c < 2; c++) {
			echoDamp_[c] += kEchoDamp_ * (t[c] - echoDamp_[c]);
			echoLow_[c] += kEchoLow_ * (echoDamp_[c] - echoLow_[c]);
		}
		const float in = echoSend_ > 0.f ? 1.f : 0.f;
		for (int c = 0; c < 2; c++) {
			float fb = (echoDamp_[1 - c] - echoLow_[1 - c]) * echoFb_;   // from the other side: the circle
			echo_[c].write(y[c] * in + std::tanh(fb * 1.2f) / 1.2f);
		}
		lastEcho_ = 0.5f * (std::fabs(tL) + std::fabs(tR));
		outL = y[0] + tL * echoSend_;
		outR = y[1] + tR * echoSend_;
	}

	// state for the display
	float combLfo(int c) const { return combLfo_[c]; }
	float solCutoff(int c) const { return solFc_[c]; }
	float echoLevel() const { return lastEcho_; }
	float echoPhase() const { return echoPh_; }
	float cutoff() const { return cutoff_; }
	float svfK() const { return svfK_; }
	float morph() const { return morph_; }
	float drive() const { return drive_; }
	float combMix() const { return combMix_; }
	float solMix() const { return solMix_; }
	float solK() const { return solK_; }
	float airGain() const { return airGain_; }
	float echoSend() const { return echoSend_; }
	float elixir() const { return elixir_; }
	static float combHz() { return kCombHz; }
	float combDepth() const { return combDepth_; }

private:
	static float clamp01(float v) { return std::min(std::max(v, 0.f), 1.f); }

	static constexpr float kCombHz = 600.f, kCombDepthMax = 0.7f, kCombLfo = 0.14f;
	static constexpr float kSolHz = 2400.f, kSolLfo = 0.057f;
	static constexpr float kEchoL = 0.31f, kEchoR = 0.47f, kEchoModMax = 0.02f, kEchoLfo = 0.11f;

	float sr_ = 48000.f, invSr_ = 1.f / 48000.f;
	FracDelay comb_[2], echo_[2];
	ZdfSvf filt_[2], sol_[2];
	float combDamp_[2] = {}, combLow_[2] = {}, combLfo_[2] = {}, combLfoStep_[2] = {};
	float air_[2] = {}, airBand_[2] = {}, dc_[2] = {}, solFc_[2] = {kSolHz, kSolHz};
	float echoDamp_[2] = {}, echoLow_[2] = {}, echoMod_ = 0.f, echoModStep_ = 0.f, lastEcho_ = 0.f;
	float combPh_ = 0.f, solPh_ = 0.25f, echoPh_ = 0.6f;
	float kCombDamp_ = 0.45f, kCombLow_ = 0.03f, kAir_ = 0.3f, kAirBand_ = 0.55f;
	float kEchoDamp_ = 0.3f, kEchoLow_ = 0.02f, kDc_ = 0.0015f;
	float drive_ = 0.f, driveK_ = 1.f, driveNorm_ = 1.f;
	float svfK_ = 2.f, cutoff_ = 20000.f, morph_ = 0.f;
	float combMix_ = 0.f, combFb_ = 0.35f, solMix_ = 0.f, solK_ = 2.f;
	float airGain_ = 0.f, echoSend_ = 0.f, echoFb_ = 0.3f;
	float elixir_ = 0.f, rate_ = 1.f, combDepth_ = 0.4f, solOct_ = 0.55f, echoModS_ = 0.006f;
	unsigned counter_ = 0;
};

} // namespace aw
