# Ametista Waves

[VCV Rack](https://vcvrack.com/) modules · [VCV Library](https://library.vcvrack.com/?brand=Ametista%20Waves) · [ametistawaves.com](https://ametistawaves.com/crystal-circuits/vcv-rack/ametista-waves)

<p align="center"><img src="docs/ametista-waves-modules.png" alt="Ametista Waves modules: Celestia, Stellar Mandala, Harmono, Venus Rose, Blank, Alchimia, Ametista" width="900"></p>

VCV Rack modules where sound meets sacred geometry: chords drawn as mandalas, an oscillator that sings the lines of sacred figures, progressions on the circle of fifths, a harmonograph, an ethereal filter, a shimmer reverb, a ping-pong delay over the sea and the dance of Venus. Stellar Mandala and Merkaba are tuned to A = 432 Hz by default (A = 440 Hz in their menu).

**A first patch:** Celestia ROOT → V/OCT, CHORD → CHORD and TRIG → TRIG of Stellar Mandala; MIX L/R of Stellar Mandala → Alchimia → Ametista → your mixer. Put Harmono right next to Stellar Mandala to see the chord.

## Contents
- [Stellar Mandala](#stellar-mandala) · spatial chord oscillator
  - [Harmono](#harmono) · harmonograph expander for Stellar Mandala
- [Merkaba](#merkaba) · sacred geometry oscillator
- [Celestia](#celestia) · chord progression sequencer
- [Alchimia](#alchimia) · ethereal stereo filter
- [Ametista](#ametista) · shimmer reverb with glass chimes
- [Acquamarina](#acquamarina) · ping-pong delay over a breathing sea
- [Venus Rose](#venus-rose) · the 8-year dance of Venus and Earth
- [Blank 8 HP](#blank-8-hp)
- [Build](#build) · [Support](#support) · [License](#license) · [Credits](#credits--inspirations)

## Stellar Mandala

A spatial polyphonic chord oscillator. One note in, a chord out: every voice is a mandala of circles turning on circles, and the mandala *is* the sound (horizontal position → left, vertical → right). Each circle is a harmonic: a mandala with N petals only holds the harmonics 1 + k·N, so the symmetry chooses the timbre. The screen draws each voice exactly as it sounds.

<p align="center"><img src="docs/stellar-mandala.png" alt="Stellar Mandala panel" width="420"></p>

**The drawing is the sound.** Choose SINGLE (TYPE all the way right), set WIDTH, BINAURAL, DRIFT and BREATH to 0, and patch MIX L → X and MIX R → Y of Harmono (or of any scope in X/Y mode): the same mandala appears. With a chord the outputs carry the sum of the voices, so the scope shows a tangle: to see the chord, use Harmono without X/Y cables.

<p align="center"><img src="docs/stellar-mandala-scope.png" alt="Stellar Mandala with MIX L and R patched into the X and Y inputs of Harmono: the same mandala on both screens" width="600"></p>

✦ The studies behind this module: [The Mandala Inside a Note](https://ametistawaves.com/harmonic-spheres/the-mandala-inside-a-note) · play it in the browser: [Mandala Synthesis](https://ametistawaves.com/playable-cosmos/mandala-synthesis)

### Views (switch, top left)
| | |
|---|---|
| TRACE | the pure mandala |
| SPIRO | every note is drawn circle after circle, from the centre outwards |
| YANTRA | a mirrored twin and rings of octaves above and below |

### Sound (knobs around the screen, each with its CV input)
| | |
|---|---|
| PETALS | symmetry: which harmonics sound (1 V per petal) |
| BLOOM | outer circles: brightness |
| SPIN | −100 % only circles turning backwards, +100 % only forwards |
| DRIFT | breaks the symmetry: the mandala never closes, bell-like tones |
| SOFT | higher circles quieter: rounder sound |
| BREATH | the petals open and close slowly |
| ORBIT | the voices turn around your head (turns per second; negative = the other way) |
| WIDTH | how far the voices travel around you |
| SPREAD | each chord voice at its own place on the orbit |
| BINAURAL | binaural beat in Hz: the two ears are detuned by half of it each way (use headphones) |

The orbit is clearest with WIDTH high and SPREAD low.

### Chord (box at the bottom)
| | |
|---|---|
| TYPE | MAJ, MIN, SUS2, SUS4, MAJ7, MIN7, 7, ADD9, MAJ9, MIN9, 6/9, LYDIAN, QUARTAL, FIFTHS, SINGLE (ignored when CHORD is patched) |
| INVERT | inversion |
| TUNE | transposes everything, in semitones |
| CLOSE · DROP 2 · WIDE | voicing |

SPIRO box: DRAW (how fast the circles enter) and LOOP (draw again by itself). YANTRA box: MIRROR (level of the twin), RINGS (octaves above and below), BEAT (detune of the twin: slow swaying).

### Play (left and right columns)
| | |
|---|---|
| CHORD · STRUM · ARP | all notes together · the notes enter one by one and stay · one note at a time. PLAY CV: 0–3.3 V chord, 3.3–6.7 V strum, above arp |
| PATTERN | Up, Down, Up-down, Random, Star (arp and strum; Up-down strums down and up in turn) |
| RATE | arp speed, or ÷4 … ×4 of the clock when CLOCK is patched; strum: 120 ms … 7 ms between the notes |
| DECAY | arp: how long each note rings; strum: how long the pluck takes to settle |
| PAD | arp only: the chord held one octave below the arpeggio (MIX outputs) |

### Inputs
| | |
|---|---|
| V/OCT | root (0 V = C4) |
| CHORD | chord type, 0–10 V across all chords (from Celestia) |
| CLOCK | arp: one note per tick; strum: strum again |
| RESET | the pattern starts again from its first note |
| TRIG | SPIRO: draw again (unpatched: every new note is drawn) |

### Outputs
| | |
|---|---|
| GATE | one gate for every arp or strum note |
| PITCH | the chord pitches, polyphonic 1 V/oct, to drive other oscillators |
| VOICE L / R | the voices, polyphonic (one channel per chord note) |
| MIX L / R | the stereo mix: use these into effects |

**Menu:** Tuning A = 432 Hz (default on; off = A = 440 Hz).

## Harmono

A harmonograph, as an expander: place it **directly on the right of Stellar Mandala**. It draws the chord that sounds as swinging pendulums, each voice against the root at the ratio of their real frequencies.

<p align="center"><img src="docs/harmono.png" alt="Harmono panel" width="180"></p>

A pure ratio (3:2, 5:4…) closes the figure and it stands still; an equal-tempered interval is slightly off, never closes, and the figure turns at the speed of the beating. The screen shows the ratio and how far the interval is from pure, in cents.

✦ The study behind this module: [The Shape of the Fifth](https://ametistawaves.com/harmonic-spheres/the-shape-of-the-fifth)

| | |
|---|---|
| LATERAL · ROTARY · CONTRARY | how the pendulums move: X against Y like a scope · rotary in the same direction (lobes = difference) · rotary in opposite directions (lobes = sum) |
| VOICES | all voices, each against the root, or only the second … fifth voice |
| JUST | Stellar Mandala plays pure ratios: the figures stop turning, the beating stops |
| DAMP | friction of the pendulums (with X/Y patched: length of the trail) |
| AMP | amplitude of the second pendulum |
| X / Y | patch any two signals (audio or CV, ±5 V) to draw them instead: an X/Y scope with a trail |

## Merkaba

An oscillator that sings sacred geometry. A point of light walks the lines of a figure without lifting the pen, once for every period of the note: what it draws is what you hear. OUT L is the left–right of the point and OUT R its up–down, so with L → X and R → Y of a scope (or of [Harmono](#harmono)) you see the figure.

<p align="center"><img src="docs/merkaba.png" alt="Merkaba panel" width="210"></p>

28 figures in five groups:
- **Circles**: vesica piscis, seed, egg, flower, fruit, germ and lotus of life
- **Stars**: hexagram, pentagram, heptagram, enneagram, Metatron's cube (with and without its circles), tree of life
- **Spirals**: golden, Fibonacci, triple
- **Solids**: merkaba, tetrahedron, octahedron, icosahedron, dodecahedron, vector equilibrium, 64 tetrahedron
- **Rings in space**: Genesa, Pentasfera, torus, seed of life on three planes

Each figure has its own colour: few sides and round shapes sound soft, stars and sharp corners sound bright. The note always comes from V/OCT; the figure gives the colour and the space.

| | |
|---|---|
| FIGURE | button: next figure (its group and name are shown on the screen) |
| AXIS | the axis the figure turns around with SPIN: 0 % upright, like a spinning top · 100 % flat, like a wheel |
| STEP / GLIDE | how GENESIS moves: STEP jumps from one whole figure to the next · GLIDE melts one figure slowly into the next |
| TUNE | ±24 semitones (starts one octave down: the figures are bright) |
| SMOOTH | rounds the corners: a softer sound |
| MASTER | button: off → 11 → 22 → 33. With LIGHT up, the dots sing in harmony: 11 octaves · 22 a pure major chord · 33 the first six harmonics (shown in the corner of the screen) |
| GENESIS | the sequence vesica → seed → egg → flower → fruit → Metatron → merkaba; turning it (or its CV) plays the sequence (CV input) |
| NUMBER | 0 … 33: the figure turns on itself this many times during each note. The note stays the same, the harmonics move up and the figure becomes a rosette (CV input) |
| SPIN | the figure turns in space; left and right = the two directions, faster towards the ends. In the centre it stops and turns back to face you (CV input) |
| LIGHT | one to seven dots of light walk the figure together, slightly apart in time and in space: a wider, shimmering sound that breathes in time (CV input) |

Inputs: FIGURE (CV: 0–10 V steps through all the figures, from the one chosen with the button), AXIS (CV), V/OCT (0 V = C4), RESET (the dots start the figure again: hard sync).

Outputs:
- **OUT L / OUT R**: the sound (left–right and up–down of the figure, ±5 V).
- **SHAPE**: a slow LFO that walks the same figure: 0–10 V, from the point nearest the centre to the furthest. A pentagram gives five peaks, the seed of life six soft waves, a spiral one slow breath. It follows GENESIS and SMOOTH. One turn of the figure takes 2 … 64 s (menu, default 8 s); RESET starts it again. On the screen it is the small star walking on the figure.

Menu: tuning A = 432 Hz (off: A = 440 Hz), speed of the SHAPE LFO.

Tips: flat figures facing you are the purest; turn SPIN and AXIS to hear them in space. GENESIS with STEP and a slow LFO (or SHAPE itself, through an attenuator) walks the whole sequence. The figure drawn by a scope with many dots of LIGHT is a tangle: the scope shows the sum of all the dots, the screen of Merkaba shows the figure.

## Celestia

A chord progression sequencer on the circle of fifths. Each clock tick counts a beat; after BEATS beats the next chord comes. Built to drive Stellar Mandala, but ROOT and TRIG work with any oscillator.

<p align="center"><img src="docs/celestia.png" alt="Celestia panel" width="210"></p>

| | |
|---|---|
| KEY | key of the progression |
| PROGRESSION | AURORA, NEBULA (lydian) · STARDUST, HALO (major) · SOLSTICE, ASCENSION, DAWN, SUPERNOVA, DEEP SPACE, PULSAR (minor) · ORBIT, INTERSTELLAR (dorian) · DARK MATTER (phrygian) |
| CLASSIC · SEVENTH · ETHEREAL | colour of the chords: triads · seventh chords · ninths, suspended, lydian |
| BEATS | clock ticks per chord (1–16) |
| VARY | chance that a chord is replaced by a relative one, always inside the scale |
| OCTAVE | −2 … +2 octaves |

| | |
|---|---|
| CLOCK · RESET · PROG | clock in · back to the first chord · progression CV (0–10 V across all progressions) |
| ROOT | chord root, 1 V/oct → V/OCT of Stellar Mandala |
| CHORD | chord type → CHORD of Stellar Mandala |
| TRIG | a trigger on every new chord |

The screen shows the circle of fifths, the chord in the progression (roman numeral and name), its pure ratios, and a small harmonograph of the chord.

**Menu:** Cosmic tuning: planet tones after Hans Cousto (with Stellar Mandala at A = 432 Hz).

## Alchimia

An ethereal stereo filter: a warm drive, a classic morphing filter, then a colour stage of slow moving light.

<p align="center"><img src="docs/alchimia.png" alt="Alchimia panel" width="240"></p>

| | |
|---|---|
| CUTOFF | filter cutoff; CV input in 1 V/oct, FM input scaled by the small FM knob |
| ELIXIR | raises Luna, Sol, Aether and Ouroboros together (CV input at the bottom) |
| IGNIS | warm drive before the filter |
| RES | resonance |
| MORPH | low-pass → band-pass → high-pass (CV input at the bottom, ±5 V) |
| MIX | 0 = the dry input, as if the module were not there · full = only the processed sound |
| LUNA | a slowly moving comb |
| SOL | a slowly sweeping low-pass |
| AETHER | air |
| OUROBOROS | a stereo echo that circles: every repeat moves to the other side |

Inputs IN L / IN R (mono if only L is patched; polyphonic cables are summed), outputs OUT L / OUT R.

## Ametista

An ethereal shimmer reverb with glass chimes tuned to what you play.

<p align="center"><img src="docs/ametista.png" alt="Ametista panel" width="270"></p>

| | |
|---|---|
| CHIMES | how often glass bells ring on the notes that come in (CV input) |
| LEVEL | how loud the chimes are |
| REFRACTION | stereo spread of the chimes |
| OCTAVE | switch: register of the chimes (up = high, middle, down = low) |
| CRYSTALLIZE | button and gate input: holds the tail forever, with a soft entry |
| SHIMMER | how much of the tail climbs (CV input) |
| INTERVAL | button: octave → fifth → octave + fifth → octave below (the name is shown on the screen) |
| MIX | half way: dry and tail both full · full turn: mostly tail |
| GEODE | size of the space |
| GLOW | decay (0.6 … 40 s) |
| DISTANCE | pre-delay (0 … 500 ms) |
| CLARITY | dark … bright |
| DAWN | the tail rises slowly, like light in the stone |
| RADIANCE | slow light moving inside the tail |
| MIST | density of the tail (CV input) |
| HAZE | slow, soft movement and width of the tail |

Inputs IN L / IN R (mono if only L is patched; polyphonic cables are summed), outputs OUT L / OUT R.

How the sound travels: the tail grows in the geode, the shimmer climbs back into it, the chimes listen to your notes and ring both into the tail and straight to the output.

![The path of the sound in Ametista](docs/ametista-flow.svg)

Tip: the chimes always follow the notes and the tuning of what comes in (432, 440 or any other). For a tail that stays closer to pitch, keep RADIANCE and HAZE low and use the octave up rather than the octave below.

## Acquamarina

A ping-pong delay over a breathing sea. The echoes bounce left and right like a ray of light between two walls of glass, a little darker at every bounce, while a soft sea rises and falls under them.

<p align="center"><img src="docs/acquamarina.png" alt="Acquamarina panel" width="270"></p>

| | |
|---|---|
| FREEZE | button and gate input: nothing new comes in, the echoes go round for ever |
| TIME | the time between the echoes, 20 ms … 2 s. With a CLOCK (one pulse = one beat) it becomes a division: 1/16, 1/8T, 1/16., 1/8, 1/4T, 1/8., 1/4, 1/2T, 1/4., 1/2, 1/2., 1 bar (CV input) |
| FEEDBACK | how many times the echoes bounce; near the top they ring for a very long time, gently held (CV input) |
| MIX | dry … only water |
| DROPS | only the starts of the notes enter the echoes: the notes ring once, the echoes repeat their drops (CV input) |
| REFRACT | centre: both sides wait the same time · turned one way, the left echo waits longer and the right one shorter · turned the other way, the opposite. A whole round (left + right) always lasts twice TIME, so the ping-pong stays on the clock (CV input, ±5 V) |
| DEPTH | each echo sinks deeper and darker |
| TIDE | a slow sway of the echo times: a soft vibrato and chorus, like seeing through moving water (CV input) |
| SEA | a sea of filtered noise in three long waves, only while you play (CV input) |

Inputs CLOCK, IN L / IN R (mono if only L is patched), outputs OUT L / OUT R. Each echo comes out of one side only: the first on the left, the second on the right, and so on.

The screen: the crystal turns faster while the echoes ring and stops with FREEZE; a ray of light bounces between the two walls (REFRACT moves them, DROPS breaks the ray into dashes, DEPTH makes each bounce dimmer and more violet) and each echo lets a small drop fall into the sea. SEA raises the water, TIDE moves it up and down.

![The path of the sound in Acquamarina](docs/acquamarina-flow.svg)

## Venus Rose

A module that turns the **8-year dance of Venus and Earth** into modulation, events, a melody and a drone.
Every 8 years Earth makes 8 orbits and Venus 13: they meet 5 times, and Venus draws a five-petalled rose in the sky.

<p align="center"><img src="docs/venus-rose.png" alt="Venus Rose panel" width="180"></p>

✦ There is also a [Venus Rose web instrument](https://ametistawaves.com/playable-cosmos/venus-rose): a separate instrument to play by touch and listen to, with its own drone, gongs and melodies. The module turns the same cycle into voltages for your patch.

### Controls
| | |
|---|---|
| SPEED | days per second (default 40 days/s: one 8-year cycle ≈ 73 s) |
| MODE button | melody mode: Star · Distance · Zodiac · Lines · 13 : 8 (shown in the small screen) |
| VIEW | EARTH = Venus seen from Earth (the looped rose) · SUN = the Earth–Venus lines seen from the Sun |
| DEPTH | size of X, Y and NEAR |
| SPREAD | shape of NEAR: a sharp peak at the meetings ↔ a broad swell |

### Inputs
| | |
|---|---|
| CV | speed modulation (LFO, envelope…): +1 V = twice as fast, −1 V = half as fast |
| RESET | restart from a meeting |
| V/OCT | pitch: transposes NOTE and the DRONE (from a keyboard or a sequencer) |

### Outputs
| | |
|---|---|
| DRONE L / R | stereo drone: Earth 136.10 Hz + Venus 221.23 Hz (Cousto), chorus, sub, breathing filter; Venus opens and grows when close, blooms at every meeting, bends down while retrograde |
| X / Y | **EARTH view:** position of Venus seen from Earth (±5 V × DEPTH), a slow LFO for modulation. **SUN view:** a fast scan of the Earth–Venus line (audio rate, ~1 kHz) to draw the rose in a scope in X/Y mode; use EARTH for modulation, or smooth it with a slew limiter. |
| NEAR | how close Venus is (0–10 V × DEPTH, 10 V at a meeting) |
| MEET | trigger at every meeting (Venus between Earth and the Sun) |
| MORN | gate: high while Venus is the morning star (from every meeting until she passes behind the Sun), low while she is the evening star |
| RETRO | 0–10 V: how fast Venus walks backwards in the sky — a smooth swell around every meeting |
| NOTE / GATE | the melody of the sky (1 V/oct) and an 80 ms gate for every note |

To see the whole rose in a scope (X/Y mode): EARTH view, high SPEED (about 3000 days/s), DEPTH at maximum, long scope time.

## Blank 8 HP

A blank panel with the seed of life and the eight phases of the moon.

<p align="center"><img src="docs/blank.png" alt="Blank 8 HP panel" width="120"></p>

## Build
With the [Rack SDK 2](https://vcvrack.com/manual/PluginDevelopmentTutorial):
```
make RACK_DIR=<path to Rack-SDK> install
```

## Support
If you enjoy these modules, you can support my work ✦ [ko-fi.com/ametistawaves](https://ko-fi.com/ametistawaves)

## License
[GNU GPL v3.0 or later](LICENSE)

## Credits & inspirations
The ideas and books these modules draw on:
- **Frank A. Farris**, [Wheels on Wheels on Wheels: Surprising Symmetry](https://scholarcommons.scu.edu/math_compsci/5) (Mathematics Magazine, 1996): the rule behind the petals of Stellar Mandala (circles turning 1 + k·N times give N-fold symmetry).
- **Anthony Ashton**, *Harmonograph: A Visual Guide to the Mathematics of Music* (Wooden Books): the pendulums of Harmono.
- **Hans Cousto**, *The Cosmic Octave*: the planet tones of Celestia and the drone of Venus Rose.
- **Dominik Chapman and Mick Grierson**, *N-gon Waves: Audio Applications of the Geometry of Regular Polygons in the Time Domain* (ICMC 2014), and **Christoph Hohnerlein, Maximilian Rest and Julius O. Smith III**, *Continuous Order Polygonal Waveform Synthesis* (ICMC 2016): polygonal synthesis, the idea of making sound by walking a shape, behind Merkaba. Also **Hohnerlein, Rest and Julian D. Parker**, *Efficient Anti-aliasing of a Complex Polygonal Oscillator* (DAFx 2017), and **Antonio Argentieri and Francesco Scagliola**, *Arbitrary Polygon Oscillator: Generalizing Polygonal Synthesis to Arbitrary Shapes, Morphing, and Three-Dimensional Polyhedra* (DAFx 2026). Merkaba is my take on it with sacred figures, circles and rings in space.
- **Derald Langham**: the Genesa, one of the figures of Merkaba. The sequence of GENESIS (vesica, seed, egg, flower, fruit, Metatron, merkaba) follows the "genesis" made popular by **Drunvalo Melchizedek**, *The Ancient Secret of the Flower of Life*.
- **[DaisySP](https://github.com/electro-smith/DaisySP)** by [Electrosmith](https://electro-smith.com/): Ametista uses its pitch shifter (with its delay line and phasor) for the shimmer. Copyright (c) 2020 Electrosmith, Corp., released under the [MIT license](src/dsp/daisysp/LICENSE). The files are included unchanged in [`src/dsp/daisysp`](src/dsp/daisysp).
- **[Raleway](https://fonts.google.com/specimen/Raleway)**, the panel font, under the [SIL Open Font License](shared/res/fonts/OFL.txt).
