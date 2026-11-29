// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stellar Mandala · a spatial chord oscillator made of mandalas.
// One note in, a chord out; every voice is a mandala of circles turning on circles
// (see dsp/MandalaVoice.hpp), drawn on the screen exactly as it sounds.
// Three views, each with its own sound: TRACE (pure), SPIRO (every note is drawn,
// circle after circle), MANDALA (mirrored twin + octave rings).
// The voices circle around your head (ORBIT), each at its own place (SPREAD).
#include "plugin.hpp"
#include "dsp/MandalaVoice.hpp"
#include <cmath>

// ---------------------------------------------------------------- chords

struct ChordType {
	const char* name;
	int n;
	int iv[5];   // semitones above the root
};

static const ChordType kChords[] = {
	{"MAJ",     3, {0, 4, 7}},
	{"MIN",     3, {0, 3, 7}},
	{"SUS2",    3, {0, 2, 7}},
	{"SUS4",    3, {0, 5, 7}},
	{"MAJ7",    4, {0, 4, 7, 11}},
	{"MIN7",    4, {0, 3, 7, 10}},
	{"7",       4, {0, 4, 7, 10}},
	{"ADD9",    4, {0, 4, 7, 14}},
	{"MAJ9",    5, {0, 4, 7, 11, 14}},
	{"MIN9",    5, {0, 3, 7, 10, 14}},
	{"6/9",     5, {0, 4, 7, 9, 14}},
	{"LYDIAN",  5, {0, 4, 7, 11, 18}},
	{"QUARTAL", 4, {0, 5, 10, 15}},
	{"FIFTHS",  4, {0, 7, 14, 21}},
	{"SINGLE",  1, {0}},
};
static const int kNumChords = sizeof(kChords) / sizeof(kChords[0]);
static const int kMaxVoices = 5;
static const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char* const kViewNames[3] = {"TRACE", "SPIRO", "MANDALA"};

// colours of the voices on the screen (root first)
// (no pale lilac or pink: drawn one over the other they looked white)
static const NVGcolor kVoiceCol[kMaxVoices] = {awMagenta, awViolet, awLavender, nvgRGB(0xd9, 0x7c, 0xff), nvgRGB(0xc0, 0x5c, 0xf0)};

struct StellarMandala : Module {
	enum ParamId {
		VIEW_PARAM, CHORD_PARAM, INVERT_PARAM, VOICING_PARAM, TUNE_PARAM,
		PETALS_PARAM, BLOOM_PARAM, SPIN_PARAM, DRIFT_PARAM, SOFT_PARAM,
		ORBIT_PARAM, WIDTH_PARAM, SPREAD_PARAM, BREATH_PARAM, BINAURAL_PARAM,
		DRAW_PARAM, LOOP_PARAM, MIRROR_PARAM, RINGS_PARAM, BEAT_PARAM,
		PARAMS_LEN
	};
	enum InputId { VOCT_INPUT, TRIG_INPUT, CHORD_INPUT, PETALS_INPUT, BLOOM_INPUT, ORBIT_INPUT, INPUTS_LEN };
	enum OutputId { PITCH_OUTPUT, VOICES_L_OUTPUT, VOICES_R_OUTPUT, MIX_L_OUTPUT, MIX_R_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	aw::MandalaVoice voices[kMaxVoices];
	aw::Orbiter orbiters[kMaxVoices];
	aw::MandalaParams mp;
	dsp::SchmittTrigger trig;
	int blockCount = 0;
	static const int kBlock = 32;   // controls are read every 32 samples, the sound runs every sample
	float orbitPhase = 0.f;
	float psi[kMaxVoices] = {};     // each voice's place on the orbit (smoothed)
	int lastNoteKey = -999999;

	// shared with the display
	int chordIdx = 4, numVoices = 4, rootClass = 9;
	int pitchClass[kMaxVoices] = {};

	StellarMandala() : voices{aw::MandalaVoice(0.f), aw::MandalaVoice(1.7f), aw::MandalaVoice(3.4f), aw::MandalaVoice(5.1f), aw::MandalaVoice(6.8f)} {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(VIEW_PARAM, 0.f, 2.f, 0.f, "View (each one has its own sound)",
			{"Trace: the pure mandala", "Spiro: every note is drawn, circle after circle", "Mandala: mirrored twin and octave rings"});
		std::vector<std::string> names;
		for (int i = 0; i < kNumChords; i++) names.push_back(kChords[i].name);
		configSwitch(CHORD_PARAM, 0.f, (float) (kNumChords - 1), 0.f, "Chord", names);
		configParam(INVERT_PARAM, -4.f, 4.f, 0.f, "Inversion");
		paramQuantities[INVERT_PARAM]->snapEnabled = true;
		configSwitch(VOICING_PARAM, 0.f, 2.f, 0.f, "Voicing", {"Close", "Open (drop 2)", "Wide"});
		configParam(TUNE_PARAM, -24.f, 24.f, 0.f, "Tune", " semitones");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;

		configParam(PETALS_PARAM, 2.f, 12.f, 5.f, "Petals (symmetry: which harmonics sound, 1 + k·N)");
		paramQuantities[PETALS_PARAM]->snapEnabled = true;
		configParam(BLOOM_PARAM, 0.f, 0.95f, 0.55f, "Bloom (outer circles: brightness)", "%", 0.f, 100.f / 0.95f);
		configParam(SPIN_PARAM, -1.f, 1.f, 0.f, "Spin (−100 % backward circles only, +100 % forward only)", "%", 0.f, 100.f);
		configParam(DRIFT_PARAM, 0.f, 1.f, 0.f, "Drift (breaks the symmetry: bells)");
		configParam(SOFT_PARAM, 0.f, 1.f, 0.4f, "Soft (higher circles quieter)", "%", 0.f, 100.f);

		configParam(ORBIT_PARAM, -1.f, 1.f, 0.1f, "Orbit (turns per second around your head; negative = the other way)", " Hz");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.8f, "Width (how far the voices travel around you)", "%", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread (each chord voice at its own place on the orbit)", "%", 0.f, 100.f);
		configParam(BREATH_PARAM, 0.f, 1.f, 0.3f, "Breath (petals open and close)", "%", 0.f, 100.f);
		configParam(BINAURAL_PARAM, 0.f, 12.f, 0.f, "Binaural beat (right ear higher; headphones)", " Hz");

		configParam(DRAW_PARAM, 0.f, 1.f, 0.725f, "Draw time (SPIRO: how fast the circles enter)", " s", 80.f, 0.05f);
		configSwitch(LOOP_PARAM, 0.f, 1.f, 0.f, "Loop (SPIRO: draw again by itself)", {"Off", "On"});
		configParam(MIRROR_PARAM, 0.f, 1.f, 0.7f, "Mirror (MANDALA: the mirrored twin)", "%", 0.f, 100.f);
		configParam(RINGS_PARAM, 0.f, 1.f, 0.6f, "Rings (MANDALA: octaves above and below)", "%", 0.f, 100.f);
		configParam(BEAT_PARAM, 0.f, 15.f, 4.f, "Beat (MANDALA: detune of the twin, slow swaying)", " cents");

		configInput(VOCT_INPUT, "Root V/oct (0 V = C4)");
		configInput(TRIG_INPUT, "Trigger (SPIRO: draw again). Unpatched: every new note is drawn");
		configInput(CHORD_INPUT, "Chord CV (0–10 V across all chords)");
		configInput(PETALS_INPUT, "Petals CV (1 V per petal)");
		configInput(BLOOM_INPUT, "Bloom CV (0–10 V = full range)");
		configInput(ORBIT_INPUT, "Orbit CV (1 V = 0.1 turn per second)");
		configOutput(PITCH_OUTPUT, "Chord pitches, polyphonic 1 V/oct (to drive other oscillators)");
		configOutput(VOICES_L_OUTPUT, "Voices left, polyphonic (one channel per chord note)");
		configOutput(VOICES_R_OUTPUT, "Voices right, polyphonic (one channel per chord note)");
		configOutput(MIX_L_OUTPUT, "Mix left");
		configOutput(MIX_R_OUTPUT, "Mix right");
	}

	void process(const ProcessArgs& args) override {
		const float sr = args.sampleRate;
		// ---------------------------------------------------- controls, every kBlock samples
		if (blockCount <= 0) {
			blockCount = kBlock;
			float chordF = params[CHORD_PARAM].getValue() + inputs[CHORD_INPUT].getVoltage() * (kNumChords - 1) / 10.f;
			chordIdx = clamp((int) std::round(chordF), 0, kNumChords - 1);
			const ChordType& ch = kChords[chordIdx];
			int n = ch.n;
			int inv = clamp((int) std::round(params[INVERT_PARAM].getValue()), -8, 8);
			int voicing = (int) params[VOICING_PARAM].getValue();
			int notes[kMaxVoices];
			for (int i = 0; i < n; i++) notes[i] = ch.iv[i];
			// inversion: the lowest note up an octave (or the highest down for negative values)
			for (int k = 0; k < std::abs(inv) && n > 1; k++) {
				if (inv > 0) { int low = notes[0]; for (int i = 0; i < n - 1; i++) notes[i] = notes[i + 1]; notes[n - 1] = low + 12; }
				else { int high = notes[n - 1]; for (int i = n - 1; i > 0; i--) notes[i] = notes[i - 1]; notes[0] = high - 12; }
			}
			if (voicing >= 1 && n >= 3) notes[n - 2] -= 12;                         // drop 2
			if (voicing >= 2 && n >= 3) { notes[0] -= 12; notes[n - 1] += 12; }     // wide

			float root = inputs[VOCT_INPUT].getVoltage() + params[TUNE_PARAM].getValue() / 12.f;
			int rootSemi = (int) std::round(root * 12.f);
			rootClass = ((rootSemi % 12) + 12) % 12;

			mp.view = (int) params[VIEW_PARAM].getValue();
			mp.petals = clamp((int) std::round(params[PETALS_PARAM].getValue() + inputs[PETALS_INPUT].getVoltage()), 2, 12);
			mp.bloom = clamp(params[BLOOM_PARAM].getValue() + inputs[BLOOM_INPUT].getVoltage() * 0.095f, 0.f, 0.95f);
			mp.spin = params[SPIN_PARAM].getValue();
			mp.drift = params[DRIFT_PARAM].getValue();
			mp.soft = params[SOFT_PARAM].getValue();
			mp.breath = params[BREATH_PARAM].getValue();
			mp.draw = 0.05f * std::pow(80.f, params[DRAW_PARAM].getValue());
			mp.loop = params[LOOP_PARAM].getValue() > 0.5f;
			mp.mirror = params[MIRROR_PARAM].getValue();
			mp.rings = params[RINGS_PARAM].getValue();
			mp.beatCents = params[BEAT_PARAM].getValue();
			mp.binauralHz = params[BINAURAL_PARAM].getValue();

			// draw again: on a trigger, or (unpatched) on every new note or chord
			bool redraw = false;
			if (inputs[TRIG_INPUT].isConnected()) {
				// read once per block: a trigger (≥1 ms) is never missed
				if (trig.process(inputs[TRIG_INPUT].getVoltage(), 0.1f, 1.f)) redraw = true;
			}
			else {
				int key = rootSemi * 64 + chordIdx * 4 + voicing + (inv + 8) * 1024;
				if (key != lastNoteKey) { lastNoteKey = key; redraw = true; }
			}

			numVoices = n;
			for (int i = 0; i < kMaxVoices; i++) {
				aw::MandalaVoice& v = voices[i];
				if (i < n) {
					float pitch = root + notes[i] / 12.f;
					pitchClass[i] = ((rootClass + ch.iv[i]) % 12 + 12) % 12;
					float f = dsp::FREQ_C4 * std::exp2(clamp(pitch, -6.f, 6.f));
					if (!v.live) v.start(f, mp.petals);
					v.freqTarget = f;
					v.gate = 1.f;
					outputs[PITCH_OUTPUT].setVoltage(pitch, i);
				}
				else v.gate = 0.f;
				if (redraw) v.redraw();
				v.prepBlock(mp, sr, kBlock);
			}
			outputs[PITCH_OUTPUT].setChannels(n);
			outputs[VOICES_L_OUTPUT].setChannels(n);
			outputs[VOICES_R_OUTPUT].setChannels(n);
		}
		blockCount--;

		// ---------------------------------------------------- sound, every sample
		const float attack = 1.f - std::exp(-1.f / (0.35f * sr));
		const float release = 1.f - std::exp(-1.f / (1.1f * sr));
		const float binInc = aw::kTau * mp.binauralHz / sr;
		float orbitHz = clamp(params[ORBIT_PARAM].getValue() + inputs[ORBIT_INPUT].getVoltage() * 0.1f, -2.f, 2.f);
		orbitPhase += aw::kTau * orbitHz * args.sampleTime;
		if (orbitPhase > aw::kTau) orbitPhase -= aw::kTau;
		if (orbitPhase < 0.f) orbitPhase += aw::kTau;
		const float width = params[WIDTH_PARAM].getValue();
		const float spread = params[SPREAD_PARAM].getValue();
		const float gainV = 0.3f;

		float mixL = 0.f, mixR = 0.f;
		for (int i = 0; i < kMaxVoices; i++) {
			aw::MandalaVoice& v = voices[i];
			if (!v.live) {
				if (i < numVoices) {
					outputs[VOICES_L_OUTPUT].setVoltage(0.f, i);
					outputs[VOICES_R_OUTPUT].setVoltage(0.f, i);
				}
				continue;
			}
			float zr, zi, br, bi;
			v.sample(sr, attack, release, binInc, zr, zi, br, bi);
			zr *= gainV; zi *= gainV; br *= gainV; bi *= gainV;
			float psiT = i * spread * aw::kTau / std::max(1, numVoices);
			psi[i] += (psiT - psi[i]) * 0.0004f;   // slow, so a spread change never clicks
			float l, r;
			orbiters[i].process(sr, orbitPhase + psi[i], width, zr, zi, br, bi, l, r);
			mixL += l; mixR += r;
			if (i < numVoices) {
				outputs[VOICES_L_OUTPUT].setVoltage(5.f * std::tanh(2.f * l), i);
				outputs[VOICES_R_OUTPUT].setVoltage(5.f * std::tanh(2.f * r), i);
			}
		}
		outputs[MIX_L_OUTPUT].setVoltage(5.f * std::tanh(0.9f * mixL));
		outputs[MIX_R_OUTPUT].setVoltage(5.f * std::tanh(0.9f * mixR));
	}
};


// ---------------------------------------------------------------- display: the mandala as it sounds

struct MandalaDisplay : TransparentWidget {
	StellarMandala* module = nullptr;
	float fit = 1.f;
	double lastTime = -1.0;
	float driftTime = 0.f, mirrorTurn = 0.f;

	struct Comp { int k; float m, a; };

	// the same circles as the sound (dsp/MandalaVoice.hpp), for one voice
	static int comps(const aw::MandalaParams& p, float bloomEff, float drawTime, bool spiro, Comp* out) {
		float sum = 0.f;
		Comp tmp[aw::kCircles];
		for (int j = 0; j < aw::kCircles; j++) {
			int k = j - aw::kRanks;
			float m = 1.f + k * (p.petals + p.drift);
			float a = aw::circleAmp(k, m, bloomEff, p.spin, p.soft);
			tmp[j] = {k, m, a};
			sum += a;
		}
		float norm = 1.f / std::pow(std::max(sum, 1e-6f), 0.6f);
		int n = 0;
		for (int j = 0; j < aw::kCircles; j++) {
			float a = tmp[j].a * norm * (spiro ? aw::drawGain(std::abs(tmp[j].k), drawTime, p.draw) : 1.f);
			if (a > 0.002f) out[n++] = {tmp[j].k, tmp[j].m, a};
		}
		return n;
	}

	// points of the curve, with circles turned step by step (no sin per point)
	static int curve(const Comp* cs, int nc, float th0, float span, int n, Vec* pts) {
		float st[aw::kCircles][5];
		float dth = span / n;
		for (int i = 0; i < nc; i++) {
			st[i][0] = std::cos(cs[i].m * th0); st[i][1] = std::sin(cs[i].m * th0);
			st[i][2] = std::cos(cs[i].m * dth); st[i][3] = std::sin(cs[i].m * dth);
			st[i][4] = cs[i].a;
		}
		for (int p = 0; p <= n; p++) {
			float x = 0.f, y = 0.f;
			for (int i = 0; i < nc; i++) {
				float* s = st[i];
				x += s[4] * s[0]; y += s[4] * s[1];
				float r = s[0] * s[2] - s[1] * s[3]; s[1] = s[0] * s[3] + s[1] * s[2]; s[0] = r;
			}
			pts[p] = Vec(x, y);
		}
		return n + 1;
	}

	static void path(NVGcontext* vg, const Vec* pts, int n, Vec c, float sc, float rot, bool mirror = false) {
		float cr = std::cos(rot), sr = std::sin(rot);
		nvgBeginPath(vg);
		for (int i = 0; i < n; i++) {
			float x = pts[i].x, y = -pts[i].y;
			float X = x * cr - y * sr, Y = x * sr + y * cr;
			if (mirror) X = -X;
			if (i == 0) nvgMoveTo(vg, c.x + X * sc, c.y + Y * sc);
			else nvgLineTo(vg, c.x + X * sc, c.y + Y * sc);
		}
	}

	static void glow(NVGcontext* vg, NVGcolor col, float w1, int a1, float w2, int a2) {
		nvgStrokeColor(vg, nvgTransRGBA(col, a1)); nvgStrokeWidth(vg, w1); nvgStroke(vg);
		nvgStrokeColor(vg, nvgTransRGBA(col, a2)); nvgStrokeWidth(vg, w2); nvgStroke(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = lastTime < 0 ? 0.f : (float) std::min(0.1, now - lastTime);
		lastTime = now;

		// what to draw (a Lotus-like preview in the module browser)
		aw::MandalaParams p;
		int n = 3, root = 9, chord = 0, view = 0;
		int pcs[kMaxVoices] = {9, 1, 4, 0, 0};
		float rots[kMaxVoices] = {0.f, 2.1f, 4.2f, 0.f, 0.f};
		float drawT[kMaxVoices] = {99.f, 99.f, 99.f, 99.f, 99.f};
		float breathPh[kMaxVoices] = {};
		if (module) {
			p = module->mp;
			n = module->numVoices; root = module->rootClass; chord = module->chordIdx; view = p.view;
			for (int i = 0; i < n; i++) {
				pcs[i] = module->pitchClass[i];
				rots[i] = module->orbitPhase + module->psi[i];
				drawT[i] = module->voices[i].drawTime;
				breathPh[i] = module->voices[i].breathPhase;
			}
		}
		else { p.petals = 6; p.bloom = 0.5f; }

		Vec c = box.size.div(2.f);
		float R = std::min(box.size.x, box.size.y) * 0.5f;
		float Rm = R * 0.68f;   // the mandala
		bool drifting = p.drift > 0.001f;
		driftTime += dt;
		mirrorTurn += dt * aw::kTau * 220.f * (std::exp2(p.beatCents / 1200.f) - 1.f);
		float span = aw::kTau * (drifting ? 3.f : 1.f), th0 = drifting ? driftTime * 0.35f : 0.f;
		float mmax = 1.f + aw::kRanks * (p.petals + p.drift);
		int np = (int) std::min(1400.f, (220.f + mmax * 6.f) * span / aw::kTau);
		static Vec pts[1402];

		nvgSave(vg);
		nvgScissor(vg, 0, 0, box.size.x, box.size.y);
		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);

		// the 12 notes and the chord as a crystal
		auto P = [&](int pc, float rr) {
			float a = -M_PI / 2.f + pc * aw::kTau / 12.f;
			return Vec(c.x + rr * std::cos(a), c.y + rr * std::sin(a));
		};
		float rn = R * 0.9f;
		for (int pc = 0; pc < 12; pc++) {
			Vec q = P(pc, rn);
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, 0.9f);
			nvgFillColor(vg, nvgTransRGBA(awViolet, 120)); nvgFill(vg);
		}
		int sorted[kMaxVoices], m = 0;
		for (int pc = 0; pc < 12; pc++)
			for (int i = 0; i < n; i++) if (pcs[i] == pc) { sorted[m++] = pc; break; }
		if (m >= 2) {
			nvgBeginPath(vg);
			for (int i = 0; i < m; i++) { Vec q = P(sorted[i], rn); if (i == 0) nvgMoveTo(vg, q.x, q.y); else nvgLineTo(vg, q.x, q.y); }
			nvgClosePath(vg);
			nvgStrokeColor(vg, nvgTransRGBA(awMagenta, 70)); nvgStrokeWidth(vg, 0.7f); nvgStroke(vg);
		}
		for (int i = n - 1; i >= 0; i--) {
			Vec q = P(pcs[i], rn);
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, i == 0 ? 2.2f : 1.6f);
			nvgFillColor(vg, kVoiceCol[i]); nvgFill(vg);
		}

		// size from the full mandala of the root (so a blooming SPIRO grows instead of shrinking)
		Comp cs[aw::kCircles];
		{
			float be = p.bloom * (1.f - p.breath * 0.55f * (0.5f + 0.5f * std::sin(breathPh[0])));
			int nc = comps(p, be, 99.f, false, cs);
			int k = curve(cs, nc, th0, span, np, pts);
			float mr = 1e-3f;
			for (int i = 0; i < k; i++) mr = std::max(mr, pts[i].norm());
			fit += (1.f / mr - fit) * 0.15f;
		}

		for (int i = 0; i < n; i++) {
			float be = p.bloom * (1.f - p.breath * 0.55f * (0.5f + 0.5f * std::sin(breathPh[i])));
			int nc = comps(p, be, drawT[i], view == 1, cs);
			int k = curve(cs, nc, th0, span, np, pts);
			float sc = Rm * fit * (view == 2 ? 1.f - i * 0.12f : 1.f);
			path(vg, pts, k, c, sc, rots[i]);
			glow(vg, kVoiceCol[i], 2.2f, 30, 0.7f, view == 1 && i > 0 ? 120 : 220);
			if (view == 2) {
				// mirrored twin, drifting at the beat; octave rings (small = above, large = below)
				path(vg, pts, k, c, sc, rots[i] - mirrorTurn, true);
				glow(vg, kVoiceCol[i], 1.2f, (int) (40 * p.mirror), 0.5f, (int) (150 * p.mirror));
				if (p.rings > 0.01f) {
					path(vg, pts, k, c, sc * 0.5f, rots[i] * 2.f);
					glow(vg, kVoiceCol[i], 1.f, (int) (25 * p.rings), 0.4f, (int) (90 * p.rings));
					path(vg, pts, k, c, sc * 1.12f, rots[i] * 0.5f);
					glow(vg, kVoiceCol[i], 1.f, (int) (25 * p.rings), 0.4f, (int) (90 * p.rings));
				}
			}
			if (view == 1 && i == 0) {
				// the circles of the root turning slowly: the pen that draws
				float tht = driftTime * 0.5f, cr = std::cos(rots[0]), sr = std::sin(rots[0]);
				auto scr = [&](float mx, float my) { return Vec(c.x + (mx * cr + my * sr) * sc, c.y + (mx * sr - my * cr) * sc); };
				Comp ord[aw::kCircles];
				std::copy(cs, cs + nc, ord);
				std::sort(ord, ord + nc, [](const Comp& a, const Comp& b) { return std::abs(a.k) < std::abs(b.k); });
				float mx = 0.f, my = 0.f;
				for (int j = 0; j < nc; j++) {
					Vec q = scr(mx, my);
					nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, ord[j].a * sc);
					nvgStrokeColor(vg, nvgTransRGBA(awLilac, 70)); nvgStrokeWidth(vg, 0.5f); nvgStroke(vg);
					mx += ord[j].a * std::cos(ord[j].m * tht); my += ord[j].a * std::sin(ord[j].m * tht);
					Vec q2 = scr(mx, my);
					nvgBeginPath(vg); nvgMoveTo(vg, q.x, q.y); nvgLineTo(vg, q2.x, q2.y);
					nvgStrokeColor(vg, nvgTransRGBA(awPink, 150)); nvgStroke(vg);
				}
				Vec t = scr(mx, my);
				nvgBeginPath(vg); nvgCircle(vg, t.x, t.y, 1.6f);
				nvgFillColor(vg, awMagenta); nvgFill(vg);
			}
		}
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);

		// chord and view names, inside the round screen (top: view, bottom: chord)
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 190));
			nvgText(vg, c.x, c.y - R * 0.78f, kViewNames[view], NULL);
			nvgFillColor(vg, nvgTransRGBA(awPink, 230));
			std::string name = std::string(kNoteNames[root]) + " " + kChords[chord].name;
			nvgText(vg, c.x, c.y + R * 0.78f, name.c_str(), NULL);
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};


// ---------------------------------------------------------------- panel layout (24 HP)
// The knobs of FORM (left) and SPACE (right) sit on a wheel around the round screen,
// like the petals of a mandala. Angles from the top, clockwise.
static const float kCx = 60.96f, kCy = 50.5f, kScreenR = 32.f, kWheelR = 42.f;
static const float kFormDeg[5] = {-40.f, -67.f, -94.f, -121.f, -148.f};   // PETALS BLOOM SPIN DRIFT SOFT
static const float kSpaceDeg[5] = {40.f, 67.f, 94.f, 121.f, 148.f};      // ORBIT WIDTH SPREAD BREATH BINAURAL
static Vec wheel(float deg, float r) {
	float a = deg * (float) M_PI / 180.f;
	return Vec(kCx + r * std::sin(a), kCy - r * std::cos(a));
}
// bottom row: three groups of small controls, then the jacks
static const float kRowY = 104.f;
static const float kChordX[3] = {10.5f, 22.3f, 34.1f};
static const float kMandX[3] = {88.3f, 100.2f, 112.1f};
static const float kJackY = 117.8f;
static const float kInX[5] = {7.6f, 18.6f, 29.6f, 40.6f, 51.6f};
static const float kOutX[5] = {69.4f, 80.4f, 91.4f, 102.4f, 113.4f};

struct StellarMandalaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);

		// title with air (wide letter spacing), at the same height as every module
		awTitle(vg, font, kCx, "STELLAR MANDALA", 0.25f);

		// the wheel: two faint arcs (FORM left, SPACE right) behind the knobs
		Vec c = mm2px(Vec(kCx, kCy));
		float r = mm2px(kWheelR);
		const NVGcolor arcCol[2] = {awViolet, awLavender};
		for (int side = 0; side < 2; side++) {
			// nanovg angles: 0 = right, clockwise; our 0 = top
			float a0 = (side == 0 ? -150.f : 30.f) - 90.f, a1 = (side == 0 ? -30.f : 150.f) - 90.f;
			nvgBeginPath(vg);
			nvgArc(vg, c.x, c.y, r, a0 * (float) M_PI / 180.f, a1 * (float) M_PI / 180.f, NVG_CW);
			nvgStrokeColor(vg, nvgTransRGBA(arcCol[side], 90));
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
		}
		const char* formL[5] = {"PETALS", "BLOOM", "SPIN", "DRIFT", "SOFT"};
		const char* spaceL[5] = {"ORBIT", "WIDTH", "SPREAD", "BREATH", "BINAURAL"};
		for (int i = 0; i < 5; i++) {
			for (int side = 0; side < 2; side++) {
				float deg = side == 0 ? kFormDeg[i] : kSpaceDeg[i];
				Vec k = wheel(deg, kWheelR), p;
				if (i == 4) p = Vec(k.x + (side == 0 ? -6.4f : 6.4f), k.y);   // the lowest two: beside the knob
				else p = wheel(deg, kWheelR + 6.6f);                            // the others: outwards
				awText(vg, font, 7.2f, label, p, side == 0 ? formL[i] : spaceL[i], side == 0 ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT);
			}
		}

		// view switch (top left) and tune (top right)
		awText(vg, font, 6.6f, label, Vec(8.8f, 14.4f), "TRACE", NVG_ALIGN_LEFT);
		awText(vg, font, 6.6f, label, Vec(8.8f, 17.6f), "SPIRO", NVG_ALIGN_LEFT);
		awText(vg, font, 6.6f, label, Vec(8.8f, 20.8f), "MANDALA", NVG_ALIGN_LEFT);
		awText(vg, font, 6.4f, label, Vec(113.5f, 17.0f), "TUNE");

		// bottom groups
		const float ly = kRowY - 5.4f;
		awGroupBox(vg, font, 2.2f, 95.4f, 40.2f, 13.4f, "CHORD", awLilac);
		const char* chordL[3] = {"TYPE", "INVERT", "VOICING"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.4f, label, Vec(kChordX[i], ly), chordL[i]);
		awGroupBox(vg, font, 44.2f, 95.4f, 34.6f, 13.4f, "SPIRO", awMagenta);
		awText(vg, font, 6.4f, label, Vec(51.6f, ly), "DRAW");
		awText(vg, font, 6.4f, label, Vec(62.0f, ly), "LOOP");
		awText(vg, font, 6.4f, label, Vec(72.0f, ly - 0.2f), "TRIG");
		awGroupBox(vg, font, 80.6f, 95.4f, 39.1f, 13.4f, "MANDALA", awPink);
		const char* mandL[3] = {"MIRROR", "RINGS", "BEAT"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.4f, label, Vec(kMandX[i], ly), mandL[i]);

		// jacks
		const float jy = kJackY - 6.3f;
		const char* inL[5] = {"V/OCT", "CHORD", "PETALS", "BLOOM", "ORBIT"};
		for (int i = 0; i < 5; i++) awText(vg, font, 6.2f, label, Vec(kInX[i], jy), inL[i]);
		const char* outL[5] = {"PITCH", "VOICE L", "VOICE R", "MIX L", "MIX R"};
		for (int i = 0; i < 5; i++) awText(vg, font, 6.2f, out, Vec(kOutX[i], jy), outL[i]);

		awBrand(vg, font, kCx);
	}
};

struct StellarMandalaWidget : ModuleWidget {
	StellarMandalaWidget(StellarMandala* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/StellarMandala.svg")));

		awAddScrews(this);

		MandalaDisplay* display = createWidget<MandalaDisplay>(mm2px(Vec(kCx - kScreenR, kCy - kScreenR)));
		display->box.size = mm2px(Vec(2.f * kScreenR, 2.f * kScreenR));
		display->module = module;
		addChild(display);

		StellarMandalaLabels* labels = createWidget<StellarMandalaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(5.6f, 17.6f)), module, StellarMandala::VIEW_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(113.5f, 22.4f)), module, StellarMandala::TUNE_PARAM));

		const int formP[5] = {StellarMandala::PETALS_PARAM, StellarMandala::BLOOM_PARAM, StellarMandala::SPIN_PARAM, StellarMandala::DRIFT_PARAM, StellarMandala::SOFT_PARAM};
		const int spaceP[5] = {StellarMandala::ORBIT_PARAM, StellarMandala::WIDTH_PARAM, StellarMandala::SPREAD_PARAM, StellarMandala::BREATH_PARAM, StellarMandala::BINAURAL_PARAM};
		for (int i = 0; i < 5; i++) {
			addParam(createParamCentered<AwKnob>(mm2px(wheel(kFormDeg[i], kWheelR)), module, formP[i]));
			addParam(createParamCentered<AwKnob>(mm2px(wheel(kSpaceDeg[i], kWheelR)), module, spaceP[i]));
		}

		const int chordP[3] = {StellarMandala::CHORD_PARAM, StellarMandala::INVERT_PARAM, StellarMandala::VOICING_PARAM};
		for (int i = 0; i < 3; i++) addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kChordX[i], kRowY)), module, chordP[i]));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(51.6f, kRowY)), module, StellarMandala::DRAW_PARAM));
		addParam(createParamCentered<AwToggle>(mm2px(Vec(62.0f, kRowY)), module, StellarMandala::LOOP_PARAM));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(72.0f, kRowY + 0.2f)), module, StellarMandala::TRIG_INPUT));
		const int mandP[3] = {StellarMandala::MIRROR_PARAM, StellarMandala::RINGS_PARAM, StellarMandala::BEAT_PARAM};
		for (int i = 0; i < 3; i++) addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kMandX[i], kRowY)), module, mandP[i]));

		const int ins[5] = {StellarMandala::VOCT_INPUT, StellarMandala::CHORD_INPUT, StellarMandala::PETALS_INPUT, StellarMandala::BLOOM_INPUT, StellarMandala::ORBIT_INPUT};
		for (int i = 0; i < 5; i++) addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[i], kJackY)), module, ins[i]));
		const int outs[5] = {StellarMandala::PITCH_OUTPUT, StellarMandala::VOICES_L_OUTPUT, StellarMandala::VOICES_R_OUTPUT, StellarMandala::MIX_L_OUTPUT, StellarMandala::MIX_R_OUTPUT};
		for (int i = 0; i < 5; i++) addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[i], kJackY)), module, outs[i]));
	}
};

Model* modelStellarMandala = createModel<StellarMandala, StellarMandalaWidget>("StellarMandala");
