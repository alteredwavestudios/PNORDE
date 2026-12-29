// ============================================================================
// PnordeTuningOutput.h - v0.9.4 OUTPUT modes + EXPRESS (one set of controls)
// ============================================================================
// WHAT IT DOES
// A MIDI note number can only name the 128 piano keys. To play the notes BETWEEN
// them (maqam, makam ...) or to give each note of a chord its own movement,
// PNORDE has to send the extra information in a way the synth understands.
// There are four common ways, and each synth supports some of them:
//
//   STANDARD  Plain MIDI on one channel. A pitch-bend wheel can only bend the
//             WHOLE channel, so only the single SEQ melody voice is tuned;
//             chords play 12-TET. Works with every synth.
//   POLY AT   Like STANDARD, plus Polyphonic Aftertouch: a separate pressure
//             value for every held key. Great for pads that react to pressure
//             per note (many hardware synths, Pigments, Phase Plant...).
//   MPE       MIDI Polyphonic Expression: every note gets its OWN channel, so
//             every note can have its own pitch bend (exact maqam / makam tuning +
//             detune), its own pressure and its own timbre (CC74).
//             Needs an MPE synth (Vital, Serum 2, Pigments, Surge XT, Equator,
//             Phase Plant, Ableton's own synths in MPE mode ...).
//   KEYMAP    The synth loads a tuning file (.scl + .kbm, written by PNORDE),
//             and each MIDI key plays one step of the scale's grid. Unlimited polyphony and
//             no pitch bend at all - the most robust way for big microtonal chords.
//             Needs a synth that reads Scala files (Surge XT, Vital, Serum 2,
//             Pigments, u-he synths, Kontakt scripts ...).
//
// EXPRESS is ONE set of musical controls - DEPTH, SPREAD, MOTION, RATE,
// DETUNE, TIMBRE - and this file translates it for the chosen OUTPUT:
//
//                pressure per note         detune per note   timbre per note
//   STANDARD     channel pressure (mean)   -                 -
//   POLY AT      poly aftertouch           -                 -
//   MPE          member channel pressure   member pitch bend member CC74
//   KEYMAP       poly aftertouch           -                 -
//
// SPREAD makes the voices of a chord DIFFERENT from each other: with spread
// 0 every note moves together; with spread 100 each voice has its own phase
// (BREATHE / SHIMMER / PULSE), its own random path (DRIFT), its own delay
// (SWELL) or its own level (STILL: higher voices brighter). That is what
// turns one chord into a moving, layered "poly AT" texture.
//
// v0.13.0
//   five more movements   FADE, RIPPLE, HEARTBEAT, STEPS, PUMP
//   RESTART               every chord begins the movement again (off = it runs through the song)
//   ALSO MOVES            the same movement as a normal controller (mod wheel, volume ...), because
//                         many sounds do not listen to aftertouch. See 'also' below.
//
// HOW TO CHANGE IT
//   A new movement: add it at the END of 'enum Motion' (songs store the number), give it a name in
//   motionName() and motionAbout(), and its curve in shape(): 0 = not pressed, 1 = pressed hard.
//   Then add a card for it in PnordeExpressPanel.inl.
//
// Real-time safety: fixed-size, allocation-free, lock-free. The router is
// used only on the audio thread.
//
// WHO USES IT
//   PluginProcessor.cpp sends every note through its Router. PnordeExpressPanel.inl shows the controls.
// BE CAREFUL
//   Songs save the numbers of OUTPUT modes and movements: new ones only at the end.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// Everything about how notes leave PNORDE and how they move while they sound.
namespace PnordeTuningOutput
{
// The four ways out. The numbers are saved in projects: never change their order.
enum Mode { standard = 0, polyAT, mpe, keymap, modeCount };
// The four ways out.
inline const char* modeName(int m) noexcept
{
    static const char* names[modeCount] { "STANDARD", "POLY AT", "MPE", "KEYMAP" };
    return names[std::clamp(m, 0, modeCount - 1)];
}
// One sentence about each way out (tooltips).
inline const char* modeAbout(int m) noexcept
{
    static const char* text[modeCount] {
        "Plain MIDI, one channel. The SEQ melody is tuned with pitch bend; chords play 12-TET. Works with every synth.",
        "Plain MIDI + Polyphonic Aftertouch: every held note gets its own pressure (EXPRESS). Chords play 12-TET.",
        "MPE: every note on its own channel (2-16) with its own pitch bend, pressure and timbre. Exact microtonal chords. Needs an MPE synth.",
        "Load PNORDE's .scl + .kbm in your synth: each MIDI key = one step of the scale's grid. Exact microtonal chords, no pitch bend, poly aftertouch." };
    return text[std::clamp(m, 0, modeCount - 1)];
}
// Can every note have its own pressure?
constexpr bool perNotePressure(int m) noexcept { return m == polyAT || m == mpe || m == keymap; }
// Can every note have its own bend?
constexpr bool perNotePitch(int m) noexcept { return m == mpe; }

// ---- EXPRESS ----------------------------------------------------------------
// The first six live in the host parameter "Express Motion". Its range must never grow (it would move
// recorded automation), so the later ones have a parameter of their own, "Express More Motions".
enum Motion { still = 0, swell, breathe, shimmer, drift, pulse, firstMotions,
              fade = firstMotions, ripple, heartbeat, steps, pump, motionCount };
// What a held chord does.
inline const char* motionName(int m) noexcept
{
    static const char* names[motionCount] { "STILL", "SWELL", "BREATHE", "SHIMMER", "DRIFT", "PULSE",
                                            "FADE", "RIPPLE", "HEARTBEAT", "STEPS", "PUMP" };
    return names[std::clamp(m, 0, motionCount - 1)];
}
// One sentence about each movement (EXPRESS window and tooltips).
inline const char* motionAbout(int m) noexcept
{
    static const char* text[motionCount] {
        "Nothing moves. With SPREAD the high notes are pressed harder than the low ones: a brighter top.",
        "Every note starts softly and grows, like a bow on a string. With SPREAD the high notes come in later.",
        "Slow waves, louder and softer. With SPREAD the notes take turns, so the chord breathes in layers.",
        "A light, fast trembling, like a tremolo. With SPREAD every note trembles for itself.",
        "Every note wanders slowly and never repeats, like an old analogue synth.",
        "The chord is chopped into short pieces in time with the song (a trance gate).",
        "Every note starts strong and dies away, like a plucked string. With SPREAD the high notes ring longer.",
        "One wave runs through the chord, from the lowest note up to the highest, again and again.",
        "Two soft bumps, then a rest: ba-dum ... ba-dum.",
        "Jumps to a new level in time with the song. With SPREAD every note gets levels of its own.",
        "The chord ducks at the start of every round and comes back, as if a bass drum pushed it away." };
    return text[std::clamp(m, 0, motionCount - 1)];
}
constexpr int rateCount = 7;
// How long one round of the movement lasts.
inline double rateBeats(int r) noexcept
{
    static constexpr double beats[rateCount] { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };
    return beats[std::clamp(r, 0, rateCount - 1)];
}
// The names of the speeds: "4 bars" ... "1/16".
inline const char* rateName(int r) noexcept
{
    static const char* names[rateCount] { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16" };
    return names[std::clamp(r, 0, rateCount - 1)];
}

// The settings of the EXPRESS window.
struct Express
{
    int depth = 0;      // 0..100  0 = the AFTERTOUCH lane only (old behaviour)
    int spread = 50;    // 0..100  how different the voices are
    int motion = still; // Motion
    int rate = 2;       // index into rateBeats
    int detune = 0;     // 0..50 cents (MPE)
    int timbre = 0;     // 0..100 CC74 spread (MPE)
    bool restart = false;   // v0.13.0: true = every chord begins the movement again
    int cc = 0;             // v0.13.0: also move this controller, 0 = none
    bool active() const noexcept { return depth > 0 || detune > 0 || timbre > 0; }
};

// Random numbers that are always the same for the same input, so a movement can be repeated exactly.
namespace detail
{
constexpr double twoPi = 6.283185307179586;
// Stirs a number until it looks random.
inline std::uint32_t hash(std::uint32_t x) noexcept
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
// The same as a value from 0 to 1.
inline double hashUnit(std::uint32_t x) noexcept { return static_cast<double>(hash(x) & 0xffffffu) / 16777215.0; }
// Smooth value noise in 0..1 (cosine-interpolated lattice), one stream per voice.
inline double smoothNoise(double t, std::uint32_t stream) noexcept
{
    const double f = std::floor(t);
    const auto i = static_cast<std::int64_t>(f);
    const double a = hashUnit(static_cast<std::uint32_t>(i) * 2654435761u ^ stream);
    const double b = hashUnit(static_cast<std::uint32_t>(i + 1) * 2654435761u ^ stream);
    const double u = (1.0 - std::cos((t - f) * 3.141592653589793)) * 0.5;
    return a + (b - a) * u;
}
}

// Where voice `rank` (0 = lowest) of `count` sits: 0..1 (a single note = 0.5).
inline double position(int rank, int count) noexcept
{
    return count <= 1 ? 0.5 : std::clamp(static_cast<double>(rank) / (count - 1), 0.0, 1.0);
}

// The motion shape 0..1 for one voice at `beat` (note started at `onBeat`).
inline double shape(const Express& e, int rank, int count, double beat, double onBeat, std::uint32_t seed) noexcept
{
    const double s = std::clamp(e.spread, 0, 100) / 100.0;
    const double pos = position(rank, count);
    const double period = rateBeats(e.rate);
    const double since = std::max(0.0, beat - onBeat);         // how long this note has been sounding
    if (e.restart) beat = since;                               // every chord makes its own beginning
    const std::uint32_t stream = seed * 7919u + static_cast<std::uint32_t>(rank) * 104729u + 17u;
    switch (e.motion)
    {
        case swell:
        {
            const double delay = s * pos * period * 0.5;
            const double x = (since - delay) / std::max(1.0e-6, period);
            return std::clamp(x, 0.0, 1.0);
        }
        case breathe:
        {
            const double phase = s * pos * 0.5 + s * 0.15 * detail::hashUnit(stream);
            return 0.5 - 0.5 * std::cos(detail::twoPi * (beat / period + phase));
        }
        case shimmer:
        {
            const double fast = period / 8.0;
            const double phase = s * pos + s * 0.3 * detail::hashUnit(stream);
            return 0.75 + 0.25 * std::sin(detail::twoPi * (beat / std::max(1.0e-6, fast) + phase));
        }
        case drift:
        {
            const double mixed = (1.0 - s) * detail::smoothNoise(beat / period, seed * 31u + 5u)
                               + s * detail::smoothNoise(beat / period, stream);
            return std::clamp(mixed, 0.0, 1.0);
        }
        case pulse:
        {
            const double phase = s * pos * 0.5;
            const double x = beat / period + phase;
            return (x - std::floor(x)) < 0.5 ? 1.0 : 0.0;
        }
        case fade:
        {
            const double x = std::clamp((since - s * pos * period * 0.5) / period, 0.0, 1.0);
            return (1.0 - x) * (1.0 - x);                      // quick at first, then slower: how a string dies away
        }
        case ripple:
        {   // one soft bump per round; the higher the note, the later its turn
            const double x = beat / period - s * pos * 0.6;
            const double turn = (x - std::floor(x)) / 0.4;
            return turn < 1.0 ? 0.5 - 0.5 * std::cos(detail::twoPi * turn) : 0.0;
        }
        case heartbeat:
        {
            const double x = beat / period - s * pos * 0.12;
            const double at = x - std::floor(x);
            const auto bump = [&](double from, double wide, double high)
            { const double t = (at - from) / wide; return t > 0.0 && t < 1.0 ? high * (0.5 - 0.5 * std::cos(detail::twoPi * t)) : 0.0; };
            return bump(0.0, 0.2, 1.0) + bump(0.2, 0.24, 0.65);
        }
        case steps:
        {
            const double x = beat / period, f = std::floor(x);
            const auto level = [&](double which)
            {
                const auto n = static_cast<std::uint32_t>(static_cast<std::int64_t>(which)) * 2654435761u;
                return (1.0 - s) * detail::hashUnit(n ^ (seed * 31u + 9u)) + s * detail::hashUnit(n ^ (stream + 3u));
            };
            const double glide = std::clamp((x - f) / 0.12, 0.0, 1.0);          // a short way over: no click
            return level(f - 1.0) + (level(f) - level(f - 1.0)) * glide * glide * (3.0 - 2.0 * glide);
        }
        case pump:
        {   // down at once, then back up; with SPREAD the high notes need longer
            const double x = beat / period, at = x - std::floor(x);
            const double back = std::clamp(at / (0.55 + 0.4 * s * (pos - 0.5)), 0.0, 1.0);
            return back * back * (3.0 - 2.0 * back);
        }
        case still:
        default:
            return std::clamp(0.5 + s * (pos - 0.5), 0.0, 1.0);
    }
}

// What one note gets: pressure, detune, timbre.
struct VoiceExpression { int pressure = 0; double detuneCents = 0.0; int timbre = 64; };

// The EXPRESS result for one voice. basePressure = the AFTERTOUCH lane
// (0..127); DEPTH 0 returns exactly the lane (old behaviour).
inline VoiceExpression evaluate(const Express& e, int rank, int count, double beat, double onBeat,
                                int basePressure, std::uint32_t seed) noexcept
{
    VoiceExpression v;
    const double depth = std::clamp(e.depth, 0, 100) / 100.0;
    const double sh = shape(e, rank, count, beat, onBeat, seed);
    const double moved = 127.0 * sh;
    v.pressure = std::clamp(static_cast<int>(std::lround(basePressure * (1.0 - depth) + moved * depth)), 0, 127);
    // DETUNE: voices fan out around the true pitch (+ for odd ranks, - for
    // even, larger towards the edges), like a chorus / unison spread. DRIFT
    // makes it wander slowly.
    if (e.detune > 0)
    {
        const double pos = position(rank, count) * 2.0 - 1.0;              // -1..1
        const double alternate = (rank % 2 == 0) ? -1.0 : 1.0;
        double cents = e.detune * (0.5 * pos + 0.5 * alternate * (0.4 + 0.6 * std::abs(pos)));
        if (e.motion == drift)
            cents += e.detune * 0.6 * (detail::smoothNoise(beat / rateBeats(e.rate), seed * 13u + static_cast<std::uint32_t>(rank) * 977u) - 0.5);
        v.detuneCents = std::clamp(cents, -50.0, 50.0);
    }
    if (e.timbre > 0)
    {
        const double pos = position(rank, count) - 0.5;                    // -0.5..0.5
        const double t = 64.0 + e.timbre * 1.27 * pos + e.timbre * 0.3 * (sh - 0.5);
        v.timbre = std::clamp(static_cast<int>(std::lround(t)), 0, 127);
    }
    return v;
}

// ---- ALSO MOVES (v0.13.0) -----------------------------------------------------
// Aftertouch is what EXPRESS is made for, but many sounds do not listen to it. So the same
// movement can also be sent as a normal controller that far more sounds know. A controller
// belongs to the whole channel, so it follows the mean of all notes of the chord.
struct Also { int cc; const char* name; const char* about; };
inline constexpr int alsoCount = 4;
// What EXPRESS can move besides pressure: mod wheel, volume, brightness, breath.
inline const Also& also(int i) noexcept
{
    static const Also list[alsoCount] {
        { 1,  "MOD WHEEL",  "CC 1. Most synth sounds do something with the mod wheel: vibrato, filter, movement." },
        { 11, "VOLUME",     "CC 11, called expression. Orchestra and piano libraries and many synths turn it into loudness." },
        { 74, "BRIGHTNESS", "CC 74, the filter in many synths. In MPE use TIMBRE instead: it does this for every note." },
        { 2,  "BREATH",     "CC 2, made for wind and brass sounds." } };
    return list[std::clamp(i, 0, alsoCount - 1)];
}
// Controllers with a job of their own (bank, data entry, sustain pedal, "all notes off" ...) are never moved.
constexpr bool usableController(int cc) noexcept
{ return cc > 0 && cc < 120 && cc != 6 && cc != 32 && cc != 38 && cc != 64 && !(cc >= 96 && cc <= 101); }
// Where a controller stands when nobody touches it. It goes back there when the music stops.
constexpr int restingValue(int cc) noexcept
{ return cc == 11 ? 127 : cc == 7 ? 100 : (cc == 74 || cc == 71 || cc == 10 || cc == 8) ? 64 : 0; }
// Its value for a movement that stands at `mean` (0..1).
inline int controllerValue(const Express& e, double mean) noexcept
{
    const double depth = std::clamp(e.depth, 0, 100) / 100.0;
    return std::clamp(static_cast<int>(std::lround(restingValue(e.cc) * (1.0 - depth) + 127.0 * mean * depth)), 0, 127);
}

// ---- KEYMAP -------------------------------------------------------------------
// Key 60 plays the KEY's tonic (in the octave of middle C), and each MIDI key
// up or down is one step of the scale's grid (24 per octave for maqamat, 53 for makamlar). `semis` is the exact pitch in 12-TET semitones
// (60.0 = middle C). Returns -1 outside the MIDI range.
inline int keymapNote(double semis, int keyPc, int divisions) noexcept
{
    if (divisions <= 0) divisions = 12;
    const double tonic = 60.0 + std::clamp(keyPc, 0, 11);
    const long steps = std::lround((semis - tonic) * divisions / 12.0);
    const long note = 60 + steps;
    return note >= 0 && note <= 127 ? static_cast<int>(note) : -1;
}
// The 12-TET pitch (semitones) the synth will play for keymap key `note`.
inline double keymapPitch(int note, int keyPc, int divisions) noexcept
{
    if (divisions <= 0) divisions = 12;
    return 60.0 + std::clamp(keyPc, 0, 11) + (note - 60) * 12.0 / divisions;
}
// Scala .scl text for the whole grid (the synth sees every step).
inline std::string sclText(int divisions)
{
    divisions = std::clamp(divisions, 1, 311);
    std::string s = "! PNORDE_" + std::to_string(divisions) + "STEP.scl\n!\n";
    s += std::to_string(divisions) + " even steps per octave (PNORDE)\n";
    s += " " + std::to_string(divisions) + "\n!\n";
    char line[48];
    for (int i = 1; i < divisions; ++i)
    {
        std::snprintf(line, sizeof line, " %.5f\n", 1200.0 * i / divisions);
        s += line;
    }
    s += " 2/1\n";
    return s;
}
// Scala .kbm: linear mapping, key 60 = the KEY's tonic near middle C.
inline std::string kbmText(int keyPc, int divisions)
{
    static const char* names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    keyPc = std::clamp(keyPc, 0, 11);
    const double hz = 440.0 * std::pow(2.0, (60.0 + keyPc - 69.0) / 12.0);
    char freq[32];
    std::snprintf(freq, sizeof freq, "%.6f", hz);
    std::string s = "! PNORDE keyboard mapping: key 60 = " + std::string(names[keyPc]) + "4, one key per step\n";
    s += "! Size of map (0 = linear: every key is the next scale step)\n0\n";
    s += "! First and last MIDI note to retune\n0\n127\n";
    s += "! Middle note (scale degree 0)\n60\n";
    s += "! Reference note and its frequency (Hz)\n60\n" + std::string(freq) + "\n";
    s += "! Scale degree of the formal octave\n" + std::to_string(std::clamp(divisions, 1, 311)) + "\n";
    return s;
}

// ---- Router -------------------------------------------------------------------
// Every polyphonic note (chords, strums, keys) goes through here. It picks the
// output channel and note, adds per-note pitch bend (MPE) and keeps the voice
// list that EXPRESS animates. The SEQ melody voice keeps its own path
// (channel 2 in MPE; the router uses member channels 3..).
class Router
{
public:
    static constexpr int maxVoices = 48;
    static constexpr int sources = 6;      // 0 block chords, 1 STRUM, 2 OWN-CLOCK, 3 KEYS, 4 HEAR (v0.12.0), 5 a previewed melody
    struct Settings
    {
        int mode = standard;
        int members = 15;          // MPE member channels (2 .. 1 + members)
        int bendRange = 48;        // MPE member bend range (semitones)
        int keyPc = 0;
        int divisions = 12;              // KEYMAP: steps per octave
        Express express;
        std::uint32_t seed = 1;
    };
    // out(kind, channel, data1, data2, sample) - kinds below.
    enum Kind { noteOnMsg, noteOffMsg, bendMsg, channelPressureMsg, polyPressureMsg, controllerMsg };

    void configure(const Settings& s) noexcept { settings = s; }
    const Settings& current() const noexcept { return settings; }
    int mode() const noexcept { return settings.mode; }

    // The exact pitch offset (cents) of the 12-TET note `note` from `source`.
    void setCents(int source, int note, double cents) noexcept
    {
        if (validSource(source) && note >= 0 && note < 128) centsTable[idx(source, note)] = static_cast<float>(cents);
    }
    void clearCents(int source) noexcept
    {
        if (!validSource(source)) return;
        for (int n = 0; n < 128; ++n) centsTable[idx(source, n)] = slideTable[idx(source, n)] = 0.0f;
        chordCount[static_cast<size_t>(source)] = 0;
    }
    // The chord a source is playing (for each voice's place in it).
    void setChord(int source, const int* notes, int count) noexcept
    {
        if (!validSource(source)) return;
        const int n = std::clamp(count, 0, 16);
        auto& c = chord[static_cast<size_t>(source)];
        for (int i = 0; i < n; ++i) c[static_cast<size_t>(i)] = notes[i];
        std::sort(c.begin(), c.begin() + n);
        chordCount[static_cast<size_t>(source)] = n;
    }
    // A slide (whole-chord pitch bend in semitones) for every voice of a source.
    template <typename Out>
    void setSourceBend(int source, double semis, int sample, Out&& out) noexcept
    {
        if (!validSource(source)) return;
        sourceBend[static_cast<size_t>(source)] = semis;
        if (settings.mode != mpe) return;
        for (auto& v : voices)
            if (v.on && v.source == source) sendBend(v, sample, out);
    }
    // v0.12.0 ROPES: one note is on its way from `semis` semitones off. It may be set
    // just before the note starts (the note then begins there). MPE only.
    template <typename Out>
    void setNoteSlide(int source, int note, double semis, int sample, Out&& out) noexcept
    {
        if (!validSource(source) || note < 0 || note > 127 || settings.mode != mpe) return;
        slideTable[idx(source, note)] = static_cast<float>(semis);
        const int i = findVoice(source, note);
        if (i >= 0) sendBend(voices[static_cast<size_t>(i)], sample, out);
    }
    double sourceBendSemis(int source) const noexcept { return validSource(source) ? sourceBend[static_cast<size_t>(source)] : 0.0; }

    // A note goes out: it gets its own channel (MPE), another key (KEYMAP), or stays as it is.
    template <typename Out>
    void noteOn(int source, int channel, int note, int velocity, int sample, double beat, Out&& out) noexcept
    {
        if (note < 0 || note > 127) return;
        if (findVoice(source, note) >= 0) noteOff(source, channel, note, sample, out);
        const double cents = validSource(source) ? centsTable[idx(source, note)] : 0.0;
        Voice v;
        v.on = true; v.source = source; v.key = note; v.velocity = velocity; v.onBeat = v.seenBeat = beat;
        v.cents = cents; v.age = ++clock;
        v.rank = rankOf(source, note, v.count);
        v.channel = channel; v.outNote = note;
        if (settings.mode == keymap)
        {
            v.outNote = keymapNote(note + cents / 100.0, settings.keyPc, settings.divisions);
            if (v.outNote < 0) return;
        }
        else if (settings.mode == mpe)
        {
            v.channel = allocateChannel(sample, out);
            if (v.channel < 0) return;
        }
        const int slot = freeSlot();
        if (slot < 0) return;
        if (settings.express.cc > 0 && settings.express.depth > 0 && activeCount() == 0)      // before the note: no blip at the old level
            sendAlso(controllerValue(settings.express, shape(settings.express, v.rank, v.count, beat, beat, seedOf(v))), v.channel, beat, sample, out);
        if (settings.mode == mpe)
        {
            sendBend(v, sample, out);
            const auto e = expression(v, beat, lastBase);
            if (settings.express.timbre > 0) { out(controllerMsg, v.channel, 74, e.timbre, sample); v.lastTimbre = e.timbre; }
            out(channelPressureMsg, v.channel, e.pressure, 0, sample);
            v.lastPressure = e.pressure;
        }
        else v.lastPressure = 0;   // no pressure sent yet: 0 is what the synth assumes
        out(noteOnMsg, v.channel, v.outNote, std::clamp(velocity, 1, 127), sample);
        voices[static_cast<size_t>(slot)] = v;
        placeLoose(source);
    }
    template <typename Out>
    void noteOff(int source, int /*channel*/, int note, int sample, Out&& out) noexcept
    {
        const int i = findVoice(source, note);
        if (i < 0) return;
        auto& v = voices[static_cast<size_t>(i)];
        if (settings.mode == polyAT || settings.mode == keymap)
            if (v.lastPressure > 0) out(polyPressureMsg, v.channel, v.outNote, 0, sample);
        out(noteOffMsg, v.channel, v.outNote, 0, sample);
        if (settings.mode == mpe) releasedAge[static_cast<size_t>(v.channel)] = ++clock;
        v.on = false;
        placeLoose(source);
    }
    // A pressure hint from a performer (its humanised swell) for one note.
    void pressureHint(int source, int note, int value) noexcept
    {
        const int i = findVoice(source, note);
        if (i >= 0) voices[static_cast<size_t>(i)].hint = std::clamp(value, 0, 127);
    }
    bool sounding(int source, int note) const noexcept { return findVoice(source, note) >= 0; }
    // Everything of one source (or every source: -1) off.
    template <typename Out>
    void allOff(int source, int sample, Out&& out) noexcept
    {
        for (auto& v : voices)
            if (v.on && (source < 0 || v.source == source)) noteOff(v.source, v.channel, v.key, sample, out);
    }
    int activeCount() const noexcept
    {
        int n = 0;
        for (const auto& v : voices) n += v.on ? 1 : 0;
        return n;
    }
    int channelOf(int source, int note) const noexcept
    {
        const int i = findVoice(source, note);
        return i >= 0 ? voices[static_cast<size_t>(i)].channel : -1;
    }
    int outNoteOf(int source, int note) const noexcept
    {
        const int i = findVoice(source, note);
        return i >= 0 ? voices[static_cast<size_t>(i)].outNote : -1;
    }

    // EXPRESS: animate the held voices. basePressure = AFTERTOUCH lane (0..127).
    template <typename Out>
    void tick(double beat, int basePressure, int sample, Out&& out) noexcept
    {
        lastBase = basePressure;
        const auto& e = settings.express;
        // How long every note has been sounding. Counted in small steps, so that a jump of the song
        // (a loop in the DAW, a held key) does not make a note look brand new or not begun yet.
        for (auto& v : voices)
            if (v.on) { v.heldBeats += std::max(0.0, beat - v.seenBeat); v.seenBeat = beat; v.onBeat = beat - v.heldBeats; }
        moveAlso(beat, sample, out);
        if (settings.mode == standard)
        {
            if (e.depth <= 0)
            {   // v0.13.0: switched off while a chord sounds: your AFTERTOUCH lane counts again (before, the last pressure hung on)
                if (lastMeanPressure >= 0 && lastMeanPressure != basePressure) out(channelPressureMsg, meanChannel, basePressure, 0, sample);
                lastMeanPressure = -1;
                return;
            }
            // One channel: the mean of the voices' pressures, as channel pressure.
            int sum = 0, n = 0, channel = -1;
            for (auto& v : voices)
                if (v.on) { sum += expression(v, beat, basePressure).pressure; ++n; channel = v.channel; }
            if (n == 0) return;
            meanChannel = channel;
            const int mean = sum / n;
            if (mean != lastMeanPressure) { out(channelPressureMsg, channel, mean, 0, sample); lastMeanPressure = mean; }
            return;
        }
        for (auto& v : voices)
        {
            if (!v.on) continue;
            const auto x = expression(v, beat, basePressure);
            if (x.pressure != v.lastPressure)
            {
                if (settings.mode == mpe) out(channelPressureMsg, v.channel, x.pressure, 0, sample);
                else out(polyPressureMsg, v.channel, v.outNote, x.pressure, sample);
                v.lastPressure = x.pressure;
            }
            if (settings.mode == mpe)
            {
                if (e.detune > 0 && e.motion == drift) sendBend(v, sample, out, beat);
                if (e.timbre > 0 && x.timbre != v.lastTimbre)
                { out(controllerMsg, v.channel, 74, x.timbre, sample); v.lastTimbre = x.timbre; }
            }
        }
    }
    // The synth's pressure was set to 0 by somebody else: send the next value even if it did not change.
    void forgetPressure() noexcept { lastMeanPressure = -1; }
    // v0.24.1: does this source hold this key of the synth now? (PnordeSharedKeys.h)
    bool holds(int source, int channel, int outNote) const noexcept
    {
        for (const auto& v : voices) if (v.on && v.source == source && v.channel == channel && v.outNote == outNote) return true;
        return false;
    }
    // v0.25.0 KEYS: MOVE: which note of its player is behind this key of the synth? -1 = none.
    int keyOf(int source, int channel, int outNote) const noexcept
    {
        for (const auto& v : voices) if (v.on && v.source == source && v.channel == channel && v.outNote == outNote) return v.key;
        return -1;
    }
    // Another key of the synth sounds for it now, and that one has no pressure yet: the next tick() sends it again.
    void withoutPressure(int source, int channel, int outNote) noexcept
    { for (auto& v : voices) if (v.on && v.source == source && v.channel == channel && v.outNote == outNote) v.lastPressure = 0; }
    // v0.24.1 PANIC ended every note in the synth: nothing is held any more.
    void forgetVoices() noexcept { for (auto& v : voices) v.on = false; }
    // v0.13.0 ALSO MOVES: is a controller away from its resting place, and not wanted any more?
    bool alsoLeft() const noexcept { return alsoCC > 0 && (alsoCC != settings.express.cc || settings.express.depth <= 0); }
    // Puts the controller back to rest (the music stops, EXPRESS is switched off, another one is chosen).
    // A volume left at 10 % would keep the synth quiet for everything that comes after.
    template <typename Out>
    void restAlso(int sample, Out&& out) noexcept
    {
        if (alsoCC > 0 && alsoValue != restingValue(alsoCC)) out(controllerMsg, alsoChannel, alsoCC, restingValue(alsoCC), sample);
        forgetAlso();
    }
    // Somebody else (a lane) moves this controller now: just let go of it.
    void forgetAlso() noexcept { alsoCC = 0; alsoValue = -1; }
    int alsoNow() const noexcept { return alsoCC > 0 ? alsoValue : -1; }
    // The MPE configuration messages (lower zone, member bend range).
    template <typename Out>
    void sendMpeConfiguration(int sample, Out&& out) const noexcept
    {
        const int members = std::clamp(settings.members, 1, 15);
        // RPN 6 on the master channel: MPE Configuration Message (lower zone).
        out(controllerMsg, 1, 101, 0, sample); out(controllerMsg, 1, 100, 6, sample);
        out(controllerMsg, 1, 6, members, sample);
        out(controllerMsg, 1, 101, 127, sample); out(controllerMsg, 1, 100, 127, sample);
        for (int ch = 2; ch <= 1 + members; ++ch)
        {
            out(controllerMsg, ch, 101, 0, sample); out(controllerMsg, ch, 100, 0, sample);
            out(controllerMsg, ch, 6, std::clamp(settings.bendRange, 1, 96), sample);
            out(controllerMsg, ch, 38, 0, sample);
            out(controllerMsg, ch, 101, 127, sample); out(controllerMsg, ch, 100, 127, sample);
        }
    }
    // Pitch-bend value for an offset in semitones at the member bend range.
    static int bendValue(double semis, int range) noexcept
    {
        range = std::max(1, range);
        const double d = std::clamp(semis, -static_cast<double>(range), static_cast<double>(range));
        return std::clamp(static_cast<int>(std::lround(8192.0 + d * 8191.0 / range)), 0, 16383);
    }

private:
    struct Voice
    {
        bool on = false;
        int source = 0, key = 0, channel = 1, outNote = 0, velocity = 100, rank = 0, count = 1;
        double onBeat = 0.0, cents = 0.0;
        double seenBeat = 0.0, heldBeats = 0.0;       // v0.13.0: the last tick, and how many beats it has been sounding
        std::uint32_t age = 0;
        int lastPressure = -1, lastTimbre = -1, lastBend = -1, hint = -1;
    };
    Settings settings;
    std::array<Voice, maxVoices> voices {};
    std::array<float, sources * 128> centsTable {};
    std::array<float, sources * 128> slideTable {};    // v0.12.0, semitones
    std::array<std::array<int, 16>, sources> chord {};
    std::array<int, sources> chordCount {};
    std::array<double, sources> sourceBend {};
    std::array<std::uint32_t, 17> releasedAge {};
    std::uint32_t clock = 0;
    int lastBase = 0, lastMeanPressure = -1, meanChannel = 1;
    int alsoCC = 0, alsoValue = -1, alsoChannel = 1;     // v0.13.0: the controller that is moving, what it got last
    double alsoBeat = 0.0;                               // when a note was last sounding

    std::uint32_t seedOf(const Voice& v) const noexcept { return settings.seed + static_cast<std::uint32_t>(v.key) * 31u; }
    // Plain KEYS bring no list of chord notes. Then the notes that sound together are the chord
    // (v0.13.0: before that SPREAD did nothing for them).
    void placeLoose(int source) noexcept
    {
        if (!validSource(source) || chordCount[static_cast<size_t>(source)] > 0) return;
        int count = 0;
        for (const auto& v : voices) count += v.on && v.source == source ? 1 : 0;
        for (auto& v : voices)
        {
            if (!v.on || v.source != source) continue;
            v.rank = 0; v.count = count;
            for (const auto& w : voices) v.rank += w.on && w.source == source && w.key < v.key ? 1 : 0;
        }
    }
    template <typename Out>
    void sendAlso(int value, int channel, double beat, int sample, Out&& out) noexcept
    {
        const int cc = settings.express.cc, on = settings.mode == mpe ? 1 : channel;      // MPE: channel 1 speaks for all notes
        if (alsoCC > 0 && (alsoCC != cc || alsoChannel != on)) restAlso(sample, out);
        alsoBeat = beat;
        if (alsoCC == cc && alsoValue == value) return;
        out(controllerMsg, on, cc, value, sample);
        alsoCC = cc; alsoValue = value; alsoChannel = on;
    }
    template <typename Out>
    void moveAlso(double beat, int sample, Out&& out) noexcept
    {
        const auto& e = settings.express;
        if (alsoLeft()) restAlso(sample, out);
        if (e.cc <= 0 || e.depth <= 0) return;
        double sum = 0.0; int n = 0, channel = 1;
        for (const auto& v : voices)
            if (v.on) { sum += shape(e, v.rank, v.count, beat, v.onBeat, seedOf(v)); if (n++ == 0) channel = v.channel; }
        if (n > 0) sendAlso(controllerValue(e, sum / n), channel, beat, sample, out);
        // A long rest: back to its place, for the melody. Not at once, or the end of the chord would swell up again.
        else if (alsoCC > 0 && (beat > alsoBeat + 4.0 || beat < alsoBeat)) restAlso(sample, out);
    }
    static constexpr bool validSource(int s) noexcept { return s >= 0 && s < sources; }
    static constexpr size_t idx(int source, int note) noexcept { return static_cast<size_t>(source * 128 + note); }
    int findVoice(int source, int key) const noexcept
    {
        for (int i = 0; i < maxVoices; ++i)
        {
            const auto& v = voices[static_cast<size_t>(i)];
            if (v.on && v.source == source && v.key == key) return i;
        }
        return -1;
    }
    int freeSlot() const noexcept
    {
        for (int i = 0; i < maxVoices; ++i) if (!voices[static_cast<size_t>(i)].on) return i;
        return -1;
    }
    int rankOf(int source, int note, int& count) const noexcept
    {
        if (!validSource(source) || chordCount[static_cast<size_t>(source)] <= 0) { count = 1; return 0; }
        const auto& c = chord[static_cast<size_t>(source)];
        const int n = chordCount[static_cast<size_t>(source)];
        count = n;
        int best = 0;
        for (int i = 0; i < n; ++i)
            if (c[static_cast<size_t>(i)] == note) return i;
        for (int i = 0; i < n; ++i) if (c[static_cast<size_t>(i)] <= note) best = i;
        return best;
    }
    // MPE: the free member channel released longest ago; if none is free the
    // oldest voice is stolen (note off first).
    template <typename Out>
    int allocateChannel(int sample, Out&& out) noexcept
    {
        const int members = std::clamp(settings.members, 1, 15);
        const int first = members >= 2 ? 3 : 2;          // channel 2 belongs to the SEQ melody voice
        const int last = 1 + members;
        int bestChannel = -1;
        std::uint32_t bestAge = 0xffffffffu;
        for (int ch = first; ch <= last; ++ch)
        {
            bool busy = false;
            for (const auto& v : voices) busy |= v.on && v.channel == ch;
            if (!busy && releasedAge[static_cast<size_t>(ch)] < bestAge) { bestAge = releasedAge[static_cast<size_t>(ch)]; bestChannel = ch; }
        }
        if (bestChannel >= 0) return bestChannel;
        int oldest = -1;
        std::uint32_t oldestAge = 0xffffffffu;
        for (int i = 0; i < maxVoices; ++i)
        {
            const auto& v = voices[static_cast<size_t>(i)];
            if (v.on && v.channel >= first && v.channel <= last && v.age < oldestAge) { oldestAge = v.age; oldest = i; }
        }
        if (oldest < 0) return -1;
        auto& stolen = voices[static_cast<size_t>(oldest)];
        const int ch = stolen.channel;
        noteOff(stolen.source, stolen.channel, stolen.key, sample, out);
        return ch;
    }
    VoiceExpression expression(const Voice& v, double beat, int basePressure) const noexcept
    {
        const int base = v.hint >= 0 && settings.express.depth == 0 ? v.hint : basePressure;
        return evaluate(settings.express, v.rank, v.count, beat, v.onBeat, base, seedOf(v));
    }
    template <typename Out>
    void sendBend(Voice& v, int sample, Out&& out, double beat = -1.0) noexcept
    {
        double semis = v.cents / 100.0 + sourceBend[static_cast<size_t>(validSource(v.source) ? v.source : 0)];
        if (validSource(v.source) && v.key >= 0 && v.key < 128) semis += slideTable[idx(v.source, v.key)];
        if (settings.express.detune > 0)
            semis += evaluate(settings.express, v.rank, v.count, beat < 0.0 ? v.onBeat : beat, v.onBeat, 0, seedOf(v)).detuneCents / 100.0;
        const int bend = bendValue(semis, settings.bendRange);
        if (bend != v.lastBend) { out(bendMsg, v.channel, bend, 0, sample); v.lastBend = bend; }
    }
};
} // namespace PnordeTuningOutput
