# When a car sounds wrong

## The rule

**A sound problem is solved in the simulation, never with a filter.**

A filter is a bandage. It takes some notes away where you heard the defect, and the same notes everywhere else. The cause is still there: it comes back at
another load, with another exhaust, or on the next car, and it is harder to find under the bandage.

If the maths are right, the sound is right. When a car sounds wrong, either a size on its sheet is wrong, or the simulation lacks something that the real engine has.

| Not a fix | A fix |
|---|---|
| a low-pass, a high-pass, a notch, an equaliser | the real size of the pipe, the silencer, the airbox or the manifold |
| a tone curve (`voice.full`, `voice.idle`) | the missing physics, added to `engine/` for every car |
| a loss made up to remove the high notes | a loss that comes from the gas: rubbing, a jet, fibres |
| a curve copied from a recording | nothing: no recording is used |
| a change of `engine/` for one car | its size, or its line in `tuning.json` ([how](TUNING.md)) |

The level is not a filter: `detail.out`, `voice.level` and `voice.idleLevel` change every note by the same amount. Use them for a car that is too loud or too
quiet, not to hide a defect.

## How to solve it

1. **Describe it.** The car, its parts, the revs, how far the throttle is open, the camera. A defect at full throttle may be gone at half, or the other way round.
2. **Hear it outside the game**: `PartsTest ... wav` writes a pull, a lift and an idle with the parts you ask for
   ([the command](HOW_IT_WORKS.md#tests)). Keep that file: it is what the next ones are compared with.
3. **Check the sizes** of that part against the real car: lengths, diameters, volumes. Most defects were there.
   Then hold the revs, and tell the notes from the noise: what comes back the same at each engine cycle is the engine, the rest is breath.
   Two sounds with the same treble can be a howl and a hiss.
4. **If the sizes are right, look for what is missing.** What does the gas do there in a real engine? Simulate that in the core, for every car, not for this one.
5. **Check the rest**: full and part throttle, foot off, idle, the garage's exhausts, and a few other cars.
6. **Listen, or ask someone to.** Measures find defects. They never prove that a car sounds good.
7. **Stay close to what already sounds good.** 0.2.0 first gave every car a wholly new model, whose measures were better. It sounded muffled, and it was
   dropped: each step is compared by ear with the last version that people liked.

## What it was, so far

On the petrol engines of `engine/`:

| What you hear | The cause | What to change |
|---|---|---|
| An idle like a tube, or a hum | the stock silencer lets the waves of its pipes through | its shut valve and its two chambers: `idle` in `tuning.json` |
| An idle too even, like a machine | every firing is the same | `idle.variation` |
| A V8 like a V10 | the two banks are joined, and their uneven puffs even out | `"crossover": false`, if the real car has two separate lines |
| Compressed | the leveler brings quiet and loud too close | `squeeze` in `leveler.json`, lower |
| Rasps at high revs | the waves turn into shocks too soon, or a pipe is too thin | the width of the pipe, then `steepness` |
| A slam when you lift | too little air is left to the engine | `overrunAir` |

On RenewedEngine's own synth:

| What you hear | The cause | What to change |
|---|---|---|
| A plain note, without detail | all the cylinders draw their air at the same point and the same moment | the place of each runner along the plenum (`detail.plenum`) |
| Muffled: the intake covers the engine | the exhaust is too quiet against the rest | `detail.exhaust` |
| A white hiss when you accelerate | the jets of gas are too loud against the notes | `detail.jet` |
| Crackles, or saturates, with a race exhaust | something bends the loudest peaks | nothing in the chain may bend them. Leave room (`kQuiet` and `kUp` in `src/output.h`), and let `src/limiter.h` turn the whole sound down |
| Shrill at high revs (280Z above 4000 rpm) | the line does not fit the car, and its waves turn into shocks | a line of the right size in `exhausts.json`, then `detail.steep` |
| A rotary hums, or sounds like a robot | its faces are not simulated one by one | `rotary.cpp`: six faces, each with its own gas |
| A rotary sounds muffled with a race exhaust | the packing of its silencer takes the high notes | a looser packing (`wool`), or a smaller silencer |
| As over a telephone, or in a box | the same few notes stand out at every engine speed: a tone correction, or a box cut into equal pieces | take the correction out. Average the spectrum of a whole pull: what stays in place is not the engine |
| A part of the garage changes nothing | its sheet does not say what the real part changes | the size it has on a real car: a shorter catalytic converter, a freer silencer, a wider pipe |
| An American V8 like a tuner car: one even note at low revs, shrill at high revs | long headers of nearly one length, those of a race car. The two banks no longer sound uneven | the short cast-iron manifolds of the real car, each runner of its own length (`primaryLens`), then `detail.exhaust` |
| A four-cylinder like a moped | the headers all have the same length | slightly different lengths (`primaryLens`) |

## What still breaks the rule

- **The city bus**: the exhausts of the garage still have two levels set by hand on it.

The parts of the garage and the engines of the 350Z and the 2007 Golf had tone curves until 0.2.0. They are gone: each part now changes a size or a setting of the
engine ([the list](HOW_IT_WORKS.md#the-parts)). Nothing may be added in their place.

Between the engine and you, the bonnet, the walls of the cabin and the ear are simple filters too. They stand for something real that is not the engine, and are the
same for every car. Do not adjust them to hide the defect of one.

`engine/leveler.h` turns the volume for loudspeakers, without picking notes. `src/speaker.h` leaves out what is under 30 Hz, which no loudspeaker plays. It is the same for every car. It once added body, bite and overtones to the whole
engine: that is the band of a telephone, and it sounded like one.
