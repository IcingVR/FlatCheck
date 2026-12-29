# FlatCheck

Headphone correction for mixing. Put it last on your main track, pick your
headphones, and monitor closer to neutral without the correction ending up in
your exports. VST3 for Windows. The code also has a VST3 and AU for macOS, not tested yet.

![FlatCheck](docs/flatcheck-dark.png)

FlatCheck is a fork of [Earware](https://github.com/AilaScott/Earware) by Aila Scott.

## What it does

- **8,850 headphone profiles** from [AutoEq](https://github.com/jaakkopasanen/AutoEq), built in and offline. The recommended one comes first, "versions" shows the others.
- **Import** AutoEq or Equalizer APO text: PK, LS, LSC, HS and HSC filters, any number of them.
- **Amount** scales the correction. **Aim for** changes the target, using only the difference from the one the profile was made for.
- **Mix** (off by default) is a second version of the correction for mixing: half the target's bass boost and gentler treble fixes above 6 kHz.
- **Previews** roughly imitate a phone, car, laptop and earbuds. They are approximations.
- **Preamp** is automatic. There is no limiter: the output meter turns red instead.
- **Bypass** matches the loudness by turning the untouched sound down, never up.
- **Turn off for exports** passes offline renders through untouched. Hosts don't announce real-time exports, so hit Bypass by hand for those.
- **Phase:** Low delay adds none. Linear adds about 170 ms, which the plugin reports to the host.

## Install

**Windows:** close your DAW and run `FlatCheck-<version>-Windows-Setup.exe`. It puts the
plugin in `C:\Program Files\Common Files\VST3`. Remove it from Windows' installed apps list.

**macOS (not released or tested yet):** close your DAW and open `FlatCheck-<version>-macOS.pkg`. It installs the VST3 and
the AU for every user.

The installers aren't signed, so Windows SmartScreen and macOS will warn about an unknown
developer. Then rescan plugins in your DAW.

To install by hand instead, copy `FlatCheck.vst3` to `C:\Program Files\Common Files\VST3`
or `/Library/Audio/Plug-Ins/VST3`. The AU goes in `/Library/Audio/Plug-Ins/Components`.

The installer scripts are in [installer](installer/).
## Build

Needs CMake 3.22 or newer and a C++20 compiler (Visual Studio 2022 or Xcode).

    git clone --recurse-submodules <this repository>
    cmake -S . -B build
    cmake --build build --config Release --target FlatCheck_VST3 FlatCheckTests

If Windows complains about long paths, keep JUCE somewhere short and add
`-DFLATCHECK_JUCE_DIR=C:/JUCE`. `FlatCheckTests` runs everything, or name groups:
`data parser sound mix window speed`.

To rebuild the headphone file from an AutoEq checkout (needs Python with numpy and Pillow):

    python plugins/FlatCheck/tools/pack_headphones.py path/to/AutoEq plugins/FlatCheck/Resources/headphones.bin

## Where things are

| File in `plugins/FlatCheck/Source` | Job |
|---|---|
| `EqMath.h`, `SoundCurve.h` | Settings in, one EQ curve out. Sound and graph both use it. |
| `Filters.*` | Turns the curve into a filter and runs it. |
| `PluginProcessor.*` | Audio, bypass, export protection, saving. A new stage such as crossfeed or a reference track would go in `processBlock`. |
| `HeadphoneData.*`, `EqImport.*` | Built-in profiles and search, pasted text. |
| `GraphView.*`, `Widgets.*`, `Panels.*`, `PluginEditor.*`, `Look.*` | The window. |

## License and credits

GPL 3.0, see [LICENSE](LICENSE). Other people's work in here is listed in
[THIRD_PARTY.md](THIRD_PARTY.md). The original plugin and its
[readme](docs/EARWARE_README.md) are still in this repository.