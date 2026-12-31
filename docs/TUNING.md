# Tune a car

The petrol engines play on one simulation, `engine/`. Its code is the physics, the same for every car: **do not change it to correct one car**. What makes a car
sound like itself is in three files of `data/Realistic`:

| File | What it holds |
|---|---|
| `engines.json`, `exhausts.json`, `vehicles.json`, `parts.json` | the real sizes: cylinders, cams, manifolds, pipes, silencers, and what the parts of the garage change |
| `tuning.json` | what a car needs beyond its sizes, one line per car |
| `leveler.json` | the only filter, at the very end, for loudspeakers. The same for every car |

To try things quickly, edit the installed files in `game\RenewedEngine\Realistic`, then restart the game. Outside the game, `DriveTest` writes a short drive to a wav:

```powershell
.\DriveTest.exe dist\RenewedEngine vp_nsn_350z_06 0000000 car.wav 2
```

It is always the same drive, with the same random numbers. Two files can be compared: what differs comes from your change.

## Before tuning.json: the sizes

A wrong size is the usual cause ([when a car sounds wrong](FIX_A_SOUND.md)). Correct it first, in the file it comes from. `DriveTest <pack> <car> <levels> sheet`
prints what the simulation receives: every pipe, box and valve, in m and mm.

## tuning.json

A car that is not in it plays with its sizes alone. Each word is optional.

| Word | Usual | What it changes |
|---|---|---|
| `idle` | none | the last silencer when its valve is shut, at idle: see below |
| `steepness` | 0.8 | how fast strong waves turn into shocks in the pipes. Lower = less rasp at high revs. The parts of the garage do not change it |
| `exhaustLift` | 1.7 | how slowly the exhaust valves open. Lower = sharper puffs. 1.7 at most, 2.2 with a race cam |
| `overrunAir` | 0.3, 0.15 from 8 cylinders | the air left to the engine when you lift, 0 to 1. Not for a carburettor |
| `collectorLength` | 1 | multiplies the length of the pipe where the headers meet |
| `pipeLength`, `pipeWidth` | 1 | multiply all the pipes after it |
| `lastMuffler` | `[1, 1]` | multiplies the length and the width of the last silencer |
| `muffler` | none | the width of the `turbo` silencers, in mm, with the stock exhaust |
| `wool` | 1 | multiplies the packing of the silencers. More = fewer high notes |
| `shutWool`, `shutLeak` | none, 0.02 | up to 6 cylinders, stock exhaust: the packing the gas crosses when the valve of a silencer is shut, and what passes beside it |
| `crossover` | `true` | `false`: the two lines of a V engine are not joined, each bank has its own. The R8, a V8, sounded like a V10 with it |
| `sequential` | none | two turbos one after the other: `[revs of full boost of the first, revs where the second joins, boost in bar]` |
| `dryClutch` | none | the rattle of a dry clutch at idle |
| `plain` | `false` | stock, the car is right as it is: only `idle` applies |
| `fit` | none | the 240SX: all its pipes follow one width. `pipes`, `stockPipes`, and `collector` for each level of the headers, in mm |
| `undoPipeScale` | 1 | divides the stock pipes by the `pipeScale` that `engines.json` gives them for RenewedEngine's own synth |

`idle`:

| Word | What it changes |
|---|---|
| `volume` | the two chambers of the silencer, in litres. Larger = deeper and calmer |
| `leak` | what passes beside the shut valve. More = the beat of the cylinders is clearer |
| `variation` | how much one firing differs from the next. 1 = an even idle, 2 = a lumpy one |
| `block` | how much of the engine itself is heard |

The sport exhaust has half the volume and leaks more, the race exhaust has no shut valve: both follow from the stock one.

## leveler.json

An idle is a thousand times weaker than full throttle, and a loudspeaker cannot play both. The leveler turns the volume, as an ear gets used to a
sound: it never bends the wave and never picks notes. The file explains each setting. `squeeze` is the one that matters: too high, and everything sounds compressed. Above a stock car at full throttle, `loud`, lower,
takes its place, so that a tuned car stands out. Above that again, `loudest` holds back the strongest race cars, which the last limiter of the mod would crush. `Leveler=0` in the ini leaves all of it out:
only `off_dB`, the volume, is left. `peak` must stay high, or a loud exhaust is turned down and the parts of the garage are not heard.

If `tuning.json` or `leveler.json` is missing or has a mistake, `RenewedEngine.log` says so, and all the cars play on RenewedEngine's own synth.
