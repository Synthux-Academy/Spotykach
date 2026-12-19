# Drift grain direction

Each deck starts with all grains following its selected
direction. The setting survives mode changes and resets on power-up.

In Drift, hold the center **Spotykach** pad and turn that deck's **Pitch**.
A breathing red arc runs from the bright red knob position to the bright white
stored setting. Turn toward white to shrink the arc. When you come within 2%
of the setting or cross it, the red disappears and Pitch controls probability.
On first use turn fully clockwise to pick up the default.

| Pitch | Result |
| --- | --- |
| Fully counterclockwise | Every new grain opposes the selected direction |
| Noon (48–52%) | Equal odds |
| Fully clockwise | All grains follow the selected direction (stock) |

While held, purple shows the share following the selected direction and white
shows the opposing share. Release Spotykach and move Pitch back to its previous
value to pick up pitch control. Alt, FX, storage and calibration retain priority.

You can edit either deck during an internal or external overdub, including
when both decks resample each other. Release Spotykach to see the write head
again. While a deck is armed for its initial take, recording that take, loading
or saving, Spotykach + Pitch leaves both its probability and pitch unchanged.
The other deck remains independent.

Odds apply at grain start. Selecting the other direction mirrors running grains
and flips the odds for new grains. Each opposing grain retriggers a 64 ms white
pulse on the other pad. Dense clouds can make it appear steady. Arming,
recording and storage take priority over the pulses.

## Host tests

Run `sh tests/drift/run.sh` from the repository root with a native C++17
compiler and the address and undefined behavior sanitizers. The tests check
direction probabilities, independent decks, overlapping grains, transport
reversal, returning to linear playback, knob pickup, and control routing during
recording, overdubbing and storage operations.

## Hardware smoke test

1. Load a sample with a sharp attack and long decay on both decks. Use Drift
   with a small spread and long grains. Start both forward.
2. Start A's Pitch at noon. Hold Spotykach and turn it partway right. The
   red arc should shrink toward the white target at the clockwise end.
   Turn fully right until the arc disappears, then back to noon. Check for a split ring
   and irregular Reverse flashes. At full left listen for reversed attacks.
   B should still play forward and its pickup display should stay unchanged.
3. Release Spotykach. Check that pitch stays put until pickup. Tap Reverse
   on A and check for forward grains and white Play flashes. Return the
   probability to full right to restore stock behavior.
4. Try both decks at noon with short grains and effects. Listen for dropouts.
   Check that record indicators take priority and that Reel and Slice respond
   normally to the direction pads.
5. Arm A for an initial take, then record. Hold Spotykach and sweep both Pitch
   controls. A should retain its pitch, odds and recording display while B edits.
   Repeat while A loads or saves a slot.
6. Overdub both decks from each other. Check independent probability pickup,
   the red recording indicators and the return of both write heads on release.
   Repeat with external audio. Check that reversing during a white flash clears it.
