; Windows installer for FlatCheck, made with Inno Setup 6.
; Build the plugin first, then:  ISCC.exe /DBundle=<full path to FlatCheck.vst3> installer\windows.iss

#ifndef Bundle
  #define Bundle AddBackslash(SourcePath) + "..\build\plugins\FlatCheck\FlatCheck_artefacts\Release\VST3\FlatCheck.vst3"
#endif
#define Version GetStringFileInfo(Bundle + "\Contents\x86_64-win\FlatCheck.vst3", "ProductVersion")

[Setup]
; Never change AppId: it's how an update finds the version it replaces.
AppId={{7C0E3B52-5D0B-4F0B-9C55-2F1C6A7D94E1}
AppName=FlatCheck
AppVersion={#Version}
AppVerName=FlatCheck {#Version}
AppPublisher=FlatCheck
AppPublisherURL=https://github.com/IcingVR/FlatCheck
; Only the license and the uninstaller go here. The plugin goes in the shared VST3 folder.
DefaultDirName={commonpf64}\FlatCheck
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Never offer to close the DAW: there could be unsaved work in it.
CloseApplications=no
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
OutputDir=..\dist
OutputBaseFilename=FlatCheck-{#Version}-Windows-Setup
UninstallDisplayName=FlatCheck

[Messages]
WelcomeLabel2=This installs the FlatCheck VST3 plugin.%n%nClose Ableton Live, or any other DAW, before you continue.
FinishedLabelNoIcons=FlatCheck is installed. Open your DAW and rescan plugins to find it.
FinishedLabel=FlatCheck is installed. Open your DAW and rescan plugins to find it.

[Files]
Source: "{#Bundle}\*"; DestDir: "{commoncf64}\VST3\FlatCheck.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\THIRD_PARTY.md"; DestDir: "{app}"; DestName: "THIRD_PARTY.txt"; Flags: ignoreversion
Source: "..\plugins\FlatCheck\Resources\AutoEq-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\plugins\FlatCheck\Resources\fonts\OFL.txt"; DestDir: "{app}"; Flags: ignoreversion
