# Changelog

## 2.2.0
New modules:
- **Merkaba**: sacred geometry oscillator. A point walks the lines of 28 figures (circles, stars, spirals, solids, rings in space) and its shadow is the sound; GENESIS plays the sequence from the vesica to the merkaba (STEP or GLIDE), NUMBER turns the figure into rosettes, SPIN and AXIS turn it in space, LIGHT adds up to seven dots of light, MASTER tunes them in harmony (11, 22, 33). SHAPE: a slow LFO that walks the same figure. A = 432 Hz tuning (menu).
- **Acquamarina**: ping-pong delay over a breathing sea. TIME free or divided from a CLOCK, FEEDBACK, DROPS (only the starts of the notes enter the echoes), REFRACT (one side waits longer, the round stays on time), DEPTH, TIDE, SEA (three slow waves of filtered noise while you play) and FREEZE.

Documentation:
- README sections for Merkaba and Acquamarina, with the path of the sound of Acquamarina.

## 2.1.3
Ametista, chimes:
- Chime key memory added. The chimes remember the notes of the last seconds, so a single note only gets its fifth when it belongs to the key being played (e.g. B in C major no longer gets F#; it gets E instead). Key changes are followed too. A single held note, with no key yet, still gets its fifth.
- The chimes now keep following the input tuning when it moves past half a semitone while playing (e.g. turning a fine-tune knob).

## 2.1.2
Ametista, chimes:
- Fixed: the chimes could ring notes a semitone away from what was playing. With a single note (a sine, a plucked guitar string) they added the two neighbouring semitones (e.g. A gave A, A# and G#). Now they ring only the notes really present: strong enough, and never a semitone next to a stronger one. A single note gets its fifth (already inside it, third harmonic), so cascades keep their variety.
- Fixed: notes below C3 (131 Hz) and above B5 (988 Hz) were not heard, so a low sine (e.g. A 110 Hz) or a high one (e.g. C6) gave wrong notes. The analysis now listens from C2 (65 Hz) to B7 (3951 Hz).
- Fixed: a quieter note inside a chord could be left out. Notes down to about a quarter of the loudest one are now kept.
- Fixed: the chimes did not always follow the input tuning: with pure tones at A = 432 Hz they stayed at 440 and rang about 31 cents sharp. They now follow the tuning of what comes in (432, 440 or any other) within half a cent.
- Unchanged: the chimes use up to three notes (with larger chords, the three strongest); noise and unpitched sounds still give random notes.

## 2.1.1
- Ametista: fixed silent/NaN output on some systems (DaisySP PitchShifter state was not fully initialised).

## 2.1.0
New modules:
- **Stellar Mandala**: spatial polyphonic chord oscillator; every voice is a mandala of circles turning on circles, drawn as it sounds. Views TRACE, SPIRO, YANTRA; chord, strum or arpeggio with pad; voices orbiting around the listener; binaural beat; A = 432 Hz tuning (menu).
- **Harmono**: harmonograph expander for Stellar Mandala; draws the chord as pendulums (lateral, rotary, contrary), JUST for pure ratios, X/Y inputs as a scope.
- **Celestia**: chord progression sequencer on the circle of fifths; 13 progressions with their modes, classic / seventh / ethereal colours, VARY, cosmic tuning (menu).
- **Alchimia**: ethereal stereo filter; warm drive, LP/BP/HP morph with V/oct cutoff and FM, then Luna, Sol, Aether and the circling Ouroboros echo, raised together by Elixir.
- **Ametista**: ethereal shimmer reverb with glass chimes tuned to the input, Dawn, Radiance, Mist, Haze and Crystallize (freeze).
- **Blank 8 HP**.

Venus Rose:
- Fixed: the GATE output in Lines mode.
- New panel background (starry sky) and crystal screws, like the new modules.

Documentation:
- README with a manual for every module; each module links to its own section.

## 2.0.0 (first release)
- Plugin "Ametista Waves" (slug AmetistaWaves), first module: Venus Rose.
- Venus Rose: orbital modulator from the 8-year cycle of Venus and Earth.
- Display with two views (EARTH / SUN), meeting points, retrograde mark.
- Outputs: X, Y, NEAR (with DEPTH and SPREAD), MEET, MORN, RETRO, melody NOTE + GATE (5 modes), stereo DRONE L / R.
