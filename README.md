<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: light)" srcset="docs/readme/hero-paper.png">
    <img src="docs/readme/hero-dark.png" alt="FlatCheck. Hear your mix, not your headphones.">
  </picture>
</h1>

<p align="center">
  A little plugin that evens out your headphones while you mix.<br>
  <b><a href="https://github.com/IcingVR/FlatCheck/releases">Download for Windows</a></b>
  &nbsp;·&nbsp; <a href="#whats-inside">What's inside</a>
  &nbsp;·&nbsp; <a href="#install">Install</a>
  &nbsp;·&nbsp; <a href="#thank-you">Thank you</a>
</p>

Every pair of headphones colors the sound a bit. FlatCheck goes last on your main track and
nudges yours closer to neutral, so you can judge the song and not the headphones.

<picture>
  <source media="(prefers-color-scheme: light)" srcset="docs/readme/steps-paper.png">
  <img src="docs/readme/steps-dark.png" alt="1. Pick: find your headphones in the list. 2. Mix: make decisions on a more neutral sound. 3. Export: it steps out of the way, so your file stays clean.">
</picture>

> [!NOTE]
> **FlatCheck is brand new, so these are test versions.** Before you trust it with a real song, export
> a short clip with it on and one with it removed, and check that they match. If your DAW exports in
> real time, hit Bypass by hand first, because plugins can't detect that.

<img src="docs/readme/strips.png" alt="">

## What's inside

- **8,850 headphone profiles.** They're built in and work offline. Save your favorites and flip between them.
- **Bring your own EQ.** Paste, drop or open AutoEq and Equalizer APO text.
- **One big Amount knob.** Use all of the correction, or just some of it.
- **Mix.** An optional take with less bass hype and gentler treble fixes. It's off until you want it.
- **Rough previews.** A quick idea of a phone, car, laptop or earbuds.
- **A graph you can read.** Red means turned up, blue means turned down, and more strips mean a bigger change.
- **Fair comparisons.** Bypass matches the loudness, so louder doesn't trick you.
- **Dark and paper.** Two looks, all drawn with wobbly ink lines.

<details>
<summary><b>The nerdy details</b></summary>
<br>

- **Aim for** changes the target, using only the difference from the one the profile was made for.
- **Mix** uses half the target's bass boost and fades to half the correction above 6 kHz.
- **Imports** can have any number of PK, LS, LSC, HS and HSC filters.
- **Preamp** is automatic. There's no limiter: the output meter turns red instead.
- **Bypass** turns the untouched sound down to match, never up.
- **Turn off for exports** passes offline renders through untouched.
- **Phase:** Low delay adds none. Linear adds about 170 ms, which the plugin reports to the DAW.

</details>

<img src="docs/readme/strips.png" alt="">

## Install

1. Grab the newest `Windows-Setup.exe` from [Releases](https://github.com/IcingVR/FlatCheck/releases). It's for 64-bit Windows 10 or 11.
2. Close your DAW and run it. It isn't signed, so if Windows warns you, choose "More info", then "Run anyway".
3. Rescan plugins, put FlatCheck last on your main track, and pick your headphones.

There's no Mac version to download yet. The code for one (VST3 and AU) is here, but it hasn't been tested.

<details>
<summary><b>Install by hand, or remove it</b></summary>
<br>

Copy `FlatCheck.vst3` to `C:\Program Files\Common Files\VST3`. To remove a version you installed
with the setup file, use Windows' installed apps list. The installer scripts are in [installer](installer/).

</details>

<details>
<summary><b>Build it yourself</b></summary>
<br>

Needs CMake 3.22 or newer and a C++20 compiler (Visual Studio 2022 or Xcode).

    git clone --recurse-submodules <this repository>
    cmake -S . -B build
    cmake --build build --config Release --target FlatCheck_VST3 FlatCheckTests

If Windows complains about long paths, keep JUCE somewhere short and add
`-DFLATCHECK_JUCE_DIR=C:/JUCE`. `FlatCheckTests` runs everything, or name groups:
`data parser sound mix window speed`.

To rebuild the headphone file from an AutoEq checkout (needs Python with numpy and Pillow):

    python plugins/FlatCheck/tools/pack_headphones.py path/to/AutoEq plugins/FlatCheck/Resources/headphones.bin

</details>

<details>
<summary><b>Where things are in the code</b></summary>
<br>

| File in `plugins/FlatCheck/Source` | Job |
|---|---|
| `EqMath.h`, `SoundCurve.h` | Settings in, one EQ curve out. Sound and graph both use it. |
| `Filters.*` | Turns the curve into a filter and runs it. |
| `PluginProcessor.*` | Audio, bypass, export protection, saving. A new stage such as crossfeed or a reference track would go in `processBlock`. |
| `HeadphoneData.*`, `EqImport.*` | Built-in profiles and search, pasted text. |
| `GraphView.*`, `Widgets.*`, `Panels.*`, `PluginEditor.*`, `Look.*` | The window. |

</details>

<img src="docs/readme/strips.png" alt="">

## Thank you

- [Earware](https://github.com/AilaScott/Earware) by **Aila Scott**, the plugin FlatCheck is a fork of. Its [readme](docs/EARWARE_README.md) and code are still in here.
- [AutoEq](https://github.com/jaakkopasanen/AutoEq) by **Jaakko Pasanen**, and everyone who measured all those headphones.
- [Zen Maru Gothic](https://fonts.google.com/specimen/Zen+Maru+Gothic), the round, friendly font, and [JUCE](https://juce.com), which it's built with.

FlatCheck is free software under the [GPL 3.0](LICENSE). The full list of other people's work is in
[THIRD_PARTY.md](THIRD_PARTY.md).
