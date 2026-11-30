// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Harmono: a harmonograph. Placed on the right of Stellar Mandala it draws the chord that
// sounds as pendulums: each voice against the root, at the ratio of their real frequencies.
// A pure ratio closes the figure and it stands still; an equal-tempered one never closes
// and the figure turns at the speed of the beating. JUST asks Stellar Mandala for pure ratios.
// With the X and Y inputs patched it draws those signals instead (an X/Y scope with a trail).
#include "plugin.hpp"
#include "HarmonoLink.hpp"

static const int kTrail = 2048;

struct Harmono : Module {
	enum ParamId { MODE_PARAM, PAIR_PARAM, JUST_PARAM, DAMP_PARAM, AMP_PARAM, PARAMS_LEN };
	enum InputId { X_INPUT, Y_INPUT, INPUTS_LEN };
	enum OutputId { OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	StellarToHarmono fromStellar[2];
	StellarToHarmono link;     // last message, read by the display
	bool linked = false;
	// X/Y trail
	float tx[kTrail] = {}, ty[kTrail] = {};
	int tw = 0, decim = 0;
	bool scope = false;

	Harmono() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		leftExpander.producerMessage = &fromStellar[0];
		leftExpander.consumerMessage = &fromStellar[1];
		configSwitch(MODE_PARAM, 0.f, 2.f, 0.f, "Motion", {"Lateral: X against Y, like a scope", "Rotary, same direction (lobes = difference)", "Rotary, contrary (lobes = sum)"});
		configSwitch(PAIR_PARAM, 0.f, 4.f, 0.f, "Voices", {"All, each against the root", "Second voice", "Third voice", "Fourth voice", "Fifth voice"});
		configSwitch(JUST_PARAM, 0.f, 1.f, 0.f, "Just intonation (Stellar Mandala plays pure ratios)", {"Off: equal temperament", "On: pure ratios"});
		configParam(DAMP_PARAM, 0.f, 1.f, 0.35f, "Damping (friction of the pendulums; with X/Y: trail length)", "%", 0.f, 100.f);
		configParam(AMP_PARAM, 0.1f, 1.f, 1.f, "Amplitude of the second pendulum", "%", 0.f, 100.f);
		configInput(X_INPUT, "X (audio or CV, ±5 V)");
		configInput(Y_INPUT, "Y (audio or CV, ±5 V)");
	}

	void process(const ProcessArgs& args) override {
		Module* m = leftExpander.module;
		linked = m && m->model == modelStellarMandala;
		if (linked) {
			link = *(StellarToHarmono*) leftExpander.consumerMessage;
			HarmonoToStellar* out = (HarmonoToStellar*) m->rightExpander.producerMessage;
			out->just = params[JUST_PARAM].getValue() > 0.5f;
			m->rightExpander.requestMessageFlip();
		}
		scope = inputs[X_INPUT].isConnected() || inputs[Y_INPUT].isConnected();
		if (scope && ++decim >= 4) {
			decim = 0;
			tx[tw] = inputs[X_INPUT].getVoltage() * 0.2f;
			ty[tw] = inputs[Y_INPUT].getVoltage() * 0.2f;
			tw = (tw + 1) % kTrail;
		}
	}
};

// ---------------------------------------------------------------- display

static const NVGcolor kHVoice[5] = {awMagenta, awViolet, awLavender, nvgRGB(0xd9, 0x7c, 0xff), nvgRGB(0xc0, 0x5c, 0xf0)};

struct HarmonoDisplay : TransparentWidget {
	Harmono* module = nullptr;
	double last = -1.0;
	float drift[5] = {};   // phase of each figure, turning at the beat of the tempered ratio

	// best ratio p/q with q <= 12, and how far the real ratio is from it
	static void nearest(float r, int& p, int& q, float& err) {
		float best = 1e9f; p = 1; q = 1;
		for (int qq = 1; qq <= 12; qq++) {
			int pp = (int) std::round(r * qq);
			float e = std::fabs(r - (float) pp / qq);
			if (e < best - 1e-6f) { best = e; p = pp; q = qq; }
		}
		err = r - (float) p / q;
	}

	void figure(NVGcontext* vg, Vec c, float S, float r, float ph, int mode, float damp, float amp, NVGcolor col, int alpha) {
		const int N = 2400;
		const float cycles = 40.f, k = damp * 0.12f;
		nvgBeginPath(vg);
		for (int i = 0; i <= N; i++) {
			float u = cycles * i / N;
			float d = std::exp(-k * u);
			float a = 2.f * (float) M_PI * u, x, y;
			if (mode == 0) {
				x = std::sin(r * a + ph) * d;
				y = std::sin(a + 0.5f * (float) M_PI) * d * amp;
			}
			else {
				float s = mode == 1 ? 1.f : -1.f;
				x = (std::cos(a) + amp * std::cos(s * r * a + ph)) / (1.f + amp) * d;
				y = (std::sin(a) + amp * std::sin(s * r * a + ph)) / (1.f + amp) * d;
			}
			if (i == 0) nvgMoveTo(vg, c.x + x * S, c.y - y * S);
			else nvgLineTo(vg, c.x + x * S, c.y - y * S);
		}
		nvgStrokeColor(vg, nvgTransRGBA(col, alpha / 3)); nvgStrokeWidth(vg, 1.6f); nvgStroke(vg);
		nvgStrokeColor(vg, nvgTransRGBA(col, alpha)); nvgStrokeWidth(vg, 0.5f); nvgStroke(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = last < 0 ? 0.f : (float) std::min(0.1, now - last);
		last = now;
		const float W = box.size.x, H = box.size.y;
		const Vec c = Vec(W * 0.5f, H * 0.5f);
		const float S = std::min(W, H) * 0.44f;
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");

		nvgSave(vg);
		nvgScissor(vg, 0, 0, W, H);
		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);

		int mode = 0, pair = 0;
		float damp = 0.35f, amp = 1.f;
		if (module) {
			mode = (int) module->params[Harmono::MODE_PARAM].getValue();
			pair = (int) module->params[Harmono::PAIR_PARAM].getValue();
			damp = module->params[Harmono::DAMP_PARAM].getValue();
			amp = module->params[Harmono::AMP_PARAM].getValue();
		}

		std::string caption;
		if (module && module->scope) {
			// X/Y trail, older points fainter
			int len = 256 + (int) ((1.f - damp) * (kTrail - 256));
			for (int j = 1; j < len; j++) {
				int i1 = (module->tw - len + j + kTrail) % kTrail, i0 = (i1 - 1 + kTrail) % kTrail;
				nvgBeginPath(vg);
				nvgMoveTo(vg, c.x + clamp(module->tx[i0], -1.1f, 1.1f) * S, c.y - clamp(module->ty[i0], -1.1f, 1.1f) * S);
				nvgLineTo(vg, c.x + clamp(module->tx[i1], -1.1f, 1.1f) * S, c.y - clamp(module->ty[i1], -1.1f, 1.1f) * S);
				nvgStrokeColor(vg, nvgTransRGBA(awMagenta, (int) (20 + 200.f * j / len)));
				nvgStrokeWidth(vg, 0.8f);
				nvgStroke(vg);
			}
			caption = "X / Y";
		}
		else {
			int n = 3;
			float freq[5] = {261.6f, 349.2f, 392.f, 0.f, 0.f};   // preview: a fourth and a fifth
			float level[5] = {1.f, 1.f, 1.f, 1.f, 1.f};
			bool live = module && module->linked && module->link.n > 0;
			if (live) {
				n = module->link.n;
				for (int i = 0; i < n; i++) { freq[i] = module->link.freq[i]; level[i] = module->link.level[i]; }
			}
			int from = pair == 0 ? 1 : std::min(pair, n - 1), to = pair == 0 ? n - 1 : from;
			if (n < 2) { from = 1; to = 0; }
			for (int i = from; i <= to; i++) {
				if (freq[0] <= 0.f || freq[i] <= 0.f) continue;
				float r = freq[i] / freq[0];
				while (r > 4.f) r *= 0.5f;
				while (r < 0.25f) r *= 2.f;
				int p, q; float err;
				nearest(r, p, q, err);
				// the figure turns at the beat between the real ratio and the pure one, slowed down
				drift[i] += 2.f * (float) M_PI * err * freq[0] * q * 0.08f * dt;
				if (drift[i] > 1000.f) drift[i] -= 2.f * (float) M_PI * 159.f;
				float vis = 0.25f + 0.75f * clamp(std::max(level[i], level[0]), 0.f, 1.f);
				figure(vg, c, S, r, drift[i] + 0.6f, mode, damp, amp, kHVoice[i], (int) (210 * vis));
				if (pair != 0 || n == 2) {
					char buf[48];
					float cents = 1200.f * std::log2(r / ((float) p / q));
					snprintf(buf, sizeof(buf), "%d : %d   %+.1f c", p, q, cents);
					caption = buf;
				}
			}
			if (!live) caption = module ? "PLACE RIGHT OF STELLAR MANDALA" : "4 : 3   3 : 2";
			else if (caption.empty()) caption = (module->params[Harmono::JUST_PARAM].getValue() > 0.5f) ? "JUST" : "EQUAL";
		}
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);
		if (font) {
			nvgFontFaceId(vg, font->handle); nvgFontSize(vg, 6.4f); nvgTextLetterSpacing(vg, 0.8f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 200));
			nvgText(vg, c.x, H - mm2px(1.6f), caption.c_str(), NULL);
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

// ---------------------------------------------------------------- panel (12 HP)

static const float kHW = 60.96f, kHC = 30.48f;
static const float kHScrX = 4.48f, kHScrY = 13.f, kHScrS = 52.f;
static const float kHRowY = 77.f, kHBoxY = 86.4f, kHBoxH = 18.4f, kHKnobY = kHBoxY + 11.1f, kHJackY = 116.8f;

struct HarmonoLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		awTitle(vg, font, kHC, "HARMONO", 0.25f);
		const char* modeL[3] = {"LATERAL", "ROTARY", "CONTRARY"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.0f, label, Vec(10.0f, kHRowY - 3.2f + 3.2f * i), modeL[i], NVG_ALIGN_LEFT);
		awText(vg, font, 7.2f, label, Vec(36.0f, kHRowY - 7.6f), "VOICES");
		awText(vg, font, 6.6f, nvgTransRGBA(awMagenta, 220), Vec(51.6f, kHRowY - 5.6f), "JUST");
		awGroupBox(vg, font, 2.2f, kHBoxY, kHW - 4.4f, kHBoxH, "PENDULUM", awMagenta);
		awText(vg, font, 7.2f, label, Vec(17.f, kHKnobY - 7.6f), "DAMP");
		awText(vg, font, 7.2f, label, Vec(44.f, kHKnobY - 7.6f), "AMP");
		awText(vg, font, 6.2f, label, Vec(24.6f, kHJackY - 6.7f), "X");
		awText(vg, font, 6.2f, label, Vec(36.4f, kHJackY - 6.7f), "Y");
		awBrand(vg, font, kHC);
	}
};

struct HarmonoWidget : ModuleWidget {
	HarmonoWidget(Harmono* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Harmono.svg")));
		awAddScrews(this);
		HarmonoDisplay* d = createWidget<HarmonoDisplay>(mm2px(Vec(kHScrX, kHScrY)));
		d->box.size = mm2px(Vec(kHScrS, kHScrS));
		d->module = module;
		addChild(d);
		HarmonoLabels* labels = createWidget<HarmonoLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);
		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(7.0f, kHRowY)), module, Harmono::MODE_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(36.0f, kHRowY)), module, Harmono::PAIR_PARAM));
		addParam(createParamCentered<AwToggle>(mm2px(Vec(51.6f, kHRowY)), module, Harmono::JUST_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(17.f, kHKnobY)), module, Harmono::DAMP_PARAM));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(44.f, kHKnobY)), module, Harmono::AMP_PARAM));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(24.6f, kHJackY)), module, Harmono::X_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(36.4f, kHJackY)), module, Harmono::Y_INPUT));
	}
};

Model* modelHarmono = createModel<Harmono, HarmonoWidget>("Harmono");
