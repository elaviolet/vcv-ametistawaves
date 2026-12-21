// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelVenusRose);
	p->addModel(modelStellarMandala);
	p->addModel(modelAmetista);
	p->addModel(modelAlchemy);
	p->addModel(modelCelestia);
	p->addModel(modelHarmono);
	p->addModel(modelMerkaba);
	p->addModel(modelAcquamarina);
	p->addModel(modelBlank8);
}
