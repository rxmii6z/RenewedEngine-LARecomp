# Changelog

## 0.2.0 (not released yet)

**A clearer, deeper and more detailed engine**, on 65 of the 66 vehicles. The city bus, a diesel, sounds as in 0.1.0.

### What's new for players

- **More detail.** You hear each cylinder at its own moment, and more of the exhaust next to the intake. The white hiss of the gas is much lower.
- **No more saturation.** Nothing bends the sound any more. When an exhaust is too loud for the output, the whole sound is turned down.
- **New rotaries.** The RX-7 and the RX-8 have a simulation of their own: the gas of the six faces of their two rotors.
- **The 280Z is no longer shrill above 4000 rpm.** It has an exhaust of its own.
- **The 1969 Camaro sounds like a muscle car, no longer like a tuner car.** It has an engine and an exhaust of its own, with the cast-iron manifolds of the
  real one. The 1965 Malibu, the 1964 Impala and the 1979 Trans Am had the same defect: they have cast-iron manifolds too.
- **The parts of the garage are simulated.** Each one changes what the real part changes: a silencer, a catalytic converter, the length of the headers, the
  cams. In 0.1.0, most of what you heard was a tone curve. The exhausts, the tailpipes and the headers change the sound the most. The intake, the engine and the
  computer alone are now subtle.
- **A settings file you can read.** `RenewedEngine.ini` explains each setting, and lists every car by its real name.
- **Settings you can change while you play.** Save `RenewedEngine.ini`, and you hear the two volumes and the reverb within a second.
- **Quieter opponents**: half the volume of your car, and never louder than at 8 m, even when they are all around you at the start of a race.
- **Quieter overall**: the engines were too loud for the game. They play at half their level, and the default `Volume` is now `0.45`. It was `0.6`.

### Technical changes

- RenewedEngine's petrol engines: the runners stand in a row along the plenum, the exhaust is louder against the rest, the jets hiss less, and the peaks are
  left whole. [What it does](docs/HOW_IT_WORKS.md#the-engines).
- `detail.steep` on the 280Z and on the four Impalas of 1996: how fast the waves of their exhaust turn into shocks.
- RenewedEngine's new model of the rotary (`core/synth/rotary.cpp`). `detail.out` sets its level.
- New lines in `data/Realistic/exhausts.json`: `s30-coupe-stock`, `fd-coupe-stock`, `se3p-coupe-stock`, `pony-69-dual`.
- New engine in `data/Realistic/engines.json`: `real-v8-6.5-solid` (1969 Camaro).
- No tone curve is left in `parts.json`, `vehicles.json` and `engines.json`.
- Removed: the `<car>+l<level>_t<tailpipe>` entries of `vehicles.json` and the `many` of `parts.json`. `line`, in `parts.json`, does it.
- In `parts.json`, `line` also takes `catScale`, `resScale` and `wool`. The computer now applies after the turbo. A family can be based on another one, up to
  nine in a row.
- Two parts that change the same size no longer add up: the one that goes further from stock counts.
- The sound leaves RenewedEngine's mixer well below full scale, what is under 30 Hz is left out (`src/speaker.h`), and a limiter that looks ahead
  (`src/limiter.h`) ends the chain.
- When the processor is short, opponents go to the lighter simulation first, and are left out last.
- A sound problem is solved in the simulation, never with a filter: [when a car sounds wrong](docs/FIX_A_SOUND.md).
- `PartsTest` also says how much the limiter holds a sound back. It lets each sound fade out before the next one: their overlap was counted as a peak.

## 0.1.0

First version, with RenewedEngine 0.5.0 and the fixes that followed it: clean cockpit view,
muffled pops inside, deep idles that differ from car to car.

- The 65 vehicles of the game, and the Nissan GT-R that LARecomp adds, have a simulated engine ([list](docs/VEHICLES.md)): 44 engines made for this port, the others from
  RenewedEngine. The game's engine loops are muted.
- The sound changes with the garage's exhaust, headers, intake, forced induction, engine and on-board computer,
  and with the tailpipe model.
- The game's reverb applies to the new engine.
- Each kind of car has its own idle level: a big V8 is loud, a luxury V12 almost silent.
- The gearbox and all the other sounds stay the game's.
- `Play with RenewedEngine.bat` starts the game with the mod. From LARecomp's launcher (seen with 1.360.1066), the mod is not loaded.
