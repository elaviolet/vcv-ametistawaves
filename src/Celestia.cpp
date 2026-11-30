// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Celestia: a chord progression sequencer. Each clock tick counts a beat; after BEATS beats
// the next chord of the progression comes. ROOT is the chord root (1 V/oct), CHORD is the
// chord type on the same CV scale as the CHORD input of Stellar Mandala, TRIG fires on
// every new chord. VARY sometimes replaces a chord with a relative one (a third above or
// below) or with a suspended colour, always inside the scale.
#include "plugin.hpp"
#include "dsp/CelestiaHarmony.hpp"

// Planet tones after Hans Cousto (orbital periods raised by octaves), by key.
// 0 where no planet falls on the key; those keys follow the Earth year (C# = 136.10 Hz).
static const float kPlanetHz[12] = {0.f, 136.10f, 144.72f, 0.f, 0.f, 172.06f, 183.58f, 194.18f, 210.42f, 221.23f, 0.f, 126.22f};
static const char* const kPlanetName[12] = {"", "EARTH YEAR", "MARS", "", "", "PLATONIC YEAR", "JUPITER", "EARTH DAY", "MOON", "VENUS", "", "SUN"};

// volts to add to a key so its root sounds at the planet tone (or on the Earth-year grid)
static float cosmicOffset(int key) {
	float f = kPlanetHz[key] > 0.f ? kPlanetHz[key] : 136.10f;
	int ref = kPlanetHz[key] > 0.f ? key : 1;
	// relative to the A = 432 Hz grid of Stellar Mandala (its default reference)
	float v = std::log2(f / (dsp::FREQ_C4 * 432.f / 440.f)) - ref / 12.f;
	return v - std::round(v);
}

struct Celestia : Module {
	enum ParamId { KEY_PARAM, PROG_PARAM, COLOR_PARAM, BEATS_PARAM, VARY_PARAM, OCTAVE_PARAM, PARAMS_LEN };
	enum InputId { CLOCK_INPUT, RESET_INPUT, PROG_INPUT, INPUTS_LEN };
	enum OutputId { ROOT_OUTPUT, CHORD_OUTPUT, TRIG_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	dsp::SchmittTrigger clockTrig, resetTrig;
	dsp::PulseGenerator trigPulse;
	int pos = 0, beat = 0;
	// the chord that is sounding (after VARY)
	int curDeg = 0, curType = CH_MAJ;
	bool varied = false;
	// shared with the display
	int key = 0, mood = 0, prog = 0, colour = 0;
	float flash = 0.f;
	bool cosmic = false;

	Celestia() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> keys(kNoteNames, kNoteNames + 12);
		for (int i = 0; i < 12; i++) if (kPlanetName[i][0]) keys[i] += std::string(" (") + kPlanetName[i] + ")";
		configSwitch(KEY_PARAM, 0.f, 11.f, 0.f, "Key", keys);
		std::vector<std::string> progs;
		for (int i = 0; i < aw::kNumProgs; i++) progs.push_back(aw::kProgs[i].name);
		configSwitch(PROG_PARAM, 0.f, (float) (aw::kNumProgs - 1), 0.f, "Progression", progs);
		configSwitch(COLOR_PARAM, 0.f, 2.f, 0.f, "Colour of the chords", {"Classic: triads", "Seventh chords", "Ethereal: ninths, suspended, lydian"});
		configParam(BEATS_PARAM, 1.f, 16.f, 4.f, "Beats per chord (clock ticks)");
		paramQuantities[BEATS_PARAM]->snapEnabled = true;
		configParam(VARY_PARAM, 0.f, 1.f, 0.f, "Vary (chance that a chord is replaced by a relative one)", "%", 0.f, 100.f);
		configParam(OCTAVE_PARAM, -2.f, 2.f, 0.f, "Octave");
		paramQuantities[OCTAVE_PARAM]->snapEnabled = true;
		configInput(CLOCK_INPUT, "Clock");
		configInput(RESET_INPUT, "Reset (back to the first chord)");
		configInput(PROG_INPUT, "Progression CV (0–10 V across all progressions)");
		configOutput(ROOT_OUTPUT, "Chord root (1 V/oct, to V/OCT of Stellar Mandala)");
		configOutput(CHORD_OUTPUT, "Chord type (to CHORD of Stellar Mandala)");
		configOutput(TRIG_OUTPUT, "Trigger on every new chord");
		mood = aw::kProgs[prog].mode;
		pickChord();
	}

	const aw::Progression& progression() const { return aw::kProgs[prog]; }

	void pickChord() {
		const aw::Progression& P = progression();
		int d = P.deg[pos % P.len];
		int style = colour;
		varied = false;
		float vary = params[VARY_PARAM].getValue();
		if (vary > 0.f && random::uniform() < vary) {
			varied = true;
			switch (random::u32() % 3) {
				case 0: d += 2; break;            // a third above (I -> iii)
				case 1: d += 5; break;            // a third below (I -> vi)
				default: style = aw::COL_SUS; break;
			}
		}
		curDeg = ((d % 7) + 7) % 7;
		curType = aw::chordFor(mood, curDeg, style);
	}

	void advance() {
		pos = (pos + 1) % progression().len;
		pickChord();
		trigPulse.trigger(1e-3f);
		flash = 1.f;
	}

	void process(const ProcessArgs& args) override {
		key = (int) params[KEY_PARAM].getValue();
		int newColour = (int) params[COLOR_PARAM].getValue();
		int newProg = clamp((int) std::round(params[PROG_PARAM].getValue() + inputs[PROG_INPUT].getVoltage() * (aw::kNumProgs - 1) / 10.f), 0, aw::kNumProgs - 1);
		if (newProg != prog || newColour != colour) {
			prog = newProg; colour = newColour;
			mood = aw::kProgs[prog].mode;
			pos %= progression().len;
			pickChord();
		}
		if (resetTrig.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) {
			pos = 0; beat = 0;
			pickChord();
			trigPulse.trigger(1e-3f);
			flash = 1.f;
		}
		if (clockTrig.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f)) {
			int beats = (int) params[BEATS_PARAM].getValue();
			if (++beat >= beats) { beat = 0; advance(); }
		}

		// root around the key: degrees above the fifth go below, so the bass moves little
		int rel = aw::degreeSemis(mood, curDeg);
		if (rel > 6) rel -= 12;
		float root = (key + rel) / 12.f + params[OCTAVE_PARAM].getValue();
		if (cosmic) root += cosmicOffset(key);
		outputs[ROOT_OUTPUT].setVoltage(root);
		outputs[CHORD_OUTPUT].setVoltage(curType * 10.f / (kNumChords - 1));
		outputs[TRIG_OUTPUT].setVoltage(trigPulse.process(args.sampleTime) ? 10.f : 0.f);
		flash = std::max(0.f, flash - args.sampleTime * 3.f);
	}

	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "pos", json_integer(pos));
		json_object_set_new(r, "cosmic", json_boolean(cosmic));
		return r;
	}
	void dataFromJson(json_t* r) override {
		if (json_t* p = json_object_get(r, "pos")) pos = (int) json_integer_value(p);
		if (json_t* c = json_object_get(r, "cosmic")) cosmic = json_boolean_value(c);
	}
};

// ---------------------------------------------------------------- display: the circle of fifths

static const float kCeW = 71.12f, kCeC = 35.56f;
static const float kScrCy = 38.5f, kScrR = 23.5f;

// just ratios of the semitones above a root, as fractions
static const int kJustNum[12] = {1, 16, 9, 6, 5, 4, 45, 3, 8, 5, 9, 15};
static const int kJustDen[12] = {1, 15, 8, 5, 4, 3, 32, 2, 5, 3, 5, 8};

static int gcdi(int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a < 0 ? -a : a; }

// the chord as whole numbers in pure intonation: MAJ = 4:5:6, MIN = 10:12:15, 7 = 36:45:54:64 ...
static int chordIntegers(int type, int* out) {
	// stacked fifths and fourths: pure fifths (3:2) and fourths (4:3), not the semitone table
	if (type == CH_FIFTHS) { out[0] = 8; out[1] = 12; out[2] = 18; out[3] = 27; return 4; }
	if (type == CH_QUARTAL) { out[0] = 27; out[1] = 36; out[2] = 48; out[3] = 64; return 4; }
	const ChordType& ch = kChords[type];
	int lcm = 1;
	for (int i = 0; i < ch.n; i++) { int d = kJustDen[ch.iv[i] % 12]; lcm = lcm / gcdi(lcm, d) * d; }
	int g = 0;
	for (int i = 0; i < ch.n; i++) {
		int sem = ch.iv[i] % 12, oct = ch.iv[i] / 12;
		out[i] = kJustNum[sem] * (lcm / kJustDen[sem]) << oct;
		g = gcdi(g, out[i]);
	}
	for (int i = 0; i < ch.n; i++) out[i] /= std::max(g, 1);
	return ch.n;
}

struct CelestiaDisplay : TransparentWidget {
	Celestia* module = nullptr;
	double last = -1.0;
	int shownType = -1, shownDeg = -1, prevType = CH_MAJ;
	float fade = 1.f, spin = 0.f, twinkle = 0.f;

	// the chord as a harmonograph: each note against the root as two damped pendulums
	// (lateral motion: X swings at the note, Y at the root), in pure ratios, so every
	// figure closes on itself; wide intervals are folded into the octave for the drawing
	void chordFigure(NVGcontext* vg, Vec c, float R, int type, NVGcolor col, int alpha, float width, int points, float cycles, float phase) {
		int ns[5];
		int n = chordIntegers(type, ns);
		if (n < 2) {
			nvgBeginPath(vg); nvgEllipse(vg, c.x, c.y, R * 0.7f, R * 0.7f);
			nvgStrokeColor(vg, nvgTransRGBA(col, alpha)); nvgStrokeWidth(vg, width); nvgStroke(vg);
			return;
		}
		const float k = 2.2f / cycles;   // damping: the last swing is about a ninth of the first
		for (int v = 1; v < n; v++) {
			float r = (float) ns[v] / ns[0];
			while (r >= 2.f) r *= 0.5f;
			nvgBeginPath(vg);
			for (int i = 0; i <= points; i++) {
				float u = cycles * i / points;
				float d = std::exp(-k * u);
				float a = 2.f * (float) M_PI * u;
				float x = std::sin(r * a + phase) * d;
				float y = std::sin(a + 0.5f * (float) M_PI) * d;
				if (i == 0) nvgMoveTo(vg, c.x + x * R, c.y - y * R);
				else nvgLineTo(vg, c.x + x * R, c.y - y * R);
			}
			nvgStrokeColor(vg, nvgTransRGBA(col, alpha)); nvgStrokeWidth(vg, width); nvgStroke(vg);
		}
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = last < 0 ? 0.f : (float) std::min(0.1, now - last);
		last = now;
		const Vec c = box.size.div(2.f);
		const float R = box.size.x * 0.5f;
		int key = 9, mood = aw::MODE_AEOLIAN, prog = 4, pos = 0, curDeg = 0, curType = CH_MIN;
		float flash = 0.f;
		if (module) {
			key = module->key; mood = module->mood; prog = module->prog; pos = module->pos;
			curDeg = module->curDeg; curType = module->curType; flash = module->flash;
		}
		const aw::Progression& P = aw::kProgs[prog];
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");

		// a new chord: the previous figure dissolves into the new one
		if (curType != shownType || curDeg != shownDeg) {
			if (shownType >= 0) { prevType = shownType; fade = 0.f; }
			shownType = curType; shownDeg = curDeg;
		}
		fade = std::min(1.f, fade + dt / 1.2f);
		twinkle += dt;
		spin += dt * 0.04f;   // slow phase: the figure breathes but its shape stays

		auto at = [&](int pc, float rr) {
			int f = (pc * 7) % 12;
			float a = -M_PI / 2.f + f * 2.f * M_PI / 12.f;
			return Vec(c.x + rr * std::cos(a), c.y + rr * std::sin(a));
		};
		const float rDot = R * 0.7f, rName = R * 0.9f;

		for (int pc = 0; pc < 12; pc++) {
			bool inKey = aw::inScale(mood, pc - key);
			if (font) {
				Vec t = at(pc, rName);
				nvgFontFaceId(vg, font->handle); nvgFontSize(vg, 6.2f); nvgTextLetterSpacing(vg, 0.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, nvgTransRGBA(awLavender, inKey ? 210 : 70));
				nvgText(vg, t.x, t.y, kNoteNames[pc], NULL);
			}
		}

		// the progression as a polygon between the chord roots
		nvgBeginPath(vg);
		for (int i = 0; i < P.len; i++) {
			Vec q = at((key + aw::degreeSemis(mood, P.deg[i])) % 12, rDot);
			if (i == 0) nvgMoveTo(vg, q.x, q.y); else nvgLineTo(vg, q.x, q.y);
		}
		nvgClosePath(vg);
		nvgFillColor(vg, nvgTransRGBA(awMagenta, 14)); nvgFill(vg);
		nvgStrokeColor(vg, nvgTransRGBA(awMagenta, 110)); nvgStrokeWidth(vg, 0.7f); nvgLineJoin(vg, NVG_ROUND); nvgStroke(vg);

		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);
		// the chords of the progression as celestial bodies by their function:
		// tonic = Earth, dominant = Sun, subdominant = Moon, the others small stars
		for (int i = 0; i < P.len; i++) {
			bool cur = (i == pos % P.len);
			int d = ((P.deg[i] % 7) + 7) % 7;
			Vec q = at((key + aw::degreeSemis(mood, d)) % 12, rDot);
			float tw = 0.5f + 0.5f * std::sin(twinkle * (1.7f + 0.37f * i) + 1.3f * i);
			float L = (cur ? 4.2f + 1.5f * flash : 2.6f) * (0.9f + 0.15f * tw);
			NVGcolor col = cur ? awMagenta : awLavender;
			int al = cur ? 255 : (int) (130 + 100 * tw);
			NVGpaint g = nvgRadialGradient(vg, q.x, q.y, 0, L * 1.9f, nvgTransRGBA(awMagenta, cur ? 140 : 50), nvgTransRGBA(awMagenta, 0));
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, L * 1.9f); nvgFillPaint(vg, g); nvgFill(vg);
			nvgStrokeWidth(vg, cur ? 1.0f : 0.8f);
			nvgStrokeColor(vg, nvgTransRGBA(col, al));
			nvgFillColor(vg, nvgTransRGBA(col, al));
			if (d == 0) {             // Earth: circle with a cross
				nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, L * 0.8f); nvgStroke(vg);
				nvgBeginPath(vg);
				nvgMoveTo(vg, q.x - L * 0.8f, q.y); nvgLineTo(vg, q.x + L * 0.8f, q.y);
				nvgMoveTo(vg, q.x, q.y - L * 0.8f); nvgLineTo(vg, q.x, q.y + L * 0.8f);
				nvgStroke(vg);
			}
			else if (d == 4) {        // Sun: circle with a point and rays
				nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, L * 0.6f); nvgStroke(vg);
				nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, L * 0.14f); nvgFill(vg);
				nvgBeginPath(vg);
				for (int k = 0; k < 8; k++) {
					float an = k * (float) M_PI / 4.f + twinkle * 0.3f;
					nvgMoveTo(vg, q.x + std::cos(an) * L * 0.85f, q.y + std::sin(an) * L * 0.85f);
					nvgLineTo(vg, q.x + std::cos(an) * L * 1.2f, q.y + std::sin(an) * L * 1.2f);
				}
				nvgStroke(vg);
			}
			else if (d == 3) {        // Moon: crescent
				nvgBeginPath(vg);
				nvgArc(vg, q.x, q.y, L * 0.8f, (float) M_PI * 0.5f, (float) M_PI * 1.5f, NVG_CW);
				nvgBezierTo(vg, q.x - L * 0.25f, q.y - L * 0.45f, q.x - L * 0.25f, q.y + L * 0.45f, q.x, q.y + L * 0.8f);
				nvgClosePath(vg); nvgFill(vg);
			}
			else {                    // the other degrees: four-pointed stars
				float w = L * 0.2f, l = L * 0.85f;
				nvgBeginPath(vg);
				nvgMoveTo(vg, q.x, q.y - l); nvgLineTo(vg, q.x + w, q.y - w); nvgLineTo(vg, q.x + l, q.y);
				nvgLineTo(vg, q.x + w, q.y + w); nvgLineTo(vg, q.x, q.y + l); nvgLineTo(vg, q.x - w, q.y + w);
				nvgLineTo(vg, q.x - l, q.y); nvgLineTo(vg, q.x - w, q.y - w); nvgClosePath(vg);
				nvgFill(vg);
			}
		}
		// the variation (a chord away from the polygon) shown where it sounds
		{
			Vec q = at((key + aw::degreeSemis(mood, curDeg)) % 12, rDot);
			float rg = 9.f + 4.f * flash;
			NVGpaint g = nvgRadialGradient(vg, q.x, q.y, 0, rg, nvgTransRGBA(awMagenta, (int) (90 + 120 * flash)), nvgTransRGBA(awMagenta, 0));
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, rg); nvgFillPaint(vg, g); nvgFill(vg);
		}

		// the chord that sounds, large in the centre; the previous one dissolving behind it
		const Vec fc = Vec(c.x, c.y - R * 0.08f);
		const float fr = R * 0.4f;
		if (fade < 1.f) chordFigure(vg, fc, fr * (1.f + 0.15f * fade), prevType, awViolet, (int) (170 * (1.f - fade)), 0.5f, 2400, 24.f, 0.6f + spin);
		chordFigure(vg, fc, fr * (0.85f + 0.15f * fade), curType, awMagenta, (int) (50 + 150 * fade), 0.5f, 2400, 24.f, 0.6f + spin);
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);

		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			char rn[8];
			aw::roman(mood, curDeg, rn);
			std::string name = std::string(rn) + "  " + kNoteNames[(key + aw::degreeSemis(mood, curDeg)) % 12] + " " + kChords[curType].name;
			nvgFontSize(vg, 8.6f); nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, awMagenta);
			nvgText(vg, c.x, c.y + R * 0.47f, name.c_str(), NULL);
			int ns[5];
			int n = chordIntegers(curType, ns);
			std::string ratio;
			for (int i = 0; i < n; i++) { if (i) ratio += " : "; ratio += std::to_string(ns[i]); }
			nvgFontSize(vg, 5.8f); nvgTextLetterSpacing(vg, 0.4f);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 200));
			nvgText(vg, c.x, c.y + R * 0.6f, ratio.c_str(), NULL);
			std::string pl = std::string(P.name) + "  -  " + aw::kModeName[mood];
			nvgFontSize(vg, 5.0f); nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, nvgTransRGBA(awViolet, 220));
			nvgText(vg, c.x, c.y + R * 0.7f, pl.c_str(), NULL);
			if (module && module->cosmic) {
				char buf[40];
				if (kPlanetHz[key] > 0.f) snprintf(buf, sizeof(buf), "%s  %.2f Hz", kPlanetName[key], kPlanetHz[key]);
				else snprintf(buf, sizeof(buf), "EARTH YEAR TUNING");
				nvgFontSize(vg, 5.2f); nvgTextLetterSpacing(vg, 0.6f);
				nvgFillColor(vg, nvgTransRGBA(awMagenta, 200));
				nvgText(vg, c.x, c.y - R * 0.6f, buf, NULL);
			}
		}
	}
};

// ---------------------------------------------------------------- panel (14 HP)

static const float kRowY = 76.6f, kMotY = 99.8f, kJackY = 117.8f;
static const float kMotX[3] = {13.6f, 35.56f, 57.5f};
static const float kInX[3] = {7.6f, 18.4f, 29.2f};
static const float kOutX[3] = {41.8f, 52.6f, 63.4f};

struct CelestiaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);
		awTitle(vg, font, kCeC, "CELESTIA", 0.25f);
		awText(vg, font, 7.2f, label, Vec(10.4f, kRowY - 6.6f), "KEY");
		awText(vg, font, 7.2f, label, Vec(kCeC, kRowY - 9.0f), "PROGRESSION");
		const char* colL[3] = {"CLASSIC", "SEVENTH", "ETHEREAL"};
		for (int i = 0; i < 3; i++) awText(vg, font, 5.8f, label, Vec(57.4f, kRowY - 3.2f + 3.2f * i), colL[i], NVG_ALIGN_LEFT);
		awGroupBox(vg, font, 2.2f, 87.8f, kCeW - 4.4f, 19.4f, "MOTION", awMagenta);
		const char* motL[3] = {"BEATS", "VARY", "OCTAVE"};
		for (int i = 0; i < 3; i++) awText(vg, font, 7.2f, label, Vec(kMotX[i], kMotY - 6.9f), motL[i]);
		const char* inL[3] = {"CLOCK", "RESET", "PROG"};
		const char* outL[3] = {"ROOT", "CHORD", "TRIG"};
		for (int i = 0; i < 3; i++) {
			awText(vg, font, 6.2f, label, Vec(kInX[i], kJackY - 6.3f), inL[i]);
			awText(vg, font, 6.2f, out, Vec(kOutX[i], kJackY - 6.3f), outL[i]);
		}
		awBrand(vg, font, kCeC);
	}
};

struct CelestiaWidget : ModuleWidget {
	CelestiaWidget(Celestia* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Celestia.svg")));
		awAddScrews(this);
		CelestiaDisplay* d = createWidget<CelestiaDisplay>(mm2px(Vec(kCeC - kScrR, kScrCy - kScrR)));
		d->box.size = mm2px(Vec(2.f * kScrR, 2.f * kScrR));
		d->module = module;
		addChild(d);
		CelestiaLabels* labels = createWidget<CelestiaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AwKnob>(mm2px(Vec(10.4f, kRowY)), module, Celestia::KEY_PARAM));
		addParam(createParamCentered<AwKnobLarge>(mm2px(Vec(kCeC, kRowY)), module, Celestia::PROG_PARAM));
		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(54.8f, kRowY)), module, Celestia::COLOR_PARAM));
		const int mp[3] = {Celestia::BEATS_PARAM, Celestia::VARY_PARAM, Celestia::OCTAVE_PARAM};
		for (int i = 0; i < 3; i++) addParam(createParamCentered<AwKnob>(mm2px(Vec(kMotX[i], kMotY)), module, mp[i]));
		const int ins[3] = {Celestia::CLOCK_INPUT, Celestia::RESET_INPUT, Celestia::PROG_INPUT};
		const int outs[3] = {Celestia::ROOT_OUTPUT, Celestia::CHORD_OUTPUT, Celestia::TRIG_OUTPUT};
		for (int i = 0; i < 3; i++) {
			addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[i], kJackY)), module, ins[i]));
			addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[i], kJackY)), module, outs[i]));
		}
	}

	void appendContextMenu(Menu* menu) override {
		Celestia* m = getModule<Celestia>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Cosmic tuning (planet tones, Cousto; with Stellar Mandala at A = 432)", "", &m->cosmic));
	}
};

Model* modelCelestia = createModel<Celestia, CelestiaWidget>("Celestia");
