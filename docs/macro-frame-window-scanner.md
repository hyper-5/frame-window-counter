# Macro frame-window scanner: implementation notes

## Why the importer cannot calculate windows by itself

Replay formats imported by `FileIO::doImportFromFile` provide ordered input events (frame, player, press/release and, for some formats, replay FPS). They do not contain a measured Frame Window. The current importer intentionally initializes the window to a placeholder and sets `isWindowEmpty`.

A Frame Window is a gameplay result: for a particular input, it is the range of timing offsets that still lets the replay continue successfully. The statistical calculator in `Math/Calculator.cpp` consumes window values; it is not a gameplay simulator and cannot infer them from timestamps.

## Required scanner design

1. Preserve the imported replay as an immutable, ordered input sequence. Do not overwrite the user's original macro.
2. Run a controlled replay in the loaded level, issuing the macro's press/release events at the recorded frames.
3. For each event (or a configurable batch), test timing offsets on both sides of the recorded frame. A test is valid only when the replay reaches the same next checkpoint / progress boundary without dying or diverging.
4. Refine the earliest and latest successful offsets with a bounded search. Treat a failed run, level completion, pause, practice checkpoint restore, or manual input as an explicit stop/reset condition, not as a successful result.
5. Store the measured range in the matching `FrameAction`, keep unmeasured actions marked `isWindowEmpty`, and expose progress/cancel state in the UI.
6. Only after measurements are complete, call the existing recalculation path. Never substitute a guessed constant (including 1.0) for a missing measurement.

## Integration constraints

- The gameplay loop and input injection must run on the Geode main thread.
- File parsing can remain on the existing blocking worker; level simulation must not run on that worker.
- Scanner state must be invalidated when the level changes or the user cancels.
- The scanner must not start automatically on import. The user should explicitly launch it while the intended level is loaded.
- The first implementation should support one-player inputs; 2P and complex replay features need separate validation.

This document records the implementation contract. It is not a claim that the scanner is already implemented.
