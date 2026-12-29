First test version of FlatCheck, a headphone correction plugin for mixing.

**This is a pre-release.** It passes its automatic checks on Windows and macOS, but it hasn't been tried by hand in a DAW on either one yet. Before you rely on "Turn off for exports", export a short clip with FlatCheck on and one with it removed, and check that they match.

**Download**
- **Windows 10 or 11 (64-bit):** the `Windows-Setup.exe` file. Installs the VST3.
- **macOS 10.15 or newer (Apple silicon and Intel):** the `macOS.pkg` file. Installs the VST3 and the AU.

Close your DAW first, and rescan plugins afterwards.

**The installers aren't signed**, so your computer will warn you about an unknown developer. On Windows, choose "More info", then "Run anyway". On a Mac, try to open it once, then allow it in System Settings under Privacy & Security.

FlatCheck is a fork of [Earware](https://github.com/AilaScott/Earware) by Aila Scott and uses headphone data from [AutoEq](https://github.com/jaakkopasanen/AutoEq) by Jaakko Pasanen. It's free software under the GPL 3.0.
