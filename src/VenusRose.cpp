// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
// Venus Rose · Ametista Waves
// Orbital modulator: Earth and Venus on circular, coplanar orbits.
//   Earth: 1 AU, 365.256 days      Venus: 0.7233 AU, 224.701 days
//   one cycle of the RATE knob = 8 Earth years (5 meetings, the pentagram)
#include "plugin.hpp"
#include <atomic>
#include <cmath>

static const float kVenusR = 0.7233f;
static const double kVenusPerEarth = 365.256 / 224.701;   // Venus orbits per Earth year
static const float kMaxGeo = 1.f + kVenusR;                // farthest Earth–Venus distance
static const float kMinGeo = 1.f - kVenusR;                // closest (inferior conjunction)
// star chord roots A3 · B3 · C#4 · E4 · F#4 in 1 V/oct (0 V = C4)
static const float kStarVolts[5] = {-3.f / 12.f, -1.f / 12.f, 1.f / 12.f, 4.f / 12.f, 6.f / 12.f};
static const char* const kModeNames[5] = {"STAR", "DISTANCE", "ZODIAC", "LINES", "13 : 8"};
// Cousto planetary frequencies
static const float kEarthHz = 136.10f;
static const float kVenusHz = 221.23f;

struct VenusRose : Module {
	enum ParamId { RATE_PARAM, VIEW_PARAM, SPREAD_PARAM, DEPTH_PARAM, MODE_PARAM, MODE_BUTTON_PARAM, PARAMS_LEN };
	enum InputId { RATE_INPUT, RESET_INPUT, VOCT_INPUT, INPUTS_LEN };
	enum OutputId {
		X_OUTPUT, Y_OUTPUT, NEAR_OUTPUT,
		NOTE_OUTPUT, GATE_OUTPUT,
		MEET_OUTPUT, EVE_OUTPUT, RETRO_OUTPUT, DRONE_L_OUTPUT, DRONE_R_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { LIGHTS_LEN };

	// sky
	double years = 0.0;          // Earth years since the start (never wrapped: the star slowly turns)
	double prevSynodic = 0.0;    // years × (Venus − Earth) orbits, a new integer = a meeting
	int meetCount = 0;
	dsp::SchmittTrigger resetTrigger;
	dsp::PulseGenerator meetPulse;
	float retroAmount = 0.f;

	// melody
	int lastMode = -1;
	long lastStep = 0, lastStepE = 0, lastStepV = 0, lastLine = 0;
	float sinceNote = 1.f;
	long noteCount = 0;
	dsp::PulseGenerator gatePulse;
	float gateGap = 0.f;   // 2 ms low before every note, so close notes still retrigger the envelope
	int lastIdx = -1;
	long linePos = 0;
	float noteV = -3.f / 12.f;
	dsp::BooleanTrigger modeButton;

	// drones
	// rich drone: per planet three detuned band-limited saws + a sine, through a breathing low-pass
	float sawPhase[2][3] = {};
	float sinePhase[2] = {};
	dsp::TBiquadFilter<float> droneFilter[2];
	int filterCounter = 0;
	float breathPhase = 0.f;
	float venusBendCents = 0.f;   // −50 cents while Venus is retrograde (as in the web page)
	float nearSmooth = 0.f;

	// shared with the display (written on the audio thread, read on the UI thread)
	static const int TRAIL = 720;
	// raw positions in AU (Sun at the centre): both views are drawn from the same trail
	float trailEX[TRAIL] = {}, trailEY[TRAIL] = {};
	float trailVX[TRAIL] = {}, trailVY[TRAIL] = {};
	std::atomic<int> trailHead{0};
	std::atomic<int> trailCount{0};
	double trailAcc = 0.0;
	float curEX = 0.f, curEY = -1.f, curVX = 0.f, curVY = -kVenusR;
	float scanPhase = 0.f;
	// the star: Earth and Venus at the last 5 meetings (ring, chronological)
	float meetEX[5] = {}, meetEY[5] = {}, meetVX[5] = {}, meetVY[5] = {};   // SUN view: X/Y sweep along the Earth–Venus line
	float meetGlow = 0.f;
	bool retro = false;

	VenusRose() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// value = log2 of the cycle frequency; one cycle = 8 years
		// value = log2 of the 8-year cycles per second; shown as days per second like the web page
		// default 40 days/s = the web page (one 8-year cycle ≈ 73 s); max ≈ 47 000 days/s (16 cycles/s, still a modulation)
		configParam(RATE_PARAM, -10.f, 4.f, std::log2(40.f / 2922.f), "Speed", " days/s", 2.f, 2922.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread (NEAR: sharp peak at the meetings ↔ broad swell)", "%", 0.f, 100.f);
		configParam(DEPTH_PARAM, 0.f, 1.f, 0.5f, "Depth of the MOTION outputs (X, Y, NEAR)", "%", 0.f, 100.f);
		configButton(MODE_BUTTON_PARAM, "Next melody mode");
		configSwitch(MODE_PARAM, 0.f, 4.f, 0.f, "Melody mode", {"Star: the five star notes, each answered an octave lower", "Distance: closer = higher", "Zodiac: Venus in the sky on the harmonic series", "Lines: every line plucks a tone of the star-point chord", "13 : 8: Earth and Venus beating"});
		configSwitch(VIEW_PARAM, 0.f, 1.f, 0.f, "View", {"Earth (Venus seen from Earth)", "Sun (Earth–Venus lines seen from the Sun)"});
		configInput(RATE_INPUT, "Speed CV (1 V/oct)");
		configInput(RESET_INPUT, "Reset");
		configInput(VOCT_INPUT, "V/oct (star melody and drones)");
		configOutput(X_OUTPUT, "X (±5 V; in SUN view it sweeps the Earth–Venus line)");
		configOutput(Y_OUTPUT, "Y (±5 V; in SUN view it sweeps the Earth–Venus line)");
		configOutput(NEAR_OUTPUT, "Nearness of Venus (0–10 V)");
		configOutput(NOTE_OUTPUT, "Melody note (1 V/oct)");
		configOutput(GATE_OUTPUT, "Melody gate (80 ms for every note)");
		configOutput(MEET_OUTPUT, "Meeting trigger (Venus passes between Earth and the Sun)");
		configOutput(EVE_OUTPUT, "Evening star gate (high while Venus is the evening star, low while she is the morning star; it rises when she passes behind the Sun)");
		configOutput(RETRO_OUTPUT, "Retrograde (0–10 V): how fast Venus walks backwards in the sky; a smooth swell around every meeting");
		configOutput(DRONE_L_OUTPUT, "Drone left (Earth 136.10 Hz + Venus 221.23 Hz; Earth a bit louder here)");
		configOutput(DRONE_R_OUTPUT, "Drone right (Venus a bit louder here; she opens and grows as she comes close)");
	}

	void restart() {
		lastMode = -1;
		years = 0.0;
		prevSynodic = 0.0;
		meetCount = 0;
		trailAcc = 0.0;
		trailHead = 0;
		trailCount = 0;
	}

	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		restart();
	}

	void process(const ProcessArgs& args) override {
		const double twoPi = 2.0 * M_PI;

		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 2.f))
			restart();

		// time
		float pitch = clamp(params[RATE_PARAM].getValue() + inputs[RATE_INPUT].getVoltage(), -10.f, 14.f);
		double cycleHz = std::exp2((double) pitch);
		double dYears = 8.0 * cycleHz * args.sampleTime;
		years += dYears;

		// positions (start: inferior conjunction, Earth at the bottom → the star points up)
		double fe = years - std::floor(years);
		double vOrbits = years * kVenusPerEarth;
		double fv = vOrbits - std::floor(vOrbits);
		double aE = twoPi * fe - M_PI / 2.0;
		double aV = twoPi * fv - M_PI / 2.0;
		float ex = (float) std::cos(aE), ey = (float) std::sin(aE);
		float vx = kVenusR * (float) std::cos(aV), vy = kVenusR * (float) std::sin(aV);
		float gx = vx - ex, gy = vy - ey;   // Venus seen from Earth

		int view = (int) params[VIEW_PARAM].getValue();
		float x, y;
		if (view == 0) {          // pentagram: Venus seen from Earth
			x = gx / kMaxGeo;
			y = gy / kMaxGeo;
		}
		else {                    // rose: the Earth–Venus line seen from the Sun, swept at 1 kHz
			scanPhase += 1000.f * args.sampleTime;
			scanPhase -= std::floor(scanPhase);
			float s = scanPhase < 0.5f ? 2.f * scanPhase : 2.f - 2.f * scanPhase;   // triangle 0..1..0
			x = -(ex + (vx - ex) * s);   // turned by 180°, like the display
			y = -(ey + (vy - ey) * s);
		}

		// nearness
		float dist = std::sqrt(gx * gx + gy * gy);
		float near01 = clamp((kMaxGeo - dist) / (kMaxGeo - kMinGeo), 0.f, 1.f);
		// SPREAD: exponent 4 (only close to the meeting) … 1 (linear) … 0.25 (wide swell)
		float spreadExp = std::exp2(2.f - 4.f * params[SPREAD_PARAM].getValue());
		float nearV = std::pow(near01, spreadExp) * 10.f;

		// retrograde: Venus moves clockwise as seen from Earth
		float k = (float) kVenusPerEarth;
		float dgx = -k * vy + ey;    // d/dt of (V − E), common factor 2π dropped
		float dgy = k * vx - ex;
		float cross = gx * dgy - gy * dgx;
		retro = cross < 0.f;
		// apparent angular speed seen from Earth; at a meeting it is −0.635 (fastest backwards)
		float omega = cross / std::max(1e-6f, gx * gx + gy * gy);
		retroAmount = clamp(-omega / 0.635f, 0.f, 1.f);

		// meetings (inferior conjunctions)
		double synodic = years * (kVenusPerEarth - 1.0);
		if (std::floor(synodic) != std::floor(prevSynodic)) {
			int m = meetCount % 5;
			meetEX[m] = ex; meetEY[m] = ey;
			meetVX[m] = vx; meetVY[m] = vy;
			meetCount++;
			double synodicSeconds = 1.0 / ((kVenusPerEarth - 1.0) * 8.0 * cycleHz);
			meetPulse.trigger((float) std::min(1e-2, 0.5 * synodicSeconds));
			meetGlow = 1.f;
		}
		bool meetHigh = meetPulse.process(args.sampleTime);
		// after a meeting Venus rises before the Sun (morning star); after the far side she sets after it (evening star)
		bool evening = (synodic - std::floor(synodic)) >= 0.5;
		prevSynodic = synodic;
		meetGlow = std::max(0.f, meetGlow - args.sampleTime * 2.5f);

		float voct = inputs[VOCT_INPUT].getVoltage();
		int point = meetCount % 5;                       // star point of the moment

		// ---- melody: NOTE, chosen by the sky — the same rules as the web page
		if (modeButton.process(params[MODE_BUTTON_PARAM].getValue() > 0.f))
			params[MODE_PARAM].setValue((float) (((int) params[MODE_PARAM].getValue() + 1) % 5));
		int mode = (int) params[MODE_PARAM].getValue();
		sinceNote += args.sampleTime;
		// web SCALE: Venus 221.23 Hz × 1 9/8 5/4 3/2 5/3, two octaves, plus ×4  (11 notes, just intonation)
		auto scaleV = [](int i) {
			static const float r[5] = {1.f, 9.f / 8.f, 5.f / 4.f, 3.f / 2.f, 5.f / 3.f};
			float f = (i >= 10) ? kVenusHz * 4.f : kVenusHz * r[i % 5] * (i < 5 ? 1.f : 2.f);
			return std::log2(f / 261.6256f);
		};
		long kStar = (long) std::floor(synodic * 10.0);              // 10 ticks per meeting cycle
		long kEarth = (long) std::floor(years * 8.0);                // 8 ticks per Earth orbit
		long kVenus = (long) std::floor(vOrbits * 8.0);              // 8 ticks per Venus orbit
		long kLine = (long) std::floor(years * 365.256 / 3.0);       // a line every 3 days
		if (mode != lastMode) {
			lastMode = mode;
			lastStep = kStar; lastStepE = kEarth; lastStepV = kVenus; lastLine = kLine;
			lastIdx = -1;
		}
		float prevNote = noteV;
		long prevCount = noteCount;
		switch (mode) {
			case 0: {   // Star: the five star notes in the order the pentagram is drawn, each answered an octave lower
				if (kStar != lastStep) {
					lastStep = kStar;
					long step = kStar / 2;
					int n = (int) ((step * 3) % 5);
					noteV = (kStar % 2 == 1) ? scaleV(n) : scaleV(5 + n); noteCount++;
				}
			} break;
			case 1: {   // Distance: closer = higher (11 notes), at most one note every 70 ms
				int idx = (int) std::round(near01 * 10.f);
				if (idx != lastIdx && sinceNote > 0.07f) {
					lastIdx = idx;
					noteV = scaleV(idx); noteCount++;
					sinceNote = 0.f;
				}
			} break;
			case 2: {   // Zodiac: where Venus is in the sky seen from Earth, on harmonics 8…16, 18, 20 of Earth/4
				static const int harm[11] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20};
				float lon = std::atan2(gy, gx) / (2.f * (float) M_PI);
				lon -= std::floor(lon);
				int idx = (int) std::floor(lon * 11.f) % 11;
				if (idx != lastIdx && sinceNote > 0.07f) {
					lastIdx = idx;
					noteV = std::log2(kEarthHz / 4.f * harm[idx] / 261.6256f); noteCount++;
					sinceNote = 0.f;
				}
			} break;
			case 3: {   // Lines: every line plucks a tone of the chord of the star point, zig-zag like fingerpicking
				if (kLine != lastLine && sinceNote > 0.085f) {
					lastLine = kLine;
					float dir = std::atan2(gy, gx) / (float) M_PI;
					dir -= std::floor(dir);
					int pos = (int) std::floor(dir * 6.f) % 6;
					linePos++;
					int idx = (linePos % 2) ? pos : (pos + 3) % 6;
					int tone = point + 2 * (idx % 3);                     // SCALE[j], SCALE[j+2], SCALE[j+4]
					noteV = scaleV(tone) + (idx >= 3 ? 1.f : 0.f);        // second octave noteCount++;
					sinceNote = 0.f;
				}
			} break;
			case 4: {   // 13 : 8: Earth ticks 8 times per orbit, Venus 8 times per her orbit
				if (kEarth != lastStepE) {
					lastStepE = kEarth;
					noteV = scaleV((int) ((kEarth * 3) % 5)); noteCount++;
				}
				if (kVenus != lastStepV) {
					lastStepV = kVenus;
					noteV = scaleV(5 + (int) ((kVenus * 2) % 5)); noteCount++;
				}
			} break;
		}
		(void) prevNote;
		if (noteCount != prevCount) {
			gatePulse.trigger(0.082f);
			gateGap = 0.002f;
		}
		bool gateHigh = gatePulse.process(args.sampleTime);
		if (gateGap > 0.f) {
			gateGap -= args.sampleTime;
			gateHigh = false;
		}
		float freqMul = std::exp2(clamp(voct, -5.f, 5.f));
		float drone[2];
		{
			// slow, smooth helpers (real time, so they breathe the same at every SPEED)
			venusBendCents += (((retro ? -50.f : 0.f)) - venusBendCents) * args.sampleTime / 1.2f;
			nearSmooth += (near01 - nearSmooth) * args.sampleTime / 0.3f;
			breathPhase += 0.06f * args.sampleTime;
			breathPhase -= std::floor(breathPhase);
			float breath = std::sin(2.f * (float) M_PI * breathPhase);

			const float hz[2] = {kEarthHz * freqMul, kVenusHz * freqMul * std::exp2(venusBendCents / 1200.f)};
			const float detune[3] = {0.99596f, 1.f, 1.00405f};   // −7, 0, +7 cents: a slow chorus
			for (int p = 0; p < 2; p++) {
				float saw = 0.f;
				for (int v = 0; v < 3; v++) {
					float dt = hz[p] * detune[v] * args.sampleTime;
					float& ph = sawPhase[p][v];
					ph += dt;
					ph -= std::floor(ph);
					// PolyBLEP saw (no aliasing)
					float t = ph, blep = 0.f;
					if (t < dt) { t /= dt; blep = t + t - t * t - 1.f; }
					else if (t > 1.f - dt) { t = (t - 1.f) / dt; blep = t * t + t + t + 1.f; }
					saw += (2.f * ph - 1.f) - blep;
				}
				saw /= 3.f;
				// Earth: a sub one octave below; Venus: a pure sine on her note
				float sineHz = (p == 0) ? hz[0] * 0.5f : hz[1];
				sinePhase[p] += sineHz * args.sampleTime;
				sinePhase[p] -= std::floor(sinePhase[p]);
				float sine = std::sin(2.f * (float) M_PI * sinePhase[p]);
				float x = 0.55f * saw + 0.6f * sine;

				if (filterCounter == 0) {
					// Earth: a warm filter that breathes; Venus: opens as she comes close, and blooms at every meeting
					float fc = (p == 0)
						? 420.f * (1.f + 0.35f * breath)
						: 500.f + 2600.f * nearSmooth * nearSmooth + 2500.f * meetGlow;
					fc = clamp(fc * std::sqrt(freqMul), 40.f, args.sampleRate * 0.45f);
					droneFilter[p].setParameters(dsp::TBiquadFilter<float>::LOWPASS, fc / args.sampleRate, 0.9f, 1.f);
				}
				drone[p] = droneFilter[p].process(x);
			}
			filterCounter = (filterCounter + 1) % 32;
			// Venus louder when close (as in the web page)
			drone[1] *= 0.5f + 0.6f * nearSmooth;
		}

		// outputs
		float depth = params[DEPTH_PARAM].getValue();
		outputs[X_OUTPUT].setVoltage(5.f * depth * x);
		outputs[Y_OUTPUT].setVoltage(5.f * depth * y);
		outputs[NEAR_OUTPUT].setVoltage(depth * nearV);
		outputs[NOTE_OUTPUT].setVoltage(noteV + voct);
		outputs[GATE_OUTPUT].setVoltage(gateHigh ? 10.f : 0.f);
		outputs[MEET_OUTPUT].setVoltage(meetHigh ? 10.f : 0.f);
		outputs[EVE_OUTPUT].setVoltage(evening ? 10.f : 0.f);
		outputs[RETRO_OUTPUT].setVoltage(10.f * retroAmount);
		// stereo in two channels: both planets in each side, Earth a bit left, Venus a bit right
		float left = 0.65f * drone[0] + 0.40f * drone[1];
		float right = 0.40f * drone[0] + 0.65f * drone[1];
		outputs[DRONE_L_OUTPUT].setVoltage(6.f * std::tanh(1.3f * left));
		outputs[DRONE_R_OUTPUT].setVoltage(6.f * std::tanh(1.3f * right));

		// trail for the display: 720 points per 8-year cycle
		curEX = ex; curEY = ey; curVX = vx; curVY = vy;
		trailAcc += dYears;
		if (trailAcc >= 8.0 / TRAIL) {
			trailAcc = std::fmod(trailAcc, 8.0 / TRAIL);
			int h = trailHead.load();
			trailEX[h] = ex; trailEY[h] = ey;
			trailVX[h] = vx; trailVY[h] = vy;
			trailHead = (h + 1) % TRAIL;
			if (trailCount.load() < TRAIL)
				trailCount = trailCount.load() + 1;
		}
	}
};


// ---------------------------------------------------------------- widgets

static const NVGcolor kMagenta = awMagenta;
static const NVGcolor kLilac = awLilac;
static const NVGcolor kViolet = awViolet;
static const NVGcolor kEarthBlue = awLavender;   // Earth and the SOUND group

// the little sky: the rose drawing itself
struct RoseDisplay : TransparentWidget {
	VenusRose* module = nullptr;

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		Vec c = box.size.div(2.f);
		float r = std::min(box.size.x, box.size.y) * 0.5f * 0.88f;

		bool sunView = module && module->params[VenusRose::VIEW_PARAM].getValue() > 0.5f;
		// SUN view turned by 180° so the star points up there too (as in the web page)
		float flip = sunView ? -1.f : 1.f;
		auto P = [&](float x, float y) { return Vec(c.x + flip * x * r, c.y - flip * y * r); };

		// trail (or a full cycle as preview in the module browser)
		static const int N = VenusRose::TRAIL;
		float pex[N], pey[N], pvx[N], pvy[N];
		int count = 0;
		if (module) {
			count = module->trailCount.load();
			int head = module->trailHead.load();
			int start = (head - count + N) % N;
			for (int i = 0; i < count; i++) {
				int idx = (start + i) % N;
				pex[i] = module->trailEX[idx]; pey[i] = module->trailEY[idx];
				pvx[i] = module->trailVX[idx]; pvy[i] = module->trailVY[idx];
			}
		}
		else {
			count = N;
			for (int i = 0; i < N; i++) {
				double t = 8.0 * i / N;
				double aE = 2.0 * M_PI * t - M_PI / 2.0;
				double aV = 2.0 * M_PI * t * kVenusPerEarth - M_PI / 2.0;
				pex[i] = (float) std::cos(aE); pey[i] = (float) std::sin(aE);
				pvx[i] = kVenusR * (float) std::cos(aV); pvy[i] = kVenusR * (float) std::sin(aV);
			}
		}

		if (!sunView) {
			// EARTH view: Venus seen from Earth, Earth at the centre
			nvgBeginPath(vg);
			for (int i = 0; i < count; i++) {
				Vec p = P((pvx[i] - pex[i]) / kMaxGeo, (pvy[i] - pey[i]) / kMaxGeo);
				if (i == 0) nvgMoveTo(vg, p.x, p.y);
				else nvgLineTo(vg, p.x, p.y);
			}
			nvgStrokeColor(vg, nvgTransRGBA(kMagenta, 190));
			nvgStrokeWidth(vg, 1.0f);
			nvgLineJoin(vg, NVG_ROUND);
			nvgStroke(vg);

			nvgBeginPath(vg);
			nvgCircle(vg, c.x, c.y, 3.2f);
			nvgStrokeColor(vg, kEarthBlue);
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
		}
		else {
			// SUN view: Sun at the centre, the two orbits, a line Earth–Venus every ~8 days
			nvgBeginPath(vg);
			nvgCircle(vg, c.x, c.y, r);
			nvgCircle(vg, c.x, c.y, r * kVenusR);
			nvgStrokeColor(vg, nvgTransRGBA(kViolet, 60));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);

			nvgBeginPath(vg);
			for (int i = 0; i < count; i += 2) {
				Vec e = P(pex[i], pey[i]);
				Vec v = P(pvx[i], pvy[i]);
				nvgMoveTo(vg, e.x, e.y);
				nvgLineTo(vg, v.x, v.y);
			}
			nvgStrokeColor(vg, nvgTransRGBA(kMagenta, 70));
			nvgStrokeWidth(vg, 0.5f);
			nvgStroke(vg);

			nvgBeginPath(vg);
			nvgCircle(vg, c.x, c.y, 3.2f);
			nvgStrokeColor(vg, kMagenta);
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
		}

		// the last 5 meetings: where Venus is at each inferior conjunction (no lines)
		if (module) {
			int total = module->meetCount;
			int n = std::min(total, 5);
			for (int j = 0; j < n; j++) {
				int m = (total - n + j) % 5;
				float ex = module->meetEX[m], ey = module->meetEY[m];
				float vx = module->meetVX[m], vy = module->meetVY[m];
				Vec q = sunView ? P(vx, vy) : P((vx - ex) / kMaxGeo, (vy - ey) / kMaxGeo);
				nvgBeginPath(vg);
				nvgCircle(vg, q.x, q.y, 3.6f);
				nvgFillColor(vg, nvgTransRGBA(kMagenta, 60));
				nvgFill(vg);
				nvgBeginPath(vg);
				nvgCircle(vg, q.x, q.y, 1.8f);
				nvgFillColor(vg, kMagenta);
				nvgFill(vg);
			}
		}

		if (!module)
			return;

		// Venus now (and Earth in the SUN view), with a glow at every meeting
		Vec v = sunView ? P(module->curVX, module->curVY)
		                : P((module->curVX - module->curEX) / kMaxGeo, (module->curVY - module->curEY) / kMaxGeo);
		if (sunView) {
			Vec e = P(module->curEX, module->curEY);
			nvgBeginPath(vg);
			nvgMoveTo(vg, e.x, e.y);
			nvgLineTo(vg, v.x, v.y);
			nvgStrokeColor(vg, nvgTransRGBA(kLilac, 160));
			nvgStrokeWidth(vg, 0.8f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, e.x, e.y, 2.4f);
			nvgFillColor(vg, kEarthBlue);
			nvgFill(vg);
		}
		float glow = module->meetGlow;
		if (glow > 0.f) {
			nvgBeginPath(vg);
			nvgCircle(vg, v.x, v.y, 3.f + 9.f * (1.f - glow));
			nvgStrokeColor(vg, nvgTransRGBAf(kMagenta, glow));
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
		}
		nvgBeginPath(vg);
		nvgCircle(vg, v.x, v.y, 2.4f);
		nvgFillColor(vg, kLilac);
		nvgFill(vg);

		// ℞ while Venus is retrograde
		if (module->retro) {
			std::shared_ptr<window::Font> font = awFont("Inter.ttf");
			if (font) {
				nvgFontFaceId(vg, font->handle);
				nvgFontSize(vg, 10.f);
				nvgFillColor(vg, nvgTransRGBA(kMagenta, 220));
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
				nvgText(vg, box.size.x - 5.f, 4.f, "Rx", NULL);
			}
		}
	}
};

// the little screen above the MODE button
struct ModeScreen : TransparentWidget {
	VenusRose* module = nullptr;
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		std::shared_ptr<window::Font> font = awFont("Inter.ttf");
		if (!font)
			return;
		int mode = module ? clamp((int) module->params[VenusRose::MODE_PARAM].getValue(), 0, 4) : 0;
		NVGcontext* vg = args.vg;
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 7.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgFillColor(vg, awPink);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgText(vg, box.size.x * 0.5f, box.size.y * 0.5f + 0.5f, kModeNames[mode], NULL);
	}
};

// all the words on the panel (Rack does not draw SVG text)
struct PanelLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> title = awFont("Cinzel.ttf");
		std::shared_ptr<window::Font> body = awFont("Inter.ttf");
		if (!title || !body)
			return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(kLilac, 200);

		NVGcolor motion = nvgTransRGBA(kLilac, 220);
		NVGcolor events = nvgTransRGBA(kMagenta, 230);
		NVGcolor melody = awPink;
		NVGcolor sound = nvgTransRGBA(kEarthBlue, 220);
		const float C = 30.48f;

		awText(vg, title, 13.f, kLilac, Vec(C, 7.2f), "VENUS ROSE");

		// controls
		awText(vg, body, 6.4f, label, Vec(8.5f, 57.4f), "SPEED");
		awText(vg, body, 6.0f, label, Vec(50.f, 56.8f), "SUN");
		awText(vg, body, 6.0f, label, Vec(50.f, 68.2f), "EARTH");
		awText(vg, body, 6.0f, label, Vec(8.5f, 72.8f), "CV");
		awText(vg, body, 6.0f, label, Vec(18.8f, 72.8f), "RESET");
		awText(vg, body, 6.0f, label, Vec(29.1f, 72.8f), "V/OCT");
		awText(vg, body, 5.8f, sound, Vec(46.6f, 72.8f), "DRONE");
		awText(vg, body, 5.4f, sound, Vec(36.6f, 78.0f), "L");
		awText(vg, body, 5.4f, sound, Vec(56.7f, 78.0f), "R");

		// groups: title on the border
		awGroupBox(vg, body, 2.2f, 85.f, 56.56f, 17.f, "MOTION", kViolet);
		awGroupBox(vg, body, 2.2f, 104.5f, 30.8f, 17.f, "EVENTS", kMagenta);
		awGroupBox(vg, body, 33.6f, 104.5f, 25.16f, 17.f, "MELODY", awPink);

		awText(vg, body, 5.8f, motion, Vec(8.f, 89.6f), "X");
		awText(vg, body, 5.8f, motion, Vec(18.f, 89.6f), "Y");
		awText(vg, body, 5.8f, motion, Vec(28.f, 89.6f), "NEAR");
		awText(vg, body, 5.8f, motion, Vec(39.6f, 89.6f), "DEPTH");
		awText(vg, body, 5.8f, motion, Vec(51.3f, 89.6f), "SPREAD");
		awText(vg, body, 5.8f, events, Vec(7.9f, 109.1f), "MEET");
		awText(vg, body, 5.8f, events, Vec(17.6f, 109.1f), "EVE");
		awText(vg, body, 5.8f, events, Vec(27.3f, 109.1f), "RETRO");
		awText(vg, body, 5.8f, melody, Vec(40.2f, 109.1f), "NOTE");
		awText(vg, body, 5.8f, melody, Vec(52.2f, 109.1f), "GATE");

		awText(vg, title, 6.6f, nvgTransRGBA(kViolet, 200), Vec(C + 2.f, 125.4f), "AMETISTA WAVES");
		awCrystalLogo(vg, title, 6.6f, "AMETISTA WAVES", Vec(C + 2.f, 125.4f));
	}
};

struct VenusRoseWidget : ModuleWidget {
	VenusRoseWidget(VenusRose* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/VenusRose.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		RoseDisplay* display = createWidget<RoseDisplay>(mm2px(Vec(9.98f, 13.f)));
		display->box.size = mm2px(Vec(41.f, 41.f));
		display->module = module;
		addChild(display);

		ModeScreen* modeScreen = createWidget<ModeScreen>(mm2px(Vec(19.48f, 56.2f)));
		modeScreen->box.size = mm2px(Vec(22.f, 4.8f));
		modeScreen->module = module;
		addChild(modeScreen);

		PanelLabels* labels = createWidget<PanelLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		// controls
		addParam(createParamCentered<AwKnob>(mm2px(Vec(8.5f, 63.6f)), module, VenusRose::RATE_PARAM));
		addParam(createParamCentered<AwButton>(mm2px(Vec(30.48f, 65.4f)), module, VenusRose::MODE_BUTTON_PARAM));
		addParam(createParamCentered<AwSwitch>(mm2px(Vec(50.f, 62.5f)), module, VenusRose::VIEW_PARAM));

		addInput(createInputCentered<AwPortIn>(mm2px(Vec(8.5f, 78.0f)), module, VenusRose::RATE_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(18.8f, 78.0f)), module, VenusRose::RESET_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(29.1f, 78.0f)), module, VenusRose::VOCT_INPUT));
		// DRONE L / R on a light pad (outputs)
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(41.6f, 78.0f)), module, VenusRose::DRONE_L_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(51.6f, 78.0f)), module, VenusRose::DRONE_R_OUTPUT));

		// MOTION
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(8.f, 95.8f)), module, VenusRose::X_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(18.f, 95.8f)), module, VenusRose::Y_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(28.f, 95.8f)), module, VenusRose::NEAR_OUTPUT));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(39.6f, 95.8f)), module, VenusRose::DEPTH_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(51.3f, 95.8f)), module, VenusRose::SPREAD_PARAM));
		// EVENTS
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(7.9f, 115.3f)), module, VenusRose::MEET_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(17.6f, 115.3f)), module, VenusRose::EVE_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(27.3f, 115.3f)), module, VenusRose::RETRO_OUTPUT));
		// MELODY
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(40.2f, 115.3f)), module, VenusRose::NOTE_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(52.2f, 115.3f)), module, VenusRose::GATE_OUTPUT));
	}
};

Model* modelVenusRose = createModel<VenusRose, VenusRoseWidget>("VenusRose");
