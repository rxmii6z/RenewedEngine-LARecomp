# Changelog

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
