# How it works

For those who want to change the mod, or keep it working after an update.

## The pieces

| File | What it does |
|---|---|
| `external/RenewedEngine` | RenewedEngine, a git submodule, never modified. Its `core` and `windows/audio_xaudio2.cpp` are compiled as they are |
| `loader/` | `MFReadWrite.dll`: passes the calls on to Windows' own file and loads `RenewedEngine.asi` |
| `src/main.cpp` | the adapter: hooks the game, reads the cars, mutes their loops, feeds the core |
| `src/parts.cpp` | the engine as the parts of the garage make it |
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
- **Opponents** (the other racers and the police, `mcOpponentAudioEntity`): the nearest get the full simulation, the next ones a lighter one. When the sound takes more than 55 % of a core, more of them get the
  lighter one, then the furthest are left out (`SelectOpponents`). They play at `[Opponents] Volume` (1),
  and never louder than at 8 m: at the start of a race they are all around the camera. At 0.5, the player's engine covered them from 20 m on.
- **Settings**: a thread looks at `RenewedEngine.ini` twice a second. When it was saved, the two volumes and the reverb are read again and
  used at once (`WatchSettings`). The rest needs a restart.

## The engines

The simulation is RenewedEngine's own. Which one plays depends on the engine:

| Engine | In RenewedEngine's `core/synth` |
|---|---|
| four-stroke petrol: every car and motorbike but the three below | `pipes.cpp` |
| the rotaries of the RX-7 and the RX-8 | `rotary.cpp` |
| the diesel of the city bus | `cylinders.cpp` |

What makes the petrol engines sound clear:

- **The cylinders** breathe through their valves into pipes of their own length. A wave runs each way in each pipe, and the crest of a strong one runs faster
  than its foot: this gives a loud exhaust its edge.
- **The runners stand in a row along the plenum**: the throttle hears the near cylinders first and the far ones a moment later. When they all came at the same
  point, the engine was one plain note, without detail.
- **The exhaust** is twice as loud against the intake and the block as in 0.1.0, and the hiss of the gas 8 dB lower.
- **Nothing bends the peaks.** 0.1.0 rounded them, which was heard as saturation on a race exhaust. The [last stage](#the-last-stage) makes room for them.

Four values of `detail` set this, `plenum`, `exhaust`, `jet` and `steep`. A car needs none of them: the usual ones are RenewedEngine's defaults. In this pack, the
motorbikes keep their older balance, the 280Z and the 1996 Impalas have a lower `steep`, and four old American V8s (1969 Camaro, 1965 Malibu, 1964 Impala, 1979 Trans Am) a louder
`exhaust`.

The rotary's level is fixed (`detail.out`), the same for all its exhausts. The level of the other engines is worked out from their power and their silencers: on
most of them, a part changes the tone more than the loudness.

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

So a part is heard as much as the simulation says. The exhaust, the tailpipe and the headers change the sound the most. The intake, the engine and the
computer alone change the loudness by less than 1 dB on most cars.
The exhaust covers most of what an open cone adds to the intake.

The changes come from the car's own list if it has one, else from its family's: one list for all the engines of a kind (`v8`,
`i4-turbo`, `rotary`, `bike`...).

A turbo bought for an engine that had none brings its own manifold, which replaces the headers. So the turbo has a `headers` list:
its manifold with the stock headers, then with level 1. With level 2 it has the one in its own `set`. Without that list, headers
could not be heard on a car with a turbo.

Each set of parts is made once. There is room for 2000 in a session. After that, new sets sound like the stock car.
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
same for every car, and the only filter of the chain.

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
| `.\RoomTest.exe` | the reverb: it fades, grows with its settings, and costs little |
| `.\NoGearboxTest.exe dist\RenewedEngine` | no gearbox sound comes out of the synth |
| `.\RenewedEngineTest.exe dist\RenewedEngine vp_nsn_240sx_98 <folder> drive` | RenewedEngine's own test: renders a car to a wav in that folder, to listen to it |

In the game, `Debug=1` in the ini writes a line a second for each car: revs, gear, throttle, torque, camera, reverb, and the
share of a core the synth takes.
