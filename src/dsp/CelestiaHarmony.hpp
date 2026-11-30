#pragma once
// Celestia: chord progressions built inside a scale. Every chord is chosen so that all
// its notes belong to the scale (major, minor or lydian), from a list of colours that
// depends on the style of the progression. Portable: no Rack dependency.
#include "../Chords.hpp"
#include <cstdlib>

namespace aw {

// modes: each progression carries its own
enum Mode { MODE_IONIAN, MODE_AEOLIAN, MODE_DORIAN, MODE_PHRYGIAN, MODE_LYDIAN };
static const int kNumModes = 5;
static const char* const kModeName[kNumModes] = {"MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN"};
static const int kScale[kNumModes][7] = {
	{0, 2, 4, 5, 7, 9, 11},   // ionian (major)
	{0, 2, 3, 5, 7, 8, 10},   // aeolian (natural minor)
	{0, 2, 3, 5, 7, 9, 10},   // dorian: minor with a bright sixth
	{0, 1, 3, 5, 7, 8, 10},   // phrygian: minor with a dark second
	{0, 2, 4, 6, 7, 9, 11},   // lydian: major with a bright fourth
};

// colour of the chords, chosen with the COLOR switch; QUARTAL closes every list because it
// fits any degree of these modes (also the diminished ones)
enum Colour { COL_CLASSIC, COL_SEVENTH, COL_ETHEREAL, COL_SUS };
static const int kColours[4][10] = {
	{CH_MAJ, CH_MIN, CH_SUS4, CH_SUS2, CH_QUARTAL, -1},
	{CH_MAJ7, CH_MIN7, CH_DOM7, CH_QUARTAL, -1},
	{CH_LYDIAN, CH_MAJ9, CH_MIN9, CH_ADD9, CH_69, CH_SUS2, CH_MAJ7, CH_MIN7, CH_QUARTAL, -1},
	{CH_SUS2, CH_SUS4, CH_QUARTAL, CH_FIFTHS, -1},
};

struct Progression {
	const char* name;
	int mode;
	int len;
	int deg[8];   // scale degrees, 0 = I
};

static const Progression kProgs[] = {
	{"AURORA",       MODE_LYDIAN,   2, {0, 1}},
	{"NEBULA",       MODE_LYDIAN,   4, {0, 1, 2, 1}},
	{"STARDUST",     MODE_IONIAN,   4, {0, 2, 5, 3}},
	{"HALO",         MODE_IONIAN,   4, {5, 3, 0, 4}},
	{"SOLSTICE",     MODE_AEOLIAN,  4, {0, 5, 2, 6}},
	{"ASCENSION",    MODE_AEOLIAN,  4, {0, 6, 5, 6}},
	{"DAWN",         MODE_AEOLIAN,  4, {0, 3, 5, 6}},
	{"SUPERNOVA",    MODE_AEOLIAN,  8, {0, 5, 2, 6, 3, 5, 6, 6}},
	{"DEEP SPACE",   MODE_AEOLIAN,  2, {0, 5}},
	{"PULSAR",       MODE_AEOLIAN,  2, {0, 6}},
	{"ORBIT",        MODE_DORIAN,   2, {0, 3}},
	{"INTERSTELLAR", MODE_DORIAN,   4, {0, 2, 6, 3}},
	{"DARK MATTER",  MODE_PHRYGIAN, 2, {0, 1}},
};
static const int kNumProgs = sizeof(kProgs) / sizeof(kProgs[0]);

inline bool inScale(int mood, int semis) {
	semis = ((semis % 12) + 12) % 12;
	for (int i = 0; i < 7; i++) if (kScale[mood][i] == semis) return true;
	return false;
}

// semitones of a degree above the key, and the colour for it
inline int degreeSemis(int mood, int deg) {
	return kScale[mood][((deg % 7) + 7) % 7];
}

inline int chordFor(int mood, int deg, int colour) {
	const int r = degreeSemis(mood, deg);
	for (int c = 0; c < 10 && kColours[colour][c] >= 0; c++) {
		const ChordType& ch = kChords[kColours[colour][c]];
		bool ok = true;
		for (int i = 0; i < ch.n && ok; i++) ok = inScale(mood, r + ch.iv[i]);
		if (ok) return kColours[colour][c];
	}
	return CH_FIFTHS;   // root and fifth only: always safe except on a diminished degree
}

// roman numeral of a degree: upper case for a major third, lower for minor, "°" if the fifth is flat
inline void roman(int mood, int deg, char* out) {
	static const char* const up[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
	static const char* const lo[7] = {"i", "ii", "iii", "iv", "v", "vi", "vii"};
	deg = ((deg % 7) + 7) % 7;
	int r = kScale[mood][deg];
	int third = (kScale[mood][(deg + 2) % 7] - r + 12) % 12;
	int fifth = (kScale[mood][(deg + 4) % 7] - r + 12) % 12;
	const char* base = third == 4 ? up[deg] : lo[deg];
	int k = 0;
	for (const char* p = base; *p; p++) out[k++] = *p;
	if (fifth == 6) { out[k++] = (char) 0xC2; out[k++] = (char) 0xB0; }
	out[k] = 0;
}

} // namespace aw
