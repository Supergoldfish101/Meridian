# Changelog

Firmware versions for the garage controller, newest first. The optional translator has its own version number, currently 1.2.0.

## 1.6.5 — 2026-12-31

- New controllers start with a blank callsign. Existing controllers keep theirs.
- Corrected the advice for other rotators. The Hy-Gain Ham-IV and T2X are now marked as not supported, because their position sensor shares a wire with the AC motor return.
- Setup instructions check the motor's direction before calibration, not after.
- Added warnings about running without a PIN and about passwords in backup files.
- Swapped the arrow icons on the CW and CCW buttons, which were the wrong way round.
- Redrew the wiring diagrams.

## 1.6.4 — 2026-12-05

- A move to a heading, or to park, continues when the dashboard is hidden or minimized. Only a held jog stops.

## 1.6.3 — 2026-10-11

- The antenna selection survives a restart. Accessories still start off.
- Saving settings no longer changes the antenna or accessory outputs. Changing the output profile still turns them all off.
- Invalid antenna commands are ignored.
- Diagnostics shows uptime and the reason for the last restart.

## 1.6.2

- Steadier heading while the rotator is idle, with the same fast response while it moves.
- The dashboard plays a short chime when a move finishes on target.
- Signal bars show the measured strength in dBm, including in setup mode.

## 1.6.0

- Added the A/B antenna profile: CH3 selects one of two antennas, and CH4 to CH6 become accessories.

## 1.5.0 — 2026-09-11

- Added the 2-port antenna profile with two accessories on CH5 and CH6.

## 1.4.2

- Fixed moves that timed out as soon as they started.
- A move to a heading the antenna is already on now cancels any earlier move.

## 1.4.1

- Fixed firmware uploads that failed straight away with "Aborted". A controller that still has this problem needs one update over USB.

## 1.4.0 — 2026-09-10

- First version that uses CH1 and CH2 as an H-bridge.
- **Don't connect the motor to a controller running anything older.** Earlier test versions used CH2 as a power switch and can leave the motor running with this wiring.
