// PNORDE MIDI CABLE (PnordeCable.h): a MACRO lane moves a knob of the DAW through a MIDI port.
//   a  the hub: one port for everybody, channels, LEARN, a port that comes late
//   b  a PNORDE that plays: the MACRO goes to the port and not to the synth, everything else as before
//   c  songs: saved, opened, copied, old songs unchanged, UNDO and presets keep the channel
//   d  LEARN of a lane on PNORDE MIDI CABLE, while the music goes on
//   e  the button, its menu and the help
//   f  the switch in the settings: off at first, no port, nothing lost in the song
//   g  notes, bends, aftertouch and controllers through the cable: everything once, nothing hangs
//   h  the settings of the cable: what you tick, MIDI OUT, the help
//   j  only on Linux: the real port of ALSA. Another program hears it, and only one can have it
//   k  the preferences for every new PNORDE: where it plays, its channel, and where a new MACRO lane goes
//   i  channels you pick yourself (MIDI CHANNEL lane, bass, chords): a number means exactly that channel
// No real MIDI port is opened here (but j): testPort gives a pretend one.       --only <letter>   --pictures <folder>
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "PlayRig.h"
#include <mutex>
namespace H = PnordeCable;

// ---- the pretend port ------------------------------------------------------------------------------------------------
struct Said { double at; int channel, cc, value; std::vector<int> bytes; };      // cc -1: no controller
static std::mutex lock_; static std::vector<Said> said; static std::atomic<int> opened { 0 }, closed { 0 }, answerNow { H::works }, asked { 0 };
struct Pretend final : H::Port
{
    Pretend() { ++opened; }
    ~Pretend() override { ++closed; }
    bool send(const std::uint8_t* d, int size) override
    {
        const int kind = d[0] & 0xf0; CHECK(d[0] >= 0x80 && d[0] < 0xf0 && size == (kind == 0xc0 || kind == 0xd0 ? 2 : 3), "a whole message: " << int(d[0]) << ", " << size << " bytes");
        const std::lock_guard<std::mutex> g(lock_); said.push_back({ juce::Time::getMillisecondCounterHiRes(), (d[0] & 15) + 1, kind == 0xb0 ? d[1] : -1, size > 2 ? d[2] : 0, { d, d + size } }); return true;
    }
};
static std::vector<Said> heard() { const std::lock_guard<std::mutex> g(lock_); return said; }
static void forget() { const std::lock_guard<std::mutex> g(lock_); said.clear(); }
static void nap(int ms) { juce::Thread::sleep(ms); }
// Waits until it is true, two seconds at most.
template <typename F> static bool soon(F&& f, int ms = 2000) { for (int i = 0; i < ms / 5; ++i) { if (f()) return true; nap(5); } return f(); }
static int sent(int channel, int cc) { int n = 0; for (auto& s : heard()) n += s.channel == channel && (cc < 0 || s.cc == cc) ? 1 : 0; return n; }
static int lastOf(int channel, int cc) { int v = -1; for (auto& s : heard()) if (s.channel == channel && s.cc == cc) v = s.value; return v; }
static double now() { return juce::Time::getMillisecondCounterHiRes(); }
static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
static juce::String xmlOf(P& p) { const auto m = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); return x != nullptr ? x->toString() : juce::String(); }
static void open(P& p, const juce::MemoryBlock& song) { p.setStateInformation(song.getData(), int(song.getSize())); }
static int macro(P& p, int cc) { const int row = p.addOptionalLane(int(PnordeLane::Type::ccMacro)); p.setCustomCCNumber(row - 7, cc); return row; }

// ---- a ---------------------------------------------------------------------------------------------------------------
static void theHub()
{
    const int before = opened.load();
    {
        auto hub = H::Hub::get(); CHECK(H::Hub::get() == hub, "one for everybody");
        auto* a = hub->join(0, false); auto* b = hub->join(0, false); auto* c = hub->join(0, false);
        CHECK(a->channel() == 1 && b->channel() == 2 && c->channel() == 3, "the next free one");
        CHECK(soon([&] { return hub->isOpen(); }) && opened == before + 1, "one port");
        hub->leave(b); auto* d = hub->join(0, false); CHECK(d->channel() == 2, "a place that became free"); auto* e = hub->join(2, false); CHECK(e->channel() == 4, "a copy gets its own"); auto* f = hub->join(2, true); CHECK(f->channel() == 2 && hub->othersOn(2, f) == 1, "you chose it: you get it");
        auto* g = hub->join(9, false); CHECK(g->channel() == 9, "the one from the song");
        // right values, right order, right time
        forget(); const double t = now() + 60.0; for (int i = 0; i < 50; ++i) a->send(102, i, t + i * 4.0); b = hub->join(7, false); b->send(103, 55, t); CHECK(soon([&] { return sent(1, 102) == 50 && sent(7, 103) == 1; }), "all there");
        int n = 0; double late = 0.0; for (auto& s : heard()) if (s.channel == 1) { CHECK(s.value == n, "in order"); CHECK(s.at > t + n * 4.0 - 2.0, "not too early"); late = std::max(late, s.at - (t + n * 4.0)); ++n; } CHECK(late < 60.0, "late: " << late << " ms");
        // LEARN: only one controller, whoever plays; afterwards the newest values
        forget(); hub->startLearning(c, 110, 33); CHECK(hub->isLearning(c) && !hub->isLearning(a), "c learns");
        hub->stopLearning(a); CHECK(hub->isLearning(c), "a has nothing to say here"); const double began = now();
        for (int i = 0; i < 200 && hub->isLearning(c); ++i) { a->send(102, i % 30, now()); b->send(103, 100 - i % 30, now()); c->send(110, 7, now()); nap(10); } const double took = now() - began; CHECK(!hub->isLearning(c) && took > 400.0 && took < 1500.0, "one wiggle, and it ends by itself: " << took << " ms");
        a->send(102, 39, now()); b->send(103, 61, now()); nap(60); int low = 127, high = 0, count = 0; for (auto& s : heard()) { if (count == PnordeLearn::values) break; CHECK(s.channel == 3 && s.cc == 110, "another one got through: channel " << s.channel << " CC " << s.cc); low = std::min(low, s.value); high = std::max(high, s.value); ++count; } CHECK(count == PnordeLearn::values && low == 0 && high >= 120, count << " values, " << low << ".." << high);
        CHECK(soon([&] { return lastOf(1, 102) == 39 && lastOf(7, 103) == 61 && lastOf(3, 110) == 7; }), "then everything stands right: " << lastOf(1, 102) << " " << lastOf(7, 103) << " " << lastOf(3, 110));
        // one lane after the other, without a gap
        hub->startLearning(a, 102, 0); nap(60); hub->startLearning(b, 103, 0); nap(30); forget(); a->send(102, 99, now()); nap(200); for (auto& s : heard()) CHECK(s.channel == 7 && s.cc == 103, "b alone"); hub->stopLearning(b); CHECK(soon([&] { return lastOf(1, 102) == 99 && lastOf(7, 103) == 61; }), "both are right again");
        // never sent before: back to what the lane says
        forget(); hub->startLearning(g, 119, 44); nap(80); hub->leave(g); CHECK(soon([&] { return lastOf(9, 119) == 44; }), "home; and who leaves stops learning");
        for (auto* l : { a, b, c, d, e, f }) hub->leave(l);
        std::vector<H::Line*> many; for (int i = 0; i < H::lines; ++i) many.push_back(hub->join(0, false)); CHECK(many.back() != nullptr && hub->join(0, false) == nullptr, "full"); int on1 = 0; for (auto* l : many) { on1 += l->channel() == 1 ? 1 : 0; CHECK(l->channel() >= 1 && l->channel() <= 16, "a channel"); } CHECK(on1 == H::lines / 16, "shared evenly"); for (auto* l : many) hub->leave(l);
    }
    CHECK(closed == opened, "the port goes with the last one");
    {   // another program has the port: PNORDE goes on asking, and what was sent meanwhile counts
        answerNow = H::usedElsewhere; auto hub = H::Hub::get(); auto* a = hub->join(0, false); CHECK(soon([&] { return hub->answer() == H::usedElsewhere; }), "it says so"); forget(); a->send(102, 77, now()); nap(50); CHECK(heard().empty(), "nothing goes out"); answerNow = H::works; CHECK(soon([&] { return hub->isOpen() && lastOf(1, 102) == 77; }, 7000), "a few seconds later it is there"); hub->leave(a);
    }
    {   // a PC that cannot do it is not asked again
        answerNow = H::notPossible; asked = 0; auto hub = H::Hub::get(); auto* a = hub->join(0, false); nap(300); CHECK(asked == 1 && hub->answer() == H::notPossible, asked.load() << " times"); answerNow = H::works; hub->setCable("something else"); CHECK(soon([&] { return hub->isOpen(); }), "another port is tried at once"); hub->leave(a);
    }
}
// ---- b ---------------------------------------------------------------------------------------------------------------
using Bytes = std::vector<std::vector<int>>;
// Plays so long in real time, as a DAW does, and returns everything for the synth. without: this controller is not wanted in the list.
static Bytes playFor(P& p, double seconds, int without = -1, bool real = true, int block = 480)
{
    FakePlayHead head; p.setPlayHead(&head); head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi; Bytes out; const double begin = now();
    p.requestSequenceReset(); for (int i = 0; i * block < seconds * 48000; ++i) { head.info.setIsPlaying(true); head.info.setPpqPosition(i * block / 24000.0); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { const auto x = m.getMessage(); if (x.isController() && x.getControllerNumber() == without) continue; out.push_back({ i, m.samplePosition, m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 }); } if (real) while (now() < begin + (i + 1) * block / 48.0) nap(1); }
    head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { const auto x = m.getMessage(); if (x.isController() && x.getControllerNumber() == without) continue; out.push_back({ 1 << 20, m.samplePosition, m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 }); } p.setPlayHead(nullptr); return out;      // what it says when the song stops counts, too
}
static void setUp(P& p, int& a, int& b, double rate = 48000.0) { p.prepareToPlay(rate, 480); plain(p); a = macro(p, 102); b = macro(p, 103); for (int i = 0; i < 128; ++i) { p.setLaneValue(a, i, i * 7 % 100); p.setLaneValue(b, i, i * 13 % 100); p.setLaneValue(6, i, i * 3 % 100); } }
static void aPlayer()
{
    P p, q; int a = 0, b = 0; setUp(p, a, b); setUp(q, a, b); const int before = opened.load(); CHECK(p.getCableChannel() == 0, "nothing of it before it is used");
    p.setOnCable(a - 7, true); CHECK(p.getCableChannel() == 1 && soon([&] { return p.getCableAnswer() == H::works; }) && opened == before + 1, "switched on"); forget();
    const auto with = playFor(p, 2.0), plainly = playFor(q, 2.0, 102, false); CHECK(with == plainly && with.size() > 40, "the synth gets everything else exactly as before: " << with.size() << ", " << plainly.size());
    nap(50); std::vector<int> port; for (auto& s : heard()) { CHECK(s.channel == 1 && s.cc == 102, "only this one"); port.push_back(s.value); } std::vector<int> usual; P r; int c = 0, d = 0; setUp(r, c, d); for (auto& m : playFor(r, 2.0, -1, false)) if ((m[2] & 0xf0) == 0xb0 && m[3] == 102) usual.push_back(m[4]); CHECK(port == usual && port.size() >= 16, "the same values as the synth would get: " << port.size() << ", " << usual.size());
    // back to the synth
    p.setOnCable(a - 7, false); forget(); const auto back = playFor(p, 0.5, -1, false); nap(50); CHECK(heard().empty(), "nothing on the port"); int n = 0; for (auto& m : back) n += (m[2] & 0xf0) == 0xb0 && m[3] == 102 ? 1 : 0; CHECK(n > 2, "the synth again");
    // an export and a muted lane are silent there
    p.setOnCable(a - 7, true); p.setNonRealtime(true); forget(); playFor(p, 2.0, -1, false); nap(50); CHECK(heard().empty(), "not in an export"); p.setNonRealtime(false); p.setLaneMuted(a, true); playFor(p, 0.5, -1, false); nap(50); CHECK(heard().empty(), "muted"); p.setLaneMuted(a, false); playFor(p, 0.5); CHECK(soon([] { return !heard().empty(); }), "heard again");
    // many at once
    std::vector<std::unique_ptr<P>> band; for (int i = 0; i < 6; ++i) { band.push_back(std::make_unique<P>()); int x = 0, y = 0; setUp(*band.back(), x, y); band.back()->setOnCable(x - 7, true); CHECK(band.back()->getCableChannel() == i + 2, "number " << i + 2); } CHECK(opened == before + 1, "still one port"); forget(); for (auto& o : band) playFor(*o, 0.5, -1, false); nap(700); for (int i = 0; i < 6; ++i) CHECK(sent(i + 2, 102) >= 3, "PNORDE " << i + 2 << " on its channel"); CHECK(sent(1, -1) == 0, "and not on that of the first");
}
// ---- c ---------------------------------------------------------------------------------------------------------------
static void songs()
{
    { P p; int a = 0, b = 0; setUp(p, a, b); CHECK(!xmlOf(p).contains("Cable"), "a song without it has nothing of it"); p.setOnCable(b - 7, true); CHECK(xmlOf(p).contains("PnordeCableChannel"), "saved"); p.setOnCable(b - 7, false); CHECK(!xmlOf(p).contains("PnordeCable" + juce::String(b - 7) + "="), "and gone again"); }
    juce::MemoryBlock one, two;
    { P p, q; int a = 0, b = 0; setUp(p, a, b); setUp(q, a, b); p.setOnCable(a - 7, true); q.setOnCable(b - 7, true); CHECK(p.getCableChannel() == 1 && q.getCableChannel() == 2, "1 and 2"); one = songOf(p); two = songOf(q); }
    { P q, p, copy; open(q, two); open(p, one); open(copy, two); CHECK(q.getCableChannel() == 2 && p.getCableChannel() == 1, "opened in another order: everybody is where they were"); CHECK(copy.getCableChannel() == 3, "a copy takes the next: " << copy.getCableChannel()); CHECK(q.isOnCable(1) && !q.isOnCable(0) && p.isOnCable(0), "the same lanes");
      // UNDO and a preset: loadValidatedState
      CHECK(q.loadValidatedState(one.getData(), int(one.getSize())) && q.getCableChannel() == 2 && q.isOnCable(0), "a preset brings its lanes, not its channel");
      // the DAW gives the same PNORDE another song
      open(copy, two); CHECK(copy.getCableChannel() == 3, "taken: it stays"); }
    { P p; open(p, one); p.setCableChannel(12); CHECK(p.getCableChannel() == 12 && p.isCableChannelPicked(), "you choose 12"); const auto mine = songOf(p); P q; open(q, mine); CHECK(q.getCableChannel() == 12 && q.isCableChannelPicked() && q.othersOnCableChannel(12) == 1, "chosen: it stays, also beside another"); q.setCableChannel(0); CHECK(q.getCableChannel() == 1 && !q.isCableChannelPicked(), "the next free one again"); forget(); p.setNonRealtime(false); p.prepareToPlay(48000.0, 480); playFor(p, 0.3); CHECK(soon([] { return sent(12, 102) > 0; }) && sent(1, -1) == 0, "it sends there"); }
    {   // the lanes move: the switch goes along, and a new lane starts at the synth
        P p; int a = 0, b = 0; setUp(p, a, b); const int c = macro(p, 104); p.setOnCable(c - 7, true); p.removeOptionalLane(a); CHECK(p.isOnCable(c - 8) && !p.isOnCable(c - 7) && p.getCustomCCNumber(c - 8) == 104, "one up"); p.removeOptionalLane(c - 1); const int d = macro(p, 105); CHECK(!p.isOnCable(d - 7), "a new lane: SYNTH"); }
    {   // a copy for DRAG never touches the port
        P p; int a = 0, b = 0; setUp(p, a, b); p.setOnCable(a - 7, true); auto hub = H::Hub::get(); CHECK(soon([&] { return hub->isOpen(); }), "open"); nap(30); forget(); const int ports = opened.load(); const auto clip = p.renderSequence(2, 0); CHECK(!clip.events.empty() && opened == ports, "a clip"); nap(60); CHECK(heard().empty(), "the knob stands still meanwhile"); int all = 0; for (int c = 1; c <= 16; ++c) all += hub->othersOn(c, nullptr); CHECK(all == 1, all << " in the hub"); }
    for (const char* damaged : { "-5", "99999", "abc", "" }) { P p; auto x = juce::AudioProcessor::getXmlFromBinary(one.getData(), int(one.getSize())); for (auto* name : { "PnordeCableChannel", "PnordeCablePicked", "PnordeCable0" }) x->setAttribute(name, damaged); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); open(p, m); if (p.isOnCable(0)) CHECK(p.getCableChannel() >= 1 && p.getCableChannel() <= 16, "channel " << p.getCableChannel()); }
}
// ---- d ---------------------------------------------------------------------------------------------------------------
static void learning()
{
    P p, q, other; int a = 0, b = 0; setUp(p, a, b); setUp(q, a, b); setUp(other, a, b); p.setOnCable(a - 7, true); other.setOnCable(a - 7, true); q.setOnCable(a - 7, true); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "open");
    playFor(p, 0.3); nap(40); forget(); p.sendLearn(a - 7); CHECK(p.learnSlot() == a - 7 && other.learnSlot() == -1, "lit in this one"); std::thread band([&] { playFor(other, 1.0); }); const auto with = playFor(p, 1.0); band.join(); const auto usual = playFor(q, 1.0, -1, false); CHECK(with == usual && with.size() > 20, "the music goes on, note for note: " << with.size() << ", " << usual.size());
    { int n = 0, others = 0; for (auto& s : heard()) if (n < PnordeLearn::values) { CHECK(s.channel == 1 && s.cc == 102, "only the one: channel " << s.channel << ", CC " << s.cc); ++n; } else others += s.channel == other.getCableChannel() ? 1 : 0; CHECK(n == PnordeLearn::values && p.learnSlot() == -1, n << " values, and it is over"); CHECK(others > 3, "then the others again: " << others); }
    p.sendLearn(a - 7); CHECK(p.learnSlot() == a - 7, "once more"); p.setCustomCCNumber(a - 7, 109); nap(60); forget(); nap(200); for (auto& s : heard()) CHECK(s.cc == 109, "the new number"); CHECK(sent(1, 109) > 5 && p.learnSlot() == a - 7, "it goes on with it");
    p.stopLearn(); CHECK(p.learnSlot() == -1, "dark"); nap(50); forget(); nap(150); CHECK(heard().empty(), "silent"); 
    p.sendLearn(a - 7); p.setOnCable(a - 7, false); CHECK(p.learnSlot() == -1, "switched to SYNTH"); p.setOnCable(a - 7, true); p.sendLearn(a - 7); p.removeOptionalLane(a); CHECK(p.learnSlot() == -1, "the lane is gone");
    // a lane at the synth learns as before, and the port does not move for it
    nap(40); forget(); other.sendLearn(b - 7); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; int n = 0; for (int i = 0; i < 40; ++i) { midi.clear(); other.processBlock(audio, midi); for (const auto m : midi) { CHECK(m.getMessage().isController() && m.getMessage().getControllerNumber() == 103, "only CC 103"); ++n; } } CHECK(n > 10 && other.learnSlot() == b - 7, n << " values for the synth"); other.stopLearn(); nap(30); CHECK(heard().empty(), "nothing on the port");
}
// ---- e ---------------------------------------------------------------------------------------------------------------
static void showRow(PolyrhythmMIDIEditor& e, int row)
{
    e.syncFromProcessor(true); e.syncCCVisibility(); e.resized(); e.scrollY = e.targetScrollY = 0.0f;
    e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.visualLaneTop(row) - e.getHeight() * 0.4f); e.resized();
}
static void item(juce::PopupMenu& m, int id, bool& there, bool& ticked, juce::String& text) { for (juce::PopupMenu::MenuItemIterator i(m, true); i.next();) if (i.getItem().itemID == id) { there = true; ticked = i.getItem().isTicked; text = i.getItem().text; } }
static void theButton(const juce::String& pictures)
{
    for (int theme : { 0, 1, 4 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; e.saveUserPreference("cableSeen", false); const int a = macro(p, 102), b = macro(p, 103); showRow(e, a); e.animationTick(); auto& one = e.cableCC[size_t(a - 7)]; auto& two = e.cableCC[size_t(b - 7)];
        CHECK(one.isVisible() && one.getButtonText() == "TO: SYNTH" && !one.getToggleState(), "SYNTH at first"); CHECK(!one.getBounds().intersects(e.learnCC[size_t(a - 7)].getBounds()) && !one.getBounds().intersects(e.ccSelect[size_t(a - 7)].getBounds()), "room for it"); CHECK(juce::GlyphArrangement::getStringWidth(PnordeFonts::ui(12.0f, true), "CABLE 16") * 0.72f <= float(one.getWidth()) - 6.0f, "the text fits");
        const auto before = xmlOf(p); auto menu = e.cableMenu(a - 7); bool there = false, ticked = false; juce::String text; item(menu, 1, there, ticked, text); CHECK(there && ticked, "ticked: SYNTH"); for (int id = 101; id <= 116; ++id) { there = false; item(menu, id, there, ticked, text); CHECK(!there, "no channels here"); } menu = e.cableSettingsMenu(); for (int id = 101; id <= 116; ++id) { there = false; item(menu, id, there, ticked, text); CHECK(there && !ticked, "channel " << id - 100); }
        e.cableChosen(a - 7, 2); CHECK(p.isOnCable(a - 7) && one.getButtonText() == "CABLE 1" && one.getToggleState() && two.getButtonText() == "TO: SYNTH", one.getButtonText()); CHECK(e.noticeOpen(), "the first time it says how"); if (pictures.isNotEmpty()) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile("help_" + juce::String(theme) + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); } e.notice->setVisible(false); e.cableChosen(b - 7, 2); CHECK(!e.noticeOpen(), "once is enough"); e.cableChosen(b - 7, 5); CHECK(e.noticeOpen(), "HOW DO I LINK A KNOB?"); e.notice->setVisible(false);
        e.cableChosen(a - 7, 107); CHECK(p.getCableChannel() == 7 && one.getButtonText() == "CABLE 7" && two.getButtonText() == "CABLE 7", "a channel for this PNORDE"); menu = e.cableSettingsMenu(); item(menu, 107, there, ticked, text); CHECK(ticked, "ticked"); { P q; int x = 0, y = 0; setUp(q, x, y); q.setOnCable(x - 7, true); q.setCableChannel(3); menu = e.cableSettingsMenu(); item(menu, 103, there, ticked, text); CHECK(text.contains("another PNORDE"), text); }
        if (pictures.isNotEmpty()) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile("lane_" + juce::String(theme) + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); }
        e.cableChosen(a - 7, 100); CHECK(p.getCableChannel() == 1 && !p.isCableChannelPicked(), "the next free one");
        auto& learn = e.learnCC[size_t(a - 7)]; learn.onClick(); CHECK(p.learnSlot() == a - 7 && learn.getToggleState(), "LEARN: lit"); learn.onClick(); CHECK(p.learnSlot() == a - 7 && learn.getToggleState(), "clicked again: it wiggles again"); CHECK(soon([&] { return p.learnSlot() == -1; }), "and it ends by itself"); e.animationTick(); CHECK(!learn.getToggleState(), "dark");
        e.undoEdit(); CHECK(!p.isOnCable(b - 7) && p.isOnCable(a - 7), "UNDO"); e.undoEdit(); CHECK(!p.isOnCable(a - 7), "UNDO"); e.redoEdit(); CHECK(p.isOnCable(a - 7) && p.getCableChannel() == 1, "REDO");
        answerNow = H::notPossible; p.setCablePort("not there"); CHECK(soon([&] { return p.getCableAnswer() == H::notPossible; }), "no port"); e.animationTick(); CHECK(one.getButtonText() == "NO PORT" && e.cableProblem().isNotEmpty(), "it says so"); answerNow = H::works; e.cableChosen(a - 7, 3); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "and works again"); e.animationTick(); CHECK(one.getButtonText() == "CABLE 1", one.getButtonText());
    }
}
// ---- f ---------------------------------------------------------------------------------------------------------------
static void theSwitch(const juce::String& pictures)
{
    const auto set = [](int state, bool saved) { auto s = PolyrhythmMIDIEditor::openSettings(); s->setValue("cableOn", saved); s->saveIfNeeded(); H::switchState() = state; };
    juce::MemoryBlock song; { P p; int a = 0, b = 0; setUp(p, a, b); p.setOnCable(a - 7, true); song = songOf(p); }
    // a new computer: no word about it in the settings
    { auto s = PolyrhythmMIDIEditor::openSettings(); s->removeValue("cableOn"); s->saveIfNeeded(); H::switchState() = -1; }
    // opened while it is on: what that song looks like then. (Opening and playing may tidy up other things.)
    const auto words = [](P& p) { juce::StringArray all; const auto m = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); for (int i = 0; i < x->getNumAttributes(); ++i) all.add(x->getAttributeName(i) + "=" + x->getAttributeValue(i)); return all; };
    const auto differs = [](const juce::StringArray& a, const juce::StringArray& b) { juce::String d; for (auto& s : a) if (!b.contains(s)) d << " -" << s.substring(0, 90); for (auto& s : b) if (!a.contains(s)) d << " +" << s.substring(0, 90); return d; };
    juce::StringArray whenOn, later; { H::switchState() = 1; P p; open(p, song); p.prepareToPlay(48000.0, 480); playFor(p, 0.6); whenOn = words(p); playFor(p, 0.3); later = words(p); H::switchState() = -1; } CHECK(soon([] { return opened == closed; }), "closed");
    const int before = asked.load();
    {   // a song opens without a window
        P p; open(p, song); CHECK(H::switchState() == 0 && p.isOnCable(0) && p.getCableChannel() == 1, "off, and the lane keeps its place"); p.prepareToPlay(48000.0, 480); forget(); const auto out = playFor(p, 0.6); int n = 0; for (auto& m : out) n += (m[2] & 0xf0) == 0xb0 && m[3] == 102 ? 1 : 0; CHECK(n == 0 && !out.empty(), "silent: not to the synth either"); CHECK(asked == before && heard().empty(), "nobody asks for a port");
        p.sendLearn(0); CHECK(p.learnSlot() == -1, "it cannot learn"); CHECK(words(p) == whenOn && words(p).joinIntoString(" ").contains("PnordeCable0=1"), "the song is the same as with PNORDE MIDI CABLE on:" << differs(whenOn, words(p)));
        H::switchState() = 1; CHECK(soon([&] { return p.getCableAnswer() == H::works && lastOf(1, 102) >= 0; }), "switched on: the port, and the newest value"); p.sendLearn(0); CHECK(p.learnSlot() == 0, "it learns"); H::switchState() = 0; CHECK(soon([&] { return opened == closed && p.learnSlot() == -1; }), "switched off: the port goes, LEARN ends"); nap(30); forget(); playFor(p, 0.3); CHECK(heard().empty(), "silent again"); CHECK(words(p) == later, "still the same song:" << differs(later, words(p))); }
    set(-1, true); { P p; open(p, song); CHECK(H::isOn() && soon([&] { return p.getCableAnswer() == H::works; }), "on, and no window needed"); }
    for (int theme : { 0, 1 })
    {
        set(0, false); Rig r(theme); auto& p = r.p; auto& e = *r.editor; const int a = macro(p, 102), b = macro(p, 103); showRow(e, a); e.animationTick(); auto& one = e.cableCC[size_t(a - 7)]; auto& two = e.cableCC[size_t(b - 7)];
        CHECK(!one.isVisible() && e.learnCC[size_t(a - 7)].isVisible(), "no button"); CHECK(e.learnCC[size_t(a - 7)].getTooltip().contains("cog menu"), "LEARN says where it is: " << e.learnCC[size_t(a - 7)].getTooltip());
        CHECK(opened == closed, "no port while it is off");
        e.setCableSwitch(true); CHECK(soon([&] { return opened == closed + 1 && p.getCableAnswer() == H::works; }) && p.getCableChannel() == 0 && !xmlOf(p).contains("Cable"), "the port is there at once, and the song knows nothing of it");
        { Rig second(theme); CHECK(opened == closed + 1 && soon([&] { return second.p.getCableAnswer() == H::works; }), "another window, the same port"); P noWindow; CHECK(noWindow.getCableAnswer() == H::opening, "without a window nothing happens"); }
        e.setCableSwitch(false); CHECK(soon([] { return opened == closed; }), "off: it goes");
        e.setCableSwitch(true); CHECK(one.isVisible() && one.getButtonText() == "TO: SYNTH" && PolyrhythmMIDIEditor::openSettings()->getBoolValue("cableOn", false), "there it is, and it is saved"); CHECK(e.learnCC[size_t(a - 7)].getTooltip().contains("TO: SYNTH"), "LEARN knows it");
        e.saveUserPreference("cableSeen", true); e.cableChosen(a - 7, 2); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "works"); e.animationTick(); CHECK(one.getButtonText() == "CABLE 1", one.getButtonText());
        e.setCableSwitch(false); CHECK(one.isVisible() && one.getButtonText() == "CABLE OFF" && !two.isVisible() && p.isOnCable(a - 7), "only the lane that uses it shows that it is off"); CHECK(soon([] { return opened == closed; }), "no port"); CHECK(juce::GlyphArrangement::getStringWidth(PnordeFonts::ui(12.0f, true), "CABLE OFF") * 0.72f <= float(one.getWidth()) - 6.0f, "the text fits");
        if (pictures.isNotEmpty()) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile("off_" + juce::String(theme) + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); }
        auto menu = e.cableMenu(a - 7); bool there = false, ticked = false; juce::String text; item(menu, 6, there, ticked, text); CHECK(there, "the menu offers the switch"); e.cableChosen(a - 7, 6); CHECK(H::isOn() && two.isVisible(), "on again"); menu = e.cableMenu(a - 7); there = false; item(menu, 6, there, ticked, text); CHECK(!there, "and no longer");
        e.setCableSwitch(false); e.cableChosen(a - 7, 1); e.animationTick(); CHECK(!one.isVisible(), "to the synth: the button goes");
        e.openPreferencesPanel(); if (pictures.isNotEmpty()) { const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile("prefs_" + juce::String(theme) + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); }
        std::function<juce::ToggleButton*(juce::Component&)> find = [&](juce::Component& c) -> juce::ToggleButton* { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<juce::ToggleButton*>(k); t != nullptr && t->getButtonText().startsWith("PNORDE MIDI CABLE")) return t; if (auto* t = find(*k)) return t; } return nullptr; };
        auto* t = find(e); CHECK(t != nullptr, "in the preferences, too"); if (t != nullptr) { CHECK(!t->getToggleState(), "off"); t->setToggleState(true, juce::dontSendNotification); t->onClick(); CHECK(H::isOn(), "switched on there"); } e.dismissContainedPanel();
    }
    set(1, true);
}
// ---- g ---------------------------------------------------------------------------------------------------------------
static std::vector<std::vector<int>> plainBytes(const Bytes& b) { std::vector<std::vector<int>> v; for (auto& m : b) { std::vector<int> x(m.begin() + 2, m.begin() + 5); const int kind = x[0] & 0xf0; if (kind == 0xc0 || kind == 0xd0) x.pop_back(); v.push_back(x); } return v; }
static std::vector<std::vector<int>> portBytes() { std::vector<std::vector<int>> v; for (auto& s : heard()) v.push_back(s.bytes); return v; }
static int hanging(const std::vector<std::vector<int>>& all) { std::map<int, bool> down; for (auto& m : all) { const int kind = m[0] & 0xf0, key = (m[0] & 15) * 128 + m[1]; if (kind == 0x90 && m[2] > 0) down[key] = true; else if (kind == 0x80 || kind == 0x90) down[key] = false; } int n = 0; for (auto& d : down) n += d.second ? 1 : 0; return n; }
static int notesIn(const std::vector<std::vector<int>>& all, int channel = 0) { int n = 0; for (auto& m : all) n += (m[0] & 0xf0) == 0x90 && m[2] > 0 && (channel == 0 || (m[0] & 15) + 1 == channel) ? 1 : 0; return n; }
static int kindBit(const std::vector<int>& m) { std::uint8_t d[3] { std::uint8_t(m[0]), std::uint8_t(m[1]), std::uint8_t(m.size() > 2 ? m[2] : 0) }; return H::kindOf(d, int(m.size())); }
static juce::String firstDifference(const std::vector<std::vector<int>>& a, const std::vector<std::vector<int>>& b) { size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i; juce::String s = ", from number " + juce::String(int(i)) + ":"; for (auto* v : { &a, &b }) { s << " |"; for (size_t k = i; k < std::min(i + 4, v->size()); ++k) { s << " ("; for (int x : (*v)[k]) s << x << " "; s << ")"; } } return s; }
static void rich(P& p) { p.prepareToPlay(48000.0, 480); plain(p, 1, 60); macro(p, 102); for (int i = 0; i < 128; ++i) { p.setLaneValue(7, i, i * 7 % 100); p.setLaneValue(5, i, i % 3 == 0 ? 80 : 0); p.setLaneValue(6, i, i * 3 % 100); } }
// A DAW whose transport stands still, for so long. Here everything finds its way.
static std::vector<std::vector<int>> still(P& p, int ms = 60) { FakePlayHead head; p.setPlayHead(&head); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::vector<std::vector<int>> out; for (int i = 0; i < ms / 10 + 3; ++i) { midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) out.push_back({ m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 }); nap(10); } p.setPlayHead(nullptr); return out; }
// Plays in real time; at `when` seconds something happens. Returns what the DAW got.
static std::vector<std::vector<int>> playAnd(P& p, double seconds, double when, const std::function<void()>& happens)
{
    FakePlayHead head; p.setPlayHead(&head); head.info.setBpm(120.0); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::vector<std::vector<int>> out; const double begin = now(); bool done = false;
    p.requestSequenceReset(); for (int i = 0; i < seconds * 100; ++i) { if (!done && i >= when * 100) { done = true; happens(); } head.info.setIsPlaying(true); head.info.setPpqPosition(i * 480 / 24000.0); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) out.push_back({ m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 }); while (now() < begin + (i + 1) * 10.0) nap(1); }
    for (int i = 0; i < 3; ++i) { head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) out.push_back({ m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0 }); nap(10); } p.setPlayHead(nullptr); return out;
}
static void theMusic()
{
    P q; rich(q); const auto usual = plainBytes(playFor(q, 2.0, -1, false)); std::map<int, int> kinds; for (auto& m : usual) ++kinds[kindBit(m)]; CHECK(kinds[H::notes] > 20 && kinds[H::bends] > 5 && kinds[H::pressure] > 5 && kinds[H::controllers] > 5, "the song has all four: " << kinds[1] << " " << kinds[2] << " " << kinds[4] << " " << kinds[8]);
    for (int what : { int(H::everything), 1, 2, 4, 8, 5 })
    {   // what is ticked goes to the cable, the rest to the DAW. Together it is what the DAW would get without a cable, message for message
        P p; rich(p); p.setCablePasses(what); CHECK(p.getCableChannel() == 1 && soon([&] { return p.getCableAnswer() == H::works; }), "open"); still(p); forget();
        const auto daw = plainBytes(playFor(p, 2.0)); nap(60); const auto cable = portBytes(); std::vector<std::vector<int>> wantCable, wantDaw; for (auto& m : usual) { const int k = kindBit(m); if (k == H::emergency || (k & what) != 0) wantCable.push_back(m); if ((k == H::emergency && what != H::everything) || (k != H::emergency && (k & what) == 0)) wantDaw.push_back(m); }
        CHECK(cable == wantCable, what << ": the cable: " << cable.size() << " of " << wantCable.size() << firstDifference(cable, wantCable)); CHECK(daw == wantDaw, what << ": the DAW: " << daw.size() << " of " << wantDaw.size()); CHECK(hanging(cable) == 0 && hanging(daw) == 0, "nothing hangs");
    }
    {   // in time? 1/16 at 120 BPM = 125 ms
        P p; rich(p); p.setCablePasses(H::everything); soon([&] { return p.getCableAnswer() == H::works; }); still(p); forget(); playFor(p, 2.0); nap(60); std::vector<double> at; for (auto& s : heard()) if ((s.bytes[0] & 0xf0) == 0x90 && s.value > 0) at.push_back(s.at); double worst = 0.0, sum = 0.0; for (size_t i = 1; i < at.size(); ++i) { const double off = std::abs(at[i] - at[0] - 125.0 * std::round((at[i] - at[0]) / 125.0)); worst = std::max(worst, off); sum += off; } std::cout << "timing: " << sum / double(std::max<size_t>(1, at.size() - 1)) << " ms on average, at worst " << worst << " ms, " << at.size() << " notes\n"; CHECK(at.size() >= 14 && sum / double(at.size()) < 8.0, "in time");
    }
    {   // the DAW leads, wherever the notes go: its tempo, a tempo that changes, a jump, a loop, STOP and PLAY again
        const auto led = [](P& p, bool real) { FakePlayHead head; p.setPlayHead(&head); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::vector<std::vector<int>> out; double beat = 0.0; const double begin = now(); p.requestSequenceReset();
            for (int i = 0; i < 300; ++i) { const double bpm = i < 80 ? 87.0 : i < 160 ? 87.0 + (i - 80) : 173.5; const bool plays = i < 200 || i >= 230; if (i == 120) beat = 8.0; if (i == 180) beat = 1.0; if (i == 230) beat = 3.5; head.info.setBpm(bpm); head.info.setIsPlaying(plays); head.info.setPpqPosition(beat); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { std::vector<int> x { m.data[0], m.data[1] }; if (m.numBytes > 2) x.push_back(m.data[2]); out.push_back(x); if (!real) { x.push_back(i * 480 + m.samplePosition); } } if (plays) beat += 480.0 * bpm / 60.0 / 48000.0; if (real) while (now() < begin + (i + 1) * 10.0) nap(1); }
            head.info.setIsPlaying(false); midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) { std::vector<int> x { m.data[0], m.data[1] }; if (m.numBytes > 2) x.push_back(m.data[2]); out.push_back(x); } p.setPlayHead(nullptr); return out; };
        P d, p; rich(d); rich(p); still(d); const auto usual2 = led(d, false); p.setCablePasses(H::everything); soon([&] { return p.getCableAnswer() == H::works; }); still(p); forget(); const double begin = now(); const auto daw = led(p, true); nap(60); const auto cable = portBytes(); CHECK(cable == usual2 && daw.empty(), "led by the DAW: " << cable.size() << " of " << usual2.size() << firstDifference(cable, usual2)); CHECK(notesIn(cable) > 20 && hanging(cable) == 0, notesIn(cable) << " notes");
        // at 87 BPM 1/16 is 172.4 ms, at 173.5 BPM 86.5 ms; and while the DAW stands still, nothing plays
        std::vector<double> slow, fast; int stopped = 0; for (auto& s : heard()) if ((s.bytes[0] & 0xf0) == 0x90 && s.value > 0) { const double t = s.at - begin; if (t < 790.0) slow.push_back(t); if (t > 2400.0 && t < 2990.0) fast.push_back(t); if (t > 2030.0 && t < 2290.0) ++stopped; } const auto gap = [](const std::vector<double>& v) { return v.size() < 2 ? 0.0 : (v.back() - v.front()) / double(v.size() - 1); }; std::cout << "the DAW leads: 1/16 every " << gap(slow) << " ms at 87 BPM, every " << gap(fast) << " ms at 173.5 BPM\n"; CHECK(std::abs(gap(slow) - 172.4) < 6.0 && std::abs(gap(fast) - 86.5) < 4.0, "its tempo"); CHECK(stopped == 0, "STOP means stop: " << stopped); }
    // something changes in the middle of a note: both sides end quiet, and it goes on over there
    struct Case { const char* name; int before, after; std::function<void(P&)> change; };
    const std::vector<Case> cases {
        { "ticked while it plays", 0, H::everything, [](P& p) { p.setCablePasses(H::everything); } },
        { "no longer ticked", H::everything, 0, [](P& p) { p.setCablePasses(0); } },
        { "only the notes", H::everything, H::notes, [](P& p) { p.setCablePasses(H::notes); } },
        { "switched off in the settings", H::everything, 0, [](P&) { H::switchState() = 0; } },
        { "an export begins", H::everything, 0, [](P& p) { p.setNonRealtime(true); } },
        { "another channel", H::everything, H::everything, [](P& p) { p.setCableChannel(9); } },
        { "the port is opened again", H::everything, H::everything, [](P& p) { p.setCablePort("another one"); } },
        { "the audio stops and starts", H::everything, H::everything, [](P& p) { p.releaseResources(); } },
        { "LEARN", H::everything, H::everything, [](P& p) { p.setOnCable(0, true); p.sendLearn(0); } } };
    for (auto& c : cases)
    {
        H::switchState() = 1; P p; rich(p); for (int i = 0; i < 128; ++i) p.setLaneValue(3, i, 100); p.setCablePasses(c.before); if (c.before) soon([&] { return p.getCableAnswer() == H::works; }); still(p); forget();
        size_t cut = 0; const auto daw = playAnd(p, 1.6, 0.56, [&] { cut = heard().size(); c.change(p); }); nap(150); const auto cable = portBytes(); CHECK(hanging(cable) == 0, c.name << ": " << hanging(cable) << " hang on the cable"); CHECK(hanging(daw) == 0, c.name << ": " << hanging(daw) << " hang in the DAW");
        const std::vector<std::vector<int>> later(cable.begin() + long(std::min(cut, cable.size())), cable.end());
        if (juce::String(c.name) == "LEARN") { int n = 0; for (auto& m : later) { if ((m[0] & 0xf0) == 0xb0 && m[1] == 102) { ++n; continue; } CHECK(n == 0 || n >= PnordeLearn::values, "LEARN: something else came: " << m[0] << " " << m[1]); } CHECK(n >= PnordeLearn::values && notesIn(later) >= 2, "LEARN speaks, then the music is back: " << n << ", " << notesIn(later)); continue; }
        if (c.after == H::everything) CHECK(notesIn(later) >= 5, c.name << ": it goes on, " << notesIn(later)); else if (c.after == 0) CHECK(notesIn(daw) >= 5 && notesIn(later) <= 1, c.name << ": the DAW goes on, " << notesIn(daw) << ", " << notesIn(later));
        if (juce::String(c.name) == "another channel") CHECK(notesIn(later, 9) >= 5, "on channel 9");
    }
    H::switchState() = 1;
    {   // PNORDE is taken out in the middle of a note; another one stays
        P stays; rich(stays); stays.setCablePasses(H::everything); soon([&] { return stays.getCableAnswer() == H::works; }); still(stays); forget(); auto goes = std::make_unique<P>(); rich(*goes); for (int i = 0; i < 128; ++i) goes->setLaneValue(3, i, 100); goes->setCablePasses(H::everything); CHECK(goes->getCableChannel() == 2, "channel 2"); still(*goes);
        FakePlayHead head; goes->setPlayHead(&head); head.info.setBpm(120.0); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 30; ++i) { head.info.setIsPlaying(true); head.info.setPpqPosition(i * 480 / 24000.0); midi.clear(); goes->processBlock(audio, midi); nap(5); } nap(60); CHECK(notesIn(portBytes(), 2) >= 1, "it plays on its own channel"); goes.reset(); nap(60); CHECK(hanging(portBytes()) == 0, "its notes end"); }
    {   // the last one goes, too
        auto p = std::make_unique<P>(); rich(*p); p->setCablePasses(H::everything); soon([&] { return p->getCableAnswer() == H::works; }); still(*p); forget(); FakePlayHead head; p->setPlayHead(&head); head.info.setBpm(120.0); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int i = 0; i < 14; ++i) { head.info.setIsPlaying(true); head.info.setPpqPosition(i * 480 / 24000.0); midi.clear(); p->processBlock(audio, midi); nap(10); } CHECK(notesIn(portBytes()) >= 1, "it plays"); p.reset(); CHECK(hanging(portBytes()) == 0, "the port goes, and no note hangs"); }
    {   // two hold the same key on the same channel: it goes up with the last one. A queue that runs over ends everything
        auto hub = H::Hub::get(); auto* a = hub->join(3, true); auto* b = hub->join(3, true); soon([&] { return hub->isOpen(); }); forget(); const std::uint8_t on[] { 0x90, 60, 99 }, off[] { 0x80, 60, 0 }; a->message(on, 3, now(), 0); b->message(on, 3, now(), 0); nap(40); a->message(off, 3, now(), 0); nap(40); CHECK(hanging(portBytes()) == 1, "b still holds it"); b->message(off, 3, now(), 0); nap(40); CHECK(hanging(portBytes()) == 0 && notesIn(portBytes(), 3) == 2, "now it goes up");
        a->message(on, 3, now(), 0); nap(40); for (int i = 0; i < 5000; ++i) a->send(102, i & 127, now() + 300.0); nap(600); CHECK(hanging(portBytes()) == 0, "an overflow: no note hangs"); hub->leave(a); hub->leave(b); }
    {   // MPE has a channel for every note: they stay. And without a port nothing is lost
        P p; rich(p); p.setOutputMode(PnordeTuningOutput::mpe); P m; rich(m); m.setOutputMode(PnordeTuningOutput::mpe); const auto same = plainBytes(playFor(m, 1.0, -1, false)); p.setCableChannel(5); p.setCablePasses(H::everything); soon([&] { return p.getCableAnswer() == H::works; }); still(p); forget(); playFor(p, 1.0); nap(60); CHECK(portBytes() == same, "MPE, as it is");
        answerNow = H::usedElsewhere; P n; rich(n); n.setCablePasses(H::everything); n.setCablePort("x"); soon([&] { return n.getCableAnswer() == H::usedElsewhere; }); still(n); const auto daw = plainBytes(playFor(n, 2.0, -1, false)); CHECK(daw == usual, "no port: the DAW gets everything, as always: " << daw.size()); answerNow = H::works; }
    {   // songs
        P p; rich(p); CHECK(!xmlOf(p).contains("Cable"), "nothing of it in a song without it"); const auto plainSong = songOf(p); p.setCablePasses(H::notes | H::bends); const auto song = songOf(p); P r; open(r, song); CHECK(r.getCablePasses() == 3, "saved"); CHECK(r.loadValidatedState(plainSong.getData(), int(plainSong.getSize())) && r.getCablePasses() == 3, "UNDO and presets leave it alone"); open(r, plainSong); CHECK(r.getCablePasses() == 0, "another song has its own");
        for (const char* damaged : { "-1", "99999", "abc" }) { auto x = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize())); x->setAttribute("PnordeCablePasses", damaged); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); P d; open(d, m); CHECK(d.getCablePasses() >= 0 && d.getCablePasses() <= 15, "damaged"); }
        const int ports = opened.load(); const auto clip = p.renderSequence(2, 0); P w; rich(w); const auto without = w.renderSequence(2, 0); CHECK(clip.events.size() == without.events.size() && !clip.events.empty() && opened == ports, "DRAG: the clip has everything"); }
}
// ---- h ---------------------------------------------------------------------------------------------------------------
static void theSettings(const juce::String& pictures)
{
    const auto picture = [&](PolyrhythmMIDIEditor& e, const juce::String& name) { if (pictures.isEmpty()) return; const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile(name + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); };
    for (int theme : { 0, 1 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; e.setCableSwitch(false); e.saveUserPreference("cableMusicSeen", false); bool there = false, ticked = false; juce::String text;
        const auto has = [&](int id) { auto m = e.cableSettingsMenu(); there = ticked = false; item(m, id, there, ticked, text); return there; };
        CHECK(has(7) && !ticked && !has(11) && !has(100), "off: one thing to click"); CHECK(e.midiOutputIds.indexOf(H::portName()) < 0, "not in MIDI OUT"); e.cableChosen(-1, 7); CHECK(H::isOn() && has(7) && ticked && has(11) && !ticked && has(10) && !ticked, "on: the list"); CHECK(e.midiOutputIds[1] == H::portName() && e.midiOutputSelect.getSelectedId() == 1, "in MIDI OUT, not chosen");
        e.cableChosen(-1, 11); CHECK(p.getCablePasses() == H::notes && has(11) && ticked, "notes"); CHECK(e.noticeOpen(), "the first time it says how"); picture(e, "music_" + juce::String(theme)); e.notice->setVisible(false); e.cableChosen(-1, 11); CHECK(p.getCablePasses() == 0, "off again"); for (int i = 0; i < 4; ++i) { e.cableChosen(-1, 11 + i); CHECK(p.getCablePasses() == (2 << i) - 1, "one after the other"); } CHECK(!e.noticeOpen(), "once is enough"); CHECK(has(10) && ticked && e.midiOutputSelect.getSelectedId() == 2 && e.midiOutputSelect.getText() == H::portName(), "all four = EVERYTHING, and MIDI OUT says so"); picture(e, "everything_" + juce::String(theme));
        e.midiOutputSelect.setSelectedId(1, juce::sendNotificationSync); CHECK(p.getCablePasses() == 0 && e.midiOutputSelect.getSelectedId() == 1, "MIDI OUT: the DAW again"); e.midiOutputSelect.setSelectedId(2, juce::sendNotificationSync); CHECK(p.getCablePasses() == H::everything && e.midiOutputSelect.getSelectedId() == 2, "MIDI OUT: the cable"); CHECK(e.cableChannelButton.isVisible() && e.cableChannelButton.getButtonText() == "CH 1", "its channel stands beside it: " << e.cableChannelButton.getButtonText()); e.cableChosen(-1, 106); CHECK(p.getCableChannel() == 6 && p.isCableChannelPicked() && e.cableChannelButton.getButtonText() == "CH 6" && e.midiOutputSelect.getSelectedId() == 2 && p.getCablePasses() == H::everything, "channel 6, and it is still the cable"); { auto m = e.cableChannelMenu(100); bool there = false, six = false; juce::String label; item(m, 106, there, six, label); CHECK(there && six, "ticked"); } e.cableChosen(-1, 100); CHECK(p.getCableChannel() == 1 && !p.isCableChannelPicked() && e.cableChannelButton.getButtonText() == "CH 1", "the next free one"); e.cableChosen(-1, 10); CHECK(p.getCablePasses() == 0 && e.midiOutputSelect.getSelectedId() == 1, "EVERYTHING off");
        CHECK(has(15) && !ticked && text.contains("none"), "no MACRO lanes: " << text); const int a = macro(p, 102), b = macro(p, 103); showRow(e, a); e.saveUserPreference("cableSeen", true); e.cableChosen(a - 7, 2); CHECK(has(15) && !ticked && text.contains("1 of 2"), text); e.cableChosen(-1, 15); CHECK(p.isOnCable(a - 7) && p.isOnCable(b - 7) && has(15) && ticked, "all of them"); e.undoEdit(); CHECK(p.isOnCable(a - 7) && !p.isOnCable(b - 7), "UNDO"); e.cableChosen(-1, 15); e.cableChosen(-1, 15); CHECK(!p.isOnCable(a - 7) && !p.isOnCable(b - 7), "none"); e.cableChosen(-1, 14); CHECK(has(15) && ticked, "with the controllers they go along"); e.cableChosen(-1, 14);
        e.cableChosen(-1, 8); CHECK(e.noticeOpen(), "how to play a synth"); e.notice->setVisible(false);
        PolyrhythmMIDIEditor::rawForTests = true; CHECK(e.needsRawPort(), "REAPER on Linux does not see our port"); e.cableChosen(-1, 5); CHECK(e.noticeOpen(), "so it says what to do"); picture(e, "raw_" + juce::String(theme)); e.notice->setVisible(false); p.setCablePort("VirMIDI 1-0"); CHECK(!e.needsRawPort(), "with this one it does"); p.setCablePort({}); PolyrhythmMIDIEditor::rawForTests = false; CHECK(!e.needsRawPort(), "everywhere else");
        answerNow = H::usedElsewhere; e.cableChosen(a - 7, 2); p.setCablePort("away"); CHECK(soon([&] { return p.getCableAnswer() == H::usedElsewhere; }) && has(16), "no port: it says why"); e.cableChosen(-1, 16); CHECK(e.noticeOpen(), "here"); e.notice->setVisible(false); answerNow = H::works;
        e.cableChosen(-1, 10); e.setCableSwitch(false); CHECK(e.midiOutputSelect.getSelectedId() == 1 && p.getCablePasses() == H::everything, "switched off: MIDI OUT is the DAW, and the song keeps what you ticked"); e.setCableSwitch(true); CHECK(e.midiOutputSelect.getSelectedId() == 2, "and on");
    }
}
// ---- i ---------------------------------------------------------------------------------------------------------------
// The channel of every note, in order: "3153".
static std::string channelsOf(const std::vector<std::vector<int>>& all, size_t most = 1000) { std::string s; for (auto& m : all) if ((m[0] & 0xf0) == 0x90 && m[2] > 0 && s.size() < most) s += "0123456789abcdefg"[(m[0] & 15) + 1]; return s; }
static std::string again(const std::string& what, size_t length) { std::string s; while (s.size() < length) s += what; return s.substr(0, length); }
static int channelLane(P& p, std::initializer_list<int> steps) { const int row = p.addOptionalLane(int(PnordeLane::Type::midiChannel)); p.setLaneLength(row, int(steps.size())); p.setLaneDivision(row, 1); p.setLaneTiming(row, 0); p.setLaneSwing(row, 50); p.setLaneDirection(row, 0); p.setLaneStartStep(row, 0); int i = 0; for (int v : steps) { p.setCellProbability(row, i, 100); p.setLaneValue(row, i++, v); } return row; }
static void onTheCable(P& p, int channel, int what) { p.setCableChannel(channel); p.setCablePasses(what); CHECK(soon([&] { return p.getCableAnswer() == H::works; }) && p.getCableChannel() == channel, "on channel " << channel); still(p); forget(); }
static void pickedChannels()
{
    std::vector<std::vector<int>> keys; { P q; rich(q); channelLane(q, { 0, 1, 5, 3 }); const auto usual = plainBytes(playFor(q, 2.0, -1, false)); CHECK(channelsOf(usual) == again("1153", channelsOf(usual).size()), "to the DAW as always: " << channelsOf(usual)); for (auto& m : usual) if ((m[0] & 0xf0) == 0x90 && m[2] > 0) keys.push_back({ m[1], m[2] }); }
    for (int mine : { 1, 3, 5, 9 })
    {   // D = this PNORDE, a number = that channel. Also when it is the usual one (1), and when it is the one of this PNORDE
        P p; rich(p); channelLane(p, { 0, 1, 5, 3 }); onTheCable(p, mine, H::everything); const auto daw = playFor(p, 2.0); nap(60); const auto cable = portBytes(); const auto heardOn = channelsOf(cable); CHECK(heardOn == again(std::string(1, char('0' + mine)) + "153", heardOn.size()) && heardOn.size() >= 14, "cable " << mine << ": " << heardOn); CHECK(hanging(cable) == 0 && daw.empty(), "every note ends, the DAW gets nothing");
        std::vector<std::vector<int>> got; for (auto& m : cable) if ((m[0] & 0xf0) == 0x90 && m[2] > 0) got.push_back({ m[1], m[2] }); CHECK(got == keys, "the same notes as always");
        // what belongs to a note goes where the note goes: controllers of a MACRO lane that is set to SYNTH, bends, aftertouch
        int at = 0, others = 0; std::set<int> where; for (size_t k = 0; k < cable.size(); ++k) { const auto& m = cable[k]; const int ch = (m[0] & 15) + 1; if ((m[0] & 0xf0) == 0x90 && m[2] > 0) at = ch; else if ((m[0] & 0xf0) == 0xb0 && m[1] == 102) { int next = 0; for (size_t j = k; j < cable.size() && next == 0; ++j) if ((cable[j][0] & 0xf0) == 0x90 && cable[j][2] > 0) next = (cable[j][0] & 15) + 1; where.insert(ch); others += ch != at && ch != next && ch != mine ? 1 : 0;      // (between two notes it goes to the usual channel, as always)
             } } CHECK(where.size() == (mine == 1 || mine == 5 || mine == 3 ? 3u : 4u), "the macro goes along: " << where.size() << " channels"); CHECK(others == 0, others << " controllers beside their note");
    }
    {   // a MACRO lane on the cable stays on the channel of this PNORDE: the knob you mapped keeps moving
        P p; rich(p); channelLane(p, { 1, 5 }); p.setOnCable(0, true); onTheCable(p, 3, H::everything); playFor(p, 1.0); nap(60); int cc = 0; for (auto& m : portBytes()) if ((m[0] & 0xf0) == 0xb0 && m[1] == 102) { ++cc; CHECK((m[0] & 15) + 1 == 3, "the macro left its channel: " << (m[0] & 15) + 1); } CHECK(cc >= 5 && channelsOf(portBytes(), 6) == "151515", cc << " " << channelsOf(portBytes(), 6)); }
    {   // only the notes: the DAW gets the rest on the channels it knows. And without notes on the cable they are as always
        P p; rich(p); channelLane(p, { 0, 1, 5 }); onTheCable(p, 3, H::notes); auto daw = plainBytes(playFor(p, 1.0)); nap(60); CHECK(channelsOf(portBytes(), 6) == "315315", channelsOf(portBytes(), 6)); int wrong = 0; for (auto& m : daw) wrong += (m[0] & 15) + 1 != 1 && (m[0] & 15) + 1 != 5 && !(m[1] >= 120 && (m[0] & 0xf0) == 0xb0) ? 1 : 0; CHECK(wrong == 0 && !daw.empty() && notesIn(daw) == 0, wrong << " strange channels in the DAW");
        p.setCablePasses(H::bends | H::controllers); still(p); forget(); daw = plainBytes(playFor(p, 1.0)); nap(60); CHECK(channelsOf(daw, 6) == "115115", channelsOf(daw, 6)); CHECK(notesIn(portBytes()) == 0 && hanging(daw) == 0, "no notes there"); }
    {   // another usual channel
        P p; rich(p); p.setDefaultMidiChannel(7); channelLane(p, { 0, 7, 1, 3 }); onTheCable(p, 3, H::everything); playFor(p, 1.0); nap(60); CHECK(channelsOf(portBytes(), 8) == "37133713", channelsOf(portBytes(), 8)); }
    {   // MPE has no such lane
        P p; rich(p); channelLane(p, { 1, 5 }); p.setOutputMode(PnordeTuningOutput::mpe); onTheCable(p, 3, H::everything); playFor(p, 1.0); nap(60); CHECK(channelsOf(portBytes(), 4) == "2222" && hanging(portBytes()) == 0, channelsOf(portBytes(), 4)); }
    {   // the bass on 1 and the chords on 1 or 5, beside a melody on D
        for (int chords : { 0, 1, 5 })
        {
            P p; rich(p); p.setBassOn(true); p.setBassLength(4); p.setBassDivision(3); { PnordeBassLines::Wish w; w.idea = 3; PnordeBassLines::Song song; const auto lane = PnordeBassLines::write(song, w).lane; for (int i = 0; i < 16; ++i) p.setBassCell(i, lane.cells[size_t(i)]); p.setBassLength(lane.length); } p.setBassChannel(1);
            p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(1); p.setChordLaneDivision(3); std::array<int, P::maxChordNotes> notes {}; notes[0] = 40; notes[1] = 64; notes[2] = 67; p.setChordNotes(0, notes, 3); p.setChordChannel(chords);
            onTheCable(p, 3, H::everything); playFor(p, 2.0); nap(80); const auto cable = portBytes(); std::map<int, int> n; for (auto& m : cable) if ((m[0] & 0xf0) == 0x90 && m[2] > 0) ++n[(m[0] & 15) + 1]; int chordNotes = 0; for (auto& m : cable) chordNotes += (m[0] & 0xf0) == 0x90 && m[2] > 0 && m[1] == 67 && (m[0] & 15) + 1 == (chords == 0 ? 3 : chords) ? 1 : 0;
            CHECK(n[1] > 0 && n[3] > 0 && chordNotes > 0 && hanging(cable) == 0 && n.size() == (chords == 5 ? 3u : 2u), "chords " << chords << ": " << n[1] << " on 1, " << n[3] << " on 3, " << n[5] << " on 5, chord " << chordNotes << ", hang " << hanging(cable));
        }
    }
    // something changes while a note sounds that you sent somewhere: nothing hangs, and it goes on in the right place
    struct Case { const char* name; std::function<void(P&)> change; std::string later; bool dawToo; }; int laneRow = -1;
    const std::vector<Case> cases {
        { "another channel for this PNORDE", [](P& p) { p.setCableChannel(9); }, "19", false }, { "the usual channel of all", [](P& p) { p.setCableChannel(1); }, "1", false }, { "its own number", [](P& p) { p.setCableChannel(5); }, "15", false },
        { "the usual channel changes", [](P& p) { p.setDefaultMidiChannel(7); }, "13", false }, { "it becomes the same", [](P& p) { p.setDefaultMidiChannel(3); }, "13", false }, { "the lane is muted", [&](P& p) { p.setLaneMuted(laneRow, true); }, "3", false },
        { "MPE", [](P& p) { p.setOutputMode(PnordeTuningOutput::mpe); }, "2", false }, { "only the bends", [](P& p) { p.setCablePasses(H::bends); }, "1", true }, { "off", [](P&) { H::switchState() = 0; }, "1", true }, { "an export", [](P& p) { p.setNonRealtime(true); }, "1", true } };
    for (auto& c : cases) for (double when : { 0.56, 0.70 })      // once in a step that says D, once in one that says 1
    {
        H::switchState() = 1; P p; rich(p); for (int i = 0; i < 128; ++i) { p.setLaneValue(3, i, 100); p.setLaneValue(5, i, 0); } laneRow = channelLane(p, { 0, 1 }); onTheCable(p, 3, H::everything); size_t cut = 0; const auto daw = playAnd(p, 1.4, when, [&] { cut = heard().size(); c.change(p); }); nap(150); const auto cable = portBytes(); CHECK(hanging(cable) == 0 && hanging(daw) == 0, c.name << " at " << when << ": hang " << hanging(cable) << " " << hanging(daw));
        std::set<char> on; const auto all = c.dawToo ? daw : std::vector<std::vector<int>>(cable.begin() + long(std::min(cut, cable.size())), cable.end()); auto s = channelsOf(all); if (!c.dawToo && s.size() > 1) s = s.substr(1); for (char x : s) on.insert(x); CHECK(s.size() >= 3 && std::string(on.begin(), on.end()) == c.later, c.name << " at " << when << ": " << s);
    }
    H::switchState() = 1;
}
// ---- k ---------------------------------------------------------------------------------------------------------------
static void defaults(const juce::String& pictures)
{
    const auto pref = [](const char* name, const juce::var& v) { auto s = PolyrhythmMIDIEditor::openSettings(); s->setValue(name, v); s->saveIfNeeded(); };
    const auto like = [&](const juce::var& out, const juce::var& channel, const juce::var& way, bool on = true) { pref("defaultMidiOut", out); pref("defaultCableChannel", channel); pref("defaultMacroWay", way); pref("cableOn", on); H::switchState() = on ? 1 : 0; };
    using Window = std::unique_ptr<PolyrhythmMIDIEditor>; const auto window = [](P& p) { return Window(dynamic_cast<PolyrhythmMIDIEditor*>(p.createEditor())); };
    const auto newLane = [](PolyrhythmMIDIEditor& e, P& p) { const int row = p.addOptionalLane(0); e.startMacroLane(row); return p.isOnCable(row - 7); };
    const auto shot = [&](PolyrhythmMIDIEditor& e, const juce::String& name) { if (pictures.isEmpty()) return; const auto image = e.createComponentSnapshot(e.getLocalBounds()); juce::FileOutputStream f(juce::File(pictures).getChildFile(name + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(image, f); };
    juce::MemoryBlock plainSong; { P p; plainSong = songOf(p); }
    { P p; auto e = window(p); CHECK(p.getCablePasses() == 0 && p.getMidiOutputIdentifier().isEmpty() && !p.isCableChannelPicked() && !newLane(*e, p) && !xmlOf(p).contains("PnordeCablePasses"), "without a wish: as ever"); CHECK(e->cableChannelButton.isVisible() && e->cableChannelButton.getButtonText() == "CH -", "no channel yet"); }
    like(H::portName(), 5, 2);
    {
        P p; auto e = window(p); CHECK(p.getCablePasses() == H::everything && p.getCableChannel() == 5 && p.isCableChannelPicked() && e->midiOutputSelect.getSelectedId() == 2, "a new one: the cable, channel " << p.getCableChannel()); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "it works");
        const auto a = e->midiOutputSelect.getBounds(), c = e->cableChannelButton.getBounds(), r = e->refreshMidiOutputs.getBounds(); CHECK(c.getX() >= a.getRight() && c.getRight() <= r.getX() && c.getY() == a.getY() && c.getX() - a.getRight() < 8 && e->cableChannelButton.getButtonText() == "CH 5", "right beside MIDI OUT: " << a.toString() << " / " << c.toString() << " / " << r.toString());
        CHECK(newLane(*e, p), "+ ADD LANE: to the cable"); const int row = p.addOptionalLane(int(PnordeLane::Type::pan)); CHECK(row >= 7 && !p.isOnCable(row - 7), "a PAN lane"); e->laneTypeSelect[size_t(row - 7)].setSelectedId(1, juce::sendNotificationSync); CHECK(p.isOnCable(row - 7), "it becomes a MACRO lane: to the cable");
        shot(*e, "footer_wide"); e->setSize(PnordeLayout::minWidth, 768); CHECK(e->cableChannelButton.getWidth() >= 44 && !e->cableChannelButton.getBounds().intersects(e->refreshMidiOutputs.getBounds()), "a small window"); shot(*e, "footer_small");
        { P q; auto f = window(q); CHECK(q.getCableChannel() == 5, "a second one: the same channel, as you wished"); auto m = f->cableChannelMenu(100); juce::String words; bool there = false, ticked = false; item(m, 105, there, ticked, words); CHECK(ticked && words.contains("another PNORDE"), "and it says so: " << words); }
        // you change your mind, close the window and open it again: nothing comes back
        e->midiOutputSelect.setSelectedId(1, juce::sendNotificationSync); e->cableChosen(-1, 100); p.setThemeIndex(4); p.setVisibleColumns(24); e = nullptr; e = window(p); CHECK(p.getCablePasses() == 0 && !p.isCableChannelPicked() && e->midiOutputSelect.getSelectedId() == 1, "the wish counts once"); CHECK(p.getVisibleColumns() == 24 && p.getThemeIndex() == 4, "like the columns and the theme: " << p.getVisibleColumns() << ", " << p.getThemeIndex());
    }
    { P p; open(p, plainSong); auto e = window(p); CHECK(p.getCablePasses() == 0 && !p.isCableChannelPicked() && !xmlOf(p).contains("PnordeCablePasses"), "a song keeps what it has"); }
    { P p; p.setCableChannel(3); p.setCablePasses(H::notes); const auto song = songOf(p); P q; open(q, song); auto e = window(q); CHECK(q.getCableChannel() == 3 && q.getCablePasses() == H::notes, "and its channel: " << q.getCableChannel()); }
    like(H::portName(), 0, 2); { P p, q; auto e = window(p), f = window(q); CHECK(p.getCableChannel() == 1 && q.getCableChannel() == 2 && !q.isCableChannelPicked(), "the next free one: " << p.getCableChannel() << ", " << q.getCableChannel()); }
    like(H::portName(), 5, 2, false); { P p; auto e = window(p); CHECK(p.getCablePasses() == 0 && !p.isCableChannelPicked() && !newLane(*e, p) && !e->cableChannelButton.isVisible() && e->midiOutputSelect.getSelectedId() == 1, "the cable is off: the DAW and the synth");
        const int wide = e->midiOutputSelect.getWidth(); e->setCableSwitch(true); e->animationTick(); CHECK(e->cableChannelButton.isVisible() && !e->cableChannelButton.getBounds().isEmpty() && p.getCablePasses() == 0, "switched on: the button comes, the notes stay where they are"); e->setCableSwitch(false); e->animationTick(); CHECK(!e->cableChannelButton.isVisible() && e->midiOutputSelect.getWidth() == wide, "and goes"); }
    for (const char* damaged : { "abc", "-3", "999", "" }) { like("there is no such port", damaged, damaged); P p; auto e = window(p); CHECK(p.getMidiOutputIdentifier().isEmpty() && p.getCablePasses() == 0 && e->midiOutputSelect.getSelectedId() == 1 && p.getCableChannel() <= 16, "a port that is gone: the DAW (" << damaged << ")"); (void) newLane(*e, p); }
    // the window PREFERENCES
    like("gone", 0, 1, false); pref("defaultMidiOutName", "My old synth");
    {
        P p; auto e = window(p); PnordePreferencesPanel* panel = nullptr; std::function<void(juce::Component&)> in = [&](juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<PnordePreferencesPanel*>(k)) panel = f; in(*k); } };
        e->openPreferencesPanel(); in(*e); if (panel == nullptr) { CHECK(false, "no PREFERENCES"); return; }
        CHECK(panel->midiOut.getText() == "My old synth   (not connected)" && !panel->cableChannel.isEnabled() && !panel->macroWay.isEnabled() && !panel->midiOut.isItemEnabled(2), "the cable is off: " << panel->midiOut.getText()); shot(*e, "defaults_off");
        panel->cable.setToggleState(true, juce::dontSendNotification); panel->cable.onClick(); CHECK(H::isOn() && panel->cableChannel.isEnabled() && panel->macroWay.isEnabled() && panel->midiOut.isItemEnabled(2), "on: they count");
        panel->midiOut.setSelectedId(2, juce::sendNotificationSync); panel->cableChannel.setSelectedId(8, juce::sendNotificationSync); panel->macroWay.setSelectedId(2, juce::sendNotificationSync); shot(*e, "defaults_on");
        auto s = PolyrhythmMIDIEditor::openSettings(); CHECK(s->getValue("defaultMidiOut") == H::portName() && s->getIntValue("defaultCableChannel") == 7 && s->getIntValue("defaultMacroWay") == 2, "saved"); CHECK(p.getCablePasses() == 0 && !p.isCableChannelPicked(), "this PNORDE stays as it is"); e->dismissContainedPanel();
        P q; auto f = window(q); CHECK(q.getCableChannel() == 7 && q.getCablePasses() == H::everything, "the next one has it");
    }
    like("", 0, 1); pref("cableOn", true);
}
// ---- j ---------------------------------------------------------------------------------------------------------------
#if JUCE_LINUX
#include <alsa/asoundlib.h>
static void theRealPort()
{
    snd_seq_t* ear = nullptr; if (snd_seq_open(&ear, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK) < 0) { std::cout << "SKIPPED: this computer has no ALSA sequencer (sudo modprobe snd-seq)\n"; int a = -1; const auto pretend = H::testPort(); H::testPort() = nullptr; CHECK(H::openPort({}, a) == nullptr && a == H::notPossible, "it says so: " << a); H::testPort() = pretend; return; }
    const auto pretend = H::testPort(); H::testPort() = nullptr; snd_seq_set_client_name(ear, "a DAW"); const int in = snd_seq_create_simple_port(ear, "in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE, SND_SEQ_PORT_TYPE_APPLICATION);
    const auto find = [&] { snd_seq_client_info_t* c; snd_seq_port_info_t* q; snd_seq_client_info_alloca(&c); snd_seq_port_info_alloca(&q); snd_seq_client_info_set_client(c, -1); std::vector<std::pair<int, int>> at; while (snd_seq_query_next_client(ear, c) >= 0) { snd_seq_port_info_set_client(q, snd_seq_client_info_get_client(c)); snd_seq_port_info_set_port(q, -1); while (snd_seq_query_next_port(ear, q) >= 0) if (juce::String(snd_seq_port_info_get_name(q)) == H::portName()) { CHECK(juce::String(snd_seq_client_info_get_name(c)) == "PNORDE", "its client: " << snd_seq_client_info_get_name(c)); at.push_back({ snd_seq_port_info_get_client(q), snd_seq_port_info_get_port(q) }); } } return at; };
    CHECK(find().empty(), "not there yet");
    for (int round = 0; round < 3; ++round)
    {   // a song opens, plays and goes, three times
        P p; rich(p); channelLane(p, { 0, 5 }); p.setCableChannel(3); p.setCablePasses(H::everything); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "open: " << p.getCableAnswer()); auto at = find(); CHECK(at.size() == 1, "one port: " << at.size()); if (at.empty()) break;
        int answer = -1; CHECK(H::openPort({}, answer) == nullptr && answer == H::usedElsewhere, "nobody else gets it: " << answer); CHECK(find().size() == 1, "still one");
        CHECK(snd_seq_connect_from(ear, in, at[0].first, at[0].second) >= 0, "connected"); still(p); snd_seq_drop_input(ear); playFor(p, 1.0); nap(60); std::map<int, int> down; std::string on; int cc = 0, bend = 0, pressure = 0; snd_seq_event_t* ev = nullptr;
        while (snd_seq_event_input(ear, &ev) >= 0 && ev != nullptr) { if (ev->type == SND_SEQ_EVENT_NOTEON && ev->data.note.velocity > 0) { ++down[ev->data.note.channel * 128 + ev->data.note.note]; on += char('1' + ev->data.note.channel); } else if (ev->type == SND_SEQ_EVENT_NOTEOFF || ev->type == SND_SEQ_EVENT_NOTEON) down.erase(ev->data.note.channel * 128 + ev->data.note.note); else if (ev->type == SND_SEQ_EVENT_CONTROLLER) ++cc; else if (ev->type == SND_SEQ_EVENT_PITCHBEND) ++bend; else if (ev->type == SND_SEQ_EVENT_CHANPRESS) ++pressure; }
        CHECK(on.size() >= 7 && on.substr(0, 4) == "3535" && down.empty() && cc > 0 && bend > 0 && pressure > 0, "heard: " << on << ", " << down.size() << " hang, " << cc << " controllers, " << bend << " bends, " << pressure << " pressure"); std::cout << "the real port: " << on << ", " << cc << " " << bend << " " << pressure << "\n";
    }
    CHECK(soon([&] { return find().empty(); }), "it goes with the last PNORDE"); snd_seq_close(ear); H::testPort() = pretend;
}
// REAPER and Bitwig only open raw devices. snd-virmidi is such a device and a port at once: PNORDE plays into the port, and we read the device as REAPER does.
static void theRawWay()
{
    const auto pretend = H::testPort(); H::testPort() = nullptr; juce::String name; P p; rich(p); for (const auto& d : p.getAvailableMidiOutputs()) if (name.isEmpty() && d.name.startsWith("VirMIDI")) name = d.name;
    if (name.isEmpty()) { std::cout << "the way of REAPER was not tried: no snd-virmidi here\n"; H::testPort() = pretend; return; }
    const auto device = "hw:" + name.fromFirstOccurrenceOf(" ", false, false).replaceCharacter('-', ','); snd_rawmidi_t* raw = nullptr; const int opened = snd_rawmidi_open(&raw, nullptr, device.toRawUTF8(), SND_RAWMIDI_NONBLOCK); CHECK(opened >= 0 && raw != nullptr, device << ": " << opened); if (raw == nullptr) { H::testPort() = pretend; return; }
    std::vector<std::uint8_t> bytes; const auto read = [&] { std::uint8_t some[256]; for (;;) { const auto n = snd_rawmidi_read(raw, some, sizeof some); if (n <= 0) return; bytes.insert(bytes.end(), some, some + n); } }; read();      // the first time switches it on
    channelLane(p, { 0, 5 }); p.setCableChannel(3); p.setCablePasses(H::everything); p.setCablePort("no such cable"); CHECK(soon([&] { return p.getCableAnswer() == H::noCable; }), "no such cable: " << p.getCableAnswer()); p.setCablePort("VirMIDI 77-0"); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), "another number, the same go-between: " << p.getCableAnswer());
    for (const auto& which : { juce::String("VirMIDI 77-0"), name })
    {
        p.setCablePort(which); nap(100); CHECK(soon([&] { return p.getCableAnswer() == H::works; }), which << ": " << p.getCableAnswer()); still(p); read(); bytes.clear(); playFor(p, 1.0); nap(60); read(); std::string on; std::set<int> down; int cc = 0, bend = 0, pressure = 0, status = 0; std::vector<int> data;
        for (const auto b : bytes)
        {   // a device may leave out a status byte that stays the same
            if (b >= 0xf8) continue; if (b >= 0x80) { status = b; data.clear(); continue; } data.push_back(b); const int kind = status & 0xf0, ch = status & 15; if (data.size() < (kind == 0xc0 || kind == 0xd0 ? 1u : 2u)) continue;
            if (kind == 0x90 && data[1] > 0) { on += char('1' + ch); down.insert(ch * 128 + data[0]); } else if (kind == 0x80 || kind == 0x90) down.erase(ch * 128 + data[0]); else if (kind == 0xb0) ++cc; else if (kind == 0xe0) ++bend; else if (kind == 0xd0) ++pressure; data.clear();
        }
        CHECK(on.size() >= 7 && on.substr(0, 4) == "3535" && down.empty() && cc > 0 && bend > 0 && pressure > 0, "heard: " << on << ", " << down.size() << " hang, " << cc << " controllers, " << bend << " bends, " << pressure << " pressure"); std::cout << "as REAPER hears it (" << name << "): " << on << ", " << cc << " " << bend << " " << pressure << "\n";
    }
    snd_rawmidi_close(raw); H::testPort() = pretend;
}
#endif
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::TemporaryFile testSettings(".settings");      // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile(); juce::String only, pictures; for (int i = 1; i + 1 < argc; ++i) { if (juce::String(argv[i]) == "--only") only = argv[i + 1]; if (juce::String(argv[i]) == "--pictures") pictures = argv[i + 1]; }
    H::testPort() = [](int& answer) -> std::unique_ptr<H::Port> { ++asked; answer = answerNow.load(); return answer == H::works ? std::make_unique<Pretend>() : nullptr; };
    { auto s = PolyrhythmMIDIEditor::openSettings(); s->setValue("cableOn", true); s->saveIfNeeded(); }      // groups a to e: it is switched on
    H::switchState() = 1;
    const auto wanted = [&](const char* g) { return only.isEmpty() || only == g; };
    if (wanted("a")) theHub(); if (wanted("b")) aPlayer(); if (wanted("c")) songs(); if (wanted("d")) learning(); if (wanted("e")) theButton(pictures); if (wanted("f")) theSwitch(pictures); if (wanted("g")) theMusic(); if (wanted("h")) theSettings(pictures); if (wanted("i")) pickedChannels(); if (wanted("k")) defaults(pictures);
   #if JUCE_LINUX
    if (wanted("j")) { theRealPort(); theRawWay(); }
   #endif
    CHECK(opened == closed, "every port was closed: " << opened.load() << ", " << closed.load());
    if (failures == 0) std::cout << "PASS: MIDI CABLE\n"; return failures == 0 ? 0 : 1;
}
