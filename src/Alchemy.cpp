// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Alchemy: warm drive (IGNIS), classic LP/BP/HP morphing filter with V/OCT
// cutoff, then the ethereal colour stage (see dsp/AlchemyEther.hpp):
// LUNA comb, SOL sweeping low-pass, AETHER air, OUROBOROS stereo echo.
// ELIXIR raises the whole colour stage at once.
#include "plugin.hpp"
#include "dsp/AlchemyEther.hpp"
#include <complex>

struct Alchemy : Module {
	enum ParamId { CUTOFF_PARAM, FM_PARAM, RES_PARAM, MORPH_PARAM, IGNIS_PARAM, LUNA_PARAM, SOL_PARAM, AETHER_PARAM, OUROBOROS_PARAM, ELIXIR_PARAM, MIX_PARAM, PARAMS_LEN };
	enum InputId { IN_L_INPUT, IN_R_INPUT, CUTOFF_INPUT, FM_INPUT, MORPH_INPUT, ELIXIR_INPUT, INPUTS_LEN };
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	aw::AlchemyEther eng;
	aw::AlchemyParams p;
	unsigned counter = 0;
	// shared with the display
	float elixir = 0.f, luna = 0.f, sol = 0.f, ignis = 0.f, aether = 0.f, ouro = 0.f;

	Alchemy() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(CUTOFF_PARAM, 0.f, 1.f, 0.75f, "Cutoff", " Hz", 1024.f, 20.f);
		configParam(FM_PARAM, -1.f, 1.f, 0.f, "FM amount", "%", 0.f, 100.f);
		configParam(RES_PARAM, 0.f, 1.f, 0.2f, "Resonance", "%", 0.f, 100.f);
		configParam(MORPH_PARAM, 0.f, 1.f, 0.f, "Morph (low-pass, band-pass, high-pass)", "%", 0.f, 100.f);
		configParam(IGNIS_PARAM, 0.f, 1.f, 0.f, "Ignis (warm drive before the filter)", "%", 0.f, 100.f);
		configParam(LUNA_PARAM, 0.f, 1.f, 0.f, "Luna (slowly moving comb)", "%", 0.f, 100.f);
		configParam(SOL_PARAM, 0.f, 1.f, 0.f, "Sol (slowly sweeping low-pass)", "%", 0.f, 100.f);
		configParam(AETHER_PARAM, 0.f, 1.f, 0.f, "Aether (air)", "%", 0.f, 100.f);
		configParam(OUROBOROS_PARAM, 0.f, 1.f, 0.f, "Ouroboros (stereo echo)", "%", 0.f, 100.f);
		configParam(ELIXIR_PARAM, 0.f, 1.f, 0.f, "Elixir (raises Luna, Sol, Aether and Ouroboros together)", "%", 0.f, 100.f);
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "Mix", "%", 0.f, 100.f);
		configInput(IN_L_INPUT, "Left (mono if only this one is patched)");
		configInput(IN_R_INPUT, "Right");
		configInput(CUTOFF_INPUT, "Cutoff CV (1 V/oct)");
		configInput(FM_INPUT, "Cutoff FM (scaled by the FM knob)");
		configInput(MORPH_INPUT, "Morph CV (±5 V)");
		configInput(ELIXIR_INPUT, "Elixir CV (0–10 V)");
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { eng.init(e.sampleRate); }
	void onAdd(const AddEvent& e) override { eng.init(APP->engine->getSampleRate()); }
	void onReset(const ResetEvent& e) override { Module::onReset(e); eng.init(APP->engine->getSampleRate()); }

	static float softLimit(float x) {
		// transparent up to 1 (5 V), then a smooth knee towards 2 (10 V)
		float a = std::fabs(x);
		if (a <= 1.f) return x;
		return std::copysign(1.f + std::tanh(a - 1.f), x);
	}

	void process(const ProcessArgs& args) override {
		if ((counter++ & 7u) == 0u) {
			float pitch = 10.f * params[CUTOFF_PARAM].getValue() + inputs[CUTOFF_INPUT].getVoltage()
				+ inputs[FM_INPUT].getVoltage() * params[FM_PARAM].getValue();
			p.cutoffHz = 20.f * std::exp2(clamp(pitch, -2.f, 12.f));
			p.res = params[RES_PARAM].getValue();
			p.morph = clamp(params[MORPH_PARAM].getValue() + inputs[MORPH_INPUT].getVoltage() / 10.f, 0.f, 1.f);
			p.ignis = ignis = params[IGNIS_PARAM].getValue();
			p.luna = luna = params[LUNA_PARAM].getValue();
			p.sol = sol = params[SOL_PARAM].getValue();
			p.aether = aether = params[AETHER_PARAM].getValue();
			p.ouroboros = ouro = params[OUROBOROS_PARAM].getValue();
			p.elixir = elixir = clamp(params[ELIXIR_PARAM].getValue() + inputs[ELIXIR_INPUT].getVoltage() / 10.f, 0.f, 1.f);
			eng.setParams(p);
		}
		// a polyphonic cable is summed (all voices), at about the loudness of one
		auto polySum = [&](Input& in) {
			int ch = in.getChannels();
			return ch > 1 ? in.getVoltageSum() / std::sqrt((float) ch) : in.getVoltage();
		};
		float inL = polySum(inputs[IN_L_INPUT]) * 0.2f;
		float inR = inputs[IN_R_INPUT].isConnected() ? polySum(inputs[IN_R_INPUT]) * 0.2f : inL;
		float wl, wr;
		eng.process(inL, inR, wl, wr);
		float mix = params[MIX_PARAM].getValue();
		outputs[OUT_L_OUTPUT].setVoltage(5.f * softLimit(inL + (wl - inL) * mix));
		outputs[OUT_R_OUTPUT].setVoltage(5.f * softLimit(inR + (wr - inR) * mix));
	}
};

// ---------------------------------------------------------------- display

static const float kAlW = 81.28f, kAlC = 40.64f;
static const float kScrX = 10.64f, kScrY = 13.f, kScrW = 60.f, kScrH = 31.f;

struct AlchemyDisplay : TransparentWidget {
	Alchemy* module = nullptr;
	float echo = 0.f, snake = 0.f, twinkle = 0.f;
	double last = -1.0;

	// frequency (20 Hz .. 20 kHz) -> x in [0,1]
	static float fx(float f) { return std::log(f / 20.f) / std::log(1000.f); }

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = last < 0 ? 0.f : (float) std::min(0.1, now - last);
		last = now;
		const float W = box.size.x, H = box.size.y;
		const float mm = mm2px(1.f);

		// state (defaults for the module browser)
		float fc = 2600.f, k = 1.4f, morph = 0.f, combMix = 0.f, lfo = 0.f, solMix = 0.f, solK = 2.f, solFc = 2400.f;
		float air = 0.f, el = 0.f, ign = 0.f, lun = 0.f, so = 0.f, ech = 0.f;
		if (module) {
			const aw::AlchemyEther& e = module->eng;
			fc = e.cutoff(); k = e.svfK(); morph = e.morph(); combMix = e.combMix(); lfo = e.combLfo(0);
			solMix = e.solMix(); solK = e.solK(); solFc = e.solCutoff(0); air = e.airGain();
			el = module->elixir; ign = module->ignis; lun = std::min(1.f, module->luna + 0.5f * el); so = std::min(1.f, module->sol + 0.5f * el);
			ech = e.echoLevel() * e.echoSend();
		}
		echo += (std::min(1.f, ech * 4.f) - echo) * std::min(1.f, dt * 6.f);
		twinkle += dt;

		nvgSave(vg);
		nvgScissor(vg, 0, 0, W, H);
		const float x0 = 2.f * mm, x1 = W - 2.f * mm, base = H - 5.f * mm, top = 4.f * mm;
		const Vec c = Vec(W * 0.5f, H * 0.5f - 1.f * mm);

		// philosopher's stone, smaller: triangle (ignis), square (echo), inner circle (comb),
		// sparkles on its points (elixir); around it the ouroboros, turning with the echoes
		{
			const float r = 9.5f * mm;
			const float s3 = std::sqrt(3.f);
			nvgStrokeWidth(vg, 0.8f);
			nvgBeginPath(vg);
			nvgMoveTo(vg, c.x, c.y - r); nvgLineTo(vg, c.x + r * s3 / 2.f, c.y + r / 2.f); nvgLineTo(vg, c.x - r * s3 / 2.f, c.y + r / 2.f); nvgClosePath(vg);
			nvgStrokeColor(vg, nvgTransRGBA(awMagenta, (int) (50 + 160 * ign))); nvgStroke(vg);
			const float side = r * s3 * s3 / (2.f + s3), by = c.y + r / 2.f;
			nvgBeginPath(vg); nvgRect(vg, c.x - side / 2.f, by - side, side, side);
			nvgStrokeColor(vg, nvgTransRGBA(awViolet, (int) (50 + 170 * echo))); nvgStroke(vg);
			nvgBeginPath(vg); nvgCircle(vg, c.x, by - side / 2.f, side / 2.f * (1.f + 0.06f * lfo * lun));
			nvgStrokeColor(vg, nvgTransRGBA(awLavender, (int) (50 + 160 * lun))); nvgStroke(vg);
			// sparkles on the three points of the triangle, brighter with the elixir
			for (int k = 0; k < 3; k++) {
				float an = -M_PI / 2.f + k * 2.f * M_PI / 3.f;
				Vec q = Vec(c.x + r * std::cos(an), c.y + r * std::sin(an));
				float tw = 0.5f + 0.5f * std::sin(twinkle * (2.1f + 0.6f * k) + 2.f * k);
				float L = (1.0f + 1.6f * el) * (0.7f + 0.5f * tw) * mm;
				float w = L * 0.22f;
				int al = (int) (90 + 160 * std::max(el, 0.25f) * (0.6f + 0.4f * tw));
				NVGpaint g = nvgRadialGradient(vg, q.x, q.y, 0, L * 2.f, nvgTransRGBA(awMagenta, al / 3), nvgTransRGBA(awMagenta, 0));
				nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, L * 2.f); nvgFillPaint(vg, g); nvgFill(vg);
				nvgBeginPath(vg);
				nvgMoveTo(vg, q.x, q.y - L); nvgLineTo(vg, q.x + w, q.y - w); nvgLineTo(vg, q.x + L, q.y);
				nvgLineTo(vg, q.x + w, q.y + w); nvgLineTo(vg, q.x, q.y + L); nvgLineTo(vg, q.x - w, q.y + w);
				nvgLineTo(vg, q.x - L, q.y); nvgLineTo(vg, q.x - w, q.y - w); nvgClosePath(vg);
				nvgFillColor(vg, nvgTransRGBA(awMagenta, al)); nvgFill(vg);
			}
			// the ouroboros: a serpent biting its tail, turning faster and brighter with the echoes
			const float rs = 12.2f * mm;
			snake += dt * (0.08f + 1.2f * echo);
			const int segs = 64;
			const float gap = 0.35f;   // the mouth, where the head meets the tail
			for (int k = 0; k < segs; k++) {
				float u0 = gap + (2.f * M_PI - gap) * k / segs, u1 = gap + (2.f * M_PI - gap) * (k + 1) / segs;
				float body = 0.4f + 1.1f * std::sin(M_PI * (float) k / segs);   // thin tail, thick middle
				nvgBeginPath(vg);
				nvgArc(vg, c.x, c.y, rs, u0 + snake, u1 + snake, NVG_CW);
				nvgStrokeColor(vg, nvgTransRGBA(k % 4 < 2 ? awViolet : awLavender, (int) (70 + 150 * std::max(echo, 0.15f))));
				nvgStrokeWidth(vg, body * mm * 0.55f);
				nvgStroke(vg);
			}
			// the head, just before the tail
			{
				float hu = gap + 2.f * M_PI - 0.02f + snake;
				Vec h = Vec(c.x + rs * std::cos(hu), c.y + rs * std::sin(hu));
				nvgBeginPath(vg); nvgEllipse(vg, h.x, h.y, 1.0f * mm, 0.8f * mm);
				nvgFillColor(vg, nvgTransRGBA(awMagenta, (int) (120 + 130 * std::max(echo, 0.15f)))); nvgFill(vg);
			}
		}

		// sun (left) and moon (right)
		{
			const Vec sp = Vec(5.5f * mm, 5.5f * mm), mp = Vec(W - 5.5f * mm, 5.5f * mm);
			const float rr = 2.3f * mm;
			if (so > 0.01f) {
				NVGpaint g = nvgRadialGradient(vg, sp.x, sp.y, 0, rr * 2.4f, nvgTransRGBA(awMagenta, (int) (90 * so)), nvgTransRGBA(awMagenta, 0));
				nvgBeginPath(vg); nvgCircle(vg, sp.x, sp.y, rr * 2.4f); nvgFillPaint(vg, g); nvgFill(vg);
			}
			nvgBeginPath(vg); nvgCircle(vg, sp.x, sp.y, rr);
			nvgStrokeColor(vg, nvgTransRGBA(awMagenta, (int) (70 + 185 * so))); nvgStrokeWidth(vg, 1.f); nvgStroke(vg);
			nvgBeginPath(vg); nvgCircle(vg, sp.x, sp.y, 0.5f * mm);
			nvgFillColor(vg, nvgTransRGBA(awMagenta, (int) (70 + 185 * so))); nvgFill(vg);
			if (lun > 0.01f) {
				NVGpaint g = nvgRadialGradient(vg, mp.x, mp.y, 0, rr * 2.4f, nvgTransRGBA(awLavender, (int) (80 * lun)), nvgTransRGBA(awLavender, 0));
				nvgBeginPath(vg); nvgCircle(vg, mp.x, mp.y, rr * 2.4f); nvgFillPaint(vg, g); nvgFill(vg);
			}
			nvgBeginPath(vg);
			nvgArc(vg, mp.x, mp.y, rr, (float) M_PI * 0.5f, (float) M_PI * 1.5f, NVG_CW);
			nvgBezierTo(vg, mp.x - rr * 0.35f, mp.y - rr * 0.55f, mp.x - rr * 0.35f, mp.y + rr * 0.55f, mp.x, mp.y + rr);
			nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(awLavender, (int) (70 + 185 * lun))); nvgFill(vg);
		}

		// air: a soft haze at the top right
		if (air > 0.002f) {
			NVGpaint g = nvgRadialGradient(vg, W * 0.82f, top, 0, W * 0.3f, nvgTransRGBA(awLavender, (int) (150 * air)), nvgTransRGBA(awLavender, 0));
			nvgBeginPath(vg); nvgRect(vg, 0, 0, W, H); nvgFillPaint(vg, g); nvgFill(vg);
		}

		// frequency grid
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		const float gf[5] = {50.f, 200.f, 1000.f, 5000.f, 20000.f};
		const char* gl[5] = {"50", "200", "1k", "5k", "20k"};
		for (int i = 0; i < 5; i++) {
			float x = x0 + (x1 - x0) * fx(gf[i]);
			nvgBeginPath(vg); nvgMoveTo(vg, x, top - 1.f * mm); nvgLineTo(vg, x, base);
			nvgStrokeColor(vg, nvgTransRGBA(awViolet, 36)); nvgStrokeWidth(vg, 0.5f); nvgStroke(vg);
			if (font) {
				nvgFontFaceId(vg, font->handle); nvgFontSize(vg, 5.f); nvgTextLetterSpacing(vg, 0.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
				nvgFillColor(vg, nvgTransRGBA(awViolet, 150));
				nvgText(vg, std::min(std::max(x, 3.f * mm), W - 3.f * mm), base + 1.f * mm, gl[i], NULL);
			}
		}
		nvgBeginPath(vg); nvgMoveTo(vg, x0, base); nvgLineTo(vg, x1, base);
		nvgStrokeColor(vg, nvgTransRGBA(awViolet, 80)); nvgStrokeWidth(vg, 0.5f); nvgStroke(vg);

		// response of the whole chain (classic filter, sol, air; comb drawn as a ripple)
		const int N = 120;
		float yMain[N + 1], yComb[N + 1], xs[N + 1];
		const float combHz = aw::AlchemyEther::combHz() / (1.f - (module ? module->eng.combDepth() : 0.4f) * lfo);
		auto dbToY = [&](float db) { db = clamp(db, -36.f, 18.f); return base - (db + 36.f) / 54.f * (base - top); };
		for (int i = 0; i <= N; i++) {
			float u = (float) i / N;
			float f = 20.f * std::pow(1000.f, u);
			std::complex<float> s(0.f, f / fc);
			std::complex<float> den = s * s + k * s + 1.f;
			std::complex<float> lp = 1.f / den, bp = s * std::sqrt(k) / den, hp = s * s / den;
			std::complex<float> h = morph < 0.5f ? lp + (bp - lp) * (morph * 2.f) : bp + (hp - bp) * ((morph - 0.5f) * 2.f);
			float mag = std::abs(h);
			if (solMix > 0.f) {
				std::complex<float> ss(0.f, f / solFc);
				float ms = std::abs(1.f / (ss * ss + solK * ss + 1.f));
				mag *= 1.f + (ms - 1.f) * solMix;
			}
			if (air > 0.f) mag *= 1.f + air * clamp((u - 0.62f) * 4.f, 0.f, 1.f) * clamp((0.93f - u) * 6.f, 0.f, 1.f);
			float db = 20.f * std::log10(std::max(mag, 1e-4f));
			xs[i] = x0 + (x1 - x0) * u;
			yMain[i] = dbToY(db);
			float ripple = combMix * 4.f * std::cos(2.f * (float) M_PI * f / combHz);
			yComb[i] = dbToY(db + ripple);
		}
		// fill and curve
		nvgBeginPath(vg); nvgMoveTo(vg, xs[0], base);
		for (int i = 0; i <= N; i++) nvgLineTo(vg, xs[i], yMain[i]);
		nvgLineTo(vg, xs[N], base); nvgClosePath(vg);
		nvgFillColor(vg, nvgTransRGBA(awMagenta, 26)); nvgFill(vg);
		if (combMix > 0.01f) {
			nvgBeginPath(vg); nvgMoveTo(vg, xs[0], yComb[0]);
			for (int i = 1; i <= N; i++) nvgLineTo(vg, xs[i], yComb[i]);
			nvgStrokeColor(vg, nvgTransRGBA(awLavender, (int) (60 + 150 * std::min(1.f, combMix * 2.f)))); nvgStrokeWidth(vg, 0.7f); nvgStroke(vg);
		}
		nvgBeginPath(vg); nvgMoveTo(vg, xs[0], yMain[0]);
		for (int i = 1; i <= N; i++) nvgLineTo(vg, xs[i], yMain[i]);
		nvgStrokeColor(vg, awMagenta); nvgStrokeWidth(vg, 1.5f); nvgLineJoin(vg, NVG_ROUND); nvgStroke(vg);

		// SOL: the sun travelling on the curve
		if (solMix > 0.01f) {
			float u = clamp(fx(solFc), 0.f, 1.f);
			int i = (int) (u * N);
			Vec sp = Vec(xs[i], yMain[i]);
			NVGpaint g = nvgRadialGradient(vg, sp.x, sp.y, 0, 2.6f * mm, nvgTransRGBA(awMagenta, (int) (230 * solMix)), nvgTransRGBA(awMagenta, 0));
			nvgBeginPath(vg); nvgCircle(vg, sp.x, sp.y, 2.6f * mm); nvgFillPaint(vg, g); nvgFill(vg);
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

// ---------------------------------------------------------------- panel (16 HP)

static const float kCutX = 15.0f, kElxX = 66.0f, kRowY = 57.6f, kFiltY = 80.0f, kEthY = 100.4f, kJackY = 117.4f;
static const float kEthX[4] = {11.8f, 31.0f, 50.3f, 69.5f};
static const float kFiltX[3] = {12.6f, 31.5f, 50.4f};

struct AlchemyLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);
		awTitle(vg, font, kAlC, "ALCHIMIA", 0.25f);
		awText(vg, font, 7.2f, label, Vec(kCutX, kRowY - 8.0f), "CUTOFF");
		awText(vg, font, 6.2f, label, Vec(29.0f, kRowY - 6.3f), "CV");
		awText(vg, font, 6.4f, label, Vec(45.0f, kRowY - 6.3f), "FM");
		awText(vg, font, 7.2f, label, Vec(kElxX, kRowY - 10.8f), "ELIXIR");
		awGroupBox(vg, font, 2.2f, 68.6f, 58.6f, 18.4f, "FILTER", awLavender);
		const char* fl[3] = {"IGNIS", "RES", "MORPH"};
		for (int i = 0; i < 3; i++) awText(vg, font, 7.2f, label, Vec(kFiltX[i], kFiltY - 6.5f), fl[i]);
		awText(vg, font, 7.2f, label, Vec(70.7f, kFiltY - 6.5f), "MIX");
		awGroupBox(vg, font, 2.2f, 89.0f, 76.88f, 18.4f, "ETHER", awMagenta);
		const char* el[4] = {"LUNA", "SOL", "AETHER", "OUROBOROS"};
		for (int i = 0; i < 4; i++) awText(vg, font, 7.2f, label, Vec(kEthX[i], kEthY - (i == 3 ? 7.5f : 6.5f)), el[i]);
		const float jx[6] = {8.0f, 18.0f, 32.0f, 42.8f, 59.2f, 70.0f};
		const char* jl[6] = {"MORPH", "ELIXIR", "IN L", "IN R", "OUT L", "OUT R"};
		for (int i = 0; i < 6; i++) awText(vg, font, 6.2f, i < 4 ? label : out, Vec(jx[i], kJackY - 6.3f), jl[i]);
		awBrand(vg, font, kAlC);
	}
};

struct AlchemyWidget : ModuleWidget {
	AlchemyWidget(Alchemy* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Alchemy.svg")));
		awAddScrews(this);
		AlchemyDisplay* d = createWidget<AlchemyDisplay>(mm2px(Vec(kScrX, kScrY)));
		d->box.size = mm2px(Vec(kScrW, kScrH));
		d->module = module;
		addChild(d);
		AlchemyLabels* labels = createWidget<AlchemyLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AwKnobLarge>(mm2px(Vec(kCutX, kRowY)), module, Alchemy::CUTOFF_PARAM));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(29.0f, kRowY)), module, Alchemy::CUTOFF_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(40.4f, kRowY)), module, Alchemy::FM_INPUT));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(49.6f, kRowY)), module, Alchemy::FM_PARAM));
		addParam(createParamCentered<AwKnobLarge>(mm2px(Vec(kElxX, kRowY)), module, Alchemy::ELIXIR_PARAM));
		const int fp[3] = {Alchemy::IGNIS_PARAM, Alchemy::RES_PARAM, Alchemy::MORPH_PARAM};
		for (int i = 0; i < 3; i++) addParam(createParamCentered<AwKnob>(mm2px(Vec(kFiltX[i], kFiltY)), module, fp[i]));
		addParam(createParamCentered<AwKnob>(mm2px(Vec(70.7f, kFiltY)), module, Alchemy::MIX_PARAM));
		const int ep[4] = {Alchemy::LUNA_PARAM, Alchemy::SOL_PARAM, Alchemy::AETHER_PARAM, Alchemy::OUROBOROS_PARAM};
		for (int i = 0; i < 4; i++) addParam(createParamCentered<AwKnob>(mm2px(Vec(kEthX[i], kEthY)), module, ep[i]));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(8.0f, kJackY)), module, Alchemy::MORPH_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(18.0f, kJackY)), module, Alchemy::ELIXIR_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(32.0f, kJackY)), module, Alchemy::IN_L_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(42.8f, kJackY)), module, Alchemy::IN_R_INPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(59.2f, kJackY)), module, Alchemy::OUT_L_OUTPUT));
		addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(70.0f, kJackY)), module, Alchemy::OUT_R_OUTPUT));
	}
};

Model* modelAlchemy = createModel<Alchemy, AlchemyWidget>("Alchimia");
