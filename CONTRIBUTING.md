# Helping with PNORDE

Thank you! Ideas, bug reports and code are all welcome.

## Found a bug?

Open an issue and tell: what you did, what happened, what you expected, your PNORDE version (click the logo), your DAW and
your system. If a song makes it happen, save it as a preset (SAVE) and add that file. Never add things with private data.

## Changing the code

1. Start with [docs/SOURCE_GUIDE.md](docs/SOURCE_GUIDE.md): what is where, and recipes for common changes.
2. For anything bigger, open an issue first, so nobody works for nothing.
3. Build and run **all** tests: `scripts\Build-And-Test.ps1` ([how](docs/BUILDING.md)), on a Mac `bash scripts/build-mac.sh`, on Linux `bash scripts/build-linux.sh`. They must all pass.
4. One pull request = one topic. Say what changes for the person who makes music.

### The rules that keep PNORDE easy to look after

**Songs come first**
- A song that opened yesterday opens tomorrow and sounds the same. Lists and host parameters only grow at the end; numbers that
  are saved never get another meaning. All of it: [Rules that keep old songs working](docs/SOURCE_GUIDE.md#rules-that-keep-old-songs-working).
- Nothing a person made is ever thrown away without asking. What cannot be read is kept.

**The audio thread never waits**
- In `processBlock()` and everything it calls: no files, no locks, no new memory, no text.

**Code that explains itself**
- One file, one job. New sums and rules go into a small `Pnorde*.h` that a test can check without a window.
- Every file starts with the same block. Copy it from any file:
  `WHAT IT DOES` / `WHO USES IT` / `HOW IT WORKS` / `HOW TO CHANGE IT` / `BE CAREFUL`.
- Every function longer than a few lines has a comment in plain English that says **what it is for**.
  In long functions, a short heading (`// ---- the bass ----`) before each part.
- Comments say **why**, and what would break. They don't repeat the code. When you change the code, change its comment.
- Numbers get names, with their unit: `constexpr double seconds = 0.9;`, not `0.9` in the middle of a sum.
- No code that is switched off "just in case". Git remembers it.
- `python tools/check_comments.py` tells you which file or longer function has no explanation. It has to say 0.

**Words people read**
- Short, plain English, for somebody who has never seen a sequencer. Buttons in CAPITALS. Every control has a tooltip.
- It has to work with the mouse alone, in every theme, and with CALM switched on (then nothing moves).

**Every fix gets a test**
- First a test that fails, then the fix. Tests never touch the settings, songs or files of the person who runs them.

**Windows, Mac and Linux**
- Both use the same code. What only one of them has goes between `#if JUCE_WINDOWS` or `#if JUCE_MAC`, with something sensible for the other.
- A header includes what it uses itself. Visual Studio forgives a missing `#include <algorithm>`, the others do not.

**No internet, no surprises**
- PNORDE never goes online. No new library without talking about it first, and only with a licence that fits the AGPL.

## The licence of what you give

PNORDE is under the [GNU AGPL, version 3](LICENSE), with the credit rules in [NOTICE.md](NOTICE.md). By sending a change you say
that it is your own work, or that you may share it, and that it can be used under these terms. You keep your copyright, and you
are welcome to add yourself to [CONTRIBUTORS.md](CONTRIBUTORS.md).
