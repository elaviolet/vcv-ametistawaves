// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ametista · an ethereal shimmer reverb (see dsp/AmetistaReverb.hpp).
// Names: GEODE = size, GLOW = decay, DISTANCE = pre-delay, CLARITY = tone,
// MIST = density of the tail, HAZE = slow ensemble on the tail,
// CHIMES = glass bells, REFRACTION = their stereo spread, CRYSTALLIZE = freeze.
#include "plugin.hpp"
#include "dsp/AmetistaReverb.hpp"

static const char* const kIntervalNames[4] = {"OCTAVE", "FIFTH", "OCTAVE + FIFTH", "OCTAVE BELOW"};

struct Ametista : Module {
	enum ParamId {
		SHIMMER_PARAM, INTERVAL_PARAM, MIX_PARAM, CHIMES_PARAM, REFRACTION_PARAM,
		GEODE_PARAM, GLOW_PARAM, DISTANCE_PARAM, CLARITY_PARAM,
		BLOOM_PARAM, DRIFT_PARAM, MIST_PARAM, HAZE_PARAM,
		CRYSTALLIZE_PARAM,
		PARAMS_LEN
	};
	enum InputId { IN_L_INPUT, IN_R_INPUT, SHIMMER_INPUT, CHIMES_INPUT, MIST_INPUT, CRYSTALLIZE_INPUT, INPUTS_LEN };
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	aw::AmetistaReverb rev;
	aw::AmetistaParams p;
	int blockCount = 0;
	static const int kBlock = 32;
	float mixS = 0.5f;
	// shared with the display
	bool frozen = false;

	Ametista() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(SHIMMER_PARAM, 0.f, 1.f, 0.4f, "Shimmer (how much of the tail climbs)", "%", 0.f, 100.f);
		configSwitch(INTERVAL_PARAM, 0.f, 3.f, 0.f, "Shimmer interval", {"Octave", "Fifth", "Octave + fifth", "Octave below"});
		configParam(MIX_PARAM, 0.f, 1.f, 0.5f, "Mix", "%", 0.f, 100.f);
		configParam(CHIMES_PARAM, 0.f, 1.f, 0.35f, "Chimes (glass bells on the notes that come in)", "%", 0.f, 100.f);
		configParam(REFRACTION_PARAM, 0.f, 1.f, 0.7f, "Refraction (stereo spread of the chimes)", "%", 0.f, 100.f);
		configParam(GEODE_PARAM, 0.f, 1.f, 0.6f, "Geode (size of the space)", "%", 0.f, 100.f);
		configParam(GLOW_PARAM, 0.f, 1.f, 0.5f, "Glow (decay, RT60)", " s", 40.f / 0.6f, 0.6f);
		configParam(DISTANCE_PARAM, 0.f, 1.f, 0.1f, "Distance (pre-delay)", " ms", 0.f, 500.f);
		configParam(CLARITY_PARAM, 0.f, 1.f, 0.6f, "Clarity (dark ... bright)", " Hz", 16000.f / 1500.f, 1500.f);
		configParam(BLOOM_PARAM, 0.f, 1.f, 0.3f, "Bloom (the tail grows slowly)", "%", 0.f, 100.f);
		configParam(DRIFT_PARAM, 0.f, 1.f, 0.3f, "Drift (movement in the tail)", "%", 0.f, 100.f);
		configParam(MIST_PARAM, 0.f, 1.f, 0.5f, "Mist (density of the tail)", "%", 0.f, 100.f);
		configParam(HAZE_PARAM, 0.f, 1.f, 0.4f, "Haze (slow, soft movement and width of the tail)", "%", 0.f, 100.f);
		configSwitch(CRYSTALLIZE_PARAM, 0.f, 1.f, 0.f, "Crystallize (hold the tail forever)", {"Off", "On"});
		configInput(IN_L_INPUT, "Left (mono if only this one is patched)");
		configInput(IN_R_INPUT, "Right");
		configInput(SHIMMER_INPUT, "Shimmer CV (0–10 V)");
		configInput(CHIMES_INPUT, "Chimes CV (0–10 V)");
		configInput(MIST_INPUT, "Mist CV (0–10 V)");
		configInput(CRYSTALLIZE_INPUT, "Crystallize gate (high = frozen)");
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { rev.init(e.sampleRate); }
	void onAdd(const AddEvent& e) override { rev.init(APP->engine->getSampleRate()); }

	float knob(int prm, int in) { return clamp(params[prm].getValue() + inputs[in].getVoltage() / 10.f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (blockCount <= 0) {
			blockCount = kBlock;
			p.shimmer = knob(SHIMMER_PARAM, SHIMMER_INPUT);
			p.interval = (int) params[INTERVAL_PARAM].getValue();
			p.chimes = knob(CHIMES_PARAM, CHIMES_INPUT);
			p.refraction = params[REFRACTION_PARAM].getValue();
			p.geode = params[GEODE_PARAM].getValue();
			p.glow = params[GLOW_PARAM].getValue();
			p.distance = params[DISTANCE_PARAM].getValue();
			p.clarity = params[CLARITY_PARAM].getValue();
			p.bloom = params[BLOOM_PARAM].getValue();
			p.drift = params[DRIFT_PARAM].getValue();
			p.mist = knob(MIST_PARAM, MIST_INPUT);
			p.haze = params[HAZE_PARAM].getValue();
			p.crystallize = params[CRYSTALLIZE_PARAM].getValue() > 0.5f || inputs[CRYSTALLIZE_INPUT].getVoltage() >= 1.f;
			frozen = p.crystallize;
			rev.setParams(p, kBlock);
		}
		blockCount--;
		// Rack audio is ±5 V; the reverb works around ±1
		float inL = inputs[IN_L_INPUT].getVoltage() * 0.2f;
		float inR = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltage() * 0.2f : inL;
		float wl, wr;
		rev.process(inL, inR, p, wl, wr);
		mixS += (params[MIX_PARAM].getValue() - mixS) * 0.001f;   // smoothed: no zipper
		float gd = std::cos(mixS * 1.5707963f), gw = std::sin(mixS * 1.5707963f);   // equal power
		outputs[OUT_L_OUTPUT].setVoltage(5.f * std::tanh(inL * gd + wl * gw));
		outputs[OUT_R_OUTPUT].setVoltage(5.f * std::tanh(inR * gd + wr * gw));
	}
};

// ---------------------------------------------------------------- display
// A double-pointed amethyst turning slowly, lit by the tail; rays = shimmer;
// sparks where the chimes sound (left/right); a slow mist drifting behind (MIST, HAZE);
// crystallized: still and magenta.

struct AmetistaDisplay : TransparentWidget {
	Ametista* module = nullptr;
	float turn = 0.f, glowS = 0.f, shimS = 0.f, t = 0.f;
	double last = -1.0;
	int lastChimes = 0;
	struct Spark { Vec p; float life; };
	Spark sparks[32];
	int nSparks = 0;

	static void star(NVGcontext* vg, Vec p, float d, NVGcolor col) {
		nvgBeginPath(vg);
		nvgMoveTo(vg, p.x, p.y - d); nvgLineTo(vg, p.x + d * 0.28f, p.y); nvgLineTo(vg, p.x, p.y + d); nvgLineTo(vg, p.x - d * 0.28f, p.y); nvgClosePath(vg);
		nvgMoveTo(vg, p.x - d * 0.7f, p.y); nvgLineTo(vg, p.x, p.y - d * 0.2f); nvgLineTo(vg, p.x + d * 0.7f, p.y); nvgLineTo(vg, p.x, p.y + d * 0.2f); nvgClosePath(vg);
		nvgFillColor(vg, col); nvgFill(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = last < 0 ? 0.f : (float) std::min(0.1, now - last);
		last = now;
		t += dt;
		bool frozen = module && module->frozen;
		int interval = module ? (int) module->params[Ametista::INTERVAL_PARAM].getValue() : 0;
		float lv = module ? module->rev.level : 0.05f;
		float sh = module ? module->rev.shimLevel : 0.02f;
		float mist = module ? module->p.mist : 0.5f, haze = module ? module->p.haze : 0.4f;
		glowS += (std::min(1.f, lv * 6.f) - glowS) * std::min(1.f, dt * 3.f);
		shimS += (std::min(1.f, sh * 25.f) - shimS) * std::min(1.f, dt * 3.f);
		if (!frozen) turn += dt * (0.25f + 0.5f * glowS);

		Vec c = box.size.div(2.f);
		c.y -= mm2px(1.2f);
		float s = box.size.y * 0.5f;
		float halfW = box.size.x * 0.5f;

		if (module) {
			int cc = module->rev.chimeCount;
			for (int k = 0; k < std::min(4, cc - lastChimes); k++) {
				if (nSparks < 32) {
					float pan = module->rev.lastChimePan;
					float x = c.x + (pan - 0.5f) * 2.f * halfW * 0.85f + (random::uniform() - 0.5f) * s * 0.15f;
					float y = c.y - s * 0.6f + random::uniform() * s * 1.0f;
					sparks[nSparks++] = {Vec(x, y), 1.f};
				}
			}
			lastChimes = cc;
		}

		nvgSave(vg);
		nvgScissor(vg, 0, 0, box.size.x, box.size.y);
		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);
		// mist: soft clouds drifting slowly across, more and wider with MIST and HAZE
		int clouds = 4 + (int) (8 * mist);
		for (int i = 0; i < clouds; i++) {
			float speed = 0.015f + 0.01f * (i % 3);
			float px = std::fmod(i * 0.37f + t * speed * (1.f + haze), 1.f);
			float x = px * (box.size.x + s) - s * 0.5f;
			float y = c.y + std::sin(i * 2.1f + t * 0.2f) * s * (0.25f + 0.35f * haze);
			float r = s * (0.28f + 0.18f * haze + 0.05f * std::sin(i + t * 0.3f));
			int a = (int) ((10 + 22 * mist) * (0.4f + 0.6f * glowS));
			NVGpaint pt = nvgRadialGradient(vg, x, y, 0.f, r, nvgTransRGBA(awViolet, a), nvgTransRGBA(awViolet, 0));
			nvgBeginPath(vg); nvgCircle(vg, x, y, r); nvgFillPaint(vg, pt); nvgFill(vg);
		}
		NVGcolor edge = frozen ? awMagenta : awLilac;
		NVGcolor fill = awViolet;
		// rays of the shimmer
		for (int i = 0; i < 12; i++) {
			float a = i * (float) M_PI / 6.f + turn * 0.3f;
			float len = s * (0.45f + 0.35f * shimS) * (0.8f + 0.2f * std::sin(now * 1.3 + i));
			nvgBeginPath(vg);
			nvgMoveTo(vg, c.x + std::cos(a) * s * 0.18f, c.y + std::sin(a) * s * 0.18f);
			nvgLineTo(vg, c.x + std::cos(a) * len, c.y + std::sin(a) * len);
			nvgStrokeColor(vg, nvgTransRGBA(awViolet, (int) (15 + 90 * shimS)));
			nvgStrokeWidth(vg, 0.6f); nvgStroke(vg);
		}
		// the double-pointed amethyst
		const int n = 6;
		Vec top[n], bot[n];
		float z[n];
		Vec tipT = Vec(c.x, c.y - s * 0.74f), tipB = Vec(c.x, c.y + s * 0.58f);
		for (int i = 0; i < n; i++) {
			float a = turn + i * 2.f * (float) M_PI / n;
			float x = std::cos(a) * s * 0.30f;
			z[i] = std::sin(a);
			top[i] = Vec(c.x + x, c.y - s * 0.28f + z[i] * s * 0.05f);
			bot[i] = Vec(c.x + x, c.y + s * 0.20f + z[i] * s * 0.05f);
		}
		for (int i = 0; i < n; i++) {
			int j = (i + 1) % n;
			float zf = 0.5f * (z[i] + z[j]);
			int alpha = (int) (20 + 30 * std::max(0.f, zf) + 70 * glowS);
			nvgBeginPath(vg);
			nvgMoveTo(vg, top[i].x, top[i].y); nvgLineTo(vg, top[j].x, top[j].y); nvgLineTo(vg, bot[j].x, bot[j].y); nvgLineTo(vg, bot[i].x, bot[i].y); nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(fill, alpha / 3)); nvgFill(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, tipT.x, tipT.y); nvgLineTo(vg, top[i].x, top[i].y); nvgLineTo(vg, top[j].x, top[j].y); nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(fill, alpha / 2)); nvgFill(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, tipB.x, tipB.y); nvgLineTo(vg, bot[i].x, bot[i].y); nvgLineTo(vg, bot[j].x, bot[j].y); nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(fill, alpha / 3)); nvgFill(vg);
		}
		nvgBeginPath(vg);
		for (int i = 0; i < n; i++) {
			int j = (i + 1) % n;
			nvgMoveTo(vg, top[i].x, top[i].y); nvgLineTo(vg, top[j].x, top[j].y);
			nvgMoveTo(vg, bot[i].x, bot[i].y); nvgLineTo(vg, bot[j].x, bot[j].y);
			nvgMoveTo(vg, top[i].x, top[i].y); nvgLineTo(vg, bot[i].x, bot[i].y);
			nvgMoveTo(vg, tipT.x, tipT.y); nvgLineTo(vg, top[i].x, top[i].y);
			nvgMoveTo(vg, tipB.x, tipB.y); nvgLineTo(vg, bot[i].x, bot[i].y);
		}
		nvgStrokeColor(vg, nvgTransRGBA(edge, (int) (130 + 120 * glowS)));
		nvgStrokeWidth(vg, 0.8f); nvgLineJoin(vg, NVG_ROUND); nvgStroke(vg);
		// sparks of the chimes
		for (int i = 0; i < nSparks; i++) {
			Spark& sp = sparks[i];
			sp.life -= dt * 0.7f;
			if (sp.life <= 0.f) { sparks[i] = sparks[--nSparks]; i--; continue; }
			star(vg, sp.p, 1.2f + 2.4f * sp.life, nvgTransRGBA(awPink, (int) (255 * sp.life)));
		}
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgTransRGBA(awLilac, 210));
			nvgText(vg, box.size.x * 0.5f, box.size.y - mm2px(2.8f), kIntervalNames[interval], NULL);
			if (frozen) {
				nvgFillColor(vg, awMagenta);
				nvgText(vg, box.size.x * 0.5f, mm2px(2.8f), "CRYSTALLIZED", NULL);
			}
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

// ---------------------------------------------------------------- panel (18 HP)

static const float kAmW = 91.44f, kAmC = 45.72f;
static const float kScrX = 20.72f, kScrY = 13.f, kScrW = 50.f, kScrH = 36.f;
static const float kSideL = 9.8f, kSideR = 81.64f;
static const float kAmCol4[4] = {13.6f, 35.0f, 56.4f, 77.8f};
static const float kJackY = 116.8f;
static const float kCvX[3] = {8.4f, 18.6f, 28.8f};
static const float kInX[2] = {44.6f, 55.4f};
static const float kOutX[2] = {71.3f, 82.1f};

struct AmetistaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);
		awTitle(vg, font, kAmC, "AMETISTA", 0.25f);
		// beside the screen: the chimes and their spread
		awText(vg, font, 7.2f, label, Vec(kSideL, 24.1f), "CHIMES");
		awText(vg, font, 7.2f, label, Vec(kSideR, 24.1f), "REFRACTION");
		// shimmer row: crystallize (button + gate) | SHIMMER | interval + mix
		awText(vg, font, 6.4f, nvgTransRGBA(awMagenta, 210), Vec(15.0f, 55.4f), "CRYSTALLIZE");
		awText(vg, font, 7.2f, label, Vec(kAmC, 51.8f), "SHIMMER");
		awText(vg, font, 6.4f, label, Vec(66.8f, 55.4f), "INTERVAL");
		awText(vg, font, 7.2f, label, Vec(80.2f, 53.9f), "MIX");
		awGroupBox(vg, font, 2.2f, 70.0f, kAmW - 4.4f, 17.0f, "SPACE", awLavender);
		const char* sp[4] = {"GEODE", "GLOW", "DISTANCE", "CLARITY"};
		for (int i = 0; i < 4; i++) awText(vg, font, 7.2f, label, Vec(kAmCol4[i], 74.6f), sp[i]);
		awGroupBox(vg, font, 2.2f, 89.4f, kAmW - 4.4f, 17.0f, "ETHER", awMagenta);
		const char* et[4] = {"BLOOM", "DRIFT", "MIST", "HAZE"};
		for (int i = 0; i < 4; i++) awText(vg, font, 7.2f, label, Vec(kAmCol4[i], 94.0f), et[i]);
		// jacks: CV on their own, IN and OUT on soft backgrounds (no border)
		const float jl = kJackY - 6.2f;
		const char* cv[3] = {"SHIM", "CHIMES", "MIST"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.2f, label, Vec(kCvX[i], jl), cv[i]);
		awText(vg, font, 6.4f, label, Vec(kInX[0], jl), "IN L");
		awText(vg, font, 6.4f, label, Vec(kInX[1], jl), "IN R");
		awText(vg, font, 6.4f, out, Vec(kOutX[0], jl), "OUT L");
		awText(vg, font, 6.4f, out, Vec(kOutX[1], jl), "OUT R");
		awBrand(vg, font, kAmC);
	}
};

struct AmetistaWidget : ModuleWidget {
	AmetistaWidget(Ametista* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Ametista.svg")));
		awAddScrews(this);
		AmetistaDisplay* d = createWidget<AmetistaDisplay>(mm2px(Vec(kScrX, kScrY)));
		d->box.size = mm2px(Vec(kScrW, kScrH));
		d->module = module;
		addChild(d);
		AmetistaLabels* labels = createWidget<AmetistaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AwKnob>(mm2px(Vec(kSideL, 31.0f)), module, Ametista::CHIMES_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(kSideR, 31.0f)), module, Ametista::REFRACTION_PARAM));
		addParam(createParamCentered<AwToggle>(mm2px(Vec(9.6f, 60.8f)), module, Ametista::CRYSTALLIZE_PARAM));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(20.4f, 60.8f)), module, Ametista::CRYSTALLIZE_INPUT));
		addParam(createParamCentered<AwKnobLarge>(mm2px(Vec(kAmC, 60.8f)), module, Ametista::SHIMMER_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(66.8f, 60.8f)), module, Ametista::INTERVAL_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(80.2f, 60.8f)), module, Ametista::MIX_PARAM));

		const int sp[4] = {Ametista::GEODE_PARAM, Ametista::GLOW_PARAM, Ametista::DISTANCE_PARAM, Ametista::CLARITY_PARAM};
		const int et[4] = {Ametista::BLOOM_PARAM, Ametista::DRIFT_PARAM, Ametista::MIST_PARAM, Ametista::HAZE_PARAM};
		for (int i = 0; i < 4; i++) {
			addParam(createParamCentered<AwKnob>(mm2px(Vec(kAmCol4[i], 80.8f)), module, sp[i]));
			addParam(createParamCentered<AwKnob>(mm2px(Vec(kAmCol4[i], 100.2f)), module, et[i]));
		}
		const int cv[3] = {Ametista::SHIMMER_INPUT, Ametista::CHIMES_INPUT, Ametista::MIST_INPUT};
		for (int i = 0; i < 3; i++) addInput(createInputCentered<AwPortIn>(mm2px(Vec(kCvX[i], kJackY)), module, cv[i]));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[0], kJackY)), module, Ametista::IN_L_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[1], kJackY)), module, Ametista::IN_R_INPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[0], kJackY)), module, Ametista::OUT_L_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[1], kJackY)), module, Ametista::OUT_R_OUTPUT));
	}
};

Model* modelAmetista = createModel<Ametista, AmetistaWidget>("Ametista");
