# How it works

For those who want to change the mod, or keep it working after an update.

## The pieces

| File | What it does |
|---|---|
| `external/RenewedEngine` | RenewedEngine, a git submodule: what is changed for this mod is changed there, for both. Its `core` and `windows/audio_xaudio2.cpp` are compiled as they are |
| `engine/engine.cpp` | the simulation of the petrol engines |
| `engine/voice.cpp`, `engine/leveler.h` | the ear behind the car, and the leveler for loudspeakers |
| `loader/` | `MFReadWrite.dll`: passes the calls on to Windows' own file and loads `RenewedEngine.asi` |
| `src/main.cpp` | the adapter: hooks the game, reads the cars, mutes their loops, feeds the core |
| `src/parts.cpp` | the engine as the parts of the garage make it |
| `src/sheet.cpp` | turns the pack's sizes into the pipes, boxes and valves of `engine/` |
| `src/room.cpp` | the game's reverb |
| `src/output.cpp` | the end of the chain: RenewedEngine's rendering, that reverb, the 30 Hz cut, then the limiter |
| `src/speaker.h` | leaves out what no loudspeaker plays, under 30 Hz |
| `src/limiter.h` | keeps the sound under full scale without bending it |
| `data/` | the settings, and the engines, exhausts, cars and parts this port adds |
| `tools/make_pack.cmake` | puts RenewedEngine's engines and exhausts and ours together in one pack |

## Getting into the game

The game must be started directly (`Play with RenewedEngine.bat`, or `larecomp.exe` itself). LARecomp's launcher runs with the
`PreferSystem32Images` mitigation, which its child processes inherit: Windows then takes `MFReadWrite.dll` from `System32`, and nothing
of the mod is loaded, not even its log.

LARecomp runs the game's code recompiled for the PC. The game's indirect calls go through a table of functions, in the
memory of the emulated console. The mod changes four entries of that table and patches no code:

| Function (guest address) | What the mod does there |
|---|---|
| player's car, audio update `0x8232A1B0` | lets it run, then reads the car and the camera |
| opponents' cars, audio update `0x823655F0` | the same |
| player's engine loops `0x82329010` | sets their volume to 0 when the car has a new sound |
| opponents' engine loops `0x82365960` | the same |

Before that, it checks that the table and two of the game's classes are what it expects. If not, it writes why in the log and
changes nothing. The addresses are those of the Complete Edition, the one LARecomp supports.

The console's memory is big-endian: read it with `U32` and `F32` of `main.cpp`.

## From the car to the sound

After each update of a car's audio, the adapter fills a `re::EngineFrame` (RenewedEngine's `core/audio.h`): the revs, throttle,
load, limiter, speed, and the positions of the car and the camera. A few choices:

- **Idle**: the game idles its cars at 1000 rpm. The engine is brought to its own idle, and follows the game from 1500 rpm above.
- **Gearbox**: the game's. RenewedEngine's is off (`synthGear = -1`): no whine, no shift noise. The engine only follows the revs and
  the torque.
- **Volume**: the game's sliders apply. When the game silences the car (menus, loading), so does the mod.
- **Traffic**: never touched. The game plays it with another class (`mcAmbientVehicleAudioEntity`), which the mod does not hook.
- **Opponents** (the other racers and the police, `mcOpponentAudioEntity`): the nearest get the full simulation, the next ones a lighter one. When the sound takes more than 50 % of a core, more of them get the
  lighter one, then the furthest are left out (`SelectOpponents`). They play at `[Opponents] Volume` (1),
  and never louder than at 8 m: at the start of a race they are all around the camera. At 0.5, the player's engine covered them from 20 m on.
- **Settings**: a thread looks at `RenewedEngine.ini` twice a second. When it was saved, the quality, the pops, the leveler, the two volumes and the reverb are read again and
  used at once (`WatchSettings`). The rest needs a restart.

## The engines

Which simulation plays depends on the engine:

| Engine | Simulation |
|---|---|
| every petrol engine: cars, motorcycles, rotaries | `engine/engine.cpp`, here |
| the same for the opponents who only get the light version, and for an engine chosen in the ini | RenewedEngine's `core/synth` |
| the diesel of the city bus | RenewedEngine's `cylinders.cpp` |

`engine/` works the engine out from its sizes, in real units (Pa, kg, m, K):

- **The cylinders** hold a mass of gas. It is compressed, it burns, it expands, and it leaves through valves that open as the cam says. No firing is quite like the one before.
- **The crankshaft** is turned by that pressure and slowed by its friction. At idle, the throttle and the spark hold the revs, as the computer of a real car does: the small
  irregularities of an idle come from there.
- **Each pipe** carries a wave each way. The gas rubs on its walls, and the crest of a strong wave runs faster than its foot: this gives a loud exhaust its edge.
- **Where pipes meet**, the pressures and the flows balance. The two banks of a V engine are joined or not, as on the car.
- **The silencers** are chambers and packing. A stock one has a valve: shut at idle, it opens with the flow.
- **The noise** of the gas comes from the gas that goes fast: at the valves, in the silencers, at the tips. None is added.
- **The intake** goes from the mouth to the valves: airbox, duct, throttle, plenum, runners.
- **Turbo and supercharger**: a wheel that the exhaust spins up, a relief valve that lets the pressure out when you lift, a blower turned by the crankshaft.
- **Lifting off**: the fuel is cut, then comes back. What did not burn may burn in the exhaust, and pops: often and hard with the ECU at its highest level, hardly with the first one (`pops` and `popForce` of the
  sheet, `popEvery` for how much fuel gathers before each one). The flame crosses the pocket of fuel, faster in a long one and in hot gas, then stops at once at its end: that is the crack (`Engine::Pop`). The wave then goes through the car's own
  pipes. While it pops, the computer keeps the valves of the silencers open (`popValve`): shut, they turned the pops, and the whole car, into thuds as the revs fell. `Pops=0` in the ini makes the sheet without them.
- **The rotaries**: the six faces of the two rotors, their ports in place of valves.
- **The block**: the engine itself, which is heard at idle.

`engine/voice.cpp` adds up the exhaust, 3 m away, the intake and the block, 6 m away, with their echo on the road. `engine/leveler.h` makes the result fit for
loudspeakers.

**The code is the same for every car.** What a car needs is in its sizes, then in `tuning.json`: [how to tune a car](TUNING.md).

`src/sheet.cpp` makes the sheet of `engine/` from the pack, with the parts of the garage on it. It goes into the profile of the car under `live`. RenewedEngine asks
`EngineSynth::makeGuest` for each synth it builds: `Voice::Make` answers for the profiles that have this sheet, and leaves the others to RenewedEngine.

`Quality` in the ini is how finely all this is worked out, never the character of the car:

| `Quality` | Your car | The opponents |
|---|---|---|
| 1 | plain | plain, two at most |
| 2 | plain | plain, those of `Cars` |
| 3 | finer pipes | finer pipes, all that are heard |
| 4 | also 96 000 times a second, and a more detailed block | as 3 |
| 5 | 192 000 times a second, 96 000 from ten cylinders up | as 3 |

**A sound problem is solved here, or in the sizes of the car, never with a filter**: [when a car sounds wrong](FIX_A_SOUND.md).

The details are in RenewedEngine's own
[How it works](https://github.com/rxmii6z/RenewedEngine/blob/main/docs/HOW_IT_WORKS.md).

## The parts

A car's configuration holds one byte for each part of the garage's PERFORMANCE page, 0 (stock) to 2:

| Offset | Part | Offset | Part |
|---|---|---|---|
| 28 | exhaust | 32 | engine |
| 29 | headers | 33 | chip |
| 30 | intake | 34 | nitrous |
| 31 | turbo | 35, 36 | clutch, gears |

The tailpipe model is the byte at 2144 + 23, 0 to 5.

Twice a second the mod reads those levels. When they change, and stay the same for two readings in a row (the garage tries the
parts one after the other while you browse), it makes the engine:

1. the car from `vehicles.json`;
2. then the changes of `parts.json` on its sheet, in this order: exhaust, tailpipe, headers, intake, engine, turbo, chip.

There is no tone curve and no level set by hand (but for the bus): a part changes what the real one changes, and the simulation does the rest.

The simulation of `engine/` takes the intake, the engine, the turbo and the computer from there. For the exhaust, the headers and the tailpipe, it starts from the
line the car left the factory with and opens it up (`FitParts` in `src/sheet.cpp`): a bare pipe in its place would ring like a tube at idle.

| Part | Level 1 | Level 2 |
|---|---|---|
| Exhaust | pipes 5 % wider, tips 12 %, catalytic converter a quarter shorter, 20 % less wool | pipes 10 % wider, tips 35 %, catalytic converter half as long, 40 % less wool |
| Headers | a quarter of the way to the length of those of `parts.json`, 3 % wider, catalytic converter a quarter shorter | half of the way, 7 % wider, catalytic converter half as long |
| Tailpipe | tips 10 % wider for each model, 50 % at most with the exhaust | |
| Engine | 70 % of the race cams, an idle 10 % less even | the same, 25 % less even |
| Turbo | short manifold, a turbine housing 2.25 times wider, which lets the beat of each cylinder through, an electric motor on the shaft that keeps the boost up, and a whole line that grows with the boost | the same with a housing 3 times wider and a catalytic converter 40 % shorter |

Alone, a part gives all of this. Together, the exhaust and the turbo lead and the others step back, or the whole sounds confused (`share` in `FitParts`). With three
parts or more, the intake keeps 25 % of its change, the cams 40 %, the headers 50 %. With two parts, it is halfway.

The table below is what `parts.json` changes. The far opponents, which RenewedEngine plays, follow all of it.

| Part | What changes in the engine |
|---|---|
| Exhaust | level 1: one silencer of type `turbo`, no resonator, no catalytic converter in the line, wider pipes and tips. Level 2: the same with a straight-through silencer and wider pipes still. The rotaries keep a catalytic converter and have packed silencers, and the bikes have sizes of their own |
| Tailpipe | the rear silencer: its size and its type, the width of the pipes, the number and the width of the tips |
| Headers | tubes of another length and width. Level 1 has a catalytic converter half as long, level 2 has none |
| Intake | an open cone in place of the airbox, a wider duct, and at level 2 a wider throttle |
| Engine | longer cams that overlap more, a higher compression, a lighter flywheel. On a rotary, ports 15 % then 35 % larger |
| Turbo | the turbine in the exhaust, its own manifold, the boost, a lower compression |
| Computer | 12 % then 25 % more boost, fuel when you lift, the limiter. On a rotary, also an earlier spark and a throttle that opens sooner |

Two parts that change the same size do not add up: the one that goes further from stock counts (`Fitted` in `src/parts.cpp`). A tailpipe takes the place of
the silencer that the exhaust system has already shortened, it does not shorten it again.

So a part is heard as much as the simulation says. The exhaust, the turbo and the headers change the sound the most. The tailpipe, the intake, the engine and the
computer alone change the loudness by less than 1 dB on most cars.
The exhaust covers most of what an open cone adds to the intake.

The changes come from the car's own list if it has one, else from its family's: one list for all the engines of a kind (`v8`,
`i4-turbo`, `rotary`, `bike`...).

A turbo bought for an engine that had none brings its own manifold, which replaces the headers. So the turbo has a `headers` list:
its manifold with the stock headers, then with level 1. With level 2 it has the one in its own `set`. Without that list, headers
could not be heard on a car with a turbo.

Each set of parts is made once. There is room for about 2000 in a session. After that, new sets sound like the stock car.
An engine chosen in the ini (`[Vehicles]`) stays as it is, whatever the parts.

The game plays its own turbo whistle, blow-off, intake and nitrous sounds, and the mod leaves them. This is why a turbo
bought in the garage has `soundTone.turbo` at 0: it would be heard twice. The game has no whistle for a factory turbo, so ours plays then.

## The reverb

The game has three reverbs of the Freeverb type, and works out an amount and a size from what surrounds the camera. The
mod reads both (`0x8286CF24`, `0x8286CF28`) and runs its own copy of that reverb on the new engines. `Reverb` in the ini scales it.

## The last stage

A race exhaust asks for more than full scale. RenewedEngine's own mixer bends what comes near it, and that is heard as harshness. So the engines are asked for
eight times quieter (`kQuiet`), which that mixer never bends, then turned up again after it (`kUp`), to half of what the volume asks: they sit
better with the game's own sounds, and a race exhaust has room.

Then what is under 30 Hz is left out (`src/speaker.h`): no loudspeaker plays it, and it only shakes the cone of a small one, which then rattles on all the rest. It is the
same for every car. The new engines have none left there: their [leveler](TUNING.md#levelerjson) takes it out already.

The limiter (`src/limiter.h`) sees each peak 3 ms ahead and turns the
whole sound down before it comes: the wave keeps its shape. It lets out 0.7 of full scale at most, so that the music and the effects of the game fit on top.

## Taking a new version of RenewedEngine

`.github/workflows/sync-renewedengine.yml` does it every day at 4:17 UTC, or at once from the Actions page (Sync RenewedEngine, Run workflow).
It only looks at what this mod uses: `core/`, `data/Realistic`, `windows/audio_xaudio2.cpp` and the offline test. The new version is committed if the
mod builds with it and passes the tests below on every vehicle. If not, the run is red and the old version stays: take the new one by
hand and adapt this mod to it.

```powershell
git submodule update --remote external/RenewedEngine
powershell -ExecutionPolicy Bypass -File tools\build.ps1
```

- If `core/audio.h` changed, `src/main.cpp` is the file to adapt.
- If the build says that a name "now exists in RenewedEngine too", rename or drop ours in `data/Realistic`.
- If a set of parts is now `BAD`, most often too loud (`held` above 25 %), check the sizes of the parts in `data/Realistic/parts.json`, then the car's own level.
- Then run the tests, and commit the submodule's new version.

## Tests

They run without the game, from the `build` folder:

| Command | What it checks |
|---|---|
| `.\PartsTest.exe dist\RenewedEngine vp_mzd_rx8_06` | one car, each part alone, then a few sets: level, tone against its stock engine, the peak it asks for, and how much the limiter holds it back (`held`) |
| `.\PartsTest.exe dist\RenewedEngine all 0 13` | the same for one car in 13 (0 to 12). All the cars take several minutes: run a few shares at once |
| `.\PartsTest.exe dist\RenewedEngine vp_mzd_rx8_06 0 5` | one fifth (0 to 4) of 120 sets spread over all the combinations |
| `.\PartsTest.exe dist\RenewedEngine wav vp_mzd_rx8_06 2220200 car.wav` | writes one set of parts to a wav, to listen to it. The levels: exhaust, headers, intake, turbo, engine, chip, tailpipe. |
| `.\DriveTest.exe dist\RenewedEngine vp_mzd_rx8_06 2220200 car.wav 2` | a short drive as in the game, always the same, to a wav. The last number is the quality, 1 to 4. It also says what it costs. More cars can follow |
| `.\DriveTest.exe dist\RenewedEngine vp_mzd_rx8_06 2220200 sheet` | prints the sheet the simulation receives |
| `.\RoomTest.exe` | the reverb: it fades, grows with its settings, and costs little |
| `.\NoGearboxTest.exe dist\RenewedEngine` | no gearbox sound comes out of the synth |
| `.\RenewedEngineTest.exe dist\RenewedEngine vp_nsn_240sx_98 <folder> drive` | RenewedEngine's own test: renders a car to a wav in that folder, to listen to it |

In the game, `Debug=1` in the ini writes a line a second for each car: revs, gear, throttle, torque, camera, reverb, and the
share of a core the synth takes.
