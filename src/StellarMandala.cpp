// Copyright (C) 2026 Daniela Bevilacqua - Ametista Waves
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stellar Mandala · a spatial chord oscillator made of mandalas.
// One note in, a chord out; every voice is a mandala of circles turning on circles
// (see dsp/MandalaVoice.hpp), drawn on the screen exactly as it sounds.
// Three views, each with its own sound: TRACE (pure), SPIRO (every note is drawn,
// circle after circle), YANTRA (mirrored twin + octave rings).
// The voices circle around your head (ORBIT), each at its own place (SPREAD).
#include "plugin.hpp"
#include "dsp/MandalaVoice.hpp"
#include <cmath>

#include "Chords.hpp"
#include "HarmonoLink.hpp"

static const float kA432 = -0.026466f;   // log2(432 / 440)

// just intonation: ratio of each semitone above the root
static const float kJust[12] = {1.f, 16.f / 15.f, 9.f / 8.f, 6.f / 5.f, 5.f / 4.f, 4.f / 3.f, 45.f / 32.f, 3.f / 2.f, 8.f / 5.f, 5.f / 3.f, 9.f / 5.f, 15.f / 8.f};
static const int kMaxVoices = 5;
static const char* const kViewNames[3] = {"TRACE", "SPIRO", "YANTRA"};

// colours of the voices on the screen (root first)
// (no pale lilac or pink: drawn one over the other they looked white)
static const NVGcolor kVoiceCol[kMaxVoices] = {awMagenta, awViolet, awLavender, nvgRGB(0xd9, 0x7c, 0xff), nvgRGB(0xc0, 0x5c, 0xf0)};

struct StellarMandala : Module {
	enum ParamId {
		VIEW_PARAM, CHORD_PARAM, INVERT_PARAM, VOICING_PARAM, TUNE_PARAM,
		PETALS_PARAM, BLOOM_PARAM, SPIN_PARAM, DRIFT_PARAM, SOFT_PARAM,
		ORBIT_PARAM, WIDTH_PARAM, SPREAD_PARAM, BREATH_PARAM, BINAURAL_PARAM,
		DRAW_PARAM, LOOP_PARAM, MIRROR_PARAM, RINGS_PARAM, BEAT_PARAM,
		PLAY_PARAM, PATTERN_PARAM, RATE_PARAM, DECAY_PARAM, PAD_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, TRIG_INPUT, CHORD_INPUT, PETALS_INPUT, BLOOM_INPUT, ORBIT_INPUT,
		SPIN_INPUT, DRIFT_INPUT, SOFT_INPUT, WIDTH_INPUT, SPREAD_INPUT, BREATH_INPUT, BINAURAL_INPUT,
		CLOCK_INPUT, RESET_INPUT, PLAY_INPUT, PATTERN_INPUT, RATE_INPUT, DECAY_INPUT, PAD_INPUT,
		INPUTS_LEN
	};
	enum OutputId { PITCH_OUTPUT, VOICES_L_OUTPUT, VOICES_R_OUTPUT, MIX_L_OUTPUT, MIX_R_OUTPUT, GATE_OUTPUT, OUTPUTS_LEN };
	enum PlayMode { PLAY_CHORD, PLAY_STRUM, PLAY_ARP };
	enum LightId { LIGHTS_LEN };

	aw::MandalaVoice voices[kMaxVoices];
	aw::Orbiter orbiters[kMaxVoices];
	// PAD: a second set of voices one octave below, holding the chord under the arpeggio
	aw::MandalaVoice padVoices[kMaxVoices];
	aw::Orbiter padOrbiters[kMaxVoices];
	float padGain = 0.f;
	bool strumDown = false;
	aw::MandalaParams mp;
	dsp::SchmittTrigger trig;
	int blockCount = 0;
	static const int kBlock = 32;   // controls are read every 32 samples, the sound runs every sample
	float orbitPhase = 0.f;
	float psi[kMaxVoices] = {};     // each voice's place on the orbit (smoothed)
	int lastNoteKey = -999999;

	// play modes: per-voice level (1 = sounding), arpeggio and strum
	float level[kMaxVoices] = {1.f, 1.f, 1.f, 1.f, 1.f};
	bool attacking[kMaxVoices] = {}, dipping[kMaxVoices] = {}, releasing[kMaxVoices] = {};
	int lastStrumKey = -999999;
	int order[kMaxVoices] = {0, 1, 2, 3, 4};   // voices sorted by pitch, low to high
	int playMode = PLAY_CHORD, pattern = 0, arpPos = -1, arpLast = -1;
	float padFloor = 0.f, rate01 = 0.5f, decayS = 0.6f, sinceClock = 0.f, clockPeriod = 0.5f, internalPhase = 0.f, multTimer = 0.f;
	int divCount = 0, multCount = 0, strumNext = -1;
	float strumTimer = 0.f;
	dsp::SchmittTrigger clockTrig, resetTrig;
	dsp::PulseGenerator gatePulse;
	float width = 0.8f, spread = 0.5f, orbitHz = 0.1f;
	// Harmono expander on the right
	float voiceFreq[kMaxVoices] = {};
	bool justTuning = false;
	HarmonoToStellar fromHarmono[2];
	bool a432 = true;

	// shared with the display
	int chordIdx = 4, numVoices = 4, rootClass = 9;
	int pitchClass[kMaxVoices] = {};

	StellarMandala() : voices{aw::MandalaVoice(0.f), aw::MandalaVoice(1.7f), aw::MandalaVoice(3.4f), aw::MandalaVoice(5.1f), aw::MandalaVoice(6.8f)} {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		rightExpander.producerMessage = &fromHarmono[0];
		rightExpander.consumerMessage = &fromHarmono[1];
		configSwitch(VIEW_PARAM, 0.f, 2.f, 0.f, "View (each one has its own sound)",
			{"Trace: the pure mandala", "Spiro: every note is drawn, circle after circle", "Yantra: mirrored twin and octave rings"});
		std::vector<std::string> names;
		for (int i = 0; i < kNumChords; i++) names.push_back(kChords[i].name);
		configSwitch(CHORD_PARAM, 0.f, (float) (kNumChords - 1), 0.f, "Chord", names);
		configParam(INVERT_PARAM, -4.f, 4.f, 0.f, "Inversion");
		paramQuantities[INVERT_PARAM]->snapEnabled = true;
		configSwitch(VOICING_PARAM, 0.f, 2.f, 0.f, "Voicing", {"Close", "Open (drop 2)", "Wide"});
		configParam(TUNE_PARAM, -24.f, 24.f, 0.f, "Tune", " semitones");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;

		configParam(PETALS_PARAM, 2.f, 12.f, 5.f, "Petals (symmetry: which harmonics sound, 1 + k·N)");
		paramQuantities[PETALS_PARAM]->snapEnabled = true;
		configParam(BLOOM_PARAM, 0.f, 0.95f, 0.55f, "Bloom (outer circles: brightness)", "%", 0.f, 100.f / 0.95f);
		configParam(SPIN_PARAM, -1.f, 1.f, 0.f, "Spin (−100 % backward circles only, +100 % forward only)", "%", 0.f, 100.f);
		configParam(DRIFT_PARAM, 0.f, 1.f, 0.f, "Drift (breaks the symmetry: bells)");
		configParam(SOFT_PARAM, 0.f, 1.f, 0.4f, "Soft (higher circles quieter)", "%", 0.f, 100.f);

		configParam(ORBIT_PARAM, -1.f, 1.f, 0.1f, "Orbit (turns per second around your head; negative = the other way)", " Hz");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.8f, "Width (how far the voices travel around you)", "%", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread (each chord voice at its own place on the orbit)", "%", 0.f, 100.f);
		configParam(BREATH_PARAM, 0.f, 1.f, 0.3f, "Breath (petals open and close)", "%", 0.f, 100.f);
		configParam(BINAURAL_PARAM, 0.f, 12.f, 0.f, "Binaural beat (the ears differ by this much, half each way; headphones)", " Hz");

		configParam(DRAW_PARAM, 0.f, 1.f, 0.725f, "Draw time (SPIRO: how fast the circles enter)", " s", 80.f, 0.05f);
		configSwitch(LOOP_PARAM, 0.f, 1.f, 0.f, "Loop (SPIRO: draw again by itself)", {"Off", "On"});
		configParam(MIRROR_PARAM, 0.f, 1.f, 0.7f, "Mirror (YANTRA: the mirrored twin)", "%", 0.f, 100.f);
		configParam(RINGS_PARAM, 0.f, 1.f, 0.6f, "Rings (YANTRA: octaves above and below)", "%", 0.f, 100.f);
		configParam(BEAT_PARAM, 0.f, 15.f, 4.f, "Beat (YANTRA: detune of the twin, slow swaying)", " cents");
		configSwitch(PLAY_PARAM, 0.f, 2.f, 0.f, "Play", {"Chord: all notes together", "Strum: the notes enter one by one and stay", "Arp: one note at a time"});
		configSwitch(PATTERN_PARAM, 0.f, 4.f, 0.f, "Pattern (Arp and Strum)", {"Up", "Down", "Up-down", "Random", "Star"});
		configParam(RATE_PARAM, 0.f, 1.f, 0.5f, "Rate (Arp: speed, or ÷4 … ×4 of the clock when CLOCK is patched; Strum: 120 ms … 7 ms between the notes)", "%", 0.f, 100.f);
		configParam(DECAY_PARAM, 0.f, 1.f, 0.5f, "Decay (Arp: how long each note rings; Strum: how long the pluck takes to settle)", " s", 80.f, 0.05f);
		configParam(PAD_PARAM, 0.f, 1.f, 0.f, "Pad (Arp: the chord held one octave below the arpeggio)", "%", 0.f, 100.f);

		configInput(VOCT_INPUT, "Root V/oct (0 V = C4)");
		configInput(TRIG_INPUT, "Trigger (SPIRO: draw again). Unpatched: every new note is drawn");
		configInput(CHORD_INPUT, "Chord CV (0–10 V across all chords; when patched the TYPE knob is ignored)");
		configInput(PETALS_INPUT, "Petals CV (1 V per petal)");
		configInput(BLOOM_INPUT, "Bloom CV (0–10 V = full range)");
		configInput(ORBIT_INPUT, "Orbit CV (1 V = 0.1 turn per second)");
		configInput(SPIN_INPUT, "Spin CV (±5 V = full range)");
		configInput(DRIFT_INPUT, "Drift CV (0–10 V = full range)");
		configInput(SOFT_INPUT, "Soft CV (0–10 V = full range)");
		configInput(WIDTH_INPUT, "Width CV (0–10 V = full range)");
		configInput(SPREAD_INPUT, "Spread CV (0–10 V = full range)");
		configInput(BREATH_INPUT, "Breath CV (0–10 V = full range)");
		configInput(BINAURAL_INPUT, "Binaural CV (1 V = 1.2 Hz)");
		configInput(CLOCK_INPUT, "Clock (Arp: one note per tick; Strum: strum again)");
		configInput(RESET_INPUT, "Reset (the pattern starts again from its first note)");
		configInput(PLAY_INPUT, "Play CV (0–3.3 V chord, 3.3–6.7 V strum, above arp; replaces the switch)");
		configInput(PATTERN_INPUT, "Pattern CV (2 V per pattern)");
		configInput(RATE_INPUT, "Rate CV (0–10 V = full range)");
		configInput(DECAY_INPUT, "Decay CV (0–10 V = full range)");
		configInput(PAD_INPUT, "Pad CV (0–10 V = full range)");
		configOutput(PITCH_OUTPUT, "Chord pitches, polyphonic 1 V/oct (to drive other oscillators)");
		configOutput(VOICES_L_OUTPUT, "Voices left, polyphonic (one channel per chord note)");
		configOutput(VOICES_R_OUTPUT, "Voices right, polyphonic (one channel per chord note)");
		configOutput(MIX_L_OUTPUT, "Mix left");
		configOutput(MIX_R_OUTPUT, "Mix right");
		configOutput(GATE_OUTPUT, "Gate (Arp and Strum: one for every note)");
	}

	void process(const ProcessArgs& args) override {
		const float sr = args.sampleRate;
		// ---------------------------------------------------- controls, every kBlock samples
		if (blockCount <= 0) {
			blockCount = kBlock;
			// with a cable in CHORD the voltage alone chooses the chord (the TYPE knob is ignored)
			float chordF = inputs[CHORD_INPUT].isConnected()
				? inputs[CHORD_INPUT].getVoltage() * (kNumChords - 1) / 10.f
				: params[CHORD_PARAM].getValue();
			chordIdx = clamp((int) std::round(chordF), 0, kNumChords - 1);
			const ChordType& ch = kChords[chordIdx];
			int n = ch.n;
			int inv = clamp((int) std::round(params[INVERT_PARAM].getValue()), -8, 8);
			int voicing = (int) params[VOICING_PARAM].getValue();
			int notes[kMaxVoices];
			for (int i = 0; i < n; i++) notes[i] = ch.iv[i];
			// inversion: the lowest note up an octave (or the highest down for negative values)
			for (int k = 0; k < std::abs(inv) && n > 1; k++) {
				if (inv > 0) { int low = notes[0]; for (int i = 0; i < n - 1; i++) notes[i] = notes[i + 1]; notes[n - 1] = low + 12; }
				else { int high = notes[n - 1]; for (int i = n - 1; i > 0; i--) notes[i] = notes[i - 1]; notes[0] = high - 12; }
			}
			if (voicing >= 1 && n >= 3) notes[n - 2] -= 12;                         // drop 2
			if (voicing >= 2 && n >= 3) { notes[0] -= 12; notes[n - 1] += 12; }     // wide

			float root = inputs[VOCT_INPUT].getVoltage() + params[TUNE_PARAM].getValue() / 12.f;
			int rootSemi = (int) std::round(root * 12.f);
			if (a432) root += kA432;   // reference A = 432 Hz (about -31.8 cents); note names unchanged
			rootClass = ((rootSemi % 12) + 12) % 12;

			mp.view = (int) params[VIEW_PARAM].getValue();
			mp.petals = clamp((int) std::round(params[PETALS_PARAM].getValue() + inputs[PETALS_INPUT].getVoltage()), 2, 12);
			mp.bloom = clamp(params[BLOOM_PARAM].getValue() + inputs[BLOOM_INPUT].getVoltage() * 0.095f, 0.f, 0.95f);
			mp.spin = clamp(params[SPIN_PARAM].getValue() + inputs[SPIN_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
			mp.drift = clamp(params[DRIFT_PARAM].getValue() + inputs[DRIFT_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			mp.soft = clamp(params[SOFT_PARAM].getValue() + inputs[SOFT_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			mp.breath = clamp(params[BREATH_PARAM].getValue() + inputs[BREATH_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			width = clamp(params[WIDTH_PARAM].getValue() + inputs[WIDTH_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			spread = clamp(params[SPREAD_PARAM].getValue() + inputs[SPREAD_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			orbitHz = clamp(params[ORBIT_PARAM].getValue() + inputs[ORBIT_INPUT].getVoltage() * 0.1f, -2.f, 2.f);
			mp.draw = 0.05f * std::pow(80.f, params[DRAW_PARAM].getValue());
			mp.loop = params[LOOP_PARAM].getValue() > 0.5f;
			mp.mirror = params[MIRROR_PARAM].getValue();
			mp.rings = params[RINGS_PARAM].getValue();
			mp.beatCents = params[BEAT_PARAM].getValue();
			mp.binauralHz = clamp(params[BINAURAL_PARAM].getValue() + inputs[BINAURAL_INPUT].getVoltage() * 1.2f, 0.f, 12.f);

			// draw again: on a trigger, or (unpatched) on every new note or chord
			bool redraw = false;
			if (inputs[TRIG_INPUT].isConnected()) {
				// read once per block: a trigger (≥1 ms) is never missed
				if (trig.process(inputs[TRIG_INPUT].getVoltage(), 0.1f, 1.f)) redraw = true;
			}
			else {
				int key = rootSemi * 64 + chordIdx * 4 + voicing + (inv + 8) * 1024;
				if (key != lastNoteKey) { lastNoteKey = key; redraw = true; }
			}

			numVoices = n;
			for (int i = 0; i < kMaxVoices; i++) {
				aw::MandalaVoice& v = voices[i];
				if (i < n) {
					float pitch = root + notes[i] / 12.f;
					if (justTuning) {
						// pure ratio of the interval above the root, octaves kept
						int oct = (int) std::floor(notes[i] / 12.f);
						int sem = notes[i] - 12 * oct;
						pitch = root + oct + std::log2(kJust[sem]);
					}
					pitchClass[i] = ((rootClass + ch.iv[i]) % 12 + 12) % 12;
					float f = dsp::FREQ_C4 * std::exp2(clamp(pitch, -6.f, 6.f));
					if (!v.live) v.start(f, mp.petals);
					v.freqTarget = f;
					voiceFreq[i] = f;
					v.gate = 1.f;
					outputs[PITCH_OUTPUT].setVoltage(pitch, i);
				}
				else v.gate = 0.f;
				if (redraw) v.redraw();
				v.prepBlock(mp, sr, kBlock);
				aw::MandalaVoice& pv = padVoices[i];
				if (i < n && playMode == PLAY_ARP && padFloor > 0.001f) {
					float fp = 0.5f * voiceFreq[i];
					if (!pv.live) pv.start(fp, mp.petals);
					pv.freqTarget = fp;
					pv.gate = 1.f;
				}
				else pv.gate = 0.f;
				if (pv.live) pv.prepBlock(mp, sr, kBlock);
			}
			outputs[PITCH_OUTPUT].setChannels(n);
			outputs[VOICES_L_OUTPUT].setChannels(n);
			outputs[VOICES_R_OUTPUT].setChannels(n);

			// voices sorted by pitch (inversion and voicing move notes around)
			for (int i = 0; i < n; i++) order[i] = i;
			std::sort(order, order + n, [&](int a, int b) { return notes[a] < notes[b]; });
			int strumKey = rootSemi * 64 + chordIdx * 4 + voicing + (inv + 8) * 1024;
			bool chordChanged = strumKey != lastStrumKey;
			lastStrumKey = strumKey;
			playBlock(kBlock / sr, n, chordChanged);
			exchangeHarmono(n);
		}
		blockCount--;

		// ---------------------------------------------------- sound, every sample
		// play-mode levels: a short attack, then hold (chord, strum) or decay (arp)
		const float upStep = 1.f / (0.006f * sr), dipStep = 1.f / (0.004f * sr);
		const float releaseMul = std::exp(-1.f / (0.02f * sr));
		const float decayMul = playMode != PLAY_CHORD ? std::exp(-1.f / (decayS * sr)) : 1.f;
		// strum: each note is plucked, then rings down to a sustain; arp: rings down to silence
		const float floorL = playMode == PLAY_STRUM ? 0.65f : 0.f;
		const float dipTo = 0.15f;
		const float toOne = 1.f - std::exp(-1.f / (0.35f * sr));   // back to the full chord: a soft swell, not a jump
		for (int i = 0; i < kMaxVoices; i++) {
			if (dipping[i]) { level[i] -= dipStep; if (level[i] <= dipTo) { level[i] = dipTo; dipping[i] = false; attacking[i] = true; } }
			else if (attacking[i]) { level[i] += upStep; if (level[i] >= 1.f) { level[i] = 1.f; attacking[i] = false; } }
			else if (releasing[i]) level[i] *= releaseMul;
			else if (playMode == PLAY_CHORD) level[i] += (1.f - level[i]) * toOne;
			else level[i] = floorL + (level[i] - floorL) * decayMul;
		}
		outputs[GATE_OUTPUT].setVoltage(gatePulse.process(args.sampleTime) ? 10.f : 0.f);

		const float attack = 1.f - std::exp(-1.f / (0.35f * sr));
		const float release = 1.f - std::exp(-1.f / (1.1f * sr));
		const float binInc = aw::kTau * mp.binauralHz / sr;
		orbitPhase += aw::kTau * orbitHz * args.sampleTime;
		if (orbitPhase > aw::kTau) orbitPhase -= aw::kTau;
		if (orbitPhase < 0.f) orbitPhase += aw::kTau;
		const float gainV = 0.3f;

		float mixL = 0.f, mixR = 0.f;
		for (int i = 0; i < kMaxVoices; i++) {
			aw::MandalaVoice& v = voices[i];
			if (!v.live) {
				if (i < numVoices) {
					outputs[VOICES_L_OUTPUT].setVoltage(0.f, i);
					outputs[VOICES_R_OUTPUT].setVoltage(0.f, i);
				}
				continue;
			}
			float zr, zi, br, bi;
			v.sample(sr, attack, release, binInc, zr, zi, br, bi);
			const float g = gainV * level[i];
			zr *= g; zi *= g; br *= g; bi *= g;
			float psiT = i * spread * aw::kTau / std::max(1, numVoices);
			psi[i] += (psiT - psi[i]) * 0.0004f;   // slow, so a spread change never clicks
			float l, r;
			orbiters[i].process(sr, orbitPhase + psi[i], width, zr, zi, br, bi, l, r);
			mixL += l; mixR += r;
			if (i < numVoices) {
				outputs[VOICES_L_OUTPUT].setVoltage(5.f * std::tanh(2.f * l), i);
				outputs[VOICES_R_OUTPUT].setVoltage(5.f * std::tanh(2.f * r), i);
			}
		}
		padGain += ((playMode == PLAY_ARP ? padFloor : 0.f) - padGain) * (1.f - std::exp(-1.f / (0.35f * sr)));   // the pad fades in and out softly
		for (int i = 0; i < kMaxVoices; i++) {
			aw::MandalaVoice& pv = padVoices[i];
			if (!pv.live) continue;
			float zr, zi, br, bi;
			pv.sample(sr, attack, release, binInc, zr, zi, br, bi);
			const float g = gainV * padGain;
			zr *= g; zi *= g; br *= g; bi *= g;
			float l, r;
			padOrbiters[i].process(sr, orbitPhase + psi[i] + 0.5f, width, zr, zi, br, bi, l, r);
			mixL += l; mixR += r;
		}
		outputs[MIX_L_OUTPUT].setVoltage(5.f * std::tanh(0.9f * mixL));
		outputs[MIX_R_OUTPUT].setVoltage(5.f * std::tanh(0.9f * mixR));
	}

	void exchangeHarmono(int n) {
		Module* m = rightExpander.module;
		if (m && m->model == modelHarmono) {
			StellarToHarmono* out = (StellarToHarmono*) m->leftExpander.producerMessage;
			out->n = n;
			for (int i = 0; i < kMaxVoices; i++) { out->freq[i] = voiceFreq[i]; out->level[i] = level[i]; }
			out->rootClass = rootClass; out->chordIdx = chordIdx;
			out->rot = orbitPhase;
			m->leftExpander.requestMessageFlip();
			justTuning = ((HarmonoToStellar*) rightExpander.consumerMessage)->just;
		}
		else justTuning = false;
	}

	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "a432", json_boolean(a432));
		return r;
	}
	void dataFromJson(json_t* r) override {
		if (json_t* a = json_object_get(r, "a432")) a432 = json_boolean_value(a);
	}

	// position in the pitch-sorted voices for step k of a pattern
	int patternVoice(int k, int n) {
		switch (pattern) {
			case 1: return order[n - 1 - (k % n)];                       // down
			case 2: {                                                    // up-down, the ends not repeated
				if (n < 2) return order[0];
				int len = 2 * n - 2, q = k % len;
				return order[q < n ? q : len - q];
			}
			case 3: {                                                    // random, never the same note twice
				if (n < 2) return order[0];
				int v;
				do { v = order[random::u32() % n]; } while (v == arpLast);
				return v;
			}
			case 4: {                                                    // star: every other point of the polygon
				int q = k % n;
				if (n % 2 == 1) return order[(2 * q) % n];
				int half = n / 2;
				return order[q < half ? 2 * q : 2 * (q - half) + 1];
			}
			default: return order[k % n];                               // up
		}
	}

	void noteOn(int v, float gateS) {
		// a short dip before the attack, so a ringing note is struck again without a click
		releasing[v] = false;
		if (level[v] > 0.2f) { dipping[v] = true; attacking[v] = false; }
		else { dipping[v] = false; attacking[v] = true; }
		arpLast = v;
		gatePulse.trigger(clamp(gateS, 0.005f, 0.5f));
	}

	void playBlock(float dtB, int n, bool newChord) {
		if (inputs[PLAY_INPUT].isConnected()) {
			float v = inputs[PLAY_INPUT].getVoltage();
			playMode = v < 3.333f ? PLAY_CHORD : (v < 6.667f ? PLAY_STRUM : PLAY_ARP);
		}
		else playMode = (int) params[PLAY_PARAM].getValue();
		pattern = clamp((int) std::round(params[PATTERN_PARAM].getValue() + inputs[PATTERN_INPUT].getVoltage() * 0.5f), 0, 4);
		rate01 = clamp(params[RATE_PARAM].getValue() + inputs[RATE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		decayS = 0.05f * std::pow(80.f, clamp(params[DECAY_PARAM].getValue() + inputs[DECAY_INPUT].getVoltage() * 0.1f, 0.f, 1.f));
		padFloor = 0.8f * clamp(params[PAD_PARAM].getValue() + inputs[PAD_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		const float rateHz = 0.5f * std::exp2(5.f * rate01);             // 0.5 .. 16 Hz without a clock
		static const int kDiv[7] = {4, 3, 2, 1, 1, 1, 1}, kMul[7] = {1, 1, 1, 1, 2, 3, 4};
		const int ri = clamp((int) std::round(rate01 * 6.f), 0, 6);

		if (resetTrig.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) {
			arpPos = -1; divCount = 0; internalPhase = 0.f; multCount = kMul[ri];
		}

		// ticks: from the clock (divided or multiplied) or from the internal rate
		bool tick = false;
		float period;
		if (inputs[CLOCK_INPUT].isConnected()) {
			sinceClock += dtB;
			if (clockTrig.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f)) {
				if (sinceClock > 0.002f) clockPeriod = std::min(sinceClock, 8.f);
				sinceClock = 0.f;
				if (divCount == 0) tick = true;
				divCount = (divCount + 1) % kDiv[ri];
				multCount = 1; multTimer = 0.f;
			}
			else if (multCount < kMul[ri]) {
				multTimer += dtB;
				if (multTimer >= clockPeriod * multCount / kMul[ri]) { tick = true; multCount++; }
			}
			period = clockPeriod * kDiv[ri] / kMul[ri];
		}
		else {
			internalPhase += rateHz * dtB;
			if (internalPhase >= 1.f) { internalPhase -= std::floor(internalPhase); tick = true; }
			period = 1.f / rateHz;
		}

		if (playMode == PLAY_CHORD) {
			strumNext = -1;
			for (int i = 0; i < kMaxVoices; i++) attacking[i] = dipping[i] = releasing[i] = false;
			return;
		}
		if (playMode == PLAY_ARP) {
			strumNext = -1;
			for (int i = 0; i < kMaxVoices; i++) releasing[i] = false;
			if (tick && n > 0) {
				arpPos = arpPos + 1;
				noteOn(patternVoice(arpPos, n), 0.5f * period);
			}
			return;
		}
		// strum: on a new chord or a clock tick, the notes enter one after the other and stay
		if (newChord || (tick && inputs[CLOCK_INPUT].isConnected())) {
			strumNext = 0; strumTimer = 0.f;
			strumDown = !strumDown;
			for (int i = 0; i < kMaxVoices; i++) { releasing[i] = true; attacking[i] = dipping[i] = false; }
		}
		if (strumNext >= 0 && strumNext < n) {
			strumTimer -= dtB;
			if (strumTimer <= 0.f) {
				// Up-down strums like a hand: down, then up, then down again
				int v = pattern == 2 ? order[strumDown ? n - 1 - strumNext : strumNext] : patternVoice(strumNext, n);
				noteOn(v, 0.01f);
				strumNext++;
				strumTimer += 0.12f * std::pow(0.06f, rate01);                 // 120 ms .. 7 ms between notes
			}
		}
	}
};


// ---------------------------------------------------------------- display: the mandala as it sounds

struct MandalaDisplay : TransparentWidget {
	StellarMandala* module = nullptr;
	float fit = 1.f;
	double lastTime = -1.0;
	float driftTime = 0.f, mirrorTurn = 0.f;

	struct Comp { int k; float m, a; };

	// the same circles as the sound (dsp/MandalaVoice.hpp), for one voice
	static int comps(const aw::MandalaParams& p, float bloomEff, float drawTime, bool spiro, Comp* out) {
		float sum = 0.f;
		Comp tmp[aw::kCircles];
		for (int j = 0; j < aw::kCircles; j++) {
			int k = j - aw::kRanks;
			float m = 1.f + k * (p.petals + p.drift);
			float a = aw::circleAmp(k, m, bloomEff, p.spin, p.soft);
			tmp[j] = {k, m, a};
			sum += a;
		}
		float norm = 1.f / std::pow(std::max(sum, 1e-6f), 0.6f);
		int n = 0;
		for (int j = 0; j < aw::kCircles; j++) {
			float a = tmp[j].a * norm * (spiro ? aw::drawGain(std::abs(tmp[j].k), drawTime, p.draw) : 1.f);
			if (a > 0.002f) out[n++] = {tmp[j].k, tmp[j].m, a};
		}
		return n;
	}

	// points of the curve, with circles turned step by step (no sin per point)
	static int curve(const Comp* cs, int nc, float th0, float span, int n, Vec* pts) {
		float st[aw::kCircles][5];
		float dth = span / n;
		for (int i = 0; i < nc; i++) {
			st[i][0] = std::cos(cs[i].m * th0); st[i][1] = std::sin(cs[i].m * th0);
			st[i][2] = std::cos(cs[i].m * dth); st[i][3] = std::sin(cs[i].m * dth);
			st[i][4] = cs[i].a;
		}
		for (int p = 0; p <= n; p++) {
			float x = 0.f, y = 0.f;
			for (int i = 0; i < nc; i++) {
				float* s = st[i];
				x += s[4] * s[0]; y += s[4] * s[1];
				float r = s[0] * s[2] - s[1] * s[3]; s[1] = s[0] * s[3] + s[1] * s[2]; s[0] = r;
			}
			pts[p] = Vec(x, y);
		}
		return n + 1;
	}

	static void path(NVGcontext* vg, const Vec* pts, int n, Vec c, float sc, float rot, bool mirror = false) {
		float cr = std::cos(rot), sr = std::sin(rot);
		nvgBeginPath(vg);
		for (int i = 0; i < n; i++) {
			float x = pts[i].x, y = -pts[i].y;
			float X = x * cr - y * sr, Y = x * sr + y * cr;
			if (mirror) X = -X;
			if (i == 0) nvgMoveTo(vg, c.x + X * sc, c.y + Y * sc);
			else nvgLineTo(vg, c.x + X * sc, c.y + Y * sc);
		}
	}

	static void glow(NVGcontext* vg, NVGcolor col, float w1, int a1, float w2, int a2) {
		nvgStrokeColor(vg, nvgTransRGBA(col, a1)); nvgStrokeWidth(vg, w1); nvgStroke(vg);
		nvgStrokeColor(vg, nvgTransRGBA(col, a2)); nvgStrokeWidth(vg, w2); nvgStroke(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		NVGcontext* vg = args.vg;
		double now = system::getTime();
		float dt = lastTime < 0 ? 0.f : (float) std::min(0.1, now - lastTime);
		lastTime = now;

		// what to draw (a Lotus-like preview in the module browser)
		aw::MandalaParams p;
		int n = 3, root = 9, chord = 0, view = 0;
		int pcs[kMaxVoices] = {9, 1, 4, 0, 0};
		float rots[kMaxVoices] = {0.f, 2.1f, 4.2f, 0.f, 0.f};
		float drawT[kMaxVoices] = {99.f, 99.f, 99.f, 99.f, 99.f};
		float breathPh[kMaxVoices] = {};
		if (module) {
			p = module->mp;
			n = module->numVoices; root = module->rootClass; chord = module->chordIdx; view = p.view;
			for (int i = 0; i < n; i++) {
				pcs[i] = module->pitchClass[i];
				rots[i] = module->orbitPhase + module->psi[i];
				drawT[i] = module->voices[i].drawTime;
				breathPh[i] = module->voices[i].breathPhase;
			}
		}
		else { p.petals = 6; p.bloom = 0.5f; }

		Vec c = box.size.div(2.f);
		float R = std::min(box.size.x, box.size.y) * 0.5f;
		float Rm = R * 0.68f;   // the mandala
		bool drifting = p.drift > 0.001f;
		driftTime += dt;
		mirrorTurn += dt * aw::kTau * 220.f * (std::exp2(p.beatCents / 1200.f) - 1.f);
		float span = aw::kTau * (drifting ? 3.f : 1.f), th0 = drifting ? driftTime * 0.35f : 0.f;
		float mmax = 1.f + aw::kRanks * (p.petals + p.drift);
		int np = (int) std::min(1400.f, (220.f + mmax * 6.f) * span / aw::kTau);
		static Vec pts[1402];

		nvgSave(vg);
		nvgScissor(vg, 0, 0, box.size.x, box.size.y);
		nvgGlobalCompositeOperation(vg, NVG_LIGHTER);

		// the 12 notes and the chord as a crystal
		auto P = [&](int pc, float rr) {
			float a = -M_PI / 2.f + pc * aw::kTau / 12.f;
			return Vec(c.x + rr * std::cos(a), c.y + rr * std::sin(a));
		};
		float rn = R * 0.9f;
		for (int pc = 0; pc < 12; pc++) {
			Vec q = P(pc, rn);
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, 0.9f);
			nvgFillColor(vg, nvgTransRGBA(awViolet, 120)); nvgFill(vg);
		}
		int sorted[kMaxVoices], m = 0;
		for (int pc = 0; pc < 12; pc++)
			for (int i = 0; i < n; i++) if (pcs[i] == pc) { sorted[m++] = pc; break; }
		if (m >= 2) {
			nvgBeginPath(vg);
			for (int i = 0; i < m; i++) { Vec q = P(sorted[i], rn); if (i == 0) nvgMoveTo(vg, q.x, q.y); else nvgLineTo(vg, q.x, q.y); }
			nvgClosePath(vg);
			nvgStrokeColor(vg, nvgTransRGBA(awMagenta, 70)); nvgStrokeWidth(vg, 0.7f); nvgStroke(vg);
		}
		for (int i = n - 1; i >= 0; i--) {
			Vec q = P(pcs[i], rn);
			nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, i == 0 ? 2.2f : 1.6f);
			nvgFillColor(vg, kVoiceCol[i]); nvgFill(vg);
		}

		// size from the full mandala of the root (so a blooming SPIRO grows instead of shrinking)
		Comp cs[aw::kCircles];
		{
			float be = p.bloom * (1.f - p.breath * 0.55f * (0.5f + 0.5f * std::sin(breathPh[0])));
			int nc = comps(p, be, 99.f, false, cs);
			int k = curve(cs, nc, th0, span, np, pts);
			float mr = 1e-3f;
			for (int i = 0; i < k; i++) mr = std::max(mr, pts[i].norm());
			fit += (1.f / mr - fit) * 0.15f;
		}

		for (int i = 0; i < n; i++) {
			float be = p.bloom * (1.f - p.breath * 0.55f * (0.5f + 0.5f * std::sin(breathPh[i])));
			int nc = comps(p, be, drawT[i], view == 1, cs);
			int k = curve(cs, nc, th0, span, np, pts);
			float sc = Rm * fit * (view == 2 ? 1.f - i * 0.12f : 1.f);
			const float vis = module ? 0.2f + 0.8f * module->level[i] : 1.f;
			path(vg, pts, k, c, sc, rots[i]);
			glow(vg, kVoiceCol[i], 2.2f, (int) (30 * vis), 0.7f, (int) ((view == 1 && i > 0 ? 120 : 220) * vis));
			if (view == 2) {
				// mirrored twin, drifting at the beat; octave rings (small = above, large = below)
				path(vg, pts, k, c, sc, rots[i] - mirrorTurn, true);
				glow(vg, kVoiceCol[i], 1.2f, (int) (40 * p.mirror * vis), 0.5f, (int) (150 * p.mirror * vis));
				if (p.rings > 0.01f) {
					path(vg, pts, k, c, sc * 0.5f, rots[i] * 2.f);
					glow(vg, kVoiceCol[i], 1.f, (int) (25 * p.rings * vis), 0.4f, (int) (90 * p.rings * vis));
					path(vg, pts, k, c, sc * 1.12f, rots[i] * 0.5f);
					glow(vg, kVoiceCol[i], 1.f, (int) (25 * p.rings * vis), 0.4f, (int) (90 * p.rings * vis));
				}
			}
			if (view == 1 && i == 0) {
				// the circles of the root turning slowly: the pen that draws
				float tht = driftTime * 0.5f, cr = std::cos(rots[0]), sr = std::sin(rots[0]);
				auto scr = [&](float mx, float my) { return Vec(c.x + (mx * cr + my * sr) * sc, c.y + (mx * sr - my * cr) * sc); };
				Comp ord[aw::kCircles];
				std::copy(cs, cs + nc, ord);
				std::sort(ord, ord + nc, [](const Comp& a, const Comp& b) { return std::abs(a.k) < std::abs(b.k); });
				float mx = 0.f, my = 0.f;
				for (int j = 0; j < nc; j++) {
					Vec q = scr(mx, my);
					nvgBeginPath(vg); nvgCircle(vg, q.x, q.y, ord[j].a * sc);
					nvgStrokeColor(vg, nvgTransRGBA(awLilac, 70)); nvgStrokeWidth(vg, 0.5f); nvgStroke(vg);
					mx += ord[j].a * std::cos(ord[j].m * tht); my += ord[j].a * std::sin(ord[j].m * tht);
					Vec q2 = scr(mx, my);
					nvgBeginPath(vg); nvgMoveTo(vg, q.x, q.y); nvgLineTo(vg, q2.x, q2.y);
					nvgStrokeColor(vg, nvgTransRGBA(awPink, 150)); nvgStroke(vg);
				}
				Vec t = scr(mx, my);
				nvgBeginPath(vg); nvgCircle(vg, t.x, t.y, 1.6f);
				nvgFillColor(vg, awMagenta); nvgFill(vg);
			}
		}
		nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);

		// chord and view names, inside the round screen (top: view, bottom: chord)
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (font) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgTransRGBA(awLavender, 190));
			nvgText(vg, c.x, c.y - R * 0.78f, kViewNames[view], NULL);
			nvgFillColor(vg, nvgTransRGBA(awPink, 230));
			std::string name = std::string(kNoteNames[root]) + " " + kChords[chord].name;
			nvgText(vg, c.x, c.y + R * 0.78f, name.c_str(), NULL);
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};


// ---------------------------------------------------------------- panel layout (28 HP)
// The knobs of FORM (left) and SPACE (right) sit on a wheel around the round screen,
// like the petals of a mandala, each with its CV input next to it on the wheel.
// Angles from the top, clockwise.
static const float kW = 142.24f;
static const float kCx = 71.12f, kCy = 50.5f, kScreenR = 32.f, kWheelR = 42.f, kCvDeg = 11.5f;
static const float kFormDeg[5] = {-40.f, -67.f, -94.f, -121.f, -148.f};   // PETALS BLOOM SPIN DRIFT SOFT
static const float kSpaceDeg[5] = {40.f, 67.f, 94.f, 121.f, 148.f};      // ORBIT WIDTH SPREAD BREATH BINAURAL
static Vec wheel(float deg, float r) {
	float a = deg * (float) M_PI / 180.f;
	return Vec(kCx + r * std::sin(a), kCy - r * std::cos(a));
}
// side columns: ARP on the left, PLAY and PAD on the right, in the space beside the wheel
static const float kColL = 7.4f, kColR = 134.84f;
static const float kArpY[3] = {36.f, 55.f, 74.f};   // PATTERN RATE DECAY (their CV 8.2 mm below)
static const float kPadY = 74.f, kPlayCvY = 28.f;
// bottom row: CHORD, SPIRO and YANTRA groups, then the jacks
static const float kRowY = 104.f, kBoxY = 95.4f, kBoxH = 13.4f;
static const float kJackY = 117.8f;
static const float kInX[5] = {8.4f, 19.2f, 30.0f, 40.8f, 51.6f};
static const float kOutX[6] = {78.44f, 89.64f, 100.84f, 112.04f, 123.24f, 134.44f};
static const float kYanX[3] = {92.f, 110.f, 128.f};

struct StellarMandalaLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = awFont("Raleway.ttf");
		if (!font) return;
		NVGcontext* vg = args.vg;
		NVGcolor label = nvgTransRGBA(awLilac, 200);
		NVGcolor out = nvgTransRGBA(awMagenta, 230);

		awTitle(vg, font, kCx, "STELLAR MANDALA", 0.25f);

		// the wheel: two faint arcs (FORM left, SPACE right) through the knobs and their inputs
		Vec c = mm2px(Vec(kCx, kCy));
		float r = mm2px(kWheelR);
		const NVGcolor arcCol[2] = {awViolet, awLavender};
		for (int side = 0; side < 2; side++) {
			float a0 = (side == 0 ? -168.f : 30.f) - 90.f, a1 = (side == 0 ? -30.f : 168.f) - 90.f;
			nvgBeginPath(vg);
			nvgArc(vg, c.x, c.y, r, a0 * (float) M_PI / 180.f, a1 * (float) M_PI / 180.f, NVG_CW);
			nvgStrokeColor(vg, nvgTransRGBA(arcCol[side], 90));
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
		}
		const char* formL[5] = {"PETALS", "BLOOM", "SPIN", "DRIFT", "SOFT"};
		const char* spaceL[5] = {"ORBIT", "WIDTH", "SPREAD", "BREATH", "BINAURAL"};
		for (int i = 0; i < 5; i++) {
			for (int side = 0; side < 2; side++) {
				float deg = side == 0 ? kFormDeg[i] : kSpaceDeg[i];
				Vec k = wheel(deg, kWheelR), p;
				if (i == 4) p = Vec(k.x + (side == 0 ? -6.4f : 6.4f), k.y);
				else p = wheel(deg, kWheelR + 6.6f);
				awText(vg, font, 7.2f, label, p, side == 0 ? formL[i] : spaceL[i], side == 0 ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT);
			}
		}

		// view switch (top left), play switch (top right)
		const char* viewL[3] = {"TRACE", "SPIRO", "YANTRA"};
		const char* playL[3] = {"CHORD", "STRUM", "ARP"};
		for (int i = 0; i < 3; i++) {
			awText(vg, font, 6.6f, label, Vec(8.8f, 14.4f + 3.2f * i), viewL[i], NVG_ALIGN_LEFT);
			awText(vg, font, 6.6f, label, Vec(kColR - 3.4f, 14.4f + 3.2f * i), playL[i], NVG_ALIGN_RIGHT);
		}
		awText(vg, font, 5.8f, label, Vec(kColR, kPlayCvY + 5.6f), "PLAY");

		// ARP column
		awText(vg, font, 6.6f, nvgTransRGBA(awMagenta, 220), Vec(kColL, 27.2f), "ARP");
		{
			Vec a = mm2px(Vec(kColL - 4.6f, 28.6f)), b = mm2px(Vec(kColL + 4.6f, 28.6f));
			nvgBeginPath(vg); nvgMoveTo(vg, a.x, a.y); nvgLineTo(vg, b.x, b.y);
			nvgStrokeColor(vg, nvgTransRGBA(awMagenta, 120)); nvgStrokeWidth(vg, 0.6f); nvgStroke(vg);
		}
		const char* arpL[3] = {"PATTERN", "RATE", "DECAY"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.2f, label, Vec(kColL, kArpY[i] - 5.4f), arpL[i]);
		awText(vg, font, 6.2f, label, Vec(kColR, kPadY - 5.4f), "PAD");

		// bottom groups
		const float ly = kRowY - 5.4f;
		awGroupBox(vg, font, 2.2f, kBoxY, 47.4f, kBoxH, "CHORD", awLilac);
		awText(vg, font, 6.4f, label, Vec(9.4f, ly), "TYPE");
		awText(vg, font, 6.4f, label, Vec(20.0f, ly), "INVERT");
		awText(vg, font, 6.4f, label, Vec(31.0f, ly), "TUNE");
		const char* voiceL[3] = {"CLOSE", "DROP 2", "WIDE"};
		for (int i = 0; i < 3; i++) awText(vg, font, 5.6f, label, Vec(41.6f, kBoxY + kBoxH * 0.5f - 3.2f + 3.2f * i), voiceL[i], NVG_ALIGN_LEFT);
		awGroupBox(vg, font, 51.4f, kBoxY, 27.0f, kBoxH, "SPIRO", awLavender);
		awText(vg, font, 6.4f, label, Vec(58.4f, ly), "DRAW");
		awText(vg, font, 6.4f, label, Vec(71.4f, ly), "LOOP");
		awGroupBox(vg, font, 80.2f, kBoxY, 59.84f, kBoxH, "YANTRA", awViolet);
		const char* yanL[3] = {"MIRROR", "RINGS", "BEAT"};
		for (int i = 0; i < 3; i++) awText(vg, font, 6.4f, label, Vec(kYanX[i], ly), yanL[i]);

		// jacks
		const float jy = kJackY - 6.3f;
		const char* inL[5] = {"V/OCT", "CHORD", "CLOCK", "RESET", "TRIG"};
		for (int i = 0; i < 5; i++) awText(vg, font, 6.2f, label, Vec(kInX[i], jy), inL[i]);
		const char* outL[6] = {"GATE", "PITCH", "VOICE L", "VOICE R", "MIX L", "MIX R"};
		for (int i = 0; i < 6; i++) awText(vg, font, 6.2f, out, Vec(kOutX[i], jy), outL[i]);

		awBrand(vg, font, kCx);
	}
};

struct StellarMandalaWidget : ModuleWidget {
	StellarMandalaWidget(StellarMandala* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/StellarMandala.svg")));

		awAddScrews(this);

		MandalaDisplay* display = createWidget<MandalaDisplay>(mm2px(Vec(kCx - kScreenR, kCy - kScreenR)));
		display->box.size = mm2px(Vec(2.f * kScreenR, 2.f * kScreenR));
		display->module = module;
		addChild(display);

		StellarMandalaLabels* labels = createWidget<StellarMandalaLabels>(Vec(0, 0));
		labels->box.size = box.size;
		addChild(labels);

		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(5.6f, 17.6f)), module, StellarMandala::VIEW_PARAM));
		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(kColR, 17.6f)), module, StellarMandala::PLAY_PARAM));
		addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kColR, kPlayCvY)), module, StellarMandala::PLAY_INPUT));

		const int formP[5] = {StellarMandala::PETALS_PARAM, StellarMandala::BLOOM_PARAM, StellarMandala::SPIN_PARAM, StellarMandala::DRIFT_PARAM, StellarMandala::SOFT_PARAM};
		const int spaceP[5] = {StellarMandala::ORBIT_PARAM, StellarMandala::WIDTH_PARAM, StellarMandala::SPREAD_PARAM, StellarMandala::BREATH_PARAM, StellarMandala::BINAURAL_PARAM};
		const int formI[5] = {StellarMandala::PETALS_INPUT, StellarMandala::BLOOM_INPUT, StellarMandala::SPIN_INPUT, StellarMandala::DRIFT_INPUT, StellarMandala::SOFT_INPUT};
		const int spaceI[5] = {StellarMandala::ORBIT_INPUT, StellarMandala::WIDTH_INPUT, StellarMandala::SPREAD_INPUT, StellarMandala::BREATH_INPUT, StellarMandala::BINAURAL_INPUT};
		for (int i = 0; i < 5; i++) {
			addParam(createParamCentered<AwKnob>(mm2px(wheel(kFormDeg[i], kWheelR)), module, formP[i]));
			addParam(createParamCentered<AwKnob>(mm2px(wheel(kSpaceDeg[i], kWheelR)), module, spaceP[i]));
			addInput(createInputCentered<AwPortSmall>(mm2px(wheel(kFormDeg[i] - kCvDeg, kWheelR)), module, formI[i]));
			addInput(createInputCentered<AwPortSmall>(mm2px(wheel(kSpaceDeg[i] + kCvDeg, kWheelR)), module, spaceI[i]));
		}

		// ARP column and PAD
		const int arpP[3] = {StellarMandala::PATTERN_PARAM, StellarMandala::RATE_PARAM, StellarMandala::DECAY_PARAM};
		const int arpI[3] = {StellarMandala::PATTERN_INPUT, StellarMandala::RATE_INPUT, StellarMandala::DECAY_INPUT};
		for (int i = 0; i < 3; i++) {
			addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kColL, kArpY[i])), module, arpP[i]));
			addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kColL, kArpY[i] + 8.2f)), module, arpI[i]));
		}
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kColR, kPadY)), module, StellarMandala::PAD_PARAM));
		addInput(createInputCentered<AwPortSmall>(mm2px(Vec(kColR, kPadY + 8.2f)), module, StellarMandala::PAD_INPUT));

		// bottom groups
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(9.4f, kRowY)), module, StellarMandala::CHORD_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(20.0f, kRowY)), module, StellarMandala::INVERT_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(31.0f, kRowY)), module, StellarMandala::TUNE_PARAM));
		addParam(createParamCentered<AwSwitch3>(mm2px(Vec(39.2f, kBoxY + kBoxH * 0.5f)), module, StellarMandala::VOICING_PARAM));
		addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(58.4f, kRowY)), module, StellarMandala::DRAW_PARAM));
		addParam(createParamCentered<AwToggle>(mm2px(Vec(71.4f, kRowY)), module, StellarMandala::LOOP_PARAM));
		const int yanP[3] = {StellarMandala::MIRROR_PARAM, StellarMandala::RINGS_PARAM, StellarMandala::BEAT_PARAM};
		for (int i = 0; i < 3; i++) addParam(createParamCentered<AwKnobSmall>(mm2px(Vec(kYanX[i], kRowY)), module, yanP[i]));

		const int ins[5] = {StellarMandala::VOCT_INPUT, StellarMandala::CHORD_INPUT, StellarMandala::CLOCK_INPUT, StellarMandala::RESET_INPUT, StellarMandala::TRIG_INPUT};
		for (int i = 0; i < 5; i++) addInput(createInputCentered<AwPortIn>(mm2px(Vec(kInX[i], kJackY)), module, ins[i]));
		const int outs[6] = {StellarMandala::GATE_OUTPUT, StellarMandala::PITCH_OUTPUT, StellarMandala::VOICES_L_OUTPUT, StellarMandala::VOICES_R_OUTPUT, StellarMandala::MIX_L_OUTPUT, StellarMandala::MIX_R_OUTPUT};
		for (int i = 0; i < 6; i++) addOutput(createOutputCentered<AwPortOut>(mm2px(Vec(kOutX[i], kJackY)), module, outs[i]));
	}

	void appendContextMenu(Menu* menu) override {
		StellarMandala* m = getModule<StellarMandala>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Tuning A = 432 Hz (off: A = 440 Hz)", "", &m->a432));
	}
};

Model* modelStellarMandala = createModel<StellarMandala, StellarMandalaWidget>("StellarMandala");
