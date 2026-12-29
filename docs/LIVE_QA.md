# Checking FlatCheck in Ableton Live

Nothing on this page has been run yet. Write down the numbers and "pass", "fail" or "pending" for each one.

FlatCheck version: ____  Live version: ____  Sample rate: ____  Buffer: ____

## Set up

- A new Live set. One audio file on one track, warping **off**, same sample rate as the set.
- All faders at 0 dB. No other effects, no groups, no limiter. FlatCheck alone on the Main track.
- A Utility device (0 dB, nothing changed) in front of FlatCheck, so there's a meter before it.
- Click every peak reading to reset it before each run, and always play the same bars from the start.

## 1. Do the meters agree?

Widen the Main track in Session view until its meter shows numbers.

1. Play the bars. Compare the peak before FlatCheck with **Mix in**. They should match within 0.1 dB.   ____ / ____
2. Compare Live's Main meter with **Monitor out**. Same limit.   ____ / ____
3. Mix in and Monitor out **may** differ from each other. "why?" should explain the gain.   ____

## 2. The switches

1. Turn on **Unity bypass** while playing. No click. When it stops saying "Switching", Monitor out equals Mix in.   ____
2. Stop, turn it off and on, press play. It's untouched from the very first beat.   ____
3. Turn on **Compare dry**. The line on the right says how far it's turned down, and the peak agrees.   ____
4. Turn off the device with Live's own switch. Write down what happens and whether the timing stays right.   ____
5. If Live lists "Unity bypass" and "Compare dry (was Bypass)" as separate things to automate, automate each one.   ____
6. Open a project from 0.1 with Bypass automation. It should sound the way it did in 0.1.   ____
7. Change Phase while playing. The window says it waits. Stop: it changes, and Live stays in time.   ____

## 3. Exports

Export settings for every file: same start and length, WAV, 32-bit float, same sample rate, **no** dither, **no** normalize.

- A: FlatCheck removed from the set.
- B: FlatCheck on, "Turn off for exports" yes, a preview and Mix on, normal (offline) export.
- C: the same as B with Phase on Linear.
- D: Unity bypass on for a second or more first, then recorded in real time onto a new track (resampling).
- E: "Turn off for exports" no. This one should be **different**, to prove the test can tell.

Put A and another file on two tracks with warping off, line up the starts, and flip the phase of one with Utility
(both Phz buttons). Look at the Main meter with no FlatCheck on it.

What's left over, in dB. Silence is a pass:

- A against B: ____   first beat: ____   last second, with any reverb tail: ____
- A against C: ____   first beat: ____   last second: ____
- A against D: ____   (line it up by hand first, real-time recordings can start a few samples off)
- A against E: ____   (should NOT be silent)

If A against a second export of A isn't silent either, something in the song is random (a synth or a chorus).
Freeze and flatten it, then start over.

## 4. The window

- Close and reopen it while playing: the bars don't jump, the maximum is still there.   ____
- Hold Phone, let go: it goes back. Hold it and switch to another program: it goes back.   ____
- 75%, 100%, 125% and 150% window size, dark and paper: everything is readable.   ____
- Tab through every control and use the arrow keys on the dials.   ____
