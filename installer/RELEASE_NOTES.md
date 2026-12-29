![FlatCheck 0.1.1: five fixes, same sound](https://raw.githubusercontent.com/IcingVR/FlatCheck/flatcheck-v0.1.1/docs/0.1.1/banner.png)

A small update that makes FlatCheck clearer to use and harder to mess up by accident. The sound hasn't changed, so your old projects will sound the same.

## What's new

### See if Mix is on
The Mix button is bigger and always says which it is: an outline when it's off, filled in when it's on.

![The Mix button, off and on](https://raw.githubusercontent.com/IcingVR/FlatCheck/flatcheck-v0.1.1/docs/0.1.1/mix.png)

### See whose measurement you're using
The source is now under the headphone's name, and the list marks the version that's on.

![The measurement source, and the version marked in the list](https://raw.githubusercontent.com/IcingVR/FlatCheck/flatcheck-v0.1.1/docs/0.1.1/source.png)

### Back and next stick to your saved headphones
Hit "save" next to the headphones you use, then flip between them. The buttons are grayed out when there's nowhere to go.

If you replace an EQ you imported, the import page now has a button to bring it back. It remembers the last one, even after you reopen the project.

### No surprises in a new copy
"Open with my last setup" no longer brings back a preview or Bypass. Saved projects still open with both exactly as you left them.

### Reset asks first
"Reset everything" now checks with you before it clears anything. Your saved headphones stay either way.

![The question before a reset](https://raw.githubusercontent.com/IcingVR/FlatCheck/flatcheck-v0.1.1/docs/0.1.1/reset.png)

## Get it

1. Download the `Windows-Setup.exe` file below. It's for 64-bit Windows 10 or 11.
2. Close your DAW and run it. If you have 0.1.0, it updates it.
3. Open your DAW and rescan plugins if FlatCheck doesn't show up.

The installer isn't signed, so Windows will probably warn you about an unknown developer. Choose "More info", then "Run anyway".

## Good to know

- **This is still a pre-release.** It passes its automatic checks on Windows, but we haven't confirmed it by hand in a DAW yet.
- **Before you rely on "Turn off for exports"**, export a short clip with FlatCheck on and one with it removed, and check that they match.
- There's no Mac version yet.

FlatCheck is a fork of [Earware](https://github.com/AilaScott/Earware) by Aila Scott and uses headphone data from [AutoEq](https://github.com/jaakkopasanen/AutoEq) by Jaakko Pasanen. It's free software under the GPL 3.0.
