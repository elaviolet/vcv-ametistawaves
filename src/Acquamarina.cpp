// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acquamarina · a ping-pong delay over a breathing sea.
// The echoes bounce left and right like a drop between two walls of glass (dsp/AcquamarinaDelay.hpp).
// TIME: free (20 ms … 2 s) or, with a CLOCK, a division of the beat. REFRACT: the right side gets
// shorter (or the other way round), as light bends entering water. DROPS: only the starts of the notes enter the echoes.
// DEPTH: each echo sinks deeper and darker. TIDE: a slow sway of the times. SEA: filtered noise in long
// waves, only while playing. FREEZE: the input closes and the echoes go round for ever.
#include "plugin.hpp"
#include "dsp/AcquamarinaDelay.hpp"
#include <cmath>

static const float kInVolts = 5.f;                  // ±5 V audio = ±1 inside
static const float kMinTimeS = 0.02f, kMaxFreeS = 2.f;
static const int kBlock = 16;                       // controls are read every 16 samples
static const NVGcolor kAqua = nvgRGB(0x5f, 0xe0, 0xd6);
static const NVGcolor kAquaLine = nvgRGB(0x9c, 0xd8, 0xe8);
static const NVGcolor kAquaPale = nvgRGB(0xc8, 0xf7, 0xf4);

// with a clock (one pulse = one beat): divisions of the beat
static const int kDivs = 12;
static const float kDivRatio[kDivs] = {1.f / 4.f, 1.f / 3.f, 3.f / 8.f, 1.f / 2.f, 2.f / 3.f, 3.f / 4.f, 1.f, 4.f / 3.f, 3.f / 2.f, 2.f, 3.f, 4.f};
static const char* const kDivNames[kDivs] = {"1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2.", "1 bar"};

// gentle limit on the outputs: straight up to 1.2 (6 V), then it bends, never above ±10 V
static float softKnee(float x) {
	float a = std::fabs(x);
	if (a <= 1.2f) return x;
	float y = 1.2f + 0.8f * std::tanh((a - 1.2f) / 0.8f);
	return x < 0.f ? -y : y;
}

// what entered the echoes, remembered for the screen (the drops are drawn from it)
static const int kHist = 1024;
static const float kHistHz = 30.f;   // 1024 / 30 ≈ 34 s

struct Acquamarina : Module {
	enum ParamId { TIME_PARAM, FEEDBACK_PARAM, MIX_PARAM, REFRACT_PARAM, DROPS_PARAM, DEPTH_PARAM, TIDE_PARAM, SEA_PARAM, FREEZE_PARAM, PARAMS_LEN };
	enum InputId { IN_L_INPUT, IN_R_INPUT, CLOCK_INPUT, TIME_INPUT, REFRACT_INPUT, TIDE_INPUT, SEA_INPUT, FREEZE_INPUT, FEEDBACK_INPUT, DROPS_INPUT, INPUTS_LEN };
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	aw::aqua::Engine engine;
	aw::aqua::Settings set;
	int counter = 0;

	// clock
	dsp::SchmittTrigger clockTrig;
	long sinceClock = 0;
	float clockPeriod = 0.f;     // seconds, 0 = no clock yet
	int division = 6;            // with the clock: which division (for the screen and the tooltip)
	bool clocked = false;

	// for the screen
	float hist[kHist] = {};
	int histW = 0;
	float histAcc = 0.f, histPhase = 0.f;
	float showTimeL = 0.3f, showTimeR = 0.3f;

	struct TimeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Acquamarina* m = dynamic_cast<Acquamarina*>(module);
			if (m && m->clocked) return std::string(kDivNames[m->division]) + " of the clock";
			float t = kMinTimeS * std::pow(kMaxFreeS / kMinTimeS, getValue());
			return t < 1.f ? string::f("%.0f ms", t * 1000.f) : string::f("%.2f s", t);
		}
	};

	Acquamarina() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TimeQuantity>(TIME_PARAM, 0.f, 1.f, 0.5f, "Time (with a clock: division of the beat)");
		configParam(FEEDBACK_PARAM, 0.f, 1.f, 0.45f, "Feedback (how many times the drop bounces)", "%", 0.f, 105.f);
		configParam(MIX_PARAM, 0.f, 1.f, 0.4f, "Mix (dry … only water)", "%", 0.f, 100.f);
		configParam(REFRACT_PARAM, -1.f, 1.f, 0.3f, "Refract (centre: both sides alike; right: the left echo waits longer; left: the right one does)", "%", 0.f, 100.f);
		configParam(DROPS_PARAM, 0.f, 1.f, 0.3f, "Drops (only the starts of the notes enter the echoes)", "%", 0.f, 100.f);
		configParam(DEPTH_PARAM, 0.f, 1.f, 0.4f, "Depth (each echo sinks deeper and darker)", "%", 0.f, 100.f);
		configParam(TIDE_PARAM, 0.f, 1.f, 0.2f, "Tide (a slow sway of the echo times)", "%", 0.f, 100.f);
		configParam(SEA_PARAM, 0.f, 1.f, 0.2f, "Sea (filtered noise in long waves, only while playing)", "%", 0.f, 100.f);
		configSwitch(FREEZE_PARAM, 0.f, 1.f, 0.f, "Freeze (the echoes go round for ever, nothing new enters)", {"Off", "On"});
		configInput(IN_L_INPUT, "Left in");
		configInput(IN_R_INPUT, "Right in (empty: the left one)");
		configInput(CLOCK_INPUT, "Clock (one pulse per beat: TIME becomes a division)");
		configInput(TIME_INPUT, "Time CV (±5 V = half the range; with a clock, ±6 divisions)");
		configInput(REFRACT_INPUT, "Refract CV (±5 V = the whole range)");
		configInput(TIDE_INPUT, "Tide CV (0–10 V = full range)");
		configInput(SEA_INPUT, "Sea CV (0–10 V = full range)");
		configInput(FEEDBACK_INPUT, "Feedback CV (0–10 V = full range)");
		configInput(DROPS_INPUT, "Drops CV (0–10 V = full range)");
		configInput(FREEZE_INPUT, "Freeze gate (high = frozen)");
		configOutput(OUT_L_OUTPUT, "Left out");
		configOutput(OUT_R_OUTPUT, "Right out");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		engine.init(APP->engine->getSampleRate());
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		engine.init(e.sampleRate);
		sinceClock = 0;
		clockPeriod = 0.f;
	}

	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		engine.init(APP->engine->getSampleRate());
	}

	float knobCv(int param, int input, float perVolt) {
		return clamp(params[param].getValue() + inputs[input].getVoltage() * perVolt, 0.f, 1.f);
	}

	void controls(float sr) {
		float tk = params[TIME_PARAM].getValue(), tcv = inputs[TIME_INPUT].getVoltage();
		clocked = inputs[CLOCK_INPUT].isConnected() && clockPeriod > 0.f;
		float t;
		if (clocked) {
			division = clamp((int) std::round(tk * (kDivs - 1) + tcv * 1.2f), 0, kDivs - 1);
			t = clockPeriod * kDivRatio[division];
			while (t > aw::aqua::kMaxSeconds) t *= 0.5f;   // too long for the memory: half as long
		}
		else t = kMinTimeS * std::pow(kMaxFreeS / kMinTimeS, clamp(tk + tcv * 0.1f, 0.f, 1.f));
		set.timeS = t;
		set.feedback = knobCv(FEEDBACK_PARAM, FEEDBACK_INPUT, 0.1f) * 1.05f;
		set.mix = params[MIX_PARAM].getValue();
		set.refract = clamp(params[REFRACT_PARAM].getValue() + inputs[REFRACT_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		set.drops = knobCv(DROPS_PARAM, DROPS_INPUT, 0.1f);
		set.tone = 1.f - params[DEPTH_PARAM].getValue();   // deep = dark
		set.tide = knobCv(TIDE_PARAM, TIDE_INPUT, 0.1f);
		set.sea = knobCv(SEA_PARAM, SEA_INPUT, 0.1f);
		set.freeze = params[FREEZE_PARAM].getValue() > 0.5f || inputs[FREEZE_INPUT].getVoltage() > 1.f;
		showTimeL = engine.dL / sr;
		showTimeR = engine.dR / sr;
	}

	void process(const ProcessArgs& args) override {
		// clock: the time between two pulses is one beat
		sinceClock++;
		if (clockTrig.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f)) {
			if (sinceClock > (long) (0.01f * args.sampleRate) && sinceClock < (long) (8.f * args.sampleRate))
				clockPeriod = (float) sinceClock / args.sampleRate;
			sinceClock = 0;
		}
		if (!inputs[CLOCK_INPUT].isConnected()) clockPeriod = 0.f;

		if (counter-- <= 0) {
			counter = kBlock - 1;
			controls(args.sampleRate);
		}

		float inL = inputs[IN_L_INPUT].getVoltage() / kInVolts;
		float inR = (inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltage() : inputs[IN_L_INPUT].getVoltage()) / kInVolts;
		float L, R;
		engine.process(set, inL, inR, L, R);
		outputs[OUT_L_OUTPUT].setVoltage(kInVolts * softKnee(L));
		outputs[OUT_R_OUTPUT].setVoltage(kInVolts * softKnee(R));

		// remember what entered (the loudest moment of each 1/30 s); frozen, the memory stops too
		histAcc = std::max(histAcc, engine.lastIn);
		histPhase += kHistHz * args.sampleTime;
		if (histPhase >= 1.f) {
			histPhase -= 1.f;
			if (!set.freeze) {
				hist[histW] = histAcc;
				histW = (histW + 1) % kHist;
			}
			histAcc = 0.f;
		}
	}

	// level that entered `ago` seconds ago
	float entered(float ago) const {
		int n = (int) std::round(ago * kHistHz);
		if (n < 1 || n >= kHist) return 0.f;
		return hist[(histW - n + kHist) % kHist];
	}
};


// ---------------------------------------------------------------- panel layout (18 HP, like Ametista)
static const float kW = 91.44f, kC = 45.72f;
static const float kScreenX = 4.2f, kScreenY = 13.f, kScreenW = 83.04f, kScreenH = 34.f;
static const float kRowY = 59.4f;                                         // FREEZE (button + gate) · TIME · FEEDBACK · MIX
static const float kFreezeX = 9.6f, kFreezeGateX = 20.4f, kFeedbackX = 66.8f, kMixX = 80.2f;
static const float kWaterY = 68.2f, kCvY = 88.2f, kBoxH = 18.4f;          // the two boxes
static const float kWaterKnobY = kWaterY + 11.1f, kCvJackY = kCvY + 11.1f;
static const float kCol5[5] = {11.4f, 28.6f, kC, 62.8f, 80.f};            // DROPS REFRACT DEPTH TIDE SEA
static const float kCol6[6] = {9.72f, 24.12f, 38.52f, 52.92f, 67.32f, 81.72f};   // CV: TIME FEEDBACK DROPS REFRACT TIDE SEA
static const float kJackY = 116.8f;                                        // CLOCK · IN L, IN R · OUT L, OUT R
static const float kClockX = 14.f, kInX[2] = {40.6f, 51.4f}, kOutX[2] = {71.3f, 82.1f};

// the same crystal knobs and jacks of the plugin, with the touch of aqua of this module
struct AqKnob : RoundKnob {
	AqKnob() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/aqua/AqKnob.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnob_bg.svg")));
	}
};
struct AqKnobLarge : RoundKnob {
	AqKnobLarge() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/aqua/AqKnobLarge.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnobLarge_bg.svg")));
	}
};
struct AqPortOut : SvgPort {
	AqPortOut() { setSvg(Svg::load(asset::plugin(pluginInstance, "res/aqua/AqPortOut.svg"))); }
};
struct AqToggle : SvgSwitch {
	AqToggle() {
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwButton_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/aqua/AqToggle_1.svg")));
	}
};

// The screen: the quartz turning in the middle; a ray of light bounces from it between two walls of
// glass (left, right, left…) and goes down to the sea, a light at each bounce as bright as that echo
// is now; each echo that arrives lets a small drop fall from its bounce into the water. REFRACT moves the walls, DROPS breaks the ray into dashes, SEA raises the water, TIDE moves it
// up and down (and sways the walls). Dust of light twinkles in the dark.
struct AcquamarinaDisplay : Widget {
	Acquamarina* module = nullptr;
	float turn = 0.f, glowS = 0.f, t = 0.f;
	double last = -1.0;
	static const int kEchoes = 7;
	float dustX[40], dustY[40], dustPh[40];
	bool dustReady = false;
	struct Drop { float x, y, vy, r, a; };
	struct Bit { float x, y, vx, vy, life; };
	struct Ring { float x, life, a; };
	Drop drops[32]; int nDrops = 0;
	Bit bits[64]; int nBits = 0;
	Ring rings[32]; int nRings = 0;
	float prevA[kEchoes + 1] = {};
	float seaLevel = 4.f;

	static void glow(NVGcontext* vg, float x, float y, float r, NVGcolor col, int alpha) {
		nvgBeginPath(vg);
		nvgCircle(vg, x, y, r);
		nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 0.f, r, nvgTransRGBA(col, (unsigned char) clamp(alpha, 0, 255)), nvgTransRGBA(col, 0)));
		nvgFill(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) { Widget::drawLayer(args, layer); return; }
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = last < 0 ? 0.f : (float) std::min(0.1, now - last);
		last = now;
		t += dt;
		float W = box.size.x, H = box.size.y, cx = W * 0.5f, mm = mm2px(1.f);
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!dustReady) {
			for (int i = 0; i < 40; i++) {
				dustX[i] = W * (0.03f + 0.94f * random::uniform());
				dustY[i] = H * (0.06f + 0.7f * random::uniform());
				dustPh[i] = 6.28f * random::uniform();
			}
			dustReady = true;
		}

		bool frozen = module ? module->set.freeze : false;
		float fb = module ? module->set.feedback : 0.45f;
		float tL = module ? module->showTimeL : 0.3f, tR = module ? module->showTimeR : 0.24f;
		float sea = module ? module->set.sea : 0.2f;
		float wet = module ? module->engine.wetLevel : 0.1f;
		glowS += (std::min(1.f, wet * 4.f) - glowS) * std::min(1.f, dt * 3.f);
		if (!frozen) turn += dt * (0.25f + 0.5f * glowS);

		nvgSave(vg);
		nvgScissor(vg, 0, 0, W, H);
		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);

		// dust of light, twinkling
		for (int i = 0; i < 40; i++) {
			float tw = 0.5f + 0.5f * std::sin(t * (0.7f + 0.05f * i) + dustPh[i]);
			nvgBeginPath(vg);
			nvgCircle(vg, dustX[i], dustY[i], (0.12f + 0.1f * tw) * mm);
			nvgFillColor(vg, nvgTransRGBA(i % 3 ? kAquaPale : awLilac, (unsigned char) (40 + 120 * tw * tw)));
			nvgFill(vg);
		}

		// the sea: a soft light on the water and two lines of waves
		float tide = module ? module->set.tide : 0.2f;
		float tidePhase = module ? (float) module->engine.tidePh[0] : t * 0.11f;
		float tideWave = std::sin(2.f * (float) M_PI * tidePhase);          // the same slow wave that sways the echoes
		seaLevel += ((3.6f + 7.5f * sea) - seaLevel) * std::min(1.f, dt * 2.f);   // mm of water: SEA raises it
		float seaY = H - mm * (seaLevel + 3.f * tide * tideWave);
		float swell = module ? sea * (0.3f + module->engine.seaWave) * (0.25f + 0.75f * module->engine.seaGate) : 0.3f;
		float waveH = mm * (0.35f + 1.1f * swell + 0.6f * tide);
		float waveSpeed = 0.5f + 0.9f * tide;   // TIDE makes the water livelier
		// the body of the water: filled from the front wave down to the bottom, lighter at the surface
		nvgBeginPath(vg);
		for (int i = 0; i <= 80; i++) {
			float x = W * i / 80.f;
			float y = seaY + waveH * std::sin(x / W * 12.f + t * waveSpeed);
			if (i == 0) nvgMoveTo(vg, x, y); else nvgLineTo(vg, x, y);
		}
		nvgLineTo(vg, W, H); nvgLineTo(vg, 0, H); nvgClosePath(vg);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0, seaY - waveH, 0, H, nvgTransRGBA(kAqua, (unsigned char) (20 + 18 * swell)), nvgTransRGBA(awViolet, 12)));
		nvgFill(vg);
		// glints: little lights that sparkle on the water and just under it
		for (int i = 0; i < 28; i++) {
			float gx = dustX[i % 40] + std::fmod(t * mm * (0.6f + 1.4f * tide) * (i % 2 ? 1.f : -1.f), W * 0.25f);
			gx = std::fmod(gx + W, W);
			float under = (i % 3) * mm * 1.6f;
			float gy = seaY + waveH * std::sin(gx / W * 12.f + t * waveSpeed) + under + mm * 0.2f;
			float tw = std::sin(t * (1.6f + 0.13f * i) + dustPh[i % 40]);
			if (tw < 0.35f) continue;
			float b = (tw - 0.35f) / 0.65f;
			nvgBeginPath(vg);
			nvgCircle(vg, gx, gy, mm * (0.1f + 0.12f * b));
			nvgFillColor(vg, nvgTransRGBA(kAquaPale, (unsigned char) ((under > 0.f ? 90 : 200) * b)));
			nvgFill(vg);
		}
		for (int j = 0; j < 2; j++) {
			float base = seaY + mm * 1.4f * j;
			nvgBeginPath(vg);
			for (int i = 0; i <= 80; i++) {
				float x = W * i / 80.f;
				float y = base + waveH * std::sin(x / W * 12.f + t * (waveSpeed + 0.2f * j) + j * 1.7f);
				if (i == 0) nvgMoveTo(vg, x, y); else nvgLineTo(vg, x, y);
			}
			nvgStrokeColor(vg, nvgTransRGBA(j ? awViolet : kAqua, j ? 70 : 140));
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
		}

		// the crystal: the double-pointed quartz of Ametista, in aqua, turning on itself
		Vec c = Vec(cx, H * 0.5f - mm * 2.6f);
		float s = H * 0.42f;
		glow(vg, c.x, c.y, s * 0.95f, kAqua, (int) (16 + 46 * glowS + (frozen ? 36 : 0)));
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
			nvgFillColor(vg, nvgTransRGBA(kAqua, alpha / 3)); nvgFill(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, tipT.x, tipT.y); nvgLineTo(vg, top[i].x, top[i].y); nvgLineTo(vg, top[j].x, top[j].y); nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(kAqua, alpha / 2)); nvgFill(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, tipB.x, tipB.y); nvgLineTo(vg, bot[i].x, bot[i].y); nvgLineTo(vg, bot[j].x, bot[j].y); nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(kAqua, alpha / 3)); nvgFill(vg);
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
		nvgStrokeColor(vg, nvgTransRGBA(frozen ? kAquaPale : kAquaLine, (int) (130 + 120 * glowS)));
		nvgStrokeWidth(vg, 0.8f); nvgLineJoin(vg, NVG_ROUND); nvgStroke(vg);

		// the echoes: a ray of light bounces between two walls of glass, left, right, left…, going down
		// a little at each bounce until it sinks into the sea. Each wall stands as far from the crystal as
		// the waiting time of its side (REFRACT moves them apart); each bounce is a light, as bright as
		// that echo is loud now; with DROPS the ray breaks into dashes and the lights get small and sharp.
		float dropsAmt = module ? module->set.drops : 0.3f;
		float tAvg = std::max(0.001f, 0.5f * (tL + tR));
		float sway = mm * 1.2f * tide * std::sin(2.f * (float) M_PI * tidePhase + 1.3f);
		// the walls show the difference a little bigger than it is (squared), so REFRACT is easy to see
		float wallL = cx - W * 0.30f * (tL / tAvg) * (tL / tAvg) + sway, wallR = cx + W * 0.30f * (tR / tAvg) * (tR / tAvg) + sway;
		for (float x : {wallL, wallR}) {
			nvgBeginPath(vg);
			for (float y = mm * 5.f; y < seaY - mm * 1.f; y += mm * 1.6f) { nvgMoveTo(vg, x, y); nvgLineTo(vg, x, y + mm * 0.5f); }
			nvgStrokeColor(vg, nvgTransRGBA(kAquaLine, 60));
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
		}
		Vec prev = Vec(cx, c.y + s * 0.58f);                               // from the lower point of the crystal
		float yTop = c.y + s * 0.2f, yBottom = seaY - mm * 1.2f;
		for (int k = 1; k <= kEchoes; k++) {
			bool left = (k % 2) == 1;
			float when = (float) ((k + 1) / 2) * tL + (float) (k / 2) * tR;   // L, then R, then L…
			float lvl = module ? module->entered(when) : (k < 6 ? 0.45f : 0.f);
			float amp = lvl * std::pow(std::max(fb, 0.01f), (float) (k - 1));
			float a = clamp(amp * 2.2f, 0.f, 1.f);
			// DEPTH: deeper, each bounce is dimmer and more violet, as each echo is darker
			float dark = 1.f - (module ? module->set.tone : 0.6f);
			float fade = std::pow(1.f - 0.45f * dark, (float) (k - 1));
			float mixV = clamp(dark * (float) k / kEchoes * 1.4f, 0.f, 1.f);
			NVGcolor rayCol = nvgLerpRGBA(kAqua, awViolet, mixV), lightCol = nvgLerpRGBA(kAquaPale, awLavender, mixV);
			a *= fade;
			float u = (float) k / kEchoes;
			Vec p = Vec(left ? wallL : wallR, yTop + (yBottom - yTop) * u);
			if (k == kEchoes) p.y = seaY - mm * 2.5f;
			// each echo that arrives lets a small drop fall from its bounce into the water
			if (module && !frozen && a - prevA[k] > 0.02f && nDrops < 32)
				drops[nDrops++] = {p.x, p.y + mm * 0.6f, 0.f, mm * (0.22f + 0.28f * std::sqrt(a)), 0.45f + 0.55f * a};
			prevA[k] = a;
			// the ray: whole, or broken into dashes with DROPS
			{
				int pieces = 14;
				float gap = clamp(dropsAmt * 0.75f, 0.f, 0.75f);
				nvgBeginPath(vg);
				for (int q = 0; q < pieces; q++) {
					float f0 = (float) q / pieces, f1 = f0 + (1.f - gap) / pieces;
					Vec q0 = prev.plus(p.minus(prev).mult(f0)), q1 = prev.plus(p.minus(prev).mult(f1));
					nvgMoveTo(vg, q0.x, q0.y); nvgLineTo(vg, q1.x, q1.y);
				}
				nvgStrokeColor(vg, nvgTransRGBA(rayCol, (unsigned char) (25 + 200 * a)));
				nvgStrokeWidth(vg, 0.6f + 0.9f * a);
				nvgStroke(vg);
			}
			// the bounce: a light, small and sharp with DROPS, wide and soft without
			if (a > 0.01f) {
				float r = mm * (0.6f + 1.6f * std::sqrt(a)) * (1.f - 0.45f * dropsAmt);
				glow(vg, p.x, p.y, r * (2.2f - dropsAmt), rayCol, (int) (140 * a));
				nvgBeginPath(vg);
				nvgCircle(vg, p.x, p.y, mm * (0.16f + 0.22f * a));
				nvgFillColor(vg, nvgTransRGBA(lightCol, (unsigned char) (110 + 140 * a)));
				nvgFill(vg);
			}
			prev = p;
		}
		// the small drops: they fall, enter the water and leave a ring and two tiny droplets
		float g = 40.f * mm;
		for (int i = 0; i < nDrops; i++) {
			Drop& d = drops[i];
			d.vy += g * dt;
			d.y += d.vy * dt;
			if (d.y >= seaY) {
				if (nRings < 32) rings[nRings++] = {d.x, 1.f, d.a};
				for (int b = 0; b < 2 && nBits < 64; b++)
					bits[nBits++] = {d.x, seaY - mm * 0.2f, (b ? 1.f : -1.f) * mm * 1.3f, -mm * 4.5f, 1.f};
				drops[i] = drops[--nDrops]; i--;
				continue;
			}
			nvgBeginPath(vg);
			nvgMoveTo(vg, d.x, d.y - d.r * 2.4f);
			nvgBezierTo(vg, d.x + d.r * 0.25f, d.y - d.r * 1.5f, d.x + d.r, d.y - d.r * 0.8f, d.x + d.r, d.y);
			nvgArc(vg, d.x, d.y, d.r, 0.f, (float) M_PI, NVG_CW);
			nvgBezierTo(vg, d.x - d.r, d.y - d.r * 0.8f, d.x - d.r * 0.25f, d.y - d.r * 1.5f, d.x, d.y - d.r * 2.4f);
			nvgClosePath(vg);
			nvgFillColor(vg, nvgTransRGBA(kAquaPale, (unsigned char) (200 * d.a)));
			nvgFill(vg);
		}
		for (int i = 0; i < nRings; i++) {
			Ring& r = rings[i];
			r.life -= dt * 1.0f;
			if (r.life <= 0.f) { rings[i] = rings[--nRings]; i--; continue; }
			float q = 1.f - r.life;
			nvgBeginPath(vg);
			nvgEllipse(vg, r.x, seaY + mm * 0.3f, mm * (0.5f + 2.6f * q), mm * (0.15f + 0.45f * q));
			nvgStrokeColor(vg, nvgTransRGBA(kAqua, (unsigned char) (160 * r.a * r.life)));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
		}
		for (int i = 0; i < nBits; i++) {
			Bit& b = bits[i];
			b.life -= dt * 2.f;
			b.vy += g * 0.6f * dt;
			b.x += b.vx * dt;
			b.y += b.vy * dt;
			if (b.life <= 0.f || b.y > seaY + mm * 0.4f) { bits[i] = bits[--nBits]; i--; continue; }
			nvgBeginPath(vg);
			nvgCircle(vg, b.x, b.y, mm * 0.13f);
			nvgFillColor(vg, nvgTransRGBA(kAquaPale, (unsigned char) (210 * b.life)));
			nvgFill(vg);
		}
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);

		// words: the time (or the division) on the left, FREEZE on the right
		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 0.8f);
			std::string time;
			if (module && module->clocked) time = std::string(kDivNames[module->division]) + "  CLOCK";
			else time = tL < 1.f ? string::f("%.0f ms", tL * 1000.f) : string::f("%.2f s", tL);
			nvgFillColor(vg, nvgTransRGBA(awLilac, 200));
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgText(vg, mm * 2.6f, mm * 3.0f, time.c_str(), NULL);
			if (frozen) {
				nvgFillColor(vg, nvgTransRGBA(kAqua, 240));
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
				nvgText(vg, W - mm * 2.6f, mm * 3.0f, "FREEZE", NULL);
			}
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

struct AcquamarinaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor aqua = nvgTransRGBA(kAqua, 235);
		awTitle(vg, font, kC, "ACQUAMARINA", 0.25f);
		// the row of the time: freeze (button + gate) | TIME | FEEDBACK | MIX
		awText(vg, font, 6.4f, aqua, Vec(0.5f * (kFreezeX + kFreezeGateX), kRowY - 6.7f), "FREEZE");
		awText(vg, font, 7.2f, label, Vec(kC, kRowY - 9.6f), "TIME");
		awText(vg, font, 6.6f, label, Vec(kFeedbackX, kRowY - 7.6f), "FEEDBACK");
		awText(vg, font, 7.2f, label, Vec(kMixX, kRowY - 7.6f), "MIX");
		awGroupBox(vg, font, 2.2f, kWaterY, kW - 4.4f, kBoxH, "WATER", awLavender);
		const char* w[5] = {"DROPS", "REFRACT", "DEPTH", "TIDE", "SEA"};
		for (int i = 0; i < 5; i++) awText(vg, font, 7.0f, label, Vec(kCol5[i], kWaterKnobY - 7.6f), w[i]);
		awGroupBox(vg, font, 2.2f, kCvY, kW - 4.4f, kBoxH, "CV", kAqua);
		const char* cv[6] = {"TIME", "FEEDBACK", "DROPS", "REFRACT", "TIDE", "SEA"};
		for (int i = 0; i < 6; i++) awText(vg, font, 6.0f, label, Vec(kCol6[i], kCvJackY - 6.7f), cv[i]);
		const float jl = kJackY - 6.7f;
		awText(vg, font, 6.4f, label, Vec(kClockX, jl), "CLOCK");
		awText(vg, font, 6.4f, label, Vec(kInX[0], jl), "IN L");
		awText(vg, font, 6.4f, label, Vec(kInX[1], jl), "IN R");
		awText(vg, font, 6.4f, aqua, Vec(kOutX[0], jl), "OUT L");
		awText(vg, font, 6.4f, aqua, Vec(kOutX[1], jl), "OUT R");
		awBrand(vg, font, kC);
	}
};

struct AcquamarinaWidget : ModuleWidget {
	AcquamarinaWidget(Acquamarina* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Acquamarina.svg")));
		awAddScrews(this);

		AcquamarinaDisplay* display = createWidget<AcquamarinaDisplay>(mm2px(Vec(kScreenX, kScreenY)));
		display->box.size = mm2px(Vec(kScreenW, kScreenH));
		display->module = module;
		addChild(display);

		AcquamarinaLabels* labels = createWidget<AcquamarinaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AqToggle>(mm2px(Vec(kFreezeX, kRowY)), module, Acquamarina::FREEZE_PARAM));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kFreezeGateX, kRowY)), module, Acquamarina::FREEZE_INPUT));
		addParam(createParamCentered<AqKnobLarge>(mm2px(Vec(kC, kRowY)), module, Acquamarina::TIME_PARAM));
		addParam(createParamCentered<AqKnob>(mm2px(Vec(kFeedbackX, kRowY)), module, Acquamarina::FEEDBACK_PARAM));
		addParam(createParamCentered<AqKnob>(mm2px(Vec(kMixX, kRowY)), module, Acquamarina::MIX_PARAM));

		const int w[5] = {Acquamarina::DROPS_PARAM, Acquamarina::REFRACT_PARAM, Acquamarina::DEPTH_PARAM, Acquamarina::TIDE_PARAM, Acquamarina::SEA_PARAM};
		for (int i = 0; i < 5; i++) addParam(createParamCentered<AqKnob>(mm2px(Vec(kCol5[i], kWaterKnobY)), module, w[i]));
		const int cv[6] = {Acquamarina::TIME_INPUT, Acquamarina::FEEDBACK_INPUT, Acquamarina::DROPS_INPUT, Acquamarina::REFRACT_INPUT, Acquamarina::TIDE_INPUT, Acquamarina::SEA_INPUT};
		for (int i = 0; i < 6; i++) addInput(createInputCentered<AwPortIn>(mm2px(Vec(kCol6[i], kCvJackY)), module, cv[i]));

		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kClockX, kJackY)), module, Acquamarina::CLOCK_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[0], kJackY)), module, Acquamarina::IN_L_INPUT));
		addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[1], kJackY)), module, Acquamarina::IN_R_INPUT));
		addOutput(createOutputCentered<AqPortOut>(mm2px(Vec(kOutX[0], kJackY)), module, Acquamarina::OUT_L_OUTPUT));
		addOutput(createOutputCentered<AqPortOut>(mm2px(Vec(kOutX[1], kJackY)), module, Acquamarina::OUT_R_OUTPUT));
	}
};

Model* modelAcquamarina = createModel<Acquamarina, AcquamarinaWidget>("Acquamarina");
