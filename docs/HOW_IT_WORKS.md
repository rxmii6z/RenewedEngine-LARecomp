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
| `src/output.cpp` | puts that reverb after RenewedEngine's rendering |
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
- **Opponents**: the nearest get the full simulation, the next ones a lighter one.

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

1. the car from `vehicles.json`. If it has an entry for this exhaust (`<car>+l<level>_t<tailpipe>`, as the 240SX), that one;
2. then the changes of `parts.json` on its sheet, in this order: exhaust, tailpipe, headers, intake, engine, chip, turbo;
3. then `many`, a few decibels less for each level fitted, or a car with everything would be too loud.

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
- If a set of parts is now `BAD`, too loud most of the time, adjust `level` in `data/Realistic/parts.json` (`many` when everything is fitted).
- Then run the tests, and commit the submodule's new version.

## Tests

They run without the game, from the `build` folder:

| Command | What it checks |
|---|---|
| `.\PartsTest.exe dist\RenewedEngine vp_mzd_rx8_06` | one car, each part alone, then a few sets: level, peaks, tone against its stock engine |
| `.\PartsTest.exe dist\RenewedEngine all 0 13` | the same for one car in 13 (0 to 12). All the cars take several minutes: run a few shares at once |
| `.\PartsTest.exe dist\RenewedEngine vp_mzd_rx8_06 0 5` | one fifth (0 to 4) of 120 sets spread over all the combinations |
| `.\PartsTest.exe dist\RenewedEngine wav vp_mzd_rx8_06 2220200 car.wav` | writes one set of parts to a wav, to listen to it. The levels: exhaust, headers, intake, turbo, engine, chip, tailpipe |
| `.\RoomTest.exe` | the reverb: it fades, grows with its settings, and costs little |
| `.\NoGearboxTest.exe dist\RenewedEngine` | no gearbox sound comes out of the synth |
| `.\RenewedEngineTest.exe dist\RenewedEngine vp_nsn_240sx_98 <folder> drive` | RenewedEngine's own test: renders a car to a wav in that folder, to listen to it |

In the game, `Debug=1` in the ini writes a line a second for each car: revs, gear, throttle, torque, camera, reverb, and the
share of a core the synth takes.
