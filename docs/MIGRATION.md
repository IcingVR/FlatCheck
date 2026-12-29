# From 0.1 to 0.2

## Old projects

They open sounding the way they did, and saving them keeps it that way. The top right of the window says
"from 0.1, sounds like 0.1". Click it to see what updating that project would change, with the gain before and
after. Nothing is updated unless you say so.

An old project keeps:

- 0.1's gain calculation, even where it left too little room for a very narrow band. The window tells you if that's the case.
- 0.1's Mix, which ignores Amount and Aim for. (Those two could still change its level a little. That's kept too.)
- Bypass automation, which means the untouched mix at a matched level. It now shows up as "Compare dry (was Bypass)".

It also gets the new meters, Mono and Unity bypass. Those are separate settings and start switched off.

Two things are different on purpose, in old projects too:

- **Phase** changes wait until playback stops. In 0.1, automating Phase during playback mixed two different delays together for a moment.
- **An EQ with numbers that can't be played** is refused, and the one before it stays on.

## Updating a project

- With Mix off, the curve stays the same. Only the gain is worked out again.
- With Mix on, it becomes Less bass, 50% above 8 kHz and Amount 100%. That's close to the old Mix, not identical. Mix off then brings back your old Amount and Aim for.
- To undo it, reopen the project without saving.

After updating and saving, don't open that project in 0.1. It wouldn't know the new settings.

## Your DAW's bypass

Plugins can tell the DAW which of their settings is "the bypass". In 0.1 that was the matched one. In 0.2 it's
Unity bypass.

Automation finds a setting by its ID, and the old ID hasn't moved, so old automation still does what it did.
The one thing to know: if an old project was saved with Bypass on, it opens with **Compare dry** on, while your
DAW's own bypass button may show "not bypassed". Both are right, they are two different settings now.

Many DAWs, Ableton Live included, have an on/off switch on the device itself. What that does is up to the DAW.

## New copies

A new copy can start from your last setup. If 0.1 saved that setup, it's updated first, because a new copy is a
new session. It never starts with a preview, Mono, Compare dry or Unity bypass on.
