// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
// Ametista Waves · shared look for every VCV plugin of the brand
// Header only. Each plugin includes it and copies ../shared/res into its own res/ when it builds (see the Makefile).
#pragma once
#include <rack.hpp>

using namespace rack;

extern Plugin* pluginInstance;

// palette: only violet and magenta tones
static const NVGcolor awMagenta = nvgRGB(0xff, 0x7a, 0xd9);
static const NVGcolor awLilac = nvgRGB(0xe2, 0xcc, 0xff);
static const NVGcolor awViolet = nvgRGB(0xa9, 0x70, 0xff);
static const NVGcolor awLavender = nvgRGB(0xc9, 0xa0, 0xff);
static const NVGcolor awPink = nvgRGB(0xff, 0xd6, 0xff);

// Cinzel / Inter from res/fonts (if present), otherwise Rack's DejaVuSans
inline std::shared_ptr<window::Font> awFont(const char* file) {
	std::string path = asset::plugin(pluginInstance, std::string("res/fonts/") + file);
	std::shared_ptr<window::Font> font;
	if (system::exists(path))   // fonts are optional: no warning in the log when they are not bundled
		font = APP->window->loadFont(path);
	if (!font)
		font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
	return font;
}

// ---------------------------------------------------------------- components

// knob: a hexagonal crystal (10 mm)
struct AwKnob : RoundKnob {
	AwKnob() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnob.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnob_bg.svg")));
	}
};

// the same knob, large (14 mm), for the main control of a module
struct AwKnobLarge : RoundKnob {
	AwKnobLarge() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnobLarge.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnobLarge_bg.svg")));
	}
};

// screw: a round head with a faceted crystal inside and a slot, so it still reads as a screw
struct AwScrew : SvgScrew {
	AwScrew() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwScrew.svg")));
	}
};

// the same knob, small (7 mm), for fine settings
struct AwKnobSmall : RoundKnob {
	AwKnobSmall() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnobSmall.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwKnobSmall_bg.svg")));
	}
};

// jacks: violet ring for inputs, magenta ring for outputs
struct AwPortIn : SvgPort {
	AwPortIn() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwPortIn.svg")));
	}
};

// smaller input for CV next to a knob (6.4 mm)
struct AwPortSmall : SvgPort {
	AwPortSmall() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwPortSmall.svg")));
	}
};

struct AwPortOut : SvgPort {
	AwPortOut() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/components/AwPortOut.svg")));
	}
};

// two-position switch (3.6 × 7.2 mm): value 0 = lever down, value 1 = lever up
struct AwSwitch : SvgSwitch {
	AwSwitch() {
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwSwitch_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwSwitch_1.svg")));
	}
};

// three-position switch (3.6 × 9 mm): value 0 = lever up, 1 = middle, 2 = down
struct AwSwitch3 : SvgSwitch {
	AwSwitch3() {
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwSwitch3_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwSwitch3_1.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwSwitch3_2.svg")));
	}
};

// the same button as a toggle: press once = on (lit), again = off
struct AwToggle : SvgSwitch {
	AwToggle() {
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwButton_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwButton_1.svg")));
	}
};

// small push button (6 mm), lights up while pressed
struct AwButton : SvgSwitch {
	AwButton() {
		momentary = true;
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwButton_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/components/AwButton_1.svg")));
	}
};

// ---------------------------------------------------------------- panel drawing helpers
// (Rack does not draw SVG text: every word on a panel is drawn with these)

inline void awText(NVGcontext* vg, std::shared_ptr<window::Font> font, float size, NVGcolor color, Vec mm, const char* s, int align = NVG_ALIGN_CENTER) {
	Vec p = mm2px(mm);
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, size);
	nvgTextLetterSpacing(vg, size * 0.12f);
	nvgFillColor(vg, color);
	nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
	nvgText(vg, p.x, p.y, s, NULL);
}

// a rounded box whose border opens for its title, written on the line
inline void awGroupBox(NVGcontext* vg, std::shared_ptr<window::Font> font, float x, float y, float w, float h, const char* name, NVGcolor color) {
	Vec a = mm2px(Vec(x, y)), b = mm2px(Vec(x + w, y + h));
	float rr = mm2px(2.2f), pad = mm2px(1.0f), size = 6.4f;
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, size);
	nvgTextLetterSpacing(vg, size * 0.18f);
	float bounds[4];
	float tw = nvgTextBounds(vg, 0.f, 0.f, name, NULL, bounds);
	float g0 = a.x + mm2px(2.6f), g1 = g0 + tw + 2.f * pad;

	nvgBeginPath(vg);
	nvgMoveTo(vg, g1, a.y);
	nvgLineTo(vg, b.x - rr, a.y);
	nvgArcTo(vg, b.x, a.y, b.x, a.y + rr, rr);
	nvgLineTo(vg, b.x, b.y - rr);
	nvgArcTo(vg, b.x, b.y, b.x - rr, b.y, rr);
	nvgLineTo(vg, a.x + rr, b.y);
	nvgArcTo(vg, a.x, b.y, a.x, b.y - rr, rr);
	nvgLineTo(vg, a.x, a.y + rr);
	nvgArcTo(vg, a.x, a.y, a.x + rr, a.y, rr);
	nvgLineTo(vg, g0, a.y);
	nvgStrokeColor(vg, nvgTransRGBA(color, 120));
	nvgStrokeWidth(vg, 0.8f);
	nvgStroke(vg);

	nvgFillColor(vg, nvgTransRGBA(color, 210));
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
	nvgText(vg, g0 + pad, a.y, name, NULL);
}

// the same title height and the same brand line on every module of the brand
static const float kAwTitleY = 7.2f, kAwTitleSize = 15.f;
static const float kAwBrandY = 125.4f, kAwBrandSize = 7.6f;

// a small crystal just left of a centred text
inline void awCrystalLogo(NVGcontext* vg, std::shared_ptr<window::Font> font, float size, const char* s, Vec centreMm) {
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, size);
	nvgTextLetterSpacing(vg, size * 0.12f);
	float bounds[4];
	float tw = nvgTextBounds(vg, 0.f, 0.f, s, NULL, bounds);
	Vec c = mm2px(centreMm);
	float h = mm2px(3.0f);                       // crystal height
	float cx = c.x - tw * 0.5f - mm2px(2.4f), top = c.y - h * 0.55f;
	auto Q = [&](float x, float y) { return Vec(cx + (x - 50.f) / 100.f * h, top + y / 100.f * h); };
	// outline: points 50,5 85,40 70,90 30,90 15,40 (the crystal of the home page)
	const float px[5] = {50, 85, 70, 30, 15}, py[5] = {5, 40, 90, 90, 40};
	nvgBeginPath(vg);
	for (int i = 0; i < 5; i++) {
		Vec q = Q(px[i], py[i]);
		if (i == 0) nvgMoveTo(vg, q.x, q.y);
		else nvgLineTo(vg, q.x, q.y);
	}
	nvgClosePath(vg);
	Vec g0 = Q(15, 5), g1 = Q(85, 90);
	nvgFillPaint(vg, nvgLinearGradient(vg, g0.x, g0.y, g1.x, g1.y, nvgRGB(0xff, 0xd6, 0xff), nvgRGB(0x5a, 0x23, 0x99)));
	nvgFill(vg);
	nvgStrokeColor(vg, nvgTransRGBA(awLilac, 160));
	nvgStrokeWidth(vg, 0.5f);
	nvgStroke(vg);
	// two facets
	nvgBeginPath(vg);
	Vec t = Q(50, 5), m = Q(50, 50);
	nvgMoveTo(vg, t.x, t.y); nvgLineTo(vg, m.x, m.y);
	Vec l = Q(15, 40), r = Q(85, 40);
	nvgMoveTo(vg, l.x, l.y); nvgLineTo(vg, m.x, m.y); nvgLineTo(vg, r.x, r.y);
	nvgStrokeColor(vg, nvgTransRGBA(awLilac, 110));
	nvgStrokeWidth(vg, 0.4f);
	nvgStroke(vg);
}


// module title, always at the same height (letterSpacing: share of the font size)
inline void awTitle(NVGcontext* vg, std::shared_ptr<window::Font> font, float centreXmm, const char* s, float letterSpacing = 0.12f) {
	Vec p = mm2px(Vec(centreXmm, kAwTitleY));
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, kAwTitleSize);
	nvgTextLetterSpacing(vg, kAwTitleSize * letterSpacing);
	nvgFillColor(vg, awLilac);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgText(vg, p.x, p.y, s, NULL);
}

// "AMETISTA WAVES" with the little crystal, always at the same height
inline void awBrand(NVGcontext* vg, std::shared_ptr<window::Font> font, float panelCentreXmm) {
	Vec c = Vec(panelCentreXmm + 2.f, kAwBrandY);
	Vec p = mm2px(c);
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, kAwBrandSize);
	nvgTextLetterSpacing(vg, kAwBrandSize * 0.12f);
	nvgFillColor(vg, nvgTransRGBA(awViolet, 200));
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgText(vg, p.x, p.y, "AMETISTA WAVES", NULL);
	awCrystalLogo(vg, font, kAwBrandSize, "AMETISTA WAVES", c);
}

// the four crystal screws in the corners
inline void awAddScrews(ModuleWidget* w) {
	w->addChild(createWidget<AwScrew>(Vec(RACK_GRID_WIDTH, 0)));
	w->addChild(createWidget<AwScrew>(Vec(w->box.size.x - 2 * RACK_GRID_WIDTH, 0)));
	w->addChild(createWidget<AwScrew>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
	w->addChild(createWidget<AwScrew>(Vec(w->box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
}
