# Piano, keys and chord voicing: research for v0.10.0

What each source gave PNORDE. Items marked (general knowledge) had no source I could
open and read; treat them as convention, not citation.

## Voicings
- Rootless: 3-5-7-9 (major, minor), 3-7-9-13 (dominant); A form has the 3rd lowest,
  B form the 7th; ii-V-I alternates them.
  https://www.thejazzpianosite.com/jazz-piano-lessons/jazz-chord-voicings/rootless-voicings/
- Shells (R-7, R-3, R-10), locked hands, drop 2, quartal.
  https://pianowithjonny.com/piano-lessons/jazz-piano-chord-voicings-the-complete-guide/
- Guide tones first, tensions high, wider spacing low.
  https://online.berklee.edu/takenote/basic-piano-voicing-techniques/
- Neo-soul: https://pianowithjonny.com/piano-lessons/4-steps-to-play-neo-soul-chords-on-piano/

## Patterns
- Stride: https://hub.yamaha.com/keyboards/k-how-to/the-basics-of-stride-piano
- Left-hand patterns: https://www.dummies.com/article/academics-the-arts/music/instruments/piano/great-left-hand-accompaniment-patterns-for-the-piano-or-keyboard-153052/
- Comping: https://en.wikipedia.org/wiki/Comping_(jazz)
- Funk: https://pianowithjonny.com/piano-lessons/funk-chords-the-complete-guide/
- Bossa: https://pianowithjonny.com/piano-lessons/learn-how-to-play-bossa-nova-piano-in-5-steps/
- Montuno, tumbao, clave: https://pianowithjonny.com/piano-lessons/piano-montunos-the-complete-guide/
  https://en.wikipedia.org/wiki/Guajeo  https://en.wikipedia.org/wiki/Clave_(rhythm)
  https://hub.yamaha.com/keyboards/k-how-to/exploring-latin-rhythms
- Reggae bubble and ska stroke: https://www.berklee.edu/news/bubblin
  https://en.wikipedia.org/wiki/Ska_stroke
- Chicago house: https://musicradar.com/how-to/make-chicago-house-chords
- Alberti and arpeggio textures:
  https://human.libretexts.org/Bookshelves/Music/Music_Theory/Music_Theory_for_the_21st-Century_Classroom_(Hutchinson)/14%3A_Accompanimental_Textures/14.03%3A_Arpeggiated_Accompaniments
- Royal road (J-pop): https://en.wikipedia.org/wiki/Royal_road_progression
- Pop, rock, metal, disco, post-punk, psychedelic, math rock, highlife: (general knowledge)

## Maths
- Roughness of intervals (preprint): https://arxiv.org/html/2603.29710v1
- What hands can play (preprint): https://arxiv.org/html/2504.05009v2
- Size of a voice leading: https://mtosmt.org/issues/mto.10.16.1/mto.10.16.1.tymoczko.html
  https://en.wikipedia.org/wiki/Voice_leading

## In the code
PnordeHands.h (hands, roughness, motion), PnordePiano.h (positions), PnordeStrum.h
(patterns), PnordeChordDiagram.h (shapes, tab), PnordeDiagramView.h (drawing).
