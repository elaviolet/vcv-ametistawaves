// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
// 8 HP blank panel: nothing to patch, only the sky
#include "plugin.hpp"
#include "AwComponents.hpp"

struct Blank8 : Module {
	Blank8() { config(0, 0, 0, 0); }
};

// the brand on two lines: on 8 HP one line would run under the screws
struct Blank8Labels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcolor c = nvgTransRGBA(awViolet, 200);
		awText(args.vg, font, kAwBrandSize, c, Vec(20.32f, 115.6f), "AMETISTA");
		awText(args.vg, font, kAwBrandSize, c, Vec(20.32f, 119.0f), "WAVES");
	}
};

struct Blank8Widget : ModuleWidget {
	Blank8Widget(Blank8* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Blank8.svg")));
		awAddScrews(this);
		Blank8Labels* labels = createWidget<Blank8Labels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);
	}
};

Model* modelBlank8 = createModel<Blank8, Blank8Widget>("Blank8");
