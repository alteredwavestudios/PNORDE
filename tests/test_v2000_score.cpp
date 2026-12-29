// v0.20.0 SCORE: the volume of the chords, the pictures of the ukulele and its friends, sheet music.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d|e      one group, to run them side by side
//                         a VOLUME: the arithmetic
//                         b VOLUME: the slider, UNDO, saving, old songs, what really sounds, PLAY and DRAG
//                         c every instrument is drawn as itself (ukulele, banjo, mandolin, oud)
//                         d SHEET MUSIC: heights, note values, the switch, every window
//                         e SHEET MUSIC: every strum of the library, odd chords, odd sizes
//   --pictures <folder>   draws all of it
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
using W = PnordeComposerPanel;
namespace SM = PnordeSheetMusic;
namespace DV = PnordeDiagramView;
using D = PnordeChordVolume;

static juce::String songBy(int performer, int genre, int seed = 5)
{ return "v=1\nseed=" + juce::String(seed) + "\ngenre=" + juce::String(genre) + "\nperformer=" + juce::String(performer + 1) + "\nkey=1\nscale=3\nselected=0\ncomplexity=70\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"; }

// ---- a: the arithmetic ------------------------------------------------------------------------------------------
static void arithmetic()
{
    for (int v = -5; v <= 140; ++v) if (v > 0) CHECK(D::apply(v, 100) == v, "100 % changes nothing: " << v);
    for (int percent = -20; percent <= 400; ++percent)
    {
        CHECK(D::apply(0, percent) == 0 && D::apply(-3, percent) == 0, "no note stays no note");
        int last = 0;
        for (int v = 1; v <= 127; ++v)
        {
            const int out = D::apply(v, percent);
            CHECK(percent <= 0 ? out == 0 : out >= 1 && out <= 127, percent << " %, " << v << ": " << out);
            CHECK(out >= last, "a louder note stays the louder one: " << percent << " %, " << v); last = out;
            if (percent > 100) CHECK(out >= v, "louder is never softer: " << percent << " %, " << v << " -> " << out);
            if (percent > 0 && percent < 100) CHECK(out <= v, "quieter is never louder");
        }
    }
    // an audio fader: the distance between an accent and a ghost note, in dB, stays
    const auto apart = [](int a, int b) { return 40.0 * std::log10(double(a) / double(b)); };
    double worst = 0.0;
    for (int percent = 40; percent < 100; ++percent) for (int soft = 30; soft <= 110; soft += 5) for (int loud = soft + 10; loud <= 127; loud += 9)
        worst = std::max(worst, std::abs(apart(D::apply(loud, percent), D::apply(soft, percent)) - apart(loud, soft)));
    CHECK(worst < 1.3, "the accents stay, worst " << worst << " dB"); std::cout << "40..99 %: the distance of two strokes changes by " << worst << " dB at most (whole MIDI numbers)\n";
    // louder: nothing is squashed against the ceiling
    for (int percent : { 110, 125, 150 })
    {
        std::set<int> different; for (int v = 60; v <= 120; v += 6) different.insert(D::apply(v, percent));
        CHECK(different.size() == 11, percent << " %: " << different.size() << " of 11 strokes are still different"); CHECK(D::apply(127, percent) == 127 && D::apply(120, percent) < 127, "only the loudest is 127");
    }
    CHECK(D::apply(100, 50) == 50 && std::abs(D::decibels(50) + 12.04) < 0.01, "half = 12 dB");
}

// ---- b: the slider ------------------------------------------------------------------------------------------------
struct Note { double at; int data[3]; bool operator==(const Note& o) const { return std::abs(at - o.at) < 1.0e-6 && data[0] == o.data[0] && data[1] == o.data[1] && data[2] == o.data[2]; } };
// Plays the song from its start. channel 0 = everything.
static std::vector<Note> play(P& p, FakePlayHead& head, double beats, int channel = 0)
{
    std::vector<Note> out; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi;
    head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 });
    head.info.setIsPlaying(false); for (int i = 0; i < 4; ++i) { midi.clear(); p.processBlock(audio, midi); }
    for (int b = 0; b * 0.02 < beats; ++b)
    {
        head.info.setIsPlaying(true); head.info.setPpqPosition(b * 0.02); midi.clear(); p.processBlock(audio, midi);
        for (const auto m : midi) { const auto* d = m.data; if (channel == 0 || (d[0] & 15) == channel - 1) out.push_back({ b * 0.02 + m.samplePosition / 24000.0, { d[0], m.numBytes > 1 ? d[1] : 0, m.numBytes > 2 ? d[2] : 0 } }); }
    }
    head.info.setIsPlaying(false); for (int i = 0; i < 4; ++i) { midi.clear(); p.processBlock(audio, midi); }
    return out;
}
static bool strikes(const Note& n) { return (n.data[0] & 0xf0) == 0x90 && n.data[2] > 0; }
static std::vector<Note> struck(const std::vector<Note>& all) { std::vector<Note> s; for (const auto& n : all) if (strikes(n)) s.push_back(n); return s; }
static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.getStateInformation(m); return m; }
static juce::String xmlOf(P& p) { const auto m = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); return x == nullptr ? juce::String() : x->toString(); }
static juce::MouseEvent mouseAt(juce::Component& c, float x, float down, int clicks = 1, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
{ const auto now = juce::Time::getCurrentTime(); const float y = c.getHeight() * 0.5f; return { juce::Desktop::getInstance().getMainMouseSource(), { x, y }, keys, 1.0f, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, { down, y }, now, clicks, x != down }; }
static float faderX(const PnordeChordFader& f, int percent) { const auto t = PnordeChordFader::track(f.getLocalBounds().toFloat()); return t.getX() + t.getWidth() * float(percent) / 150.0f; }

static void slider()
{
    Rig r; auto& e = *r.editor; auto& p = r.p;
    CHECK(!e.chordFader.isVisible(), "no CHORD lane, no slider");
    CHECK(e.openStarterSong(3), "a starter song"); pump(40);
    e.setChordMode(0); CHECK(!e.chordFader.isVisible(), "CHORDS: no slider"); e.setChordMode(1); CHECK(!e.chordFader.isVisible(), "MELODY: no slider");
    e.setChordMode(2); CHECK(e.chordFader.isVisible(), "BOTH: there it is"); CHECK(e.chordFader.getValue() == 100, "100 % to begin with");
    for (const auto& [w, h] : std::initializer_list<std::pair<int, int>> { { 960, 760 }, { 1500, 900 }, { 1720, 1080 }, { 2800, 1620 } })
    {
        e.setSize(w, h); pump(10); const auto f = e.getLocalArea(&e.chordFader, e.chordFader.getLocalBounds()).toFloat();
        CHECK(f.getHeight() >= 12.0f && f.getWidth() > 120.0f, w << " x " << h << ": " << f.toString());
        const float top = e.chordLaneTop(); CHECK(e.chordLengthBox().getBottom() <= f.getY() + 1.0f && f.getBottom() <= top + float(h) * 0.092f, w << " x " << h << ": below the length box and inside the header, " << e.chordLengthBox().toString() << " / " << f.toString() << " top " << top);
    }
    e.setSize(1500, 900); pump(10);
    // a drag is one step of UNDO
    auto& f = e.chordFader; const auto steps = [&] { int n = 0; while (p.getChordVolume() != 100 && n < 5) { e.undoEdit(); ++n; } return n; };
    f.mouseDown(mouseAt(f, faderX(f, 100), faderX(f, 100))); for (int v = 95; v >= 40; v -= 5) f.mouseDrag(mouseAt(f, faderX(f, v), faderX(f, 100))); f.mouseUp(mouseAt(f, faderX(f, 40), faderX(f, 100)));
    CHECK(std::abs(p.getChordVolume() - 40) <= 2, "dragged to " << p.getChordVolume()); const int low = p.getChordVolume();
    CHECK(steps() == 1 && p.getChordVolume() == 100, "one UNDO"); pump(60); e.refreshChordFader(); CHECK(f.getValue() == 100, "the slider follows UNDO"); e.redoEdit(); e.refreshChordFader(); CHECK(p.getChordVolume() == low && f.getValue() == low, "REDO");
    f.mouseDown(mouseAt(f, faderX(f, 70), faderX(f, 70))); f.mouseUp(mouseAt(f, faderX(f, 70), faderX(f, 70))); CHECK(std::abs(p.getChordVolume() - 70) <= 2, "a click beside the knob: it jumps there, " << p.getChordVolume());
    f.mouseDoubleClick(mouseAt(f, faderX(f, 70), faderX(f, 70), 2)); CHECK(p.getChordVolume() == 100, "double-click = 100 %");
    f.mouseDown(mouseAt(f, faderX(f, 100), faderX(f, 100))); f.mouseDrag(mouseAt(f, -500.0f, faderX(f, 100))); CHECK(p.getChordVolume() == 0, "all the way down"); f.mouseDrag(mouseAt(f, 5000.0f, faderX(f, 100))); CHECK(p.getChordVolume() == 150, "all the way up"); f.mouseUp(mouseAt(f, 5000.0f, faderX(f, 100)));
    // saved, and read again
    p.setChordVolume(63); { const auto song = songOf(p); P q; q.prepareToPlay(48000.0, 480); q.setStateInformation(song.getData(), int(song.getSize())); CHECK(q.getChordVolume() == 63, "saved with the song: " << q.getChordVolume()); }
    p.setChordVolume(100); CHECK(!xmlOf(p).contains("PnordeChordVolume"), "100 % is not even written: the song is the same as before");
    { P q; q.prepareToPlay(48000.0, 480); q.setChordVolume(30); const auto song = songOf(p); q.setStateInformation(song.getData(), int(song.getSize())); CHECK(q.getChordVolume() == 100, "a song without it: 100 %"); }
    for (const auto& [text, expected] : std::initializer_list<std::pair<const char*, int>> { { "0", 0 }, { "150", 150 }, { "abc", 100 }, { "-7", 0 }, { "99999", 100 }, { "nan", 100 } })
    {
        p.setChordVolume(63); const auto song = songOf(p); auto x = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize())); x->setAttribute("PnordeChordVolume", text); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m);
        P q; q.prepareToPlay(48000.0, 480); q.setStateInformation(m.getData(), int(m.getSize())); const int v = q.getChordVolume(); CHECK(v >= 0 && v <= 150, "a broken number stays in range: " << text << " -> " << v); if (text[0] != '-' && text[0] != '9') CHECK(v == expected, text << " -> " << v);
    }
    // a Quick Program has its own
    p.setChordVolume(80); p.selectProgram(1); p.setChordVolume(35); p.selectProgram(0); CHECK(p.getChordVolume() == 80, "program 1: " << p.getChordVolume()); p.selectProgram(1); CHECK(p.getChordVolume() == 35, "program 2: " << p.getChordVolume()); p.selectProgram(0);
    pump(60); e.refreshChordFader(); CHECK(f.getValue() == 80, "the slider follows the program");
    // what sounds. Chords on a channel of their own, for every kind of player
    int strokes = 0, songs = 0;
    for (int starter = 0; starter < 12; ++starter)
    {
        if (!e.openStarterSong(starter)) continue;
        pump(10); e.setChordMode(2); p.setChordChannel(7); p.setChordVolume(100); ++songs;
        const auto before = play(p, r.head, 32.0), chords = [&] { std::vector<Note> c; for (const auto& n : before) if ((n.data[0] & 15) == 6) c.push_back(n); return c; }();
        const auto hits = struck(chords); CHECK(hits.size() > 8, "song " << starter << ": " << hits.size() << " notes in the chords"); strokes += int(hits.size());
        for (int percent : { 1, 30, 60, 85, 130, 150 })
        {
            p.setChordVolume(percent); const auto all = play(p, r.head, 32.0); std::vector<Note> now, rest, restBefore; for (const auto& n : all) ((n.data[0] & 15) == 6 ? now : rest).push_back(n); for (const auto& n : before) if ((n.data[0] & 15) != 6) restBefore.push_back(n);
            CHECK(rest == restBefore, "song " << starter << ", " << percent << " %: the melody is untouched"); const auto h = struck(now); CHECK(h.size() == hits.size(), "every stroke is still there");
            int wrong = 0; for (size_t i = 0; i < std::min(h.size(), hits.size()); ++i) wrong += std::abs(h[i].at - hits[i].at) > 1.0e-6 || h[i].data[1] != hits[i].data[1] || h[i].data[2] != D::apply(hits[i].data[2], percent); CHECK(wrong == 0, "song " << starter << ", " << percent << " %: " << wrong << " notes are not as computed");
        }
        p.setChordVolume(0); { const auto silent = play(p, r.head, 32.0, 7); CHECK(struck(silent).empty(), "0 % = silence"); }
        p.setChordVolume(100); CHECK(play(p, r.head, 32.0) == before, "song " << starter << ": back at 100 %: exactly the old notes");
    }
    CHECK(songs >= 10 && strokes > 500, songs << " songs, " << strokes << " strokes"); std::cout << songs << " songs, " << strokes << " strokes: quieter, louder, silent and back\n";
    // turned down while a chord sounds: no note is left hanging
    {
        e.openStarterSong(6); e.setChordMode(2); p.setChordChannel(7); std::map<int, int> on; juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; const int volumes[] { 100, 0, 150, 1, 0, 60 };
        const auto hear = [&] { for (const auto m : midi) if ((m.data[0] & 15) == 6) { if ((m.data[0] & 0xf0) == 0x90 && m.data[2] > 0) ++on[m.data[1]]; else if ((m.data[0] & 0xe0) == 0x80) on[m.data[1]] = 0; else if ((m.data[0] & 0xf0) == 0xb0 && (m.data[1] == 123 || m.data[1] == 120)) on.clear(); } };
        for (int b = 0; b < 3000; ++b) { if (b % 37 == 0) p.setChordVolume(volumes[(b / 37) % 6]); r.head.info.setIsPlaying(true); r.head.info.setPpqPosition(b * 0.02); midi.clear(); p.processBlock(audio, midi); hear(); }
        r.head.info.setIsPlaying(false); for (int i = 0; i < 6; ++i) { midi.clear(); p.processBlock(audio, midi); hear(); } int hanging = 0; for (const auto& [n, count] : on) hanging += count != 0; CHECK(hanging == 0, hanging << " notes hang"); p.setChordVolume(100);
    }
    // DRAG BARS writes what sounds
    {
        const auto clip = [&](int volume) { p.setChordVolume(volume); std::vector<int> v; for (const auto& ev : p.renderSequence(4, 0).events) if ((ev.data[0] & 0xf0) == 0x90 && (ev.data[0] & 15) == 6 && ev.data[2] > 0) v.push_back(ev.data[2]); return v; };
        const auto full = clip(100), half = clip(50); CHECK(!full.empty() && full.size() == half.size(), "DRAG BARS: " << full.size() << " / " << half.size()); bool right = true; for (size_t i = 0; i < std::min(full.size(), half.size()); ++i) right = right && half[i] == D::apply(full[i], 50); CHECK(right, "the clip is as loud as the song"); CHECK(clip(0).empty(), "0 %: no chords in the clip"); CHECK(clip(100) == full, "and back");
    }
    // PLAY in COMPOSITION, and DRAG CHORDS
    {
        PnordeBand::Result song; for (int seed = 1; seed < 40 && !song.valid; ++seed) { PnordeBand::Options w; w.seed = unsigned(seed); w.mode = PnordeBand::chordsAndMelody; song = PnordeBand::generate(w); } CHECK(song.valid, "a song");
        const auto velocities = [&](int volume, bool loudness) { PnordeMidiExport::Playing how; how.chordVolume = volume; how.songLoudness = loudness; std::vector<int> v; PnordeMidiExport::performChords(song, 120.0, how, [](size_t, double, const int*, int) {}, [&](double, bool on, int note, int value) { if (on && note < 128) v.push_back(value); }); return v; };
        const auto full = velocities(100, true), half = velocities(50, true), file = velocities(50, false), fileFull = velocities(100, false); CHECK(!full.empty() && full.size() == half.size(), "PLAY: " << full.size());
        bool right = true; for (size_t i = 0; i < std::min(full.size(), half.size()); ++i) right = right && half[i] == D::apply(full[i], 50); CHECK(right, "PLAY is as loud as the song"); CHECK(file == fileFull, "the .mid of DRAG CHORDS keeps its own loudness"); CHECK(velocities(0, true).empty(), "PLAY at 0 %");
    }
}

// ---- c: every instrument is drawn as itself --------------------------------------------------------------------------
static void instruments()
{
    using namespace PnordeBand;
    struct Player { int performer, instrument, genre; };
    for (const Player who : { Player { guitar, PnordeChordDiagram::guitar, 4 }, Player { ukulele, PnordeChordDiagram::ukulele, 4 }, Player { banjo, PnordeChordDiagram::banjo, 4 }, Player { mandolin, PnordeChordDiagram::mandolin, 4 }, Player { oud, PnordeChordDiagram::oud, 4 } })
    {
        const char* name = PnordeChordDiagram::instrumentName(who.instrument); int drawn = 0, missing = 0;
        for (int seed = 1; seed <= 6; ++seed)
        {
            Composer c(songBy(who.performer, who.genre, seed)); auto& w = c.panel(); pump(5);
            c.press("YOUR CHORDS"); CHECK(int(w.voices.size()) >= w.prog.size(), name << ": voices"); for (int i = 0; i < std::min(w.prog.size(), int(w.voices.size())); ++i) { const auto& v = w.voices[size_t(i)]; (v.strings && v.board.instrument == who.instrument && v.board.valid ? drawn : missing)++; }
            if (seed > 2) continue;
            // the lane, and the windows that open from it
            c.press("APPLY"); pump(20); auto& e = *c.r.editor; int step = -1; for (int s = 0; s < 64 && step < 0; ++s) if (c.r.p.getChordNoteCount(s) > 0) step = s; CHECK(step >= 0, name << ": a chord in the lane"); if (step < 0) continue;
            CHECK(e.laneInstrument(step) == who.instrument, name << ": the lane knows its instrument, " << e.laneInstrument(step));
            for (int pattern : { int(c.r.p.getStrumStep(step)), PnordeStrum::pack(0, -1) })
            {
                c.r.p.setStrumStep(step, pattern); e.showChordRecorder(step); pump(10);
                PnordeChordRecorderPanel* chord = nullptr; std::function<void(juce::Component&)> look = [&](juce::Component& in) { for (auto* k : in.getChildren()) { if (auto* f = dynamic_cast<PnordeChordRecorderPanel*>(k)) chord = f; look(*k); } }; look(e);
                CHECK(chord != nullptr && chord->shownOn == who.instrument, name << ", strum " << pattern << ": the chord window shows " << (chord == nullptr ? -1 : chord->shownOn)); if (chord != nullptr) for (auto* k : chord->getChildren()) if (k->isVisible()) CHECK(!k->getBounds().toFloat().intersects(chord->sheetChip()), name << ": SHEET MUSIC lies on " << k->getBounds().toString()); e.dismissContainedPanel(); pump(5);
                e.showStrumEditor(PnordeStrum::patternOf(pattern), step); pump(10); PnordeStrumEditorPanel* strum = nullptr; std::function<void(juce::Component&)> find = [&](juce::Component& in) { for (auto* k : in.getChildren()) { if (auto* f = dynamic_cast<PnordeStrumEditorPanel*>(k)) strum = f; find(*k); } }; find(e);
                CHECK(strum != nullptr && strum->instrumentNow() == who.instrument, name << ", strum " << pattern << ": the strum editor shows " << (strum == nullptr ? -1 : strum->instrumentNow())); if (strum != nullptr) for (auto* k : strum->getChildren()) if (k->isVisible()) CHECK(!k->getBounds().toFloat().intersects(strum->sheetChip()), name << ": SHEET MUSIC lies on " << k->getBounds().toString()); e.dismissContainedPanel(); pump(5);
            }
        }
        CHECK(missing == 0 && drawn >= 24, name << ": " << drawn << " chords on its neck, " << missing << " not"); std::cout << name << ": " << drawn << " chords on its own neck\n";
    }
    { Composer c(songBy(piano, 11)); auto& w = c.panel(); c.press("YOUR CHORDS"); for (const auto& v : w.voices) CHECK(!v.strings, "a piano stays a piano"); }
}

// ---- d: sheet music ---------------------------------------------------------------------------------------------------
static void sheetMusic()
{
    // heights: a letter = a line or a space
    const auto place = [](int midi, int on, std::vector<int> chord) { return SM::place(midi, on, PnordeChordDiagram::Spelling::of(chord)); };
    CHECK(place(60, PnordeChordDiagram::piano, { 60, 64, 67 }).step == 35 && place(64, PnordeChordDiagram::piano, { 60, 64, 67 }).step == SM::trebleBottom, "C4 and E4");
    CHECK(place(64, PnordeChordDiagram::guitar, { 60, 64, 67 }).step == SM::trebleBottom + 7, "a guitar is written an octave higher"); CHECK(place(43, PnordeChordDiagram::piano, { 43, 47, 50 }).step == SM::bassBottom, "G2 = lowest line of the bass staff");
    for (int root = 24; root < 96; ++root) for (const auto& shape : { std::vector<int> { 0, 4, 7 }, { 0, 3, 7, 10 }, { 0, 3, 6, 9 }, { 0, 4, 8 }, { 0, 4, 7, 11, 14, 18 } }) for (int on = 0; on < PnordeChordDiagram::instrumentCount; ++on)
    {
        std::vector<int> notes; for (int n : shape) notes.push_back(root + n); const auto names = PnordeChordDiagram::Spelling::of(notes);
        static const int keys[7] { 0, 2, 4, 5, 7, 9, 11 };
        for (int n : notes) { const auto s = SM::place(n, on, names); CHECK(s.step / 7 * 12 + keys[s.step % 7] + s.sign == SM::written(n, on), "the written note is the note that sounds: " << n << " step " << s.step << " sign " << s.sign << " written " << names.name(n, false)); }
    }
    // note values: they fill exactly the time, never cross a beat unless they begin on one, and each has a real value
    const std::set<int> values { 96, 72, 48, 24, 18, 16, 12, 9, 8, 6, 4, 3 };
    for (int slot : { 24, 12, 8, 6, 4, 3, 18, 9 }) for (int at = 0; at < 96; at += slot) for (int length = slot; length <= 192; length += slot)
    {
        const int triplet = slot == 8 || slot == 4 ? slot : 0; int sum = 0, next = at;
        for (const auto& piece : SM::split(at, length, triplet)) { CHECK(piece.start == next, "one after the other"); next += piece.length; sum += piece.length; CHECK(values.count(piece.length) == 1, "slot " << slot << ", at " << at << ", " << length << ": a value of " << piece.length); CHECK(piece.start / 96 == (piece.start + piece.length - 1) / 96, "inside its bar"); if (piece.start % 24 != 0) CHECK(piece.start / 24 == (piece.start + piece.length - 1) / 24, "the beat stays visible"); }
        CHECK(sum == length, "slot " << slot << ", at " << at << ": " << sum << " of " << length);
    }
    // the switch
    Composer c(songBy(PnordeBand::guitar, 4)); auto& w = c.panel(); w.setMoreTools(0); auto& e = *c.r.editor; CHECK(!SM::on(), "off to begin with"); const auto shot = [&] { return w.createComponentSnapshot(w.getLocalBounds(), true, 1.0f); };
    const auto differs = [](const juce::Image& a, const juce::Image& b) { int n = 0; const juce::Image::BitmapData p(a, juce::Image::BitmapData::readOnly), q(b, juce::Image::BitmapData::readOnly); for (int y = 0; y < a.getHeight(); y += 3) for (int x = 0; x < a.getWidth(); x += 3) n += p.getPixelColour(x, y) != q.getPixelColour(x, y); return n; };
    for (const char* page : { "1  CHORDS", "2  VOICES", "3  STRUM", "5  LEARN" })
    {
        c.press(page); if (juce::String(page).contains("STRUM")) { CHECK(!w.sheetButton.isVisible(), "STROKES has no chord pictures"); w.showCardView(W::shapesView); } pump(5); const juce::String before = xmlOf(c.r.p); CHECK(w.sheetButton.isVisible(), page << ": the button"); for (auto* other : w.getChildren()) if (other->isVisible() && other != &w.sheetButton) CHECK(!other->getBounds().intersects(w.sheetButton.getBounds()), page << ": it lies on another control at " << other->getBounds().toString());
        const auto tab = shot(); c.press("SHEET MUSIC"); CHECK(SM::on() && e.presetPreferences->getBoolValue("sheetMusic", false), page << ": on, and remembered"); const auto sheet = shot(); CHECK(differs(tab, sheet) > 300, page << ": other pictures, " << differs(tab, sheet)); c.press("SHEET MUSIC"); CHECK(!SM::on() && !e.presetPreferences->getBoolValue("sheetMusic", true), "off again"); CHECK(differs(tab, shot()) < 40, page << ": the diagrams are back, " << differs(tab, shot())); CHECK(xmlOf(c.r.p) == before, page << ": the song knows nothing about it");
    }
    c.press("4  MELODY"); CHECK(!w.sheetButton.isVisible(), "MELODY has no pictures of chords");
    // STRUM: SHEET cards, whatever the switch says; TAB stays tab
    c.press("3  STRUM"); c.press("SHEET"); CHECK(w.cardView == W::sheetView && e.presetPreferences->getIntValue("strumCardView", 0) == 3, "the fourth view"); { const auto one = shot(); c.press("TAB"); const auto two = shot(); CHECK(differs(one, two) > 300, "SHEET is not TAB"); }
    // the preferences and the menus
    e.setSheetMusic(true); { P q; q.prepareToPlay(48000.0, 480); SM::on() = false; std::unique_ptr<PolyrhythmMIDIEditor> other(dynamic_cast<PolyrhythmMIDIEditor*>(q.createEditor())); CHECK(SM::on(), "the next PNORDE opens with it"); } e.setSheetMusic(false);
    e.dismissContainedPanel(); pump(10); e.openPreferencesPanel(); pump(10); PnordePreferencesPanel* prefs = nullptr; std::function<void(juce::Component&)> look2 = [&](juce::Component& in) { for (auto* k : in.getChildren()) { if (auto* f = dynamic_cast<PnordePreferencesPanel*>(k)) prefs = f; look2(*k); } }; look2(e);
    CHECK(prefs != nullptr, "PREFERENCES"); if (prefs != nullptr) { prefs->sheetMusic.setToggleState(true, juce::dontSendNotification); prefs->sheetMusic.onClick(); CHECK(SM::on(), "switched on in the preferences"); prefs->sheetMusic.setToggleState(false, juce::dontSendNotification); prefs->sheetMusic.onClick(); CHECK(!SM::on(), "and off"); }
    e.dismissContainedPanel(); SM::on() = false;
}

// ---- e: every strum as sheet music ----------------------------------------------------------------------------------
static void sheetStrums()
{
    // every strum of the library, on every instrument: the notes on the staff are the notes of the strum
    int strums = 0, drawn = 0; double took = 0.0; const DV::Look look { juce::Colours::white, juce::Colours::black, juce::Colours::red, juce::Colours::teal, juce::Colours::blue };
    for (int k = 0; k < PnordeStrum::libraryCount(); ++k) for (int on : { int(PnordeChordDiagram::guitar), int(PnordeChordDiagram::piano), int(PnordeChordDiagram::ukulele) })
    {
        const int pattern = PnordeStrum::libraryIndex(k); const int notes[] { 48, 55, 60, 64, 67 }; DV::Picture picture; picture.set(notes, 5, on, PnordeStrum::pack(pattern, -1)); if (picture.strip.columns.empty()) continue;
        const auto& s = picture.strip; ++strums; const int slot = std::max(1, juce::roundToInt(s.slotBeats * SM::beat)); std::vector<int> all; for (const auto& column : s.columns) all.insert(all.end(), column.sounds.begin(), column.sounds.end());
        const auto names = PnordeChordDiagram::Spelling::of(all); const auto events = SM::eventsOf(s, names, slot, false, true); int strikesHere = 0; for (const auto& column : s.columns) strikesHere += column.stroke != PnordeChordDiagram::none && column.stroke != PnordeChordDiagram::stop && !column.sounds.empty();
        CHECK(int(events.size()) == strikesHere, PnordeStrum::pattern(pattern).name << ": " << events.size() << " of " << strikesHere << " strokes"); int until = 0; for (const auto& ev : events) { CHECK(ev.start >= until && ev.length > 0, PnordeStrum::pattern(pattern).name << ": strokes one after the other"); until = ev.start + ev.length; } CHECK(s.once || until <= int(s.columns.size()) * slot, "inside the picture");
        juce::Image i(juce::Image::RGB, 480, 170, true, juce::SoftwareImageType()); const auto t = juce::Time::getMillisecondCounterHiRes(); { juce::Graphics g(i); g.fillAll(juce::Colours::white); DV::pattern(g, { 0, 0, 480, 170 }, s, look, 1.0f, DV::asSheet); } took += juce::Time::getMillisecondCounterHiRes() - t;
        int dark = 0; { const juce::Image::BitmapData d(i, juce::Image::BitmapData::readOnly); for (int y = 0; y < 170; ++y) for (int x = 0; x < 480; ++x) dark += d.getPixelColour(x, y).getBrightness() < 0.4f; } const bool good = dark > 250 && dark < 480 * 170 / 4; CHECK(good, PnordeStrum::pattern(pattern).name << " on " << on << ": " << dark << " dark points"); drawn += good;
    }
    CHECK(strums > 300 && drawn == strums, drawn << " of " << strums << " strums drawn"); std::cout << strums << " strums as sheet music, " << took / std::max(1, strums) << " ms each\n";
    // very small and very large places, odd chords: nothing breaks
    for (int w : { 1, 11, 13, 40, 90, 300, 1400 }) for (int h : { 1, 12, 30, 80, 700 }) for (int on = 0; on < PnordeChordDiagram::instrumentCount; ++on)
    { juce::Image i(juce::Image::RGB, w, h, true, juce::SoftwareImageType()); juce::Graphics g(i); for (const auto& n : { std::vector<int> {}, { 0 }, { 127 }, { 0, 127 }, { 60, 61, 62, 63, 64, 65 }, { 21, 33, 60, 61, 90, 108 } }) SM::chord(g, i.getBounds().toFloat(), n.data(), int(n.size()), on, juce::Colours::white); }
}

// ---- pictures -----------------------------------------------------------------------------------------------------------
static void save(juce::Component& c, const juce::File& folder, const juce::String& name, float scale = 1.0f)
{ const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
static void saveImage(const juce::Image& i, const juce::File& folder, const juce::String& name) { const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(i, out); }
static void pictures(const juce::File& folder)
{
    folder.createDirectory(); const DV::Look look { juce::Colour(0xfffff9f0), juce::Colour(0xff20283a), juce::Colour(0xffe0559a), juce::Colour(0xff18a3a8), juce::Colour(0xff7a62d8) };
    {   // a table of chords and strums, large
        juce::Image i(juce::Image::RGB, 1500, 1160, true, juce::SoftwareImageType()); { juce::Graphics g(i); g.fillAll(look.paper); int x = 0;
        for (const auto& [on, notes] : std::initializer_list<std::pair<int, std::vector<int>>> { { 0, { 40, 47, 52, 56, 59, 64 } }, { 1, { 43, 50, 59, 62, 65, 69 } }, { 1, { 60, 64, 67, 71 } }, { 1, { 36, 43, 51 } }, { 2, { 67, 60, 64, 72 } }, { 4, { 55, 63, 70, 77 } }, { 1, { 48, 49, 50, 61, 62, 63, 66 } } })
        { SM::chord(g, { float(x) + 8, 8, 198, 300 }, notes.data(), int(notes.size()), on, look.ink, 1.4f); x += 212; }
        int row = 0; for (const auto& [pattern, on] : std::initializer_list<std::pair<const char*, int>> { { "INDIE", 0 }, { "8THS", 0 }, { "PULSE", 1 }, { "ISLAND", 2 }, { "M 16", 4 }, { "ARP UP", 1 }, { "BLOCK", 1 }, { "CHOP", 4 } })
        {
            int found = -1; for (int k = 0; k < PnordeStrum::libraryCount() && found < 0; ++k) if (const int p = PnordeStrum::libraryIndex(k); juce::String(PnordeStrum::pattern(p).shortName) == pattern) found = p; if (found < 0) { std::cout << "no " << pattern << "\n"; continue; }
            const int notes[] { 48, 55, 60, 64, 67 }; DV::Picture picture; picture.set(notes, 5, on, PnordeStrum::pack(found, -1)); DV::pattern(g, { float(row % 2) * 750.0f + 10.0f, 320.0f + float(row / 2) * 208.0f, 720.0f, 200.0f }, picture.strip, look, 1.2f, DV::asSheet); ++row;
        }
        } saveImage(i, folder, "table");
    }
    struct Who { const char* name; int performer, genre; };
    for (int theme : { 0, 5 }) for (const Who who : { Who { "guitar", PnordeBand::guitar, 4 }, Who { "piano", PnordeBand::piano, 11 }, Who { "ukulele", PnordeBand::ukulele, 4 }, Who { "strings", PnordeBand::strings, 4 } })
    {
        if (theme != 0 && juce::String(who.name) != "guitar") continue;
        for (bool sheet : { false, true })
        {
            if (!sheet && juce::String(who.name) != "ukulele") continue;
            const juce::String end = juce::String("_") + who.name + (sheet ? "_sheet_" : "_tab_") + juce::String(theme);
            Composer c(songBy(who.performer, who.genre), theme); SM::on() = sheet; auto& w = c.panel(); w.setMoreTools(0);
            c.press("YOUR CHORDS"); pump(5); save(w, folder, "yours" + end); c.press("2  VOICES"); save(w, folder, "voices" + end); c.press("3  STRUM"); w.showCardView(W::sheetView); save(w, folder, "strum" + end); w.showCardView(W::shapesView); save(w, folder, "shapes" + end); c.press("5  LEARN"); save(w, folder, "learn" + end); w.showCardView(W::strokesView);
            c.press("1  CHORDS"); c.press("BASIC"); save(w, folder, "basic" + end); c.press("APPLY"); pump(20); auto& e = *c.r.editor; int step = 0; while (step < 63 && c.r.p.getChordNoteCount(step) == 0) ++step;
            e.dismissContainedPanel(); e.setChordMode(2); e.setSize(1500, 900); e.showChordRecorder(step); pump(20); save(e, folder, "chord" + end); e.dismissContainedPanel(); e.showStrumEditor(PnordeStrum::patternOf(c.r.p.getStrumStep(step)), step); pump(20); save(e, folder, "editor" + end); e.dismissContainedPanel(); SM::on() = false;
        }
    }
    for (int theme : { 0, 5 }) for (const auto& [w, h] : std::initializer_list<std::pair<int, int>> { { 960, 760 }, { 1720, 1080 } })
    { Rig r(theme); auto& e = *r.editor; e.openStarterSong(3); e.setChordMode(2); r.p.setChordVolume(theme == 0 ? 100 : 62); e.setSize(w, h); e.refreshChordFader(); pump(30); e.scrollY = e.targetScrollY = 100000.0f; e.resized(); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); save(e, folder, "slider_" + juce::String(w) + "_" + juce::String(theme)); }
    { Rig r; auto& e = *r.editor; e.openPreferencesPanel(); pump(20); save(e, folder, "preferences"); }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    juce::String only;
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) arithmetic();
    if (wanted("b")) slider();
    if (wanted("c")) instruments();
    if (wanted("d")) sheetMusic();
    if (wanted("e")) sheetStrums();
    if (failures == 0) std::cout << "PASS: v0.20.0 score\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
