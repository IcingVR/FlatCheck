FlatCheck now shows you what goes in, what you hear, and why the two are different.

## What's new

- **Mix in and Monitor out.** Your mix's real peak, next to what comes out after the EQ. If your DAW's meter dropped when you added FlatCheck, this explains it. "why?" shows where each dB went.
- **Unity bypass.** Your mix, sample for sample, at 0 dB.
- **Compare dry.** This is the old Bypass with a clearer name: your untouched mix, turned down to about the same loudness.
- **Mix you can change.** It's now a starting point with controls you can see, and Off brings back what you had.
- **Better headroom.** Very narrow EQ bands can't sneak past the automatic gain any more.
- **Mono, and previews you can hold.** Hold Phone or Car to hear it only while you press.
- **A clearer graph** with exact numbers under the mouse.

## If you export in real time

0.1 told you to use Bypass before a real-time export. That printed your mix **quieter** than it should be. Use **Unity bypass** instead. Normal offline exports with "Turn off for exports" on weren't affected.

## Your old projects

They sound the same as before. The window offers to update them and shows what would change first. [The details](https://github.com/IcingVR/FlatCheck/blob/main/docs/MIGRATION.md).

## Get it

1. Download the `Windows-Setup.exe` file below. It's for 64-bit Windows 10 or 11.
2. Close your DAW and run it. If you have an older FlatCheck, it updates it.
3. Open your DAW and rescan plugins if FlatCheck doesn't show up.

The installer isn't signed, so Windows will probably warn you about an unknown developer. Choose "More info", then "Run anyway".

## Good to know

- **This is still a pre-release.** It passes its automatic checks on Windows, but it hasn't been confirmed by hand in a DAW yet.
- **Before you rely on "Turn off for exports"**, export a short clip with FlatCheck on and one with it removed, and check that they match. There's a [checklist for Ableton Live](https://github.com/IcingVR/FlatCheck/blob/main/docs/LIVE_QA.md).
- There's no Mac version yet.

FlatCheck is a fork of [Earware](https://github.com/AilaScott/Earware) by Aila Scott and uses headphone data from [AutoEq](https://github.com/jaakkopasanen/AutoEq) by Jaakko Pasanen. It's free software under the GPL 3.0.
