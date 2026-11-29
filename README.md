# Ametista Waves

[VCV Rack](https://vcvrack.com/) modules · [ametistawaves.com](https://ametistawaves.com/)

## Venus Rose

A module that turns the **8-year dance of Venus and Earth** into modulation, events, a melody and a drone.
Every 8 years Earth makes 8 orbits and Venus 13: they meet 5 times, and Venus draws a five-petalled rose in the sky.

<p align="center"><img src="docs/venus-rose.png" alt="Venus Rose panel" width="300"></p>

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

## In development
New modules being built in this repository. **They are not in the VCV Library yet**: panels, sounds and controls may still change.

<p align="center"><img src="docs/in-development.png" alt="Stellar Mandala, Alchemy and Ametista (in development)" width="480"></p>

| | |
|---|---|
| **Stellar Mandala** | spatial polyphonic chord oscillator: the sound is drawn as a mandala of turning circles (left = X, right = Y) |
| **Alchemy** | ethereal stereo filter: warm drive, LP/BP/HP morph, then Luna, Sol, Aether and Ouroboros, all raised by Elixir |
| **Ametista** | ethereal shimmer reverb with glass chimes tuned to what you play, mist and a freeze (Crystallize) |

## Build
With the [Rack SDK 2](https://vcvrack.com/manual/PluginDevelopmentTutorial):
```
make RACK_DIR=<path to Rack-SDK> install
```

## Support
If you enjoy these modules, you can support my work ✦ [ko-fi.com/ametistawaves](https://ko-fi.com/ametistawaves)

## License
[GNU GPL v3.0 or later](LICENSE)
