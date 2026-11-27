# Venus Rose · Ametista Waves

A VCV Rack module that turns the **8-year dance of Venus and Earth** into modulation, events, a melody and a drone.
Every 8 years Earth makes 8 orbits and Venus 13: they meet 5 times, and Venus draws a five-petalled rose in the sky.

<p align="center"><img src="docs/venus-rose.png" alt="Venus Rose panel" width="300"></p>

Part of the **Ametista Waves** plugins — [ametistawaves.com](https://ametistawaves.com/)

## Controls
| | |
|---|---|
| SPEED | days per second (default 40 days/s: one 8-year cycle ≈ 73 s) |
| MODE button | melody mode: Star · Distance · Zodiac · Lines · 13 : 8 (shown in the small screen) |
| VIEW | EARTH = Venus seen from Earth (the looped rose) · SUN = the Earth–Venus lines seen from the Sun |
| DEPTH | size of X, Y and NEAR |
| SPREAD | shape of NEAR: a sharp peak at the meetings ↔ a broad swell |

## Inputs
| | |
|---|---|
| CV | speed, 1 V/oct |
| RESET | restart from a meeting (star pointing up) |
| V/OCT | transposes NOTE and the DRONE |

## Outputs
| | |
|---|---|
| DRONE L / R | stereo drone: Earth 136.10 Hz + Venus 221.23 Hz (Cousto), chorus, sub, breathing filter; Venus opens and grows when close, blooms at every meeting, bends down while retrograde |
| X / Y | position of Venus (±5 V × DEPTH) — patch into a scope in X/Y mode to see the rose |
| NEAR | how close Venus is (0–10 V × DEPTH, 10 V at a meeting) |
| MEET | trigger at every meeting (Venus between Earth and the Sun) |
| EVE | gate: high while Venus is the evening star, low while she is the morning star |
| RETRO | 0–10 V: how fast Venus walks backwards in the sky — a smooth swell around every meeting |
| NOTE / GATE | the melody of the sky (1 V/oct) and an 80 ms gate for every note |

## Build
With the [Rack SDK 2](https://vcvrack.com/manual/PluginDevelopmentTutorial):
```
make RACK_DIR=<path to Rack-SDK> install
```

## License
Code: [GNU GPL v3.0 or later](LICENSE) © 2026 Ametista Waves.
Panel graphics in `res/` and `shared/res/components/`: © 2026 Ametista Waves, released under the same license.
