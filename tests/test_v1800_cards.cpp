// v0.18.0 STRUM CARDS: one card for every chord with three pictures, its padlock and its arrows; WHOLE SONG.
//   (no arguments)        every check, one after the other
//   --only a|b|c|d        one group, to run them side by side
//                         a the row of cards: places, scrolling, pictures, controls, guide
//                         b choosing: click, group, all, padlock, drag, older songs, UNDO
//                         c WHOLE SONG: there and back, KEY, ropes, UNDO, PNORDE goes along or not
//                         d what is saved: nothing new in songs, the picture is a preference
//   --pictures <folder>   draws the page
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include <algorithm>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
using W = PnordeComposerPanel;

static const char* const guitarSong = "v=1\nseed=5\ngenre=4\nperformer=2\nkey=10\nscale=4\nselected=0\ncomplexity=80\nblocks=9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,4,,;7,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;0,0,0,0,-1,2,,;7,0,0,0,-1,2,,";
static const char* const pianoSong = "v=1\nseed=5\ngenre=11\nperformer=10\nkey=1\nscale=3\nselected=0\ncomplexity=70\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
static const char* const mixedSong = "v=1\nseed=9\ngenre=16\nperformer=2\nkey=7\nscale=8\nselected=2\ncomplexity=90\nblocks=0,0,0,0,-1,8,,;5,0,0,0,-1,4,,;2,1,0,0,-1,2,,;7,0,0,0,-1,2,,;9,1,0,0,-1,12,,;0,0,0,0,-1,1,,;5,0,0,0,-1,3,,";


// ---- helpers -------------------------------------------------------------------------------------------------
static juce::String name(juce::Component* c)
{ if (auto* b = dynamic_cast<juce::Button*>(c)) return b->getButtonText() + " (" + b->getTooltip().substring(0, 24) + ")"; if (auto* s = dynamic_cast<juce::SettableTooltipClient*>(c)) return s->getTooltip().substring(0, 30); return c->getBounds().toString(); }
// No control on another one, none outside, none on a part of the page that is drawn.
static void tidy(W& w, const juce::String& where)
{
    std::vector<juce::Component*> list; for (auto* c : w.getChildren()) if (c->isVisible() && c != &w.arrows && c != &w.zoom) list.push_back(c);
    for (size_t i = 0; i < list.size(); ++i)
    {
        CHECK(w.getLocalBounds().contains(list[i]->getBounds()) && !list[i]->getBounds().isEmpty(), where << ": outside: " << name(list[i]));
        if (w.cardsShown()) CHECK(!list[i]->getBounds().toFloat().intersects(W::cardsArea()), where << ": on the cards: " << name(list[i]));
        for (size_t k = 0; k < i; ++k) if (!w.picker.isVisible() || (list[i] != &w.picker && list[k] != &w.picker)) CHECK(!list[i]->getBounds().intersects(list[k]->getBounds()), where << ": " << name(list[i]) << " lies on " << name(list[k]));
        if (w.picker.isVisible() && list[i] != &w.picker) CHECK(!list[i]->getBounds().intersects(w.picker.getBounds()), where << ": under the list: " << name(list[i]));
    }
}
static void checkGuide(PnordeGuide& g, const juce::String& where)
{
    CHECK(g.isVisible() && g.all().size() >= 3, where << ": only " << g.all().size() << " parts"); const auto room = g.getLocalBounds();
    for (int i = 0; i < int(g.all().size()); ++i)
    {
        g.show(i); const auto& s = g.all()[size_t(i)]; const auto shared = g.noteBounds().getIntersection(s.area);
        CHECK(s.title.isNotEmpty() && s.text.length() > 30 && room.contains(s.area) && room.contains(g.noteBounds()) && shared.isEmpty(), where << ", " << s.title << ": " << s.area.toString() << " / " << g.noteBounds().toString());
        CHECK(g.laid.getHeight() + 46 + 50 <= g.noteBounds().getHeight() + 1, where << ", " << s.title << ": the text does not fit");
        for (const char ch : s.text.toStdString() + s.title.toStdString() + s.tryIt.toStdString()) CHECK(static_cast<unsigned char>(ch) < 128, where << ", " << s.title << ": a sign nobody can read");
    }
    g.show(0);
}
static juce::MouseWheelDetails wheelOf(float x, float y) { juce::MouseWheelDetails d; d.deltaX = x; d.deltaY = y; d.isReversed = d.isSmooth = d.isInertial = false; return d; }
static void wheel(Composer& c, juce::Point<float> at, float x, float y)
{
    auto* w = c.window(); const auto now = juce::Time::getCurrentTime();
    w->mouseWheelMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, juce::MouseInputSource::defaultOrientation,
                                       juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, w, w, now, at, now, 0, false), wheelOf(x, y));
}
static std::vector<int> strumsOf(const W& w) { std::vector<int> v; for (int i = 0; i < w.prog.size(); ++i) v.push_back(w.strumOf(i)); return v; }
static juce::String song(int chords, int beats, const char* start) { juce::String s(start); s << "\nblocks="; for (int i = 0; i < chords; ++i) s << (i ? ";" : "") << (i * 5) % 12 << "," << (i % 3 == 1 ? 1 : 0) << ",0,0,-1," << beats << ",,"; return s; }

// ---- a: the row ----------------------------------------------------------------------------------------------
static void theRow()
{
    static const char* const starts[] { "v=1\nseed=5\ngenre=4\nperformer=2\nkey=1\nscale=3\ncomplexity=70", "v=1\nseed=7\ngenre=11\nperformer=10\nkey=4\nscale=3\ncomplexity=70", "v=1\nseed=8\ngenre=2\nperformer=6\nkey=8\nscale=4\nstrums=0" };
    for (const char* start : starts)
        for (const auto& [chords, beats] : { std::pair { 1, 4 }, { 2, 2 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 8, 4 }, { 2, 32 }, { 16, 4 }, { 64, 1 }, { 5, 12 } })
        {
            Composer c(song(chords, beats, start)); auto& w = c.panel(); w.setMoreTools(0); c.press("3  STRUM"); const juce::String where = juce::String(chords) + " chords of " + juce::String(beats) + " beats";
            CHECK(w.prog.size() == chords && w.cardsShown() && int(w.cardLefts.size()) == chords + 1, where);
            // from left to right, never on top of each other, the whole height; the row is wider than the page only when it has to be
            for (int i = 0; i < chords; ++i) { const auto r = w.songCardBounds(i); CHECK(r.getWidth() >= W::cardLeast - 1.0f && r.getHeight() == W::cardsArea().getHeight(), where << ": card " << i << " " << r.toString()); if (i > 0) CHECK(r.getX() >= w.songCardBounds(i - 1).getRight() + W::cardGap - 1.5f, where << ": beside"); }
            CHECK(w.cardsScroll() == w.cardsBar.isVisible() && (w.cardsScroll() || w.inSight(chords - 1)), where << ": the bar"); CHECK(chords > 4 || beats > 4 || !w.cardsScroll(), where << ": four chords of a bar fit without scrolling");
            // every card can be brought into sight, by the wheel, the arrow keys and the bar
            for (int i = 0; i < chords; ++i) { w.showSongCard(i); CHECK(w.inSight(i) || w.songCardBounds(i).getWidth() > W::cardsArea().getWidth(), where << ": card " << i << " in sight"); }
            if (w.cardsScroll())
            {
                wheel(c, W::cardsArea().getCentre(), 0.0f, 9.0f); wheel(c, W::cardsArea().getCentre(), 0.0f, 9.0f); for (int k = 0; k < 40; ++k) wheel(c, W::cardsArea().getCentre(), 0.0f, 1.0f); CHECK(w.cardsLeft == 0.0f, where << ": the wheel to the start");
                const float before = w.cardsLeft; wheel(c, W::cardsArea().getCentre(), 0.0f, -0.4f); CHECK(w.cardsLeft > before, where << ": the wheel"); wheel(c, { 400.0f, 520.0f }, 0.0f, -0.4f);
                const float there = w.cardsLeft; wheel(c, W::cardsArea().getCentre(), -0.2f, 0.0f); CHECK(w.cardsLeft > there || w.inSight(chords - 1), where << ": a trackpad");
                for (int k = 0; k < 200; ++k) wheel(c, W::cardsArea().getCentre(), 0.0f, -1.0f); CHECK(w.inSight(chords - 1) || beats > 4, where << ": the wheel to the end"); CHECK(w.cardsLeft <= w.cardsWide() - W::cardsArea().getWidth() + 1.0f, where << ": not past it");
                w.cardsBar.setCurrentRangeStart(0.0, juce::sendNotificationSync); CHECK(w.cardsLeft == 0.0f, where << ": the bar moves the row");
            }
            w.select(0); for (int i = 1; i < chords; ++i) { w.keyPressed(juce::KeyPress(juce::KeyPress::rightKey)); CHECK(w.selected == i && (w.inSight(i) || w.songCardBounds(i).getWidth() > W::cardsArea().getWidth()), where << ": the right arrow key"); }
            // the parts lie inside their card and apart; what is under the mouse is what is drawn there
            for (int i : { 0, chords / 2, chords - 1 })
            {
                w.showSongCard(i); const auto r = w.songCardBounds(i); std::vector<juce::Rectangle<float>> parts { W::cardLockBox(r), W::cardHearBox(r), W::cardStrumBox(r), W::cardPictureBox(r) }; for (int b = 0; b < 6; ++b) parts.push_back(W::cardArrowBox(r, b));
                for (size_t a = 0; a < parts.size(); ++a) { CHECK(r.contains(parts[a]), where << ": part " << a << " of card " << i); for (size_t b = 0; b < a; ++b) CHECK(!parts[a].intersects(parts[b]), where << ": parts " << a << " and " << b); }
                const auto spot = [&](juce::Point<float> p) { const auto s = w.spotAt(p); return s.kind == W::Spot::songCard && s.index == i ? s.voice : -1; };
                if (w.inSight(i)) { CHECK(spot(parts[0].getCentre()) == W::cardLock && spot(parts[1].getCentre()) == W::cardHear && spot(parts[2].getCentre()) == W::cardWhole && spot(parts[3].getCentre()) == W::cardPicture, where << ": what is where"); for (int b = 0; b < 6; ++b) CHECK(spot(parts[size_t(4 + b)].getCentre()) == W::cardArrow + b, where << ": arrow " << b); }
            }
            // every picture, selected, under the mouse, playing; the line of PLAY stays in the row
            for (int view = 0; view < W::cardViewCount; ++view)
            {
                w.showCardView(view); for (int left : { 0, 333, 100000 }) { w.scrollCardsTo(float(left)); c.hover({ 500.0f, 250.0f }); for (double beat : { 0.0, 1.9, w.prog.beats() * 0.5, w.prog.beats() - 0.01 }) { w.playingBeat = beat; w.playingBlock = w.prog.blockAtBeat(int(beat)); for (const auto& r : w.lineAt(beat)) CHECK(W::cardsArea().contains(r), where << ": the line " << r.toString()); w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f); } }
                w.playingBeat = -1.0; w.playingBlock = -1; tidy(w, where + ", picture " + juce::String(view));
            }
            // the TAB of a card is the part of the strum that its chord plays, and the row says what the tape plays
            w.showCardView(W::tabView); w.scrollCardsTo(0.0f); w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f);
            for (int i = 0; i < chords; ++i) { CHECK(!w.cardStrums[size_t(i)].empty(), where << ": chord " << i << " has a strum"); double all = 0.0; for (const auto& s : w.cardStrums[size_t(i)]) for (const auto& run : s.runs) all += run.second - run.first; CHECK(std::abs(all - beats) < 0.001, where << ": chord " << i << " " << all); }
            juce::String seen; for (int i = 0; i < std::min(chords, 4); ++i) for (const auto& tab : w.cardTabs[size_t(i)]) CHECK(tab.shown <= tab.steps && int(tab.strip.columns.size()) == std::max(0, tab.shown), where << ": columns");
        }
    {   // a chord in the middle of a bar shows the middle of its strum: the count goes on
        int whole = -1; for (int k = 0; whole < 0 && k < 200; ++k) { const int p = PnordeStrum::libraryIndex(k); if (PnordeFlow::usable(p, PnordeBand::guitar, PnordeMeter::m44) && !PnordeStrum::pattern(p).oneShot && std::strcmp(PnordeStrum::pattern(p).shortName, "8 DOWN") == 0) whole = p; }
        CHECK(whole >= 0, "a strum of one bar"); Composer c("v=1\nseed=5\ngenre=11\nperformer=2\nkey=1\nscale=3\nrhythm0=" + juce::String(whole) + "\ncomplexity=0\nblocks=0,0,0,0,-1,2,,;5,0,0,0,-1,2,,;7,0,0,0,-1,4,,"); auto& w = c.panel(); c.press("3  STRUM"); w.showCardView(W::tabView); w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f);
        const auto& a = w.cardTabs[0][0].strip.columns; const auto& b = w.cardTabs[1][0].strip.columns; CHECK(!a.empty() && !b.empty() && a[0].count == "1" && b[0].count == "3", "the second half of the bar: " << (b.empty() ? std::string() : b[0].count) << " of " << PnordeStrum::pattern(w.strumOf(0)).name << " and " << PnordeStrum::pattern(w.strumOf(1)).name << ", steps " << w.cardTabs[1][0].first << "+" << w.cardTabs[1][0].shown << " of " << w.cardTabs[1][0].steps);
    }
    for (int theme = 0; theme < 12; ++theme)
        for (const char* memory : { guitarSong, pianoSong, mixedSong })
        {   // every theme, the guide, the list; nothing lies on anything
            Composer c(memory, theme); auto& w = c.panel(); w.setMoreTools(0);
            for (int page = 0; page < W::pageCount; ++page) { w.setPage(page); tidy(w, "page " + juce::String(page)); for (auto& b : w.songArrows) CHECK(b.isVisible() && b.isEnabled(), "WHOLE SONG on every page"); }
            c.press("3  STRUM"); c.press("GUIDE"); checkGuide(*w.guide, "STRUM"); w.guide->finish(); w.openPicker(1); tidy(w, "the list"); if (theme % 4 == 0) { c.press("GUIDE"); checkGuide(*w.guide, "the list"); w.guide->finish(); }
            c.press("1  CHORDS"); CHECK(!w.picker.isVisible(), "another page closes the list"); c.press("GUIDE"); checkGuide(*w.guide, "CHORDS"); w.guide->finish();
            c.press("3  STRUM"); w.switchStrums(false); tidy(w, "BLOCK"); if (theme % 4 == 1) { c.press("GUIDE"); checkGuide(*w.guide, "BLOCK"); w.guide->finish(); }
        }
    {   // no chords, a melody alone, a melody over the CHORD lane: the page stays whole
        Composer c(guitarSong); auto& w = c.panel(); c.press("3  STRUM"); c.press("APPLY"); w.edit([&] { w.prog.clear(); }); for (int v = 0; v < 3; ++v) { w.showCardView(v); w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f); } tidy(w, "no chords"); for (auto& b : w.songArrows) CHECK(!b.isEnabled(), "nothing to move"); w.openPicker(0); CHECK(!w.picker.isVisible(), "no list without a chord"); w.keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
        c.press("UNDO"); CHECK(w.prog.size() == 8, "UNDO"); w.setMode(PnordeBand::melodyOnly); w.setPage(W::strumPage); for (int v = 0; v < 3; ++v) { w.showCardView(v); w.createComponentSnapshot(w.getLocalBounds(), true, 0.5f); } tidy(w, "a melody alone"); c.click(W::cardPictureBox(w.songCardBounds(0)).getCentre()); CHECK(!w.picker.isVisible(), "resting chords have no list");
    }
}

// ---- b: choosing ---------------------------------------------------------------------------------------------------
static void choosing()
{
    for (const char* memory : { guitarSong, pianoSong, mixedSong })
    {
        Composer c(memory); auto& w = c.panel(); c.press("3  STRUM"); const auto field = [&](int i) { w.showSongCard(i); return W::cardStrumBox(w.songCardBounds(i)).getCentre(); };
        const auto before = strumsOf(w); const int n = w.prog.size();
        // a click opens the list for this chord, and a choice changes this chord only
        c.click(field(1)); CHECK(w.picker.isVisible() && !w.cardsShown() && w.pickBlock == 1 && w.selected == 1 && !w.cardsBar.isVisible() && !w.viewButtons[0].isVisible() && !w.reroll.isVisible(), "the list for the second chord");
        w.picker.clearFilters(); int other = -1; for (int row : w.picker.rows) if (const int p = w.picker.all[size_t(row)].pattern; std::find(before.begin(), before.end(), p) == before.end() && !PnordeStrum::isEditable(p)) { other = p; break; }
        w.picker.onChoose(other); auto want = before; want[1] = other; CHECK(strumsOf(w) == want && w.isLocked(1), "only the second chord"); w.stopPlaying();
        // the strip above goes on with another chord
        c.click(w.pieces(w.stripShape(), 2).front().getCentre()); CHECK(w.picker.isVisible() && w.pickBlock == 2 && w.picker.wish.now == before[2], "the list goes on with the third chord"); w.stopPlaying(); w.picker.onDone(); CHECK(w.cardsShown() && w.viewButtons[0].isVisible() && w.reroll.isVisible(), "DONE");
        // EVERY CHORD WITH THIS STRUM: the group stays together while you try one after the other
        const auto group = w.sameStrum(0); w.openPicker(0, true); int third = -1; w.picker.clearFilters(); for (int row : w.picker.rows) if (const int p = w.picker.all[size_t(row)].pattern; p != other && p != before[0] && !PnordeStrum::isEditable(p)) third = p;
        w.picker.onChoose(other); w.picker.onChoose(third); w.stopPlaying(); for (int i = 0; i < n; ++i) CHECK((w.strumOf(i) == third) == (std::find(group.begin(), group.end(), i) != group.end()) || want[size_t(i)] == third, "the whole group, chord " << i);
        w.picker.onChoose(-1); w.stopPlaying(); for (int i : group) CHECK(!w.isLocked(i), "LET PNORDE CHOOSE frees the group"); w.closePicker(); CHECK(w.isLocked(1) == (std::find(group.begin(), group.end(), 1) == group.end()), "and nobody else");
        // the padlock
        for (int i = 0; i < n; ++i) if (w.isLocked(i)) w.toggleLock(i);
        CHECK(strumsOf(w) == before, "all padlocks open: as in the beginning"); w.showSongCard(2); c.click(W::cardLockBox(w.songCardBounds(2)).getCentre()); CHECK(w.isLocked(2) && !w.picker.isVisible() && strumsOf(w) == before, "a closed padlock keeps what plays");
        for (int k = 0; k < 5; ++k) { c.press("NEW PERFORMANCE"); CHECK(w.strumOf(2) == before[2], "also with NEW PERFORMANCE"); } while (w.takeNow > 0) c.press("<"); CHECK(strumsOf(w) == before, "back to the first take");
        // onto another card: the strum; between two: the chord
        const auto names = w.prog.names(4); w.showSongCard(1); w.showSongCard(0); const int mine = w.strumOf(0); c.drag(W::cardPictureBox(w.songCardBounds(0)).getCentre(), W::cardPictureBox(w.songCardBounds(1)).getCentre());
        CHECK(w.strumOf(1) == mine && w.isLocked(1) && w.prog.names(4) == names && !w.picker.isVisible(), "a card on a card copies its strum"); c.press("UNDO"); CHECK(strumsOf(w) == before && !w.isLocked(1), "UNDO");
        w.showSongCard(0); const auto first = w.chordAt(0), second = w.chordAt(1); c.drag(W::cardPictureBox(w.songCardBounds(1)).getCentre(), { w.songCardBounds(0).getX() + 3.0f, 250.0f }); CHECK(w.chordAt(0) == second && w.chordAt(1) == first && w.selected == 0, "a card between cards moves the chord"); c.press("UNDO"); CHECK(w.prog.names(4) == names, "UNDO");
        c.drag(W::cardPictureBox(w.songCardBounds(1)).getCentre(), { 450.0f, 560.0f }); CHECK(w.prog.names(4) == names && strumsOf(w) == before, "dropped somewhere else: nothing");
        // the arrows of a card move this chord only, like the strip on the other pages
        w.showSongCard(1); const auto notes = w.voices; c.click(W::cardArrowBox(w.songCardBounds(1), 5).getCentre()); CHECK(w.voices[1].notes[0] == notes[1].notes[0] + 12 || w.message.contains("cannot"), "an octave up"); for (size_t i = 0; i < notes.size(); ++i) if (i != 1) CHECK(w.voices[i].same(notes[i]), "the others stay");
        c.click(W::cardArrowBox(w.songCardBounds(1), 1).getCentre()); CHECK(w.chordAt(1).root == (second.root + 1) % 12 || w.message.contains("cannot"), "a half step up"); while (!w.past.empty() && w.prog.names(4) != names) c.press("UNDO");
        // use for all, free all
        w.openPicker(1); w.picker.onChoose(other); w.stopPlaying(); w.picker.onForAll(); for (int i = 0; i < n; ++i) CHECK(w.strumOf(i) == other && w.isLocked(i), "USE FOR ALL CHORDS"); CHECK(w.sameStrum(0).size() == size_t(n) && w.songStrums.size() == 1, "one strum, one colour"); w.closePicker(); w.strumForAll(-1); for (int i = 0; i < n; ++i) CHECK(!w.isLocked(i), "all free"); CHECK(strumsOf(w) == before, "as PNORDE had it");
        // hearing a card: it plays on while its strum changes, and stops
        w.showSongCard(0); c.click(W::cardHearBox(w.songCardBounds(0)).getCentre()); CHECK(w.sounding == W::aRhythm && w.heardCard == 0 && w.selected == 0, "the triangle"); w.edit([&] { w.prog.blocks[0].rhythm = PnordeBand::rhythmFor(other, w.result.performer); }); CHECK(w.sounding == W::aRhythm && w.heardPattern == other, "the new strum at once"); c.click(W::cardHearBox(w.songCardBounds(0)).getCentre()); CHECK(w.sounding == W::nothing, "again: stop");
        w.playProgression(); w.showSongCard(1); c.click(W::cardHearBox(w.songCardBounds(1)).getCentre()); CHECK(w.sounding == W::theSong, "while PLAY runs it goes on from here"); w.stopPlaying();
        // the menu of a card
        juce::PopupMenu menu; w.addStrumItems(menu, 0, true); int items = 0; for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) ++items; CHECK(items >= 5, "strum items: " << items);
        for (int id : { 0, 5, 6, 7 }) { w.strumItem(W::strumItems + id, 1); CHECK(w.result.valid, "menu " << id); } CHECK(w.followsOctave(1), "it follows"); w.followOctave(1, false); CHECK(!w.followsOctave(1) && w.followsOctave(0), "FIXED"); { size_t s = 0; while (w.slotBlock[s] != 1) ++s; CHECK(w.result.moveOctave[s] == 0, "in the result"); } w.followOctave(1, true);
    }
    // songs from before v0.18.0 that chose MAIN, VARIATION or FILL
    for (const char* memory : { guitarSong, pianoSong })
        for (int role = 0; role < 3; ++role)
        {
            int own = -1; { Composer c(memory); auto& w = c.panel(); c.press("3  STRUM"); w.openPicker(0); w.picker.clearFilters(); for (int row : w.picker.rows) if (const int p = w.picker.all[size_t(row)].pattern; !PnordeStrum::isEditable(p) && p != w.rhythmPattern(0) && p != w.rhythmPattern(1) && p != w.rhythmPattern(2)) own = p; w.closePicker(); }
            Composer c(juce::String(memory) + "\nrhythm" + juce::String(role) + "=" + juce::String(own)); auto& w = c.panel(); CHECK(c.value("rhythm" + juce::String(role)).getIntValue() == own, "saved as before"); c.press("3  STRUM"); const auto before = strumsOf(w); std::vector<int> shut; for (int i = 0; i < w.prog.size(); ++i) { if (w.isLocked(i)) shut.push_back(i); CHECK(w.isLocked(i) == (before[size_t(i)] == own), "its chords have a closed padlock"); }
            if (shut.empty()) continue;
            w.toggleLock(shut[0]); const auto after = strumsOf(w); for (size_t i = 0; i < before.size(); ++i) if (int(i) != shut[0]) CHECK(before[i] != own || (after[i] == own && w.isLocked(int(i))), "opening one padlock changes no other chord"); CHECK(!w.isLocked(shut[0]) && after[size_t(shut[0])] != own, "and this one is free"); c.press("UNDO"); CHECK(strumsOf(w) == before && w.rhythms[size_t(role)] == own, "UNDO");
            w.strumForAll(-1); for (int i = 0; i < w.prog.size(); ++i) CHECK(!w.isLocked(i), "all free");
        }
    {   // Return opens the list; KEY and METER come back with UNDO; RETURN does nothing on other pages
        Composer c(guitarSong); auto& w = c.panel(); w.setPage(W::chordsPage); w.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)); CHECK(!w.picker.isVisible(), "not here"); c.press("3  STRUM"); w.select(3); w.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)); CHECK(w.picker.isVisible() && w.pickBlock == 3, "Return"); w.closePicker();
        const auto song_ = w.prog.encode(); w.keySelect.setSelectedId(3, juce::sendNotificationSync); CHECK(w.keyNow == 2 && w.prog.encode() != song_, "another KEY"); c.press("UNDO"); CHECK(w.keyNow == 9 && w.keySelect.getSelectedId() == 10 && w.prog.encode() == song_ && w.result.key == 9, "UNDO brings KEY back"); c.press("REDO"); CHECK(w.keyNow == 2 && w.keySelect.getSelectedId() == 3, "REDO"); c.press("UNDO");
        w.meterSelect.setSelectedId(PnordeMeter::m34 + 1, juce::sendNotificationSync); CHECK(w.meterNow == PnordeMeter::m34, "3/4"); c.press("UNDO"); CHECK(w.meterNow == PnordeMeter::m44 && w.meterSelect.getSelectedId() == PnordeMeter::m44 + 1 && w.prog.encode() == song_, "UNDO brings METER back");
    }
}

// ---- c: WHOLE SONG ---------------------------------------------------------------------------------------------------
static juce::MemoryBlock saved(P& p) { juce::MemoryBlock b; p.getStateInformation(b); return b; }
static std::string lanesOf(P& p) { std::string s = std::to_string(p.getKey()) + "/" + std::to_string(p.getScale()) + ":"; for (int i = 0; i < p.getChordLaneLength(); ++i) { for (int v = 0; v < p.getChordNoteCount(i); ++v) s += std::to_string(p.getChordNote(i, v)) + ","; s += std::to_string(p.getStrumStep(i)) + ";"; } for (int r = 1; r < 7; ++r) for (int i = 0; i < p.getLaneLength(r); ++i) s += std::to_string(p.getLaneValue(r, i)) + " "; return s; }
static void wholeSong()
{
    int moved = 0, refused = 0;
    for (int genre = 0; genre < PnordeBand::genreCount; ++genre)
    {   // every genre, a player each: there and back is exact, every note moves by the same step
        const int player = genre % (PnordeBand::performerCount - 1) + 1;
        Composer c("v=1\nseed=" + juce::String(3 + genre) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=" + juce::String(player + 1) + "\nkey=" + juce::String(genre % 12 + 1) + "\nscale=" + juce::String(genre % 2 ? 3 : 4) + (genre % 3 ? "" : "\nmode=2") + "\nblocks=0,0,0,0,-1,4,,;5,2,0,0,-1,4,,;2,1,0,0,-1,2,,;7,0,0,0,-1,6,,");
        auto& w = c.panel(); if (genre % 4 == 1) w.setPage(W::strumPage);
        if (static_cast<int>(w.voices.size()) != w.prog.size()) { CHECK(!w.canShift(), "nothing to move"); continue; }
        const auto song_ = w.prog.encode(); const auto voices = w.voices; const int key = w.keyNow; const auto strums = strumsOf(w);
        for (int kind = 0; kind < 3; ++kind)
            for (int by : { 1, -1 })
            {
                const juce::String where = juce::String(PnordeBand::genreName(genre)) + ", " + PnordeBand::performerName(player) + ", kind " + juce::String(kind) + (by > 0 ? " up" : " down"); const auto scaleWas = w.scaleNow(); const size_t steps = w.past.size();
                w.shiftSong(kind, by); if (w.past.size() == steps) { ++refused; CHECK(w.message.contains("stays where it is") && w.prog.encode() == song_, where << ": all or nothing"); continue; }
                ++moved; CHECK(w.past.size() == steps + 1 && w.past.back().shifted && w.result.valid && int(w.voices.size()) == w.prog.size(), where << ": one step to undo"); CHECK(w.keyNow == (kind == 0 ? (key + by + 12) % 12 : key) && w.keySelect.getSelectedId() == w.keyNow + 1 && w.scaleNow() == scaleWas, where << ": KEY and SCALE");
                for (size_t i = 0; i < voices.size(); ++i)
                {
                    const auto& a = voices[i]; const auto& b = w.voices[i]; double sum = 0.0; CHECK(b.count >= 1 && b.low() >= 21 && b.top() <= 108, where << ": chord " << i << " can be heard"); for (int k = 0; k < b.count; ++k) sum += b.notes[size_t(k)]; for (int k = 0; k < a.count; ++k) sum -= double(a.notes[size_t(k)]) * b.count / a.count;
                    CHECK(sum * by > -0.001 * b.count || kind == 1 || a.count != b.count, where << ": chord " << i << " goes the right way: " << sum); if (kind == 2) CHECK(w.chordAt(int(i)).root == PnordeProgression::Progression::decode(song_).blocks[i].chord.root, where << ": the same chord");
                }
                CHECK(strumsOf(w) == strums, where << ": the strums stay"); w.shiftSong(kind, -by); CHECK(w.prog.encode() == song_ && w.keyNow == key, where << ": and exactly back"); for (size_t i = 0; i < voices.size(); ++i) CHECK(w.voices[i].same(voices[i]), where << ": chord " << i << " sounds as before");
                w.goBack(); w.goBack(); CHECK(w.prog.encode() == song_ && w.keyNow == key, where << ": UNDO twice"); w.goForward(); CHECK(w.prog.encode() != song_ || kind == 2, where << ": REDO"); w.goBack(); CHECK(w.prog.encode() == song_, where << ": and back");
            }
        // far up and down again, one kind after the other: never a chord that nobody can hear, never stuck
        for (int kind = 0; kind < 3; ++kind) { for (int k = 0; k < 14; ++k) w.shiftSong(kind, 1); for (int k = 0; k < 14; ++k) w.shiftSong(kind, -1); for (const auto& v : w.voices) CHECK(v.count >= 1 && v.low() >= 21 && v.top() <= 108, "in range"); CHECK(w.result.valid, "valid"); }
        if (genre % 5 == 0) w.createComponentSnapshot(w.getLocalBounds(), true, 0.4f);
    }
    CHECK(moved > PnordeBand::genreCount * 4, "moved " << moved << ", refused " << refused);
    for (const char* mode : { "1", "2" })
    {   // PNORDE goes along
        Composer c(juce::String(guitarSong) + "\nmode=" + mode + "\ntuneOn=1"); auto& w = c.panel(); auto& p = c.r.p; const juce::String where = juce::String("mode ") + mode;
        const auto empty = lanesOf(p); w.shiftSong(0, 1); CHECK(lanesOf(p) == empty && w.written != W::inLanes, where << ": nothing written before APPLY"); w.shiftSong(0, -1); c.press("APPLY"); const auto before = lanesOf(p); CHECK(w.written == W::inLanes && before != empty, where << ": in the lanes");
        for (int b = 0; b < 6; ++b)
        {
            w.songArrows[b].onClick(); const auto now = lanesOf(p); CHECK(now != before && w.written == W::inLanes && w.message.contains("went along"), where << ", arrow " << b << ": PNORDE went along: " << w.message); CHECK(p.getKey() == w.keyNow, where << ": KEY");
            { size_t s = 0; for (int i = 0; i < p.getChordLaneLength(); ++i) { const auto& slot = w.result.chords[size_t(i / juce::jmax(1, w.result.stepsPerSlot))]; for (int v = 0; v < slot.count; ++v) s += p.getChordNote(i, v) != slot.notes[size_t(v)]; } CHECK(s == 0, where << ": exactly the chords of the window"); }
            { const auto state = saved(p); const auto lanes = lanesOf(p); c.press("APPLY"); CHECK(lanesOf(p) == lanes, where << ", arrow " << b << ": APPLY finds nothing new"); (void) state; }
            c.press("UNDO"); CHECK(lanesOf(p) == before && w.written == W::inLanes, where << ", arrow " << b << ": UNDO takes PNORDE along"); c.press("REDO"); CHECK(lanesOf(p) == now, where << ", arrow " << b << ": REDO, too"); w.songArrows[b ^ 1].onClick(); CHECK(lanesOf(p) == before, where << ", arrow " << b << ": the opposite arrow");
        }
        // what was changed by hand is never written over
        const int was = p.getStrumStep(1); p.setLaneValue(2, 0, 33); p.setStrumHumanise(77); w.shiftSong(1, 1); CHECK(w.message.contains("went along") && p.getLaneValue(2, 0) == 33 && p.getStrumHumanise() == 77 && p.getStrumStep(1) == was, where << ": a loudness and HUMAN of your own stay"); w.shiftSong(1, -1);
        std::array<int, PnordeChordMemory::maxNotes> own {}; own.fill(-1); own[0] = 48; own[1] = 55; p.setChordNotes(2, own, 2); const auto hand = lanesOf(p); w.shiftSong(0, 1); CHECK(lanesOf(p) == hand && w.message.contains("by hand") && w.written == W::changedSince, where << ": a chord of your own: nothing is written: " << w.message); c.press("UNDO"); CHECK(lanesOf(p) == hand, where << ": nor by UNDO");
        c.press("APPLY"); CHECK(lanesOf(p) != hand && w.written == W::inLanes, where << ": APPLY does"); p.setKey((p.getKey() + 5) % 12); const auto turned = lanesOf(p); w.shiftSong(2, -1); CHECK(lanesOf(p) == turned && !w.message.contains("went along"), where << ": another KEY in PNORDE: nothing is written");
        // PNORDE's own UNDO takes one shift back as one step
        c.press("APPLY"); const auto start = lanesOf(p); w.shiftSong(0, 1); CHECK(lanesOf(p) != start, "moved"); c.r.editor->undoEdit(); CHECK(lanesOf(p) == start, where << ": one UNDO step in PNORDE");
    }
    {   // LIVE writes everything as always; another Quick Program is never touched
        Composer c(guitarSong); auto& w = c.panel(); w.live.setToggleState(true, juce::sendNotificationSync); if (w.live.onClick) w.live.onClick(); w.shiftSong(0, 1); pump(400); CHECK(c.r.p.getKey() == w.keyNow && w.written == W::inLanes, "LIVE"); w.live.setToggleState(false, juce::sendNotificationSync);
        c.press("APPLY"); c.r.p.selectProgram(1); const auto other = lanesOf(c.r.p); w.shiftSong(0, 1); CHECK(lanesOf(c.r.p) == other && !w.message.contains("went along"), "another Quick Program stays as it is"); c.r.p.selectProgram(0);
    }
    {   // ropes hold, locks hold, AUTO keeps its scale, another player voices anew
        Composer c(pianoSong); auto& w = c.panel(); w.setPage(W::voicesPage); w.select(0); w.naturalSlides.onClick(); const auto joins = w.prog.blocks[0].joins; CHECK(!joins.empty(), "a rope"); w.toggleLock(1); w.shiftSong(0, 1); CHECK(w.prog.blocks[0].joins == joins && w.isLocked(1), "ropes and padlocks go along"); w.shiftSong(2, -1); CHECK(w.prog.blocks[0].joins == joins, "also an octave down");
        w.scaleSelect.setSelectedId(1, juce::sendNotificationSync); const int scale = w.scaleNow(); w.shiftSong(1, 1); CHECK(w.scaleNow() == scale, "AUTO finds no other scale"); }
    {   // shapes that only the arrows kept are free again for another player
        Composer c(pianoSong); auto& w = c.panel(); w.shiftSong(0, 1); w.shiftSong(1, 1); CHECK(w.mine, "kept"); w.performer.setSelectedId(PnordeBand::guitar + 1, juce::sendNotificationSync); CHECK(w.result.valid && !w.mine, "a guitar takes its own shapes");
    }
}

// ---- d: what is saved ---------------------------------------------------------------------------------------------------
static void saving()
{
    for (const char* memory : { guitarSong, pianoSong, mixedSong })
    {   // looking around writes nothing into the song, and the same song is saved in the same words
        Composer c(memory); auto& w = c.panel(); c.press("APPLY"); const auto number = w.songNumber(); const auto lines = w.memory(); c.press("3  STRUM");
        for (int v = 0; v < 3; ++v) w.viewButtons[size_t(v)].onClick(); w.scrollCardsTo(500.0f); w.openPicker(1); w.picker.clearFilters(); w.closePicker(); w.playProgression(); w.stopPlaying(); w.select(0); w.setPage(W::chordsPage); w.select(-1); w.select(juce::jlimit(0, 7, juce::StringArray::fromLines(lines).indexOf("selected=2") >= 0 ? 2 : 0));
        CHECK(w.songNumber() == number && w.written == W::inLanes && w.memory() == lines, "looking around changes nothing"); for (const auto& line : juce::StringArray::fromLines(lines)) CHECK(!line.startsWithIgnoreCase("card") && !line.startsWithIgnoreCase("shift"), "no new words in a song: " << line);
        W again(themes[0], 0, {}, 16, 1); again.restore(lines); CHECK(again.memory() == lines, "saved, opened, saved: the same");
    }
    {   // DRAG gives the song as it is now, and a test never writes into your documents
        Composer c(guitarSong); auto& w = c.panel(); const auto documents = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory); juce::MemoryBlock one, two;
        const auto a = w.writeMidi(0); a.loadFileAsData(one); w.shiftSong(2, -1); const auto b = w.writeMidi(0); b.loadFileAsData(two); CHECK(one.getSize() > 50 && two.getSize() > 50 && one != two, "DRAG CHORDS: an octave lower");
        c.press("APPLY"); const auto all = c.r.editor->writeSequenceMidi(); for (const auto& f : { a, b, all }) CHECK(f.existsAsFile() && !f.isAChildOf(documents), "in a temporary folder: " << f.getFullPathName());
    }
    {   // SHOW is remembered for every song, and a broken setting does no harm
        Composer c(guitarSong); auto& w = c.panel(); c.press("3  STRUM"); c.press("SHAPES"); CHECK(w.cardView == W::shapesView && c.r.editor->presetPreferences->getIntValue("strumCardView") == W::shapesView, "SHAPES"); c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->showBandPanel(); pump(20); CHECK(c.panel().cardView == W::shapesView, "still SHAPES");
        for (const char* broken : { "99", "-4", "abc", "2147483647" }) { c.r.editor->dismissContainedPanel(); pump(20); c.r.editor->presetPreferences->setValue("strumCardView", juce::String(broken)); c.r.editor->showBandPanel(); pump(20); auto& x = c.panel(); CHECK(x.cardView >= 0 && x.cardView < W::cardViewCount, broken); x.setPage(W::strumPage); x.createComponentSnapshot(x.getLocalBounds(), true, 0.5f); }
        c.r.editor->presetPreferences->setValue("strumCardView", 0);
    }
}

static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 5, 11 })
    {
        const auto save = [&](Composer& c, const juce::String& name)
        {
            const auto image = c.r.editor->createComponentSnapshot(c.r.editor->getLocalBounds(), true, 1.0f);
            const auto file = folder.getChildFile(name + "_" + juce::String(theme) + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out);
        };
        {   // a new song: BLOCK
            Composer c({}, theme); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::strumPage); pump(20); save(c, "block"); w.showCardView(W::shapesView); save(c, "block_shapes"); w.showCardView(W::strokesView);
        }
        for (const auto& [song, name] : { std::pair { guitarSong, "guitar" }, { pianoSong, "piano" }, { mixedSong, "mixed" } })
        {
            Composer c(song, theme); auto& w = c.panel(); w.setMoreTools(0); w.setPage(W::strumPage); pump(20);
            save(c, juce::String(name) + "_strokes"); w.showCardView(W::tabView); save(c, juce::String(name) + "_tab"); w.showCardView(W::shapesView); save(c, juce::String(name) + "_shapes");
            w.showCardView(W::strokesView); w.toggleLock(1); w.scrollCardsTo(300.0f); w.select(3); c.hover(w.cardHearBox(w.songCardBounds(2)).getCentre()); w.sounding = W::theSong; w.playingBeat = 9.4; w.playingBlock = w.prog.blockAtBeat(9); save(c, juce::String(name) + "_play");
            w.sounding = W::nothing; w.playingBeat = -1.0; w.playingBlock = -1; w.openPicker(2); pump(10); save(c, juce::String(name) + "_list"); w.closePicker(); c.press("GUIDE"); save(c, juce::String(name) + "_guide"); w.guide->finish();
            w.setPage(W::chordsPage); save(c, juce::String(name) + "_chords");
        }
    }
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
    if (wanted("a")) theRow();
    if (wanted("b")) choosing();
    if (wanted("c")) wholeSong();
    if (wanted("d")) saving();
    PolyrhythmMIDIEditor::midiClipFolder().deleteRecursively();           // the clips of this test, beside its own settings
    if (failures == 0) std::cout << "PASS: v0.18.0 strum cards\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
