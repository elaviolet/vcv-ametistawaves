// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Merkaba · a sacred geometry oscillator (DRAFT).
// A dot walks every line of a sacred figure in one unbroken path, once per period of the
// note (see dsp/SacredGeometry.hpp). What you hear is the figure's shadow: X goes to the
// left output, Y to the right, Z (depth) to its own output. The figure turns in space
// (SPIN, AXIS): the note stays the same, the colour and the space of the sound change.
// GENESIS: Vesica → Seed → Egg → Flower → Fruit → Metatron → Merkaba, each figure
// melting into the next (the sequence as Drunvalo Melchizedek popularised it).
// Not yet: anti-aliasing (corners can alias on high notes), polyphony.
#include "plugin.hpp"
#include "dsp/SacredGeometry.hpp"
#include <cmath>

using aw::sacred::Library;
using aw::sacred::Table;

static const float kA432 = -0.026466f;   // log2(432 / 440)
static const float kBaseHz = 261.6256f;  // C4 = 0 V
static const float kOutVolts = 5.f;      // the figure fits in ±5 V
static const float kMaxSpin = 0.5f;      // turns per second at SPIN fully right (or left: backward)
static const int kMaxSmooth = 180;       // SMOOTH fully up averages 2 × 180 + 1 points of 4096 (rounder corners)
static const float kFadeS = 0.05f;       // a new figure fades in over 50 ms, so changing shape never clicks
static const int kBlock = 16;
static const int kMaxNumber = 33;      // NUMBER goes up to the master number 33            // controls and rotation are read every 16 samples

// what the dot is walking: one figure, or a moment of the Genesis sequence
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

// one point of the shape at phase 0…1; w = SMOOTH window (fractional: no steps while turning the knob)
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

// quaternion turned into a rotation matrix (row-major)
static void quatToMat(const float q[4], float m[9]) {
	float w = q[0], x = q[1], y = q[2], z = q[3];
	m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - w * z); m[2] = 2 * (x * z + w * y);
	m[3] = 2 * (x * y + w * z); m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z - w * x);
	m[6] = 2 * (x * z - w * y); m[7] = 2 * (y * z + w * x); m[8] = 1 - 2 * (x * x + y * y);
}

// the FIGURE knob shows the figure's name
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

struct Merkaba : Module {
	enum ParamId { FIGURE_PARAM, NEXT_PARAM, GENESIS_PARAM, TUNE_PARAM, SPIN_PARAM, AXIS_PARAM, SMOOTH_PARAM, NUMBER_PARAM, PARAMS_LEN };
	enum InputId { VOCT_INPUT, RESET_INPUT, FIGURE_INPUT, GENESIS_INPUT, SPIN_INPUT, AXIS_INPUT, SMOOTH_INPUT, NUMBER_INPUT, INPUTS_LEN };
	enum OutputId { L_OUTPUT, R_OUTPUT, DEPTH_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	bool a432 = true;

	// the last thing touched decides what plays: the FIGURE button (or its CV) plays the chosen figure,
	// turning GENESIS (or moving its CV) plays the Genesis sequence
	bool genesisMode = false;
	float lastGenesis = 0.f, lastGenesisCv = 0.f, lastFigureCv = 0.f;
	dsp::BooleanTrigger nextTrig;

	// sound state
	double phase = 0.0;
	GeoShape cur, old;
	float fade = 1.f;            // 0 → 1 while the new figure fades in
	float smoothW = 0.f;         // SMOOTH window, slewed
	float q[4] = {1.f, 0.f, 0.f, 0.f};
	float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
	float freq = kBaseHz;
	int counter = 0;
	dsp::SchmittTrigger resetTrig;

	Merkaba() {
		const int n = (int) Library::get().tables.size();
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<FigureQuantity>(FIGURE_PARAM, 0.f, (float) (n - 1), 11.f, "Figure");
		paramQuantities[FIGURE_PARAM]->snapEnabled = true;   // no knob on the panel: the button below steps through the figures
		configButton(NEXT_PARAM, "Next figure");
		configParam(GENESIS_PARAM, 0.f, 6.f, 0.f, "Genesis (turn it to play the sequence: vesica, seed, egg, flower, fruit, Metatron, Merkaba)");
		configParam(TUNE_PARAM, -24.f, 24.f, 0.f, "Tune", " semitones");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;
		configParam(SPIN_PARAM, -1.f, 1.f, 0.1f, "Spin (turns per second; negative = the other way)", " Hz", 0.f, kMaxSpin);
		configParam(AXIS_PARAM, 0.f, 1.f, 0.35f, "Axis (0 % upright, 100 % flat)", "%", 0.f, 100.f);
		configParam(SMOOTH_PARAM, 0.f, 1.f, 0.f, "Smooth (rounds the corners: a softer sound)", "%", 0.f, 100.f);
		configParam<NumberQuantity>(NUMBER_PARAM, 0.f, (float) kMaxNumber, 0.f, "Number (turns of the figure on itself during each note: the harmonics move up by this many)");
		paramQuantities[NUMBER_PARAM]->snapEnabled = true;
		configInput(VOCT_INPUT, "V/oct (0 V = C4)");
		configInput(RESET_INPUT, "Reset (the dot starts the figure again: hard sync)");
		configInput(FIGURE_INPUT, "Figure CV (0–10 V steps through all the figures, from the one chosen with the button)");
		configInput(GENESIS_INPUT, "Genesis CV (0–10 V = the whole sequence)");
		configInput(SPIN_INPUT, "Spin CV (±5 V = full range)");
		configInput(AXIS_INPUT, "Axis CV (0–10 V = full range)");
		configInput(SMOOTH_INPUT, "Smooth CV (0–10 V = full range)");
		configInput(NUMBER_INPUT, "Number CV (0–10 V = 0…33, in whole steps)");
		configOutput(L_OUTPUT, "Left (X of the figure's shadow)");
		configOutput(R_OUTPUT, "Right (Y of the figure's shadow)");
		configOutput(DEPTH_OUTPUT, "Depth (Z: how near the dot is)");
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
		s.num = clamp((int) std::round(params[NUMBER_PARAM].getValue() + inputs[NUMBER_INPUT].getVoltage() * kMaxNumber / 10.f), 0, kMaxNumber);
		return s;
	}

	void controls(float sampleRate) {
		GeoShape s = readShape();
		// a new figure (or a change of mode) fades in; moving along Genesis is already smooth
		// (a new NUMBER fades in too: changing it mid-note would make the figure jump to another angle)
		if (s.genesis != cur.genesis || (!s.genesis && s.fig != cur.fig) || s.num != cur.num) {
			old = cur;
			fade = 0.f;
		}
		cur = s;

		float smooth = clamp(params[SMOOTH_PARAM].getValue() + inputs[SMOOTH_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		float target = smooth * smooth * kMaxSmooth;
		smoothW += (target - smoothW) * 0.05f;   // slewed: the window never jumps

		float pitch = inputs[VOCT_INPUT].getVoltage() + params[TUNE_PARAM].getValue() / 12.f;
		if (a432) pitch += kA432;   // reference A = 432 Hz (about -31.8 cents)
		freq = clamp(kBaseHz * dsp::exp2_taylor5(pitch), 0.1f, sampleRate * 0.45f);

		// turn the figure a little: axis between upright (y) and flat (x), slightly tilted
		float spin = clamp(params[SPIN_PARAM].getValue() + inputs[SPIN_INPUT].getVoltage() * 0.2f, -1.f, 1.f) * kMaxSpin;
		float axis = clamp(params[AXIS_PARAM].getValue() + inputs[AXIS_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		float ax = axis, ay = 1.f - axis, az = 0.15f, al = std::sqrt(ax * ax + ay * ay + az * az);
		float ang = 2.f * (float) M_PI * spin * kBlock / sampleRate;
		float sh = std::sin(ang * 0.5f), d[4] = {std::cos(ang * 0.5f), ax / al * sh, ay / al * sh, az / al * sh};
		float r[4] = {
			d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3],
			d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2],
			d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1],
			d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0]};
		float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
		for (int i = 0; i < 4; i++) q[i] = r[i] / rl;
		quatToMat(q, rot);
	}

	void process(const ProcessArgs& args) override {
		if (counter-- <= 0) { counter = kBlock - 1; controls(args.sampleRate); }
		if (resetTrig.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) phase = 0.0;

		phase += freq * args.sampleTime;
		phase -= std::floor(phase);

		float p[3];
		shapePoint(cur, phase, smoothW, p);
		if (fade < 1.f) {
			float o[3];
			shapePoint(old, phase, smoothW, o);
			for (int k = 0; k < 3; k++) p[k] = o[k] + (p[k] - o[k]) * fade;
			fade = std::min(1.f, fade + args.sampleTime / kFadeS);
		}
		float x = rot[0] * p[0] + rot[1] * p[1] + rot[2] * p[2];
		float y = rot[3] * p[0] + rot[4] * p[1] + rot[5] * p[2];
		float z = rot[6] * p[0] + rot[7] * p[1] + rot[8] * p[2];
		outputs[L_OUTPUT].setVoltage(kOutVolts * x);
		outputs[R_OUTPUT].setVoltage(kOutVolts * y);
		outputs[DEPTH_OUTPUT].setVoltage(kOutVolts * z);
	}

	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "a432", json_boolean(a432));
		json_object_set_new(r, "genesis", json_boolean(genesisMode));
		return r;
	}
	void dataFromJson(json_t* r) override {
		if (json_t* a = json_object_get(r, "a432")) a432 = json_boolean_value(a);
		if (json_t* g = json_object_get(r, "genesis")) genesisMode = json_boolean_value(g);
		lastGenesis = params[GENESIS_PARAM].getValue();   // loading a patch is not a turn of the knob
	}
};


// ---------------------------------------------------------------- panel layout (20 HP)
static const float kW = 101.6f, kCx = 50.8f;
static const float kScreenX = 17.8f, kScreenY = 12.f, kScreenS = 66.f;   // square XY screen
static const float kNumX = 8.6f, kNumY = 41.f, kNumCvY = 52.6f;               // NUMBER, left of the screen
static const float kKnobY = 88.f, kCvY = 99.6f, kJackY = 117.8f;
static const float kColX[6] = {9.4f, 26.f, 42.6f, 59.2f, 75.8f, 92.4f};    // FIGURE GENESIS TUNE SPIN AXIS SMOOTH

// the screen: the figure drawn as it sounds (front lines magenta, back lines violet)
struct MerkabaDisplay : TransparentWidget {
	Merkaba* module = nullptr;

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		float W = box.size.x, H = box.size.y, cx = W * 0.5f, cy = H * 0.5f, R = W * 0.4f;
		GeoShape s;
		float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, w = 0.f;
		if (module) { s = module->cur; for (int i = 0; i < 9; i++) m[i] = module->rot[i]; w = module->smoothW; }

		nvgSave(vg);
		nvgScissor(vg, 0, 0, W, H);
		const int N = 1024;
		float prev[3];
		float p[3];
		shapePoint(s, 0.0, w, p);
		for (int k = 0; k < 3; k++) prev[k] = m[k * 3] * p[0] + m[k * 3 + 1] * p[1] + m[k * 3 + 2] * p[2];
		nvgLineCap(vg, NVG_ROUND);
		nvgStrokeWidth(vg, 1.1f);
		for (int i = 1; i <= N; i++) {
			shapePoint(s, (double) (i % N) / N, w, p);
			float c[3];
			for (int k = 0; k < 3; k++) c[k] = m[k * 3] * p[0] + m[k * 3 + 1] * p[1] + m[k * 3 + 2] * p[2];
			float depth = 0.5f * (c[2] + prev[2]);   // −1 back … +1 front
			NVGcolor col = depth > 0.f ? awMagenta : awViolet;
			nvgBeginPath(vg);
			nvgMoveTo(vg, cx + prev[0] * R, cy - prev[1] * R);
			nvgLineTo(vg, cx + c[0] * R, cy - c[1] * R);
			nvgStrokeColor(vg, nvgTransRGBA(col, (unsigned char) (90 + 80 * (depth + 1.f))));
			nvgStroke(vg);
			for (int k = 0; k < 3; k++) prev[k] = c[k];
		}

		// mode on top, figure name at the bottom
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (font) {
			const Library& lib = Library::get();
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 190));
			std::string top = s.genesis ? "GENESIS" : lib.tables[s.fig].group;
			if (s.num > 0) top += " · " + std::to_string(s.num);
			nvgText(vg, cx, mm2px(3.6f), top.c_str(), NULL);
			std::string name;
			if (!s.genesis) name = lib.tables[s.fig].name;
			else {
				int i = std::min(5, (int) s.g);
				float f = genesisBlend(s.g - i);
				name = f <= 0.f ? lib.tables[lib.genesis[i]].name : f >= 1.f ? lib.tables[lib.genesis[i + 1]].name
					: lib.tables[lib.genesis[i]].name + " > " + lib.tables[lib.genesis[i + 1]].name;
			}
			nvgFillColor(vg, nvgTransRGBA(awPink, 230));
			nvgText(vg, cx, H - mm2px(3.6f), name.c_str(), NULL);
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
		awText(vg, font, 6.8f, label, Vec(kNumX, kNumY - 7.6f), "NUMBER");

		const char* knobL[6] = {"FIGURE", "GENESIS", "TUNE", "SPIN", "AXIS", "SMOOTH"};
		for (int i = 0; i < 6; i++) awText(vg, font, 6.8f, label, Vec(kColX[i], kKnobY - (i == 0 ? 5.6f : 7.6f)), knobL[i]);   // FIGURE is a button (smaller)

		const float jy = kJackY - 6.7f;
		awText(vg, font, 6.6f, label, Vec(kColX[0], jy), "V/OCT");
		awText(vg, font, 6.6f, label, Vec(kColX[1], jy), "RESET");
		const char* outL[3] = {"L", "R", "DEPTH"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.6f, out, Vec(kColX[3 + i], jy), outL[i]);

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


		addParam(createParamCentered<AwButton>(mm2px(Vec(kColX[0], kKnobY)), module, Merkaba::NEXT_PARAM));
		const int knobs[5] = {Merkaba::GENESIS_PARAM, Merkaba::TUNE_PARAM, Merkaba::SPIN_PARAM, Merkaba::AXIS_PARAM, Merkaba::SMOOTH_PARAM};
		for (int i = 0; i < 5; i++) addParam(createParamCentered<AwKnob>(mm2px(Vec(kColX[i + 1], kKnobY)), module, knobs[i]));

		// a CV input under every knob except TUNE (that one has V/OCT)
		const int cvCol[5] = {0, 1, 3, 4, 5};
		const int cvIn[5] = {Merkaba::FIGURE_INPUT, Merkaba::GENESIS_INPUT, Merkaba::SPIN_INPUT, Merkaba::AXIS_INPUT, Merkaba::SMOOTH_INPUT};
		for (int i = 0; i < 5; i++) addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kColX[cvCol[i]], kCvY)), module, cvIn[i]));

		addParam(createParamCentered<AwKnob>(mm2px(Vec(kNumX, kNumY)), module, Merkaba::NUMBER_PARAM));
		addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kNumX, kNumCvY)), module, Merkaba::NUMBER_INPUT));

		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kColX[0], kJackY)), module, Merkaba::VOCT_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kColX[1], kJackY)), module, Merkaba::RESET_INPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kColX[3], kJackY)), module, Merkaba::L_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kColX[4], kJackY)), module, Merkaba::R_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kColX[5], kJackY)), module, Merkaba::DEPTH_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Merkaba* m = getModule<Merkaba>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Tuning A = 432 Hz (off: A = 440 Hz)", "", &m->a432));
	}
};

Model* modelMerkaba = createModel<Merkaba, MerkabaWidget>("Merkaba");
