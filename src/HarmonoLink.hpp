#pragma once
// Messages between Stellar Mandala and the Harmono expander placed on its right.
// Stellar Mandala -> Harmono: the voices that sound. Harmono -> Stellar Mandala: tuning.

struct StellarToHarmono {
	int n = 0;              // voices in the chord
	float freq[5] = {};     // Hz
	float level[5] = {};    // 0..1 (play modes)
	int rootClass = 0, chordIdx = 0;
	float rot = 0.f;        // orbit angle of the root, radians
};

struct HarmonoToStellar {
	bool just = false;      // pure ratios instead of equal temperament
};
