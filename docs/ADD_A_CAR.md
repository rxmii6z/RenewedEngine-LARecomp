# Change a car, or add one

All the vehicles of the game have an engine ([list](VEHICLES.md)). This is how to give one another engine, or to add a car that
a mod brings.

Everything is in JSON: no code to write. The format is RenewedEngine's, described in its
[DATA_FORMAT.md](https://github.com/rxmii6z/RenewedEngine/blob/main/docs/DATA_FORMAT.md).

To try things quickly, edit the installed files in `game\RenewedEngine\Realistic`, then restart the game. For good, edit
`data/Realistic` in this repository and build again: `install.ps1` overwrites the installed ones.

## 1. Find the car's name

Drive it, then look in `RenewedEngine.log`:

    car 'vp_vw_golf_83': real-i4-1.8-gti

A car without an engine says `no engine in the pack, the game's sound stays`.

## 2. Give it an engine

In `vehicles.json`, under `vehicles`:

```json
"vp_vw_golf_83": {"engine": "real-i4-2.4-twin-cam-coupe"}
```

The engine is a name of `engines.json`: any of RenewedEngine's, or your own added to `data/Realistic/engines.json`. Take one
with the right number of cylinders and close to the car's rev limit: if the two are too far apart, the revs are stretched.

This is enough to hear the car. A car whose name ends in `_dub` uses the engine of the same name without it.

## 3. Its parts

In `parts.json`, under `cars`, give the car a family, and all the parts of the garage work:

```json
"vp_vw_golf_83": "i4"
```

The families: `i4`, `i6`, `v6`, `v8`, `v8-high` (high-revving, already sharp from the factory), `v8-carb`, `v10`, `v12`, the same
with `-turbo` (`i4`, `i6`, `v6`, `v8`, `v12`), `supercharged`, `supercharged-i4`, `rotary`, `rotary-turbo`, `bike`, `diesel`. If the
engine is not in front, add the car to a list of `places` too.

The next step is only for a car that should not sound like its family.

## 4. Its own parts (optional)

In `parts.json`, under the car's name: `exhaust`, `headers`, `intake`, `engine`, `chip` and `turbo`, each with level 1 then level 2,
and `tail` with the five tailpipes. This list replaces the family's. With `"base": "<family>"`, what it does not say comes from that family.

```json
"vp_vw_golf_83": {
  "intake": [
    {"set": {"acoustics": {"intake": {"filter": "cone"}}}},
    {"set": {"acoustics": {"intake": {"filter": "cone"}}}, "scale": {"acoustics": {"intake": {"tb": 1.12}}}}
  ]
}
```

- `scale` multiplies the numbers of the engine's sheet, `set` replaces them, `add` adds to them. They apply in that order.
- `line` changes the exhaust:
  - `drop`: what a pipe replaces, among `cat`, `res` and `premuffler` (the silencers before the last one);
  - `pipeScale` and `tipScale` multiply the diameters of the pipes and of the tips, and `tips` `{"n": 2}` asks for at least two tips;
  - `catScale`, `resScale` and `mufflerScale` `[length, diameter]` multiply the sizes of the catalytic converters, the resonators and the silencers;
  - `mufflerType`: `chambered`, `turbo` or `straight`, from the most closed to the freest. A silencer that is freer already stays as it is;
  - `wool`: the packing of the `straight` silencers, on a rotary only. It takes the high notes around 2.5 kHz first: on a race exhaust, it soon sounds muffled.
- Two parts that change the same size do not add up. The one that goes further from stock counts, as one part takes the place of the other on the car.
- `headers`, in a level of `turbo`: the changes made on top of it with the stock headers, then with level 1. Needed when the turbo
  sets a manifold of its own, or the headers are not heard with it.
- A part that is not there changes nothing.
- Change the sizes that the real part changes: a filter, a throttle, a pipe. On a rotary, `acoustics` also has `ports`, `spark` and `intake.pedal`
  ([data format](https://github.com/rxmii6z/RenewedEngine/blob/main/docs/DATA_FORMAT.md)). No tone curve ([why](FIX_A_SOUND.md)).

Give the headers slightly different lengths (`primaryLens`), as real ones have. All equal, every cylinder sounds the same, and a
four-cylinder is heard as a single one turning twice as fast: a moped.

The 240SX is the example to copy.

## 5. Its exhaust and its small settings (optional)

How a petrol car sounds beyond its sizes is one line of `tuning.json`: [tune a car](TUNING.md). A car without a line there plays with its sizes alone.

A car's entry can also change its engine's sheet, as the 280Z's does:

```json
"vp_dsn_280z_75": {
  "engine": "real-i6-2.8-sport-coupe",
  "exhaust": "s30-coupe-stock",
  "set": {"voice": {"level": 0.4, "idleLevel": 6.7}, "detail": {"steep": 0.3}}
}
```

(`voice` and `detail` only count on RenewedEngine's own synth: the far opponents, the bus, the engines chosen in the ini.)

- `voice.level` and `voice.idleLevel` (dB) bring the car, and its idle, to the loudness of the others. Compare the `pull` and `idle` that `PartsTest` prints
  with those of a similar car.
- `exhaust`: a line of `exhausts.json`, RenewedEngine's or your own. Give yours a name that RenewedEngine does not use:

  ```json
  "s30-coupe-stock": {
    "name": "Stock line of a short coupe: one pipe, a resonator under the floor, a silencer at the very back, one tip",
    "line": [{"k": "pipe", "len": 1.0, "d": 55}, {"k": "res", "len": 0.35, "d": 95}, {"k": "pipe", "len": 0.8, "d": 55},
             {"k": "muffler", "len": 0.45, "d": 160, "type": "turbo"}, {"k": "pipe", "len": 0.15, "d": 55}],
    "tips": {"n": 1, "len": 0.1, "d": 55}
  }
  ```

- `detail`: leave it out at first, the usual values suit most cars. `plenum` (0.4), `exhaust` (2), `jet` (0.24) and `steep` (1) are explained in
  [How it works](HOW_IT_WORKS.md#the-engines). Lower `steep` when a line cracks at high revs and its sizes are right.
- A rotary has none of those four. Its level is `detail.out` (dB), the same for all its exhausts.

**When it does not sound right, correct a size, never the tone.** No filter and no tone curve (`voice.full`, `voice.idle`): they hide the defect, and it stays.
[When a car sounds wrong](FIX_A_SOUND.md) lists the usual causes.

Listen at part throttle too, and with the exhausts of the garage: a race exhaust must be rawer than the stock one, and still sound like the same car.

## 6. Check it

`PartsTest.exe dist\RenewedEngine <car>`, from the `build` folder, checks one car with its parts. In the game, `RenewedEngine.log`
shows the engine chosen and the levels it read.
