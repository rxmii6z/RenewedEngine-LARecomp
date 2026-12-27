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

The next two steps are only for a car that should not sound like its family.

## 4. Its own exhausts (optional)

`<car>+l<level>_t<tailpipe>` is the same car with an exhaust of the garage: performance level 0 to 2, tailpipe model 0 to 5.

```json
"vp_vw_golf_83+l2_t0": {
  "engine": "real-i4-2.4-twin-cam-coupe",
  "line": {"pipeScale": 1.1, "tipScale": 1.3},
  "set": {"voice": {"level": -1}}
}
```

`line` changes the exhaust's pipes and mufflers, `set` replaces values of the engine's sheet. A tailpipe that is not there sounds
like the stock one at the same level. A level that is not there sounds like the stock car.

## 5. Its own parts (optional)

In `parts.json`, under the car's name: `exhaust`, `headers`, `intake`, `engine`, `chip` and `turbo`, each with level 1 then level 2,
and `tail` with the five tailpipes. This list replaces the family's.

```json
"vp_vw_golf_83": {
  "many": {"from": 2, "level": -0.45, "idleLevel": -0.8},
  "intake": [
    {"add": {"detail": {"intake": 1.7}}},
    {"add": {"detail": {"intake": 2.6}}, "scale": {"acoustics": {"intake": {"tb": 1.12}}}}
  ]
}
```

- `scale` multiplies the numbers of the engine's sheet, `set` replaces them, `add` adds to them. They apply in that order.
- `line` frees the exhaust: the fields of a change of the stock line (`pipeScale`, `drop`, `mufflerType`...).
- `many`: how many decibels to add for each level fitted (the exhaust does not count) past the first `from`.
- `headers`, in a level of `turbo`: the changes made on top of it with the stock headers, then with level 1. Needed when the turbo
  sets a manifold of its own, or the headers are not heard with it.
- A part that is not there changes nothing.

Give the headers slightly different lengths (`primaryLens`), as real ones have. All equal, every cylinder sounds the same, and a
four-cylinder is heard as a single one turning twice as fast: a moped.

The 240SX is the example to copy.

## 6. Check it

`PartsTest.exe dist\RenewedEngine <car>`, from the `build` folder, checks one car with its parts. In the game, `RenewedEngine.log`
shows the engine chosen and the levels it read.
