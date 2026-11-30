#pragma once
// Chord types shared by Stellar Mandala (CHORD knob and input) and Celestia (CHORD output).
// The order is the CV scale: 0-10 V spread over all types, one step = 10 / (kNumChords - 1) V.

struct ChordType {
	const char* name;
	int n;
	int iv[5];   // semitones above the root
};

static const ChordType kChords[] = {
	{"MAJ",     3, {0, 4, 7}},
	{"MIN",     3, {0, 3, 7}},
	{"SUS2",    3, {0, 2, 7}},
	{"SUS4",    3, {0, 5, 7}},
	{"MAJ7",    4, {0, 4, 7, 11}},
	{"MIN7",    4, {0, 3, 7, 10}},
	{"7",       4, {0, 4, 7, 10}},
	{"ADD9",    4, {0, 4, 7, 14}},
	{"MAJ9",    5, {0, 4, 7, 11, 14}},
	{"MIN9",    5, {0, 3, 7, 10, 14}},
	{"6/9",     5, {0, 4, 7, 9, 14}},
	{"LYDIAN",  5, {0, 4, 7, 11, 18}},
	{"QUARTAL", 4, {0, 5, 10, 15}},
	{"FIFTHS",  4, {0, 7, 14, 21}},
	{"SINGLE",  1, {0}},
};
static const int kNumChords = sizeof(kChords) / sizeof(kChords[0]);
enum ChordId { CH_MAJ, CH_MIN, CH_SUS2, CH_SUS4, CH_MAJ7, CH_MIN7, CH_DOM7, CH_ADD9, CH_MAJ9, CH_MIN9, CH_69, CH_LYDIAN, CH_QUARTAL, CH_FIFTHS, CH_SINGLE };
static const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
