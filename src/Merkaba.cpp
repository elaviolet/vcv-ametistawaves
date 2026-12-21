// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Merkaba · a sacred geometry oscillator.
// A dot walks every line of a sacred figure in one unbroken path, once per period of the
// note (see dsp/SacredGeometry.hpp). What you hear is the figure's shadow: X goes to the
// left output, Y to the right, Z (depth) to its own output. The figure turns in space
// (SPIN, AXIS): the note stays the same, the colour and the space of the sound change.
// GENESIS: Vesica → Seed → Egg → Flower → Fruit → Metatron → Merkaba, each figure
// melting into the next (the sequence as Drunvalo Melchizedek popularised it).
// NUMBER: the figure turns on itself a whole number of times during each note.
// LIGHT: up to seven dots of light walk the same figure, spread along the path,
// slightly out of tune and each seen from a slightly different angle: a wide, shimmering choir.
// The sound is computed 4 times faster than the sample rate and filtered back down
// (the corners of the figures are very bright and would otherwise fold back as hiss).
// Not yet: polyphony.
#include "plugin.hpp"
#include "dsp/SacredGeometry.hpp"
#include <cmath>

using aw::sacred::Library;
using aw::sacred::Table;

static const float kA432 = std::log2(432.f / 440.f);
static const int kLfoRates = 6;
static const float kLfoSeconds[kLfoRates] = {2.f, 4.f, 8.f, 16.f, 32.f, 64.f};   // one turn of the SHAPE LFO   // reference A = 432 Hz (about -31.8 cents)
static const float kBaseHz = 261.6256f;  // C4 = 0 V
static const float kOutVolts = 5.f;      // the figure fits in ±5 V
static const float kMaxSpin = 0.5f;      // turns per second at SPIN fully right (or left: backward)
static const float kSpinDead = 0.04f;    // SPIN near the centre (±4 %) = still: easy to find with the mouse
static const float kFrontS = 0.3f;       // with SPIN still, the figure glides back to face you (about 1 s to arrive)
static const int kMaxSmooth = 180;       // SMOOTH fully up averages 2 × 180 + 1 points of 4096 (rounder corners)
static const float kFadeS = 0.05f;       // a new figure fades in over 50 ms, so changing shape never clicks
static const int kBlock = 16;            // controls and rotation are read every 16 samples
static const int kMaxNumber = 33;        // NUMBER goes up to the master number 33
static const int kOver = 4;              // oversampling: the dots are walked 4 times per output sample
static const int kLights = 7;            // LIGHT fully up = seven dots

// LIGHT: where each dot sits. Dot 0 is the one that was always there; the others come in one by one.
// Each one is turned a little around the upright axis (degrees), alternating sides so the choir opens
// to the left and to the right, and moved a little off the note by a few Hz instead of cents:
// then the dots beat against each other in time (once every 4, 2 and 4/3 seconds, all together again
// every 4 seconds), the same on every note. On low notes the shift is kept under kLightMaxCents.
static const float kLightBeatHz[kLights] = {0.f, 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f};
static const float kLightMaxCents = 14.f;
// a dot whose note goes above kHighFrom fades out, gone at kHighTo (dot 0 always stays)
static const float kHighFrom = 4000.f, kHighTo = 8000.f;
static const float kLightTurn[kLights] = {0.f, 9.f, -9.f, 17.f, -17.f, 26.f, -26.f};

// MASTER: the master numbers give the dots of light their own notes (dot 0 always stays on the note).
// Each master number is reduced as in numerology (11 → 1+1 = 2, 22 → 4, 33 → 6), and the result
// picks notes from the harmonic series, the purest notes there are:
//  11 → 2 · duality: the note and its octave.
//  22 → 4 · the builder: the pure major chord of harmonics 4 : 5 : 6, with octaves.
//  33 → 6 · the master: the first six harmonics together (plus the octave below), the choir inside every note.
// A dot comes in already on its note (no slide), and the small LIGHT beating stays on top.
static const int kMasterModes = 4;   // off, 11, 22, 33
static const char* const kMasterNames[kMasterModes] = {"off", "11", "22", "33"};
static const double kMasterRatio[kMasterModes][kLights] = {
	{1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0},
	{1.0, 2.0, 1.0, 2.0, 1.0, 2.0, 1.0},
	{1.0, 3.0 / 2.0, 2.0, 5.0 / 4.0, 3.0, 5.0 / 2.0, 4.0},
	{1.0, 2.0, 3.0, 1.0 / 2.0, 4.0, 5.0, 6.0},
};

// what the dots are walking: one figure, or a moment of the Genesis sequence
struct GeoShape {
	bool genesis = false;
	int fig = 11;     // Metatron's cube
	float g = 0.f;    // 0…6 along the Genesis sequence
	int num = 0;      // NUMBER: whole turns of the figure on itself during one note
};

// on the Genesis knob each figure holds still for a while, then melts into the next:
// halfway between two figures the path is a tangle, so that part is kept short
static float genesisBlend(float fr) {
	if (fr < 0.3f) return 0.f;
	if (fr > 0.7f) return 1.f;
	float x = (fr - 0.3f) / 0.4f;
	return x * x * (3.f - 2.f * x);
}

// one point of the shape at phase 0…1; w = SMOOTH window (fractional only while the knob moves)
static void shapePoint(const GeoShape& s, double phase, float w, float out[3]) {
	const Library& lib = Library::get();
	auto smoothed = [&](const Table& T, float o[3]) {
		int w0 = (int) w;
		float fr = w - w0;
		aw::sacred::point(T, phase, w0, o);
		if (fr > 0.001f) {
			float b[3];
			aw::sacred::point(T, phase, w0 + 1, b);
			for (int d = 0; d < 3; d++) o[d] += (b[d] - o[d]) * fr;
		}
	};
	if (!s.genesis) smoothed(lib.tables[s.fig], out);
	else {
		int i = std::min(5, (int) s.g);
		float f = genesisBlend(s.g - i);
		smoothed(lib.tables[lib.genesis[i]], out);
		if (f > 0.f) {
			float b[3];
			smoothed(lib.tables[lib.genesis[i + 1]], b);
			for (int d = 0; d < 3; d++) out[d] += (b[d] - out[d]) * f;
		}
	}
	// NUMBER: while the dot walks the figure once, the figure turns num times on itself (in its own plane).
	// A whole number of turns brings it back where it started, so the note stays in tune;
	// every harmonic moves num rungs up the ladder (harmonic m becomes m + num).
	if (s.num != 0) {
		double a = 2.0 * M_PI * s.num * phase;
		float c = (float) std::cos(a), sn = (float) std::sin(a), x = out[0], y = out[1];
		out[0] = x * c - y * sn;
		out[1] = x * sn + y * c;
	}
}

// with several dots the peaks can reach more than twice one dot's: above 1.2 a soft knee bends them
// so the outputs stay under ±10 V; one dot alone (peaks at 1) is never touched
static float softKnee(float x) {
	float a = std::fabs(x);
	if (a <= 1.2f) return x;
	float y = 1.2f + 0.8f * std::tanh((a - 1.2f) / 0.8f);
	return x < 0.f ? -y : y;
}

// quaternion turned into a rotation matrix (row-major)
static void quatToMat(const float q[4], float m[9]) {
	float w = q[0], x = q[1], y = q[2], z = q[3];
	m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - w * z); m[2] = 2 * (x * z + w * y);
	m[3] = 2 * (x * y + w * z); m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z - w * x);
	m[6] = 2 * (x * z - w * y); m[7] = 2 * (y * z + w * x); m[8] = 1 - 2 * (x * x + y * y);
}

// how much each dot of light is on (0…1): the dots come in one after the other as LIGHT goes up
static float lightWeight(int k, float light) {
	if (k == 0) return 1.f;
	return clamp(light * (kLights - 1) - (k - 1), 0.f, 1.f);
}

// the FIGURE button shows the figure's name
struct FigureQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		const Library& lib = Library::get();
		int i = clamp((int) std::round(getValue()), 0, (int) lib.tables.size() - 1);
		return lib.tables[i].name;
	}
};

// NUMBER shows the master numbers by name
struct NumberQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		int n = (int) std::round(getValue());
		if (n == 0) return "0 (off)";
		if (n == 11 || n == 22 || n == 33) return std::to_string(n) + " (master number)";
		return std::to_string(n);
	}
};

// LIGHT shows how many dots are shining
struct LightQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		float v = getValue();
		int n = 1;
		for (int k = 1; k < kLights; k++) if (lightWeight(k, v) > 0.f) n++;
		return n == 1 ? "1 dot" : string::f("%d dots", n);
	}
};

// SHAPE LFO: how far from the centre the slow point is, as the figure looks from the front (a sphere of
// rings seen from the front is a disc, so its points move in and out too). Each figure's own range is
// stretched to 0–10 V, so every figure gives a full LFO.
struct ShapeRange {
	std::vector<float> lo, hi;
	ShapeRange() {
		const Library& lib = Library::get();
		for (const Table& T : lib.tables) {
			float mn = 1e9f, mx = 0.f;
			for (int i = 0; i < 1024; i++) {
				float o[3];
				aw::sacred::point(T, i / 1024.0, 0, o);
				float r = std::sqrt(o[0] * o[0] + o[1] * o[1]);
				mn = std::min(mn, r); mx = std::max(mx, r);
			}
			lo.push_back(mn); hi.push_back(std::max(mx, mn + 1e-3f));
		}
	}
	static const ShapeRange& get() { static ShapeRange r; return r; }
	// the range of what is sounding now (two figures while Genesis melts one into the next)
	void of(const GeoShape& s, float& l, float& h) const {
		const Library& lib = Library::get();
		if (!s.genesis) { l = lo[s.fig]; h = hi[s.fig]; return; }
		int i = std::min(5, (int) s.g);
		int a = lib.genesis[i], b = lib.genesis[i + 1];
		float f = genesisBlend(s.g - i);
		l = lo[a] + (lo[b] - lo[a]) * f; h = hi[a] + (hi[b] - hi[a]) * f;
	}
};

struct Merkaba : Module {
	enum ParamId { FIGURE_PARAM, NEXT_PARAM, GENESIS_PARAM, TUNE_PARAM, SPIN_PARAM, AXIS_PARAM, SMOOTH_PARAM, NUMBER_PARAM, LIGHT_PARAM, MASTER_PARAM, MASTER_BUTTON_PARAM, STEP_PARAM, PARAMS_LEN };
	enum InputId { VOCT_INPUT, RESET_INPUT, FIGURE_INPUT, GENESIS_INPUT, SPIN_INPUT, AXIS_INPUT, NUMBER_INPUT, LIGHT_INPUT, INPUTS_LEN };
	enum OutputId { L_OUTPUT, R_OUTPUT, SHAPE_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	bool a432 = true;
	// SHAPE LFO: a slow point walks the figure that sounds; its distance from the centre is the output
	double lfoPh = 0.0;
	int lfoRate = 2;                 // index in kLfoSeconds
	float lfoTarget = 0.f, lfoOut = 0.f, lfoSmooth = 0.01f;

	// the last thing touched decides what plays: the FIGURE button (or its CV) plays the chosen figure,
	// turning GENESIS (or moving its CV) plays the Genesis sequence
	bool genesisMode = false;
	bool lastStep = true;         // STEP switch on the last block (flipping it fades)
	float lastGenesis = 0.f, lastGenesisCv = 0.f, lastFigureCv = 0.f;
	dsp::BooleanTrigger nextTrig, masterTrig;

	// sound state
	double phase[kLights] = {};
	int dotNum[kLights] = {};    // the NUMBER each dot is using: it changes only when the dot starts a new turn
	GeoShape cur, old;
	float fade = 1.f;            // 0 → 1 while the new figure fades in
	float smoothW = 0.f;         // SMOOTH window, slewed
	float light = 0.f;           // LIGHT, slewed (0…1)
	float q[4] = {1.f, 0.f, 0.f, 0.f};
	float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
	float dotRot[kLights][9];    // each dot: the figure's rotation, plus its own small turn
	float weight[kLights] = {};
	double ratio[kLights];      // each dot's note compared with the played note (MASTER)
	float beatHz[kLights] = {};  // each dot's small shift in Hz (LIGHT beating)
	float highGain[kLights] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f};   // dots too high fade out
	float norm = 1.f;            // keeps the loudness the same with one dot or seven
	float freq = kBaseHz;
	int counter = 0;
	int master = 0;              // MASTER: 0 off, 1 = 11, 2 = 22, 3 = 33
	dsp::SchmittTrigger resetTrig;
	dsp::Decimator<kOver, 8> dec[2];   // L, R back down to the sample rate

	Merkaba() {
		ShapeRange::get();   // measured once, not in the audio thread
		const int n = (int) Library::get().tables.size();
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<FigureQuantity>(FIGURE_PARAM, 0.f, (float) (n - 1), 11.f, "Figure");
		paramQuantities[FIGURE_PARAM]->snapEnabled = true;   // no knob on the panel: the button below steps through the figures
		configButton(NEXT_PARAM, "Next figure");
		configParam(GENESIS_PARAM, 0.f, 6.f, 0.f, "Genesis (turn it to play the sequence: vesica, seed, egg, flower, fruit, Metatron, Merkaba)");
		// TUNE starts an octave down: the figures are bright (rich in high harmonics), so on C4 they seem
		// higher than the note. Measured: the ear still hears the played note on almost every figure
		// (the missing fundamental), so no per-figure correction, just a lower start. 0 V stays C4 at TUNE 0.
		configParam(TUNE_PARAM, -24.f, 24.f, -12.f, "Tune", " semitones");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;
		configParam(SPIN_PARAM, -1.f, 1.f, 0.f, "Spin (turns per second; negative = the other way; centre = still, facing you)", " Hz", 0.f, kMaxSpin);
		configParam(AXIS_PARAM, 0.f, 1.f, 0.35f, "Axis (0 % upright, 100 % flat)", "%", 0.f, 100.f);
		configParam(SMOOTH_PARAM, 0.f, 1.f, 0.f, "Smooth (rounds the corners: a softer sound)", "%", 0.f, 100.f);
		configParam<NumberQuantity>(NUMBER_PARAM, 0.f, (float) kMaxNumber, 0.f, "Number (turns of the figure on itself during each note: the harmonics move up by this many)");
		paramQuantities[NUMBER_PARAM]->snapEnabled = true;
		configParam<LightQuantity>(LIGHT_PARAM, 0.f, 1.f, 0.f, "Light (dots of light on the figure: a wider, shimmering sound)");
		configSwitch(MASTER_PARAM, 0.f, (float) (kMasterModes - 1), 0.f, "Master number", {"off (the dots sing in unison)", "11 · duality (octaves)", "22 · the builder (pure major chord)", "33 · the master (first six harmonics)"});
		configButton(MASTER_BUTTON_PARAM, "Master number (off, 11, 22, 33)");
		configSwitch(STEP_PARAM, 0.f, 1.f, 1.f, "Genesis passage", {"Glide: one figure turns slowly into the next", "Step: whole figures only, it jumps from one to the next"});
		configInput(VOCT_INPUT, "V/oct (0 V = C4)");
		configInput(RESET_INPUT, "Reset (the dots start the figure again: hard sync)");
		configInput(FIGURE_INPUT, "Figure CV (0–10 V steps through all the figures, from the one chosen with the button)");
		configInput(GENESIS_INPUT, "Genesis CV (0–10 V = the whole sequence)");
		configInput(SPIN_INPUT, "Spin CV (±5 V = full range)");
		configInput(AXIS_INPUT, "Axis CV (0–10 V = full range)");
		configInput(NUMBER_INPUT, "Number CV (0–10 V = 0…33, in whole steps)");
		configInput(LIGHT_INPUT, "Light CV (0–10 V = one to seven dots)");
		configOutput(L_OUTPUT, "Left (X of the figure's shadow)");
		configOutput(R_OUTPUT, "Right (Y of the figure's shadow)");
		configOutput(SHAPE_OUTPUT, "Shape LFO (0–10 V: how far from the centre a slow point walking the figure is, from the nearest to the furthest)");
		for (int k = 0; k < kLights; k++) ratio[k] = 1.0;
		resetPhases();
	}

	// the dots start spread evenly along the figure
	void resetPhases() {
		for (int k = 0; k < kLights; k++) { phase[k] = (double) k / kLights; dotNum[k] = cur.num; }
		lfoPh = 0.0;
	}

	GeoShape readShape() {
		const int n = (int) Library::get().tables.size();
		GeoShape s;
		// FIGURE button: next figure, back to figure mode
		if (nextTrig.process(params[NEXT_PARAM].getValue() > 0.f)) {
			params[FIGURE_PARAM].setValue((float) (((int) std::round(params[FIGURE_PARAM].getValue()) + 1) % n));
			genesisMode = false;
		}
		float gen = params[GENESIS_PARAM].getValue(), genCv = inputs[GENESIS_INPUT].getVoltage(), figCv = inputs[FIGURE_INPUT].getVoltage();
		// compared with where they were when they last decided, so even a very slow CV counts
		if (std::fabs(gen - lastGenesis) > 0.005f || std::fabs(genCv - lastGenesisCv) > 0.05f) {
			genesisMode = true;
			lastGenesis = gen; lastGenesisCv = genCv;
		}
		if (std::fabs(figCv - lastFigureCv) > 0.05f) {
			genesisMode = false;
			lastFigureCv = figCv;
		}
		s.genesis = genesisMode;
		int fig = (int) std::round(params[FIGURE_PARAM].getValue() + figCv * (n - 1) / 10.f);
		s.fig = ((fig % n) + n) % n;
		s.g = clamp(gen + genCv * 0.6f, 0.f, 6.f);
		// STEP: Genesis jumps from one whole figure to the next and never stays in between
		if (params[STEP_PARAM].getValue() > 0.5f) s.g = std::round(s.g);
		s.num = clamp((int) std::round(params[NUMBER_PARAM].getValue() + inputs[NUMBER_INPUT].getVoltage() * kMaxNumber / 10.f), 0, kMaxNumber);
		return s;
	}

	void controls(float sampleRate) {
		// SHAPE LFO: one turn of the figure in kLfoSeconds[lfoRate]; 0 V nearest the centre, 10 V furthest
		lfoPh += kBlock / (sampleRate * kLfoSeconds[lfoRate]);
		lfoPh -= std::floor(lfoPh);
		{
			float q[3], lo, hi;
			shapePoint(cur, lfoPh, smoothW, q);
			ShapeRange::get().of(cur, lo, hi);
			lfoTarget = 10.f * clamp((std::sqrt(q[0] * q[0] + q[1] * q[1]) - lo) / (hi - lo), 0.f, 1.f);
			lfoSmooth = 1.f - std::exp(-1.f / (0.004f * sampleRate));
		}
		GeoShape s = readShape();
		bool stepOn = params[STEP_PARAM].getValue() > 0.5f;
		if (masterTrig.process(params[MASTER_BUTTON_PARAM].getValue() > 0.f))
			params[MASTER_PARAM].setValue((float) (((int) params[MASTER_PARAM].getValue() + 1) % kMasterModes));
		master = clamp((int) std::round(params[MASTER_PARAM].getValue()), 0, kMasterModes - 1);
		// a new figure (or a change of mode) fades in; gliding along Genesis is already smooth,
		// stepping along it (or flipping the switch) fades like a new figure
		// NUMBER does not fade: each dot takes the new number when it starts its next turn (see process)
		if (s.genesis != cur.genesis || (!s.genesis && s.fig != cur.fig)
		    || (s.genesis && (stepOn || stepOn != lastStep) && s.g != cur.g)) {
			old = cur;
			fade = 0.f;
		}
		cur = s;
		lastStep = stepOn;

		// SMOOTH: whole steps of the window (1 point in 4096 is too small to hear), slewed while moving;
		// once it arrives, one table lookup per point instead of two
		float smooth = params[SMOOTH_PARAM].getValue();
		float target = std::round(smooth * smooth * kMaxSmooth);
		smoothW += (target - smoothW) * 0.05f;
		if (std::fabs(target - smoothW) < 0.02f) smoothW = target;

		float lt = clamp(params[LIGHT_PARAM].getValue() + inputs[LIGHT_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		light += (lt - light) * 0.05f;   // slewed: dots fade in and out, never pop

		float pitch = inputs[VOCT_INPUT].getVoltage() + params[TUNE_PARAM].getValue() / 12.f;
		if (a432) pitch += kA432;
		freq = clamp(kBaseHz * dsp::exp2_taylor5(pitch), 0.1f, sampleRate * 0.45f);

		// turn the figure a little: axis between upright (y) and flat (x), slightly tilted
		float spinIn = clamp(params[SPIN_PARAM].getValue() + inputs[SPIN_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		// the dead zone is taken out of the scale, so the speed still starts from zero at its edge
		float spinMag = std::max(0.f, std::fabs(spinIn) - kSpinDead) / (1.f - kSpinDead);
		float spin = (spinIn < 0.f ? -spinMag : spinMag) * kMaxSpin;
		float axis = clamp(params[AXIS_PARAM].getValue() + inputs[AXIS_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		float ax = axis, ay = 1.f - axis, az = 0.15f, al = std::sqrt(ax * ax + ay * ay + az * az);
		float ang = 2.f * (float) M_PI * spin * kBlock / sampleRate;
		float sh = std::sin(ang * 0.5f), d[4] = {std::cos(ang * 0.5f), ax / al * sh, ay / al * sh, az / al * sh};
		float r[4] = {
			d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3],
			d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2],
			d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1],
			d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0]};
		if (spin == 0.f) {
			// still: glide back to facing you (the identity rotation), along the shorter way round
			float k = 1.f - std::exp(-(float) kBlock / sampleRate / kFrontS);
			float sgn = r[0] < 0.f ? -1.f : 1.f;
			r[0] += (sgn - r[0]) * k;
			for (int i = 1; i < 4; i++) r[i] += (0.f - r[i]) * k;
		}
		float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
		for (int i = 0; i < 4; i++) q[i] = r[i] / rl;
		quatToMat(q, rot);

		// each dot of light: its weight, and the figure's rotation followed by its own small turn
		float sum2 = 0.f;
		for (int k = 0; k < kLights; k++) {
			weight[k] = lightWeight(k, light);
			// MASTER: the dot's own note (it fades in already there); LIGHT adds a few Hz of beating on top
			ratio[k] = kMasterRatio[master][k];
			float f = freq * (float) ratio[k];
			float maxHz = f * (std::exp2(kLightMaxCents / 1200.f) - 1.f);
			float b = kLightBeatHz[k] * light;
			beatHz[k] = clamp(b, -maxHz, maxHz);
			// a dot pushed very high (MASTER 22 or 33 on a high note) would fill the top with harsh
			// folded-back partials: it fades out between kHighFrom and kHighTo (slewed, so a jump of the note never pops)
			if (k > 0) {
				float hg = clamp((kHighTo - f) / (kHighTo - kHighFrom), 0.f, 1.f);
				highGain[k] += (hg - highGain[k]) * 0.05f;
				weight[k] *= highGain[k];
			}
			sum2 += weight[k] * weight[k];
			float a = kLightTurn[k] * light * (float) M_PI / 180.f, c = std::cos(a), sn = std::sin(a);
			// own turn around the upright axis (figure space): x' = c x + s z, z' = -s x + c z
			for (int row = 0; row < 3; row++) {
				const float* m = &rot[row * 3];
				dotRot[k][row * 3 + 0] = m[0] * c - m[2] * sn;
				dotRot[k][row * 3 + 1] = m[1];
				dotRot[k][row * 3 + 2] = m[0] * sn + m[2] * c;
			}
		}
		norm = 1.f / std::sqrt(sum2);   // the dots are not in step, so their power adds up
	}

	void process(const ProcessArgs& args) override {
		if (counter-- <= 0) { counter = kBlock - 1; controls(args.sampleRate); }
		if (resetTrig.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) resetPhases();

		const float dt = args.sampleTime / kOver;
		float bufL[kOver], bufR[kOver];
		for (int o = 0; o < kOver; o++) {
			float L = 0.f, R = 0.f;
			for (int k = 0; k < kLights; k++) {
				if (weight[k] <= 0.f) continue;
				// each dot runs at its own slightly detuned speed (cents → ratio)
				phase[k] += (freq * ratio[k] + beatHz[k]) * dt;
				// NUMBER changes at the start of a turn: there the rotation is zero whatever the number,
				// so the dot goes on without a jump (no click, and no mix of two rosettes)
				if (phase[k] >= 1.0) dotNum[k] = cur.num;
				phase[k] -= std::floor(phase[k]);
				GeoShape sk = cur, ok = old;
				sk.num = ok.num = dotNum[k];
				float p[3];
				shapePoint(sk, phase[k], smoothW, p);
				if (fade < 1.f) {
					float po[3];
					shapePoint(ok, phase[k], smoothW, po);
					for (int j = 0; j < 3; j++) p[j] = po[j] + (p[j] - po[j]) * fade;
				}
				const float* m = dotRot[k];
				float w = weight[k];
				L += w * (m[0] * p[0] + m[1] * p[1] + m[2] * p[2]);
				R += w * (m[3] * p[0] + m[4] * p[1] + m[5] * p[2]);
			}
			bufL[o] = L * norm; bufR[o] = R * norm;
			if (fade < 1.f) fade = std::min(1.f, fade + dt / kFadeS);
		}
		outputs[L_OUTPUT].setVoltage(kOutVolts * softKnee(dec[0].process(bufL)));
		outputs[R_OUTPUT].setVoltage(kOutVolts * softKnee(dec[1].process(bufR)));
		// SHAPE: the slow point's distance from the centre, smoothed between two control blocks
		lfoOut += (lfoTarget - lfoOut) * lfoSmooth;
		outputs[SHAPE_OUTPUT].setVoltage(lfoOut);
	}

	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "a432", json_boolean(a432));
		json_object_set_new(r, "genesis", json_boolean(genesisMode));
		json_object_set_new(r, "lfoRate", json_integer(lfoRate));
		return r;
	}
	void dataFromJson(json_t* r) override {
		if (json_t* a = json_object_get(r, "a432")) a432 = json_boolean_value(a);
		if (json_t* g = json_object_get(r, "genesis")) genesisMode = json_boolean_value(g);
		if (json_t* l = json_object_get(r, "lfoRate")) lfoRate = clamp((int) json_integer_value(l), 0, kLfoRates - 1);
		lastGenesis = params[GENESIS_PARAM].getValue();   // loading a patch is not a turn of the knob
	}
};


// ---------------------------------------------------------------- panel layout (14 HP)
static const float kCx = 35.56f;   // 14 HP = 71.12 mm
static const float kScreenX = 12.56f, kScreenY = 12.f, kScreenS = 46.f;    // square XY screen
static const float kSideL = 6.3f, kSideR = 64.8f, kSideY1 = 22.f, kSideY2 = 38.f, kSideY3 = 51.f;   // FIGURE, AXIS | TUNE, SMOOTH, MASTER
static const float kBigY = 70.f, kBigCvY = 82.6f;                          // GENESIS NUMBER SPIN LIGHT + their CVs
static const float kBigX[4] = {10.f, 27.f, 44.1f, 61.1f};
static const float kInY = 99.6f;                                            // FIGURE CV, AXIS CV | V/OCT, RESET
static const float kInX[4] = {10.f, 24.f, 44.6f, 57.6f};
static const float kOutY = 116.8f;
static const float kOutX[3] = {44.6f, 57.6f, 17.f};                         // OUT L, OUT R (right) | SHAPE (left)

// the screen: the figure drawn as it sounds (front lines magenta, back lines violet), with its dots of light
struct MerkabaDisplay : TransparentWidget {
	Merkaba* module = nullptr;

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		float W = box.size.x, H = box.size.y, cx = W * 0.5f, cy = H * 0.5f, R = W * 0.33f;   // leaves room for the words above and below
		GeoShape s;
		float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, w = 0.f, light = 0.f;
		if (module) { s = module->cur; for (int i = 0; i < 9; i++) m[i] = module->rot[i]; w = module->smoothW; light = module->light; }
		auto project = [&](const float p[3], float c[3]) { for (int k = 0; k < 3; k++) c[k] = m[k * 3] * p[0] + m[k * 3 + 1] * p[1] + m[k * 3 + 2] * p[2]; };

		nvgSave(vg);
		nvgScissor(vg, 0, 0, W, H);
		const int N = 1024;
		float p[3], prev[3], c[3];
		shapePoint(s, 0.0, w, p);
		project(p, prev);
		nvgLineCap(vg, NVG_ROUND);
		nvgStrokeWidth(vg, 1.0f);
		for (int i = 1; i <= N; i++) {
			shapePoint(s, (double) (i % N) / N, w, p);
			project(p, c);
			float depth = 0.5f * (c[2] + prev[2]);   // −1 back … +1 front
			NVGcolor col = depth > 0.f ? awMagenta : awViolet;
			nvgBeginPath(vg);
			nvgMoveTo(vg, cx + prev[0] * R, cy - prev[1] * R);
			nvgLineTo(vg, cx + c[0] * R, cy - c[1] * R);
			nvgStrokeColor(vg, nvgTransRGBA(col, (unsigned char) (90 + 80 * (depth + 1.f))));
			nvgStroke(vg);
			for (int k = 0; k < 3; k++) prev[k] = c[k];
		}

		// the dots of light, shown walking slowly (the real ones run hundreds of times a second)
		double t = system::getTime() * 0.035;
		for (int k = 0; k < kLights; k++) {
			float wk = lightWeight(k, light);
			if (wk <= 0.f) continue;
			double ph = t * (1.0 + kLightBeatHz[k] * 0.08) + (double) k / kLights;
			ph -= std::floor(ph);
			shapePoint(s, ph, w, p);
			project(p, c);
			float x = cx + c[0] * R, y = cy - c[1] * R;
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 4.5f);
			nvgFillColor(vg, nvgTransRGBA(awMagenta, (unsigned char) (55 * wk)));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 1.8f);
			nvgFillColor(vg, nvgTransRGBA(awPink, (unsigned char) (235 * wk)));
			nvgFill(vg);
		}

		// the SHAPE LFO: a small star walking the figure slowly
		if (module) {
			shapePoint(s, module->lfoPh, w, p);
			project(p, c);
			float x = cx + c[0] * R, y = cy - c[1] * R, d = 3.6f;
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 6.f);
			nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 0.f, 6.f, nvgTransRGBA(awLavender, 110), nvgTransRGBA(awLavender, 0)));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, x, y - d); nvgLineTo(vg, x + d * 0.28f, y - d * 0.28f); nvgLineTo(vg, x + d, y); nvgLineTo(vg, x + d * 0.28f, y + d * 0.28f);
			nvgLineTo(vg, x, y + d); nvgLineTo(vg, x - d * 0.28f, y + d * 0.28f); nvgLineTo(vg, x - d, y); nvgLineTo(vg, x - d * 0.28f, y - d * 0.28f); nvgClosePath(vg);
			nvgFillColor(vg, nvgRGBA(0xf2, 0xe8, 0xff, 235));
			nvgFill(vg);
		}

		// group (and NUMBER) on top, figure name at the bottom
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (font) {
			const Library& lib = Library::get();
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 1.0f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 190));
			std::string top = s.genesis ? "GENESIS" : lib.tables[s.fig].group;
			if (s.num > 0) top += " · " + std::to_string(s.num);
			nvgText(vg, cx, mm2px(3.2f), top.c_str(), NULL);
			// MASTER number in the top right corner, in magenta
			if (module && module->master > 0) {
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, nvgTransRGBA(awMagenta, 230));
				nvgText(vg, W - mm2px(2.4f), mm2px(3.2f), kMasterNames[module->master], NULL);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			}
			std::string name;
			if (!s.genesis) name = lib.tables[s.fig].name;
			else {
				int i = std::min(5, (int) s.g);
				float f = genesisBlend(s.g - i);
				name = f <= 0.f ? lib.tables[lib.genesis[i]].name : f >= 1.f ? lib.tables[lib.genesis[i + 1]].name
					: lib.tables[lib.genesis[i]].name + " > " + lib.tables[lib.genesis[i + 1]].name;
			}
			nvgFillColor(vg, nvgTransRGBA(awPink, 230));
			nvgText(vg, cx, H - mm2px(3.2f), name.c_str(), NULL);
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

struct MerkabaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);

		awTitle(vg, font, kCx, "MERKABA", 0.25f);

		// beside the screen: a button (label 5.6 mm above) and three small knobs (6.1 mm above)
		awText(vg, font, 5.8f, label, Vec(kSideL, kSideY1 - 5.6f), "FIGURE");
		awText(vg, font, 5.8f, label, Vec(kSideL, kSideY2 - 6.1f), "AXIS");
		awText(vg, font, 5.8f, label, Vec(kSideR, kSideY1 - 6.1f), "TUNE");
		awText(vg, font, 5.8f, label, Vec(kSideR, kSideY2 - 6.1f), "SMOOTH");
		awText(vg, font, 5.8f, label, Vec(kSideR, kSideY3 - 5.6f), "MASTER");
		awText(vg, font, 5.8f, label, Vec(kSideL, kSideY3 - 5.6f), "STEP");
		awText(vg, font, 5.8f, label, Vec(kSideL, kSideY3 + 5.6f), "GLIDE");

		const char* bigL[4] = {"GENESIS", "NUMBER", "SPIN", "LIGHT"};
		for (int i = 0; i < 4; i++) awText(vg, font, 6.8f, label, Vec(kBigX[i], kBigY - 7.6f), bigL[i]);

		const char* inL[4] = {"FIGURE", "AXIS", "V/OCT", "RESET"};
		for (int i = 0; i < 4; i++) awText(vg, font, 6.6f, label, Vec(kInX[i], kInY - 6.7f), inL[i]);
		const char* outL[3] = {"OUT L", "OUT R", "SHAPE"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.6f, out, Vec(kOutX[i], kOutY - 6.7f), outL[i]);

		awBrand(vg, font, kCx);
	}
};

struct MerkabaWidget : ModuleWidget {
	MerkabaWidget(Merkaba* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Merkaba.svg")));
		awAddScrews(this);

		MerkabaDisplay* display = createWidget<MerkabaDisplay>(mm2px(Vec(kScreenX, kScreenY)));
		display->box.size = mm2px(Vec(kScreenS, kScreenS));
		display->module = module;
		addChild(display);

		MerkabaLabels* labels = createWidget<MerkabaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		// beside the screen
		addParam(createParamCentered<AwButton>(mm2px(Vec(kSideL, kSideY1)), module, Merkaba::NEXT_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kSideL, kSideY2)), module, Merkaba::AXIS_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kSideR, kSideY1)), module, Merkaba::TUNE_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kSideR, kSideY2)), module, Merkaba::SMOOTH_PARAM));
		addParam(createParamCentered<AwButton>(mm2px(Vec(kSideR, kSideY3)), module, Merkaba::MASTER_BUTTON_PARAM));   // next to LIGHT, which it tunes
		addParam(createParamCentered<AwSwitch>(mm2px(Vec(kSideL, kSideY3)), module, Merkaba::STEP_PARAM));   // above GENESIS, which it steps

		// the four knobs to play, each with its CV underneath
		const int big[4] = {Merkaba::GENESIS_PARAM, Merkaba::NUMBER_PARAM, Merkaba::SPIN_PARAM, Merkaba::LIGHT_PARAM};
		const int bigCv[4] = {Merkaba::GENESIS_INPUT, Merkaba::NUMBER_INPUT, Merkaba::SPIN_INPUT, Merkaba::LIGHT_INPUT};
		for (int i = 0; i < 4; i++) {
			addParam(createParamCentered<AwKnob>(mm2px(Vec(kBigX[i], kBigY)), module, big[i]));
			addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kBigX[i], kBigCvY)), module, bigCv[i]));
		}

		const int ins[4] = {Merkaba::FIGURE_INPUT, Merkaba::AXIS_INPUT, Merkaba::VOCT_INPUT, Merkaba::RESET_INPUT};
		for (int i = 0; i < 4; i++) addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[i], kInY)), module, ins[i]));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[0], kOutY)), module, Merkaba::L_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[1], kOutY)), module, Merkaba::R_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[2], kOutY)), module, Merkaba::SHAPE_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Merkaba* m = getModule<Merkaba>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Tuning A = 432 Hz (off: A = 440 Hz)", "", &m->a432));
		std::vector<std::string> rates;
		for (int i = 0; i < kLfoRates; i++) rates.push_back(string::f("%.0f s", kLfoSeconds[i]));
		menu->addChild(createIndexPtrSubmenuItem("SHAPE LFO: one turn of the figure in", rates, &m->lfoRate));
	}
};

Model* modelMerkaba = createModel<Merkaba, MerkabaWidget>("Merkaba");
