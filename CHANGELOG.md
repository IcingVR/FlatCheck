# Changelog

## 0.2.0 (not released yet)

**Levels**
- Two meters, Mix in and Monitor out, on one scale up to +6 dBFS: left and right apart, a maximum and an "over" mark that stay until you clear them.
- "why?" splits the gain into its parts and names the frequency it makes room for.

**Bypass and exports**
- New Unity bypass: the exact input samples, only later by the reported delay. Your DAW's plugin bypass control now asks for this one.
- The old Bypass is now called Compare dry, because that's what it always did: the untouched mix at an estimated matched level. Its automation still works.
- 0.1 told you to use Bypass before a real-time export. That was wrong: it printed your mix quieter. Use Unity bypass.
- Protected exports are exact from the first sample, also when they start in the middle of a fade.

**Headroom**
- The automatic gain now comes from the finished filter's real loudest point. 0.1 looked at 701 points and could miss very narrow bands: a 12 dB band at 18 kHz with Q 50 came out 9.7 dB too loud.
- Boosts below 10 Hz stop at the loudest point above it, so inaudible rumble doesn't cost level. In a check of 164 built-in profiles the gain moved by less than 0.02 dB.

**Mix**
- Mix is now a preset you can see and change: Less bass and 50% correction above 8 kHz. Off brings back what you had.
- New control for how much correction is left above 8 kHz, and an AutoEq button that goes straight back to the original.
- Guessing the bass target of an unknown EQ is off until you turn it on.

**Everything else**
- Mono button. Hold a preview button to hear it only while you press.
- Exact Hz and dB under the mouse, a scale with signs, arrows where the line leaves the graph, and a choice to include the gain.
- Unavailable targets say why. Imports show what happened to the file's preamp and to filters that were off.
- Phase changes wait until playback stops. Switches that need no new filter no longer build one.
- Projects from 0.1 keep their sound until you update them. See [docs/MIGRATION.md](docs/MIGRATION.md).

**Left for later:** two A/B monitoring setups, favorites tied to one exact measurement, loudness that learns from your song, true peak and LUFS meters, reference playback, mastering tools.

## 0.1.1
Back and next for saved headphones only, a bigger Mix button, the measurement source on the main page, a question before resetting. No change in sound.

## 0.1.0
First release.
