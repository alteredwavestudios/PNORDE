# From PNORDE to your synth

PNORDE makes **notes and controller movements** (MIDI). Your synth makes the sound. This page shows how to connect the two in
different DAWs, and how to let the MACRO lanes turn the knobs of your synth.

- [The idea](#the-idea)
- [Which version of PNORDE?](#which-version-of-pnorde)
- [1. Notes: your DAW, step by step](#1-notes-your-daw-step-by-step)
- [2. Knobs: MACRO lanes](#2-knobs-macro-lanes)
- [3. The bridge: a virtual MIDI cable](#3-the-bridge-a-virtual-midi-cable)
- [4. The PNORDE app (no DAW)](#4-the-pnorde-app-no-daw)
- [It is silent, or the wrong thing moves](#it-is-silent-or-the-wrong-thing-moves)

> **What was tried?** PNORDE is made and tested with **Ableton Live 12 on Windows**, and its VST3 plays in Live on a Mac, too. The steps for the other DAWs come from their
> manuals and from guides for plug-ins that work the same way (links at the end). Did something look different on your computer?
> Please open an issue, so we can fix this page.

## The idea

```text
 Track 1: PNORDE  ---- notes, bends, CC 102, CC 103 ... ---->  Track 2: [CC mapper] -> your synth -> sound
```

Two tracks. The second one **listens** to the first, and its **monitoring is on**. That is nearly all there is to it.

Does your DAW not let a plug-in play another one? Two ways always work:
- **Drag**: pull the orange DRAG button in PNORDE onto the track of your synth. You get a MIDI clip.
- **A bridge**: a virtual MIDI cable that carries the notes and the knobs, see [part 3](#3-the-bridge-a-virtual-midi-cable).

## Which version of PNORDE?

**Take the VST3 if your DAW can use it.** Everything on this page works with it, without any extra program.

| Version | Can it play your synth inside the DAW, and turn its knobs? |
|---|---|
| **VST3** | **Yes.** Ableton Live, FL Studio, REAPER, Bitwig, Cubase, Studio One |
| LV2 | Yes, where you connect plug-ins yourself: Ardour, Carla, Qtractor |
| AU (only on a Mac) | In Logic Pro 11 or newer. **Not in Ableton Live**, which takes no MIDI from an AU: use the VST3 there, or a [bridge](#3-the-bridge-a-virtual-midi-cable) |
| The PNORDE app | No, it runs beside your DAW. It needs a [bridge](#3-the-bridge-a-virtual-midi-cable) |

## 1. Notes: your DAW, step by step

### Ableton Live
1. PNORDE on a MIDI track, your synth on a second MIDI track.
2. On the track of the synth: **MIDI From** = the track with PNORDE. In the box below it, choose **PNORDE**.
3. **Monitor** = **In**. Press play.

Good to know: Live joins all MIDI channels into one on this way.

### FL Studio
1. Add PNORDE and your synth as two channels.
2. In the window of PNORDE, click the cog (top left), then the tab with the wrapper settings. Under MIDI, set **Output port** to a
   free number, for example 1.
3. In the window of your synth, do the same, but set **Input port** to the same number.

The other way is **Patcher**: put both in it, right-click PNORDE → *Outputs* → *Events*, and pull a cable from its green dot to
the synth.

### REAPER
1. PNORDE on track 1, your synth on track 2.
2. Pull a cable from the **Route** button of track 1 to track 2. In the window that opens, set **Audio** to *None* and leave **MIDI** on *All*.

Or put PNORDE on the synth's own track, *in front of* the synth. Then no send is needed.

### Bitwig Studio
1. PNORDE on an instrument track, your synth on a second one.
2. On the track of the synth, choose the PNORDE track as the note input and switch monitoring on.
   Or put a **Note Receiver** in front of the synth and choose the PNORDE track in it.

### Cubase / Nuendo
1. PNORDE on an instrument track, your synth on a second one.
2. In the Inspector of the synth's track, open **Routing** and choose PNORDE as the MIDI input. Switch **Monitor** on.

### Studio One
1. PNORDE on an instrument track, your synth on a second one.
2. Open the header of the synth's track, choose PNORDE as its input, and switch **Monitor** on.

### Pro Tools
PNORDE is not made for Pro Tools (it needs plug-ins in the AAX format). Use the PNORDE app with a [bridge](#3-the-bridge-a-virtual-midi-cable).

### Ardour, Carla, Qtractor (LV2)
Use the LV2 version. Connect the MIDI output of PNORDE with the MIDI input of the synth in the connection window.

### Logic Pro
The Mac version is new, and nobody has tried these steps with PNORDE yet. They need Logic Pro 11 or newer.
1. PNORDE on a software instrument track (the AU version), your synth on a second one.
2. Click the synth's track and open the **Track Inspector**. At **Internal MIDI In**, choose *Instrument Output* and then the track with PNORDE.
3. Switch **Input Monitoring** on (the **I** in the header of the synth's track), and press play.

In an older Logic Pro, use a [bridge](#3-the-bridge-a-virtual-midi-cable).

### Ableton Live on a Mac
The same as on Windows, but use the **VST3**. With an AU, the second box under **MIDI From** is missing: Live takes no MIDI from it. If it has to be the AU,
use a [bridge](#3-the-bridge-a-virtual-midi-cable).

## 2. Knobs: MACRO lanes

Every **MACRO** lane sends one controller number (CC). A new PNORDE uses:

| MACRO | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| CC | 102 | 103 | 104 | 105 | 106 | 107 | 108 | 109 |

You can choose another number in the header of the lane. MOD WHEEL (CC 1), EXPRESSION (CC 11), PAN (CC 10) and SUSTAIN (CC 64) have
lanes of their own, and most synths understand them without any setup.

The knobs of a synth don't know what CC 102 means until you tell them. There are three ways.

### PNORDE MIDI CABLE: any knob of your DAW

PNORDE has a MIDI cable of its own. With it a MACRO lane moves a knob through the MIDI mapping of your DAW. You need no other program.

It is off at first. Click the cog, then **PNORDE MIDI CABLE...**, and switch it on. That counts for this computer and for every song.

1. In the header of the MACRO lane click **TO: SYNTH** and choose **PNORDE MIDI CABLE**. Now this lane goes to the DAW, and no longer to the synth.
2. Only once: let the cable in. In Ableton Live: *Settings → Link, Tempo & MIDI*, switch on **Remote** for the input PNORDE MIDI CABLE.
3. Stop the song. In Live: **Ctrl + M**, then click the knob.
4. Click **LEARN** in the lane of PNORDE. This MACRO wiggles once, and the knob has it. If not, click LEARN again. Then **Ctrl + M** in Live.

**Why stop the song?** While Live is mapping, a knob takes the newest controller it hears. In a song that plays, that can be another MACRO.

**Live does not show the input PNORDE MIDI CABLE?** The port is there as soon as the cable is switched on and a window of PNORDE was open. Wait five
seconds, then close the Settings window of Live (not Live itself) and open it again. Still not there? Unplug a USB device for MIDI or sound and plug
it in again: then Live looks for its ports once more.

- A knob inside a plug-in: open the little triangle on its title bar in Live, click **Configure**, touch the knob, and map the slider that appears.
- **Several PNORDEs** share the cable. Each has a MIDI channel of its own, so two of them can use the same CC number. PNORDE takes the next free
  channel, and it is saved with your song. You can choose another one with the button **CH**, right beside **MIDI OUT**.
- **Your own defaults:** cog → *Preferences*. There you choose where every new PNORDE plays (MIDI OUT), which channel it takes on the cable, and
  whether a new MACRO lane goes to the synth or to the cable. Songs keep what they have.
- **Before you export:** record the knob as automation first. An export does not listen to MIDI ports.
- **Which computers?** Windows 11, version 25H2 or newer, and Linux (new, please tell us if it works for you; REAPER and Bitwig need
  [one step more](LINUX.md#reaper-and-bitwig-the-go-between) there). Nobody has tried it on a Mac yet. On an older
  Windows start a [bridge](#3-the-bridge-a-virtual-midi-cable) such as loopMIDI, and choose it under *Port* in the same menu.
- **Good to know:** on Windows the cable uses Microsoft's new MIDI, which is still a preview. The file for it comes along with PNORDE. Once Windows has
  its own, PNORDE takes that one, and the next installer removes ours.

### PNORDE MIDI CABLE: notes and everything else

The cable can carry the music, too. Cog → **PNORDE MIDI CABLE...**, and tick what goes through it: MACRO lanes, notes, pitch bend, aftertouch,
controllers, or EVERYTHING. What is ticked goes **only** through the cable, the rest goes to the DAW as always. So nothing is played twice.
*MIDI OUT → PNORDE MIDI CABLE* is the same as EVERYTHING. PNORDE still follows your DAW: its tempo, PLAY, STOP and loops.

1. In Live: *Settings → Link, Tempo & MIDI*, switch on **Track** for the input PNORDE MIDI CABLE.
2. On the track of your synth: **MIDI From** = PNORDE MIDI CABLE, and below it the channel of this PNORDE. **Monitor** = In.
3. On the track of PNORDE itself, **MIDI From** must not be *All Ins*. Else PNORDE hears itself.

- **Several synths from one PNORDE:** add a MIDI CHANNEL lane. A step with a number goes to exactly that channel, **D** to the channel of this
  PNORDE. Make a track for each synth, all with MIDI From = PNORDE MIDI CABLE, each with its own channel. The CHANNEL of the bass and of the
  chords works the same way. A MACRO lane on the cable always stays on the channel of this PNORDE, so the knob you mapped keeps moving.
- With **OUT: MPE** every note has a channel of its own. Choose *All Channels* then. A MIDI CHANNEL lane does nothing here.
- **An export** does not listen to MIDI ports. Record the notes into a clip first, or drag them out of PNORDE.
- In most songs you don't need this: Live can take the notes straight from the track of PNORDE ([part 1](#ableton-live)).

### The best way: a CC mapper

A CC mapper is a small helper **between PNORDE and your synth**. You tell it "CC 102 turns *this* knob". It works with every synth,
you can set how far the knob turns, and it is saved with your song. We recommend it.

```text
 [ PNORDE ]  -->  [ CC mapper:  102 -> Cutoff,  103 -> Reverb ]  -->  [ synth ]
```

| Your DAW | What to use |
|---|---|
| **Ableton Live** (Suite, or Standard with Max for Live) | A free Max for Live CC mapper, see below. |
| **REAPER** | Built in. Touch the knob → **Param** (top of the plug-in window) → **Parameter modulation/MIDI link** → **Link from MIDI or FX parameter** → MIDI → CC 102. |
| **Bitwig Studio** | Built in. Add the modulator **MIDI** to the synth, set it to CC 102, then pull its output onto the knob. |
| **FL Studio** | Built in. Right-click the knob → **Link to controller** (for a plug-in: move the knob, then *Tools → Last tweaked → Link to controller*). Click LEARN in the lane of PNORDE, or type the number under **Ctrl**. FL listens to its controller ports here, so this needs a [bridge](#3-the-bridge-a-virtual-midi-cable). |
| **Cubase, Studio One, others** | The *MIDI learn* of the synth, see below. |

**Ableton Live, step by step**
1. Get a CC mapper from [maxforlive.com](https://maxforlive.com): search there for "CC Mapper". There are small ones and ones with many
   knobs, for example [this one](https://maxforlive.com/library/device.php?id=7106). Look at what other people wrote about it before you download.
2. Put it on the track of your synth, **in front of** the synth.
3. Type **102** as the number of the first slot (103 for the second, and so on).
4. Click **Map** in that slot, then click the knob of your synth. For a plug-in, first open its little triangle, click **Configure** and
   touch the knob, so Live knows it.
5. Press play and draw in the lane MACRO 1. The knob moves.

> **Careful in Live:** use *either* the mapper *or* the MIDI learn of the synth for a knob, never both. And stay with **102 to 119**. Some
> synths have links of their own for CC 20 to 31, and we saw Live 12.4 crash while opening a song whose clips moved knobs through them.

### The quick way: MIDI learn of the synth

Many synths have it: right-click a knob → *MIDI learn*.
1. Do that in your synth.
2. Click **LEARN** in the header of the MACRO lane. This one number wiggles once, up and down. Everything else is silent for that moment.
3. The synth has the knob? Good. If not, click LEARN again.

It works best while the song is stopped: a synth that goes on listening could take another number from the music.

## 3. The bridge: a virtual MIDI cable

A virtual cable connects two music programs in the same computer. You need it for the PNORDE app, for an AU in Ableton Live, and for
every DAW that takes no MIDI from a plug-in. With the VST3 in the DAWs above you don't need it.

| | The cable | |
|---|---|---|
| Windows | **loopMIDI** (free, by Tobias Erichsen) | Start it, click **+**, and let it run. Microsoft is making one of its own for Windows 11: [MIDI Loopback](https://microsoft.github.io/MIDI/tools/midiloopbacksetup/) (still a preview) |
| Mac | **IAC Driver** | It is already there. Open *Audio MIDI Setup* → *Window → Show MIDI Studio*, double-click *IAC Driver* and tick *Device is online* |
| Linux | **Midi Through**, or JACK | It is already there. The plug-in and the app also have a cable of their own: [PNORDE MIDI CABLE](#pnorde-midi-cable-any-knob-of-your-daw). REAPER and Bitwig need [one step more](LINUX.md#reaper-and-bitwig-the-go-between) |

1. In PNORDE: **MIDI OUT** (bottom left) = that cable. This works in the app and in the plug-in. The notes then go into the cable, and no longer
   to the DAW directly.
2. In your DAW: switch the cable on as a MIDI **input** (in Ableton Live: *Settings → Link, Tempo & MIDI*, **Track** for notes and
   **Remote** if knobs should follow a CC). Choose it as the input of the track with your synth, and switch monitoring on.
3. The plug-in keeps the time of your DAW by itself. The app has its own: set the same tempo in both.

Now the MIDI mapping of the DAW works, too: start it, click a knob, click **LEARN** in the MACRO lane, and stop the mapping. Do it while the song is stopped.

> Don't tick the cable under *Active MIDI inputs* in SETUP of the app. The notes would come straight back into PNORDE.

## 4. The PNORDE app (no DAW)

**PNORDE - Dream Sequencer** is the same PNORDE as a program of its own.

- **MIDI OUT** (bottom left): where the notes go. *Microsoft GS Wavetable Synth* is a simple synth that comes with Windows,
  so you hear something at once. A real synth on a MIDI or USB cable is in the list, too.
- **BPM** (top right): the tempo.
- **SETUP**: your sound card and your MIDI keyboard.
- Your work is saved by itself, and comes back when you open the program again. SAVE makes a preset, which the plug-in can open, too.
- DRAG works as well: pull a clip from the app into your DAW.
- To play a synth in your DAW, it needs [the bridge](#3-the-bridge-a-virtual-midi-cable).

## It is silent, or the wrong thing moves

| What you see | Try this |
|---|---|
| Your DAW does not offer PNORDE as a MIDI input | Is it the VST3? An AU in Ableton Live and the PNORDE app need [the bridge](#3-the-bridge-a-virtual-midi-cable). |
| Nothing at all | Is **MIDI OUT** in PNORDE set to HOST / DAW (or to your cable)? Is the DAW playing? Is monitoring on at the track of the synth? Does the synth sound when you play your keyboard? |
| PNORDE says STOPPED | Press play in the DAW. Or switch **WITH DAW** off and use the play button in PNORDE. In the app: SETUP → is a sound card chosen? It keeps the time. |
| Notes, but no knob moves | Same CC number in the lane and in the mapper? Is the mapper **in front of** the synth? Is the M (mute) of the lane off? |
| Several knobs move at once | The synth has an old MIDI learn for that number. Delete it, or choose another number in the lane. |
| A lane says CABLE OFF | The song uses the PNORDE MIDI CABLE, but it is switched off on this computer. The MACRO is silent until you click the button and switch it on, or choose SYNTH. |
| A lane says NO PORT | Rest the mouse on the button: it says why. Most often another program has the port (the PNORDE app beside your DAW), or Windows is too old. |
| A lane on the cable moves nothing | In Live: is **Remote** on for the input PNORDE MIDI CABLE? Is the lane muted? |
| Every knob gets linked to the wrong lane | Stop the song, then use the **LEARN** button: only this one controller wiggles. Switch the learning off before you press play. |
| Slides sound out of tune | The bend range of the synth must be the same as **BEND RANGE** in PNORDE. |

## Where this comes from

[Ableton: the MIDI output of a plug-in](https://help.ableton.com/hc/en-us/articles/209070189-Accessing-the-MIDI-output-of-a-VST-plug-in) ·
[Ableton: MIDI CC in Live](https://help.ableton.com/hc/en-us/articles/360010389480) ·
[FL Studio: plug-in wrapper](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/wrapper.htm) ·
[FL Studio: Patcher](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Patcher.htm) ·
[FL Studio: linking](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/automation_linking.htm) ·
[Bitwig: routing](https://www.bitwig.com/userguide/latest/routing) ·
[Bitwig: modulators](https://www.bitwig.com/userguide/latest/modulator) ·
[Scaler: routing guide for many DAWs](https://scalermusic.com/wp-content/uploads/2025/06/Scaler-3-MIDI-Output-DAW-Routing-Guide.pdf)
