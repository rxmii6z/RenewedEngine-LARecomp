# RenewedEngine for LARecomp

**Simulated engine sounds, played live, in *Midnight Club: Los Angeles*.**

[Download](https://github.com/rxmii6z/RenewedEngine-LARecomp/releases) &middot;
[Install](#install) &middot;
[Changelog](CHANGELOG.md) &middot;
[How it works](docs/HOW_IT_WORKS.md) &middot;
[Vehicles](docs/VEHICLES.md) &middot;
[Change a car](docs/ADD_A_CAR.md) &middot;
[Tune a car](docs/TUNING.md) &middot;
[Fix a sound](docs/FIX_A_SOUND.md) &middot;
[Report a bug](https://github.com/rxmii6z/RenewedEngine-LARecomp/issues)

[RenewedEngine](https://github.com/rxmii6z/RenewedEngine) gives the cars of GTA San Andreas a simulated engine instead of
a recording: the cylinders fire, the pressure runs through the exhaust, and you hear what comes out of the tailpipe.
This mod brings it to *Midnight Club: Los Angeles*, played on PC with [LARecomp](https://github.com/mzzvxm/LARecomp), with a simulation of its own for the petrol engines.

**Every vehicle of the game has its engine**: 65 of them and the Nissan GT-R that LARecomp adds, from the 1.8 of the 1983 Golf to the V12s, with the rotaries, the
motorcycles, the police cars and the city bus. See [the list](docs/VEHICLES.md).

This is a separate project: it is not part of LARecomp, nor endorsed by its authors.

## What you get

- **A live engine in place of the game's loops**, built from the real one's published figures: cylinders, bore and stroke,
  firing order, compression, turbo or supercharger. It follows the revs, the pedal and the load.
- **No recording**: what you hear is the simulated gas, from the intake to the tailpipe, and the engine's block.
  [More about it](docs/HOW_IT_WORKS.md#the-engines).
- **Tuning you can hear**: the parts of the garage's PERFORMANCE page change the engine, alone or together.
- **The game's own reverb** on the new engine: under a bridge or in a tunnel, it echoes like the rest.
- **The rest of the game stays the same**: the gearbox, the driving, and every other sound.

| Part | What you hear |
|---|---|
| Exhaust system | louder and rawer, more so at level 2, and still the voice of the car. The tailpipe model fitted counts too |
| Exhaust headers | another tone, more so at level 2. A turbo brings its own manifold, which takes their place |
| Cold air intake | a little more induction noise when you accelerate |
| Forced induction | a turbocharged engine: louder, with more bass, and each cylinder still heard. On an engine that has a turbo or a supercharger, a bigger one |
| Engine upgrade | a rougher idle at level 2, revs that rise and fall faster |
| On-board computer (ECU) | a sharper answer to the pedal. **At its highest level, pops and bangs** when you lift, change gear or hit the limiter. A louder exhaust lets them out better. `Pops=0` in the ini turns them off |
| Tailpipe models (body shop) | wider tips, a little louder. Five of them, cars only |
| Nitrous, clutch, gear kit, suspension | nothing on the engine. The nitrous keeps the game's sound |

One part alone is a mild change, above all with the stock exhaust, which muffles a lot. Together they are easy to hear.

## Install

**You need** a Windows PC with [LARecomp](https://github.com/mzzvxm/LARecomp) installed, and the game already working. If you
do not have it yet, follow [its own guide](https://github.com/mzzvxm/LARecomp/wiki/Getting-Started) first. This mod contains no file of the game.

1. **Download** `RenewedEngine-LARecomp-<version>.zip` from the [releases](https://github.com/rxmii6z/RenewedEngine-LARecomp/releases)
   (not "Source code").
2. **Close the game.**
3. **Open LARecomp's `game` folder**: it is in the folder you chose when you installed LARecomp, for example `C:\LARecomp\game`. You are in
   the right place if you see `larecomp.exe`.
4. **Extract everything in the zip there**, next to `larecomp.exe`. You should now have:

   ```text
   LARecomp\game\
     larecomp.exe                  (already there)
     Play with RenewedEngine.bat   starts the game with the mod
     MFReadWrite.dll               loads the mod
     RenewedEngine.asi             the mod
     RenewedEngine.ini             its settings
     RenewedEngine\                the engines
   ```

   (`MFReadWrite.dll` has the name of a Windows file: [here is why](#what-is-mfreadwritedll).)

5. **Play**: double-click `Play with RenewedEngine.bat`, in that same folder, and drive any car. There is nothing to turn on.

> [!IMPORTANT]
> **Do not start the game with the launcher's Play button**: the mod would not load, and you would hear the original sound
> ([why](#why-not-from-the-launcher)). Keep the launcher for its updates and settings.

To start it from the desktop, right-click `Play with RenewedEngine.bat` and make a shortcut to it.

To hear what tuning does, buy parts on the PERFORMANCE page of a garage, then drive.

### If you hear no difference

Open `RenewedEngine.log`, in the same `game` folder:

| What you find | What it means |
|---|---|
| no such file | the mod did not start. Start the game with `Play with RenewedEngine.bat`, not from the launcher. Check also that the files are next to `larecomp.exe`, and not in a folder of their own |
| `hook player's car: on` | the mod is running. Check `Volume` in `RenewedEngine.ini`, and the sound volume in the game |
| `not supported`, or `not the version of the game the mod knows` | this version of LARecomp or of the game is not known to the mod, which changed nothing. Look for a newer version of the mod |

If the game started with the `.bat` does not find its own files, tell it where they are: open the `.bat` with Notepad and add
`--game_data_root="C:\your\folder"` at the end of its last line.

Still stuck? [Open an issue](https://github.com/rxmii6z/RenewedEngine-LARecomp/issues) with that file and your version of LARecomp.

### Update, or uninstall

- **A new version of the mod**: extract the new zip over the old files. It replaces `RenewedEngine.ini`: keep yours if you changed it.
- **LARecomp was updated**: if the original sound is back, extract the zip again.
- **Uninstall**: delete `Play with RenewedEngine.bat`, `MFReadWrite.dll`, `RenewedEngine.asi`, `RenewedEngine.ini`, `RenewedEngine.log` and the `RenewedEngine` folder from the
  `game` folder. Do not touch the `MFReadWrite.dll` of Windows itself.

## Settings

In `RenewedEngine.ini`, which explains each setting and lists every car by its real name. You can change the quality, the pops, the leveler, the two volumes and the reverb while you play: save the file, and you hear it within a second. The rest is read
when the game starts.

| Setting | Default | What it does |
|---|---|---|
| `Pack` | `Realistic` | the folder of `RenewedEngine` the engines come from |
| `Volume` | `0.45` | engine volume, from 0 to 2: your car's, the other racers' and the police's. The game's own volume sliders apply too |
| `Quality` | `4` | how finely the engines are worked out, 1 (light) to 5 (heavy). Go down if the sound crackles. 5 hardly changes more |
| `Pops` | `1` | pops and bangs in the exhaust, `0` = none. They need the ECU of the garage: at its highest level to hear them well, the first one only gives a few small ones |
| `Leveler` | `1` | brings quiet and loud sounds closer, for loudspeakers. `0` = as far apart as in reality: very quiet idles, very loud race cars |
| `MuteGameEngine` | `1` | mutes the game's engine sound, only for the cars that have a new one |
| `Reverb` | `1` | the game's reverb on the new engines: `0` = none, up to `3` |
| `Debug` | `0` | `1` = writes what the game reports to `RenewedEngine.log`, once a second |
| `[Opponents] Enabled`, `Cars`, `Volume` | `1`, `4`, `1` | the other racers and the police: on or off, how many near you (4 more further away), how loud, from 0 to 2. The traffic always keeps the game's sound |
| `[Vehicles]` | | another engine for a car (`vp_nsn_240sx_98=real-v12-6.2`, a name of the pack's `engines.json`), or `off` for the game's sound. The garage's parts do not change an engine chosen here |

## Good to know

- **Tested with** LARecomp 1.0.9 on Windows 11. Later versions may need an update of the mod.
- **Performance**: at the default `Quality`, your car takes 13 to 22 % of one core of a Ryzen 7 5800X, the V12s the most, and each opponent 5 to 13 %. At quality 5, your car takes 20 to 37 %.
  The mod stays under half of one core: when it gets too heavy, it uses a lighter version for more of the opponents, then plays fewer.
- **What was checked**: every vehicle and its parts were tested outside the game, for levels and errors. In the game, only a few cars
  were driven, mostly the 240SX.
- **Cars added by other mods** keep the sound they come with. You can [give them an engine](docs/ADD_A_CAR.md).
- **Some engines are a guess**, when the game does not say which one a car has: they are listed in [the vehicles](docs/VEHICLES.md).
- **The sizes of the parts are estimates.** The game gives a power figure for each part, not a description of it. They are easy to
  change in `RenewedEngine\Realistic\parts.json`.

## What is MFReadWrite.dll?

**What it does.** It starts the mod. LARecomp has no plugin folder, so something has to load `RenewedEngine.asi` into the game: that is
all this small file is for. Without it, the mod does nothing.

**Where it comes from.** It was written for this mod. It has the name of a Windows file, but it is not a copy of it, and it was not
downloaded from anywhere. Its whole source is [one short file](loader/mfreadwrite.cpp), which you can read and [build yourself](#build-it).

**How it works.** Windows has a file of that name in `System32`, which programs use to read and write audio and video. LARecomp asks for it when
it starts, for custom music. Windows looks in the game's folder first, so it finds the mod's file, which then does two things:

1. it loads `RenewedEngine.asi`;
2. it passes everything the game asks for on to the real file in `System32`, so custom music works as before.

The Windows file is never changed or replaced, and other programs keep using it: only the game sees the one in its folder.

<a id="why-not-from-the-launcher"></a>
**Why not from the launcher?** LARecomp's launcher (seen with version 1.360.1066) runs with a Windows protection that looks for DLLs in
`System32` before the program's own folder, and the game it starts inherits it. The game then gets the real file of Windows, and the mod is
never loaded. `Play with RenewedEngine.bat` starts `larecomp.exe` directly, as a double-click on it does. It changes no setting.

**Why this one?** A file can play this part only if the game already asks Windows for it. `larecomp.exe` asks for several, and this one is the
best fit:

- it is tiny: 7 functions to pass on, and the game uses only one of them;
- other tools rarely need it. The better known choices, such as `dxgi.dll` or `d3d12.dll`, are the ones graphics mods like ReShade use, and
  two mods cannot share one name;
- nothing in LARecomp has to be modified: no file of the game is touched, and deleting this one is enough to turn the mod off.

**Good to know.** An antivirus may be wary of it, because malware sometimes uses the same method. If yours is, check that your zip comes from
[the releases of this page](https://github.com/rxmii6z/RenewedEngine-LARecomp/releases), or build the mod yourself. If another mod already
has a `MFReadWrite.dll` in the `game` folder, do not overwrite it: the two cannot be installed together.

## Build it

You need LARecomp installed: the scripts use its compiler, CMake and headers.

```powershell
git clone --recurse-submodules https://github.com/rxmii6z/RenewedEngine-LARecomp
cd RenewedEngine-LARecomp
powershell -ExecutionPolicy Bypass -File tools\build.ps1
powershell -ExecutionPolicy Bypass -File tools\install.ps1
```

LARecomp is looked for in `C:\LARecomp`: add `-LARecomp <folder>` to both scripts if yours is elsewhere.
`tools\install.ps1 -Remove` uninstalls, and `tools\package.ps1` makes the zip of a release.

RenewedEngine itself is a submodule: its code is not copied here. Once a day a
[workflow](.github/workflows/sync-renewedengine.yml) looks for a new version of it, builds the mod with it, tests every vehicle, and takes it if
all is well. To get it on your side, then build again:

```powershell
git pull --recurse-submodules
```

More about this in [How it works](docs/HOW_IT_WORKS.md#taking-a-new-version-of-renewedengine).

## Credits and licence

- [RenewedEngine](https://github.com/rxmii6z/RenewedEngine), by rxmii6z: what this mod is built on, its simulation for the far opponents and the bus, and the engines the others are derived from.
- [LARecomp](https://github.com/mzzvxm/LARecomp), by its authors: the game on PC.
- Licence: [AGPL-3.0](LICENSE), like RenewedEngine. The other code the release contains is listed in
  [licenses](licenses/README.md).

*Midnight Club: Los Angeles* belongs to Rockstar Games and Take-Two. The car names belong to their makers. This is a fan project,
with no link to them.
