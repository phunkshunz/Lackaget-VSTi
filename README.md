# MASKINHALLEN : LÄCKAGET

**Phunkshunz AUDIO**: tre euklidiska ringar som sakta glider av rutnätet och hittar hem igen.

LÄCKAGET 2 är helt ombyggd (SLIRA-motorn). Den gamla kylanläggningen (version 1) finns kvar i git-historiken.

- **4 RINGAR** (A-D): egen längd (STEG), egna slag (SLAG), egen takt (1/32 till 1/4 med trioler). Olika längder ger polyrytmer.
- **MÅL**: varje ring styr en av 16 saker: VOLYM, PAN, SMUTS, EKO, FILTER, PUMP, KROSS, SUB, ISPROPP, BAKLÄNGES, HOPPA, HALVFART, OMKAST, TRYCKFALL, FLASHGAS, KONDENS.
- **SLIR**: ringen vrider sig långsamt, inte i hela steg. Slagen halkar av rutnätet och hittar tillbaka.
- **DRAG**, **KANT**, **SVANS**: vartannat steg släpar eller rusar, hård eller mjuk start, kort eller lång svans.
- **GLID**: **GREPP** (rutnätet drar i slagen), **ACCENT** med eget glidande mönster, **STÖK** (seedat, samma varje varv), **EKO**.
- **LÅS**: alla ringar tillbaka på rutnätet direkt. Går att trigga med en hållen MIDI-not.
- **SPELA**: SPOLA, BROMS, HALKA (håll, eller MIDI C#1/D1/D#1), TIDVATTEN, TRÖGHET, KOPPLING, DUELL, KICKSTART, TRYCKVAKT, FILL, SLIRPLATTA, eget mönster (klicka på ringarna), MIDI C3+ = SLAG.
- Snurrande ringar och en spårvy som visar var slagen ligger jämfört med rutnätet.
- Tyst in = tyst ut. Ingen latens.

Status: 2.1 (28 nov 2026): 4 ringar, SCENER (4 st, glider in), MIDI-styrning med färdig mappning för Novation Launch Control och Launch Control XL, 221 lägen, 16 mål (FILTER, PUMP, KROSS, SUB, ISPROPP, BAKLÄNGES, HOPPA, HALVFART, OMKAST, TRYCKFALL, FLASHGAS, KONDENS nya), RULL/CHANS/SPÖK/VÄND/FÄRG per ring, ÖS/MOTOR/BREDD/AVFROST, panel 1200 × 640, 201 lägen, SV/EN, tärningar på varje del. Fullversion (låst med samma licensnycklar som förut) och gratis demo för Mac, Windows och Linux.

![LÄCKAGET](docs/LACKAGET-panel.png)

## Köp, demo och manual

- Fullversionen köps i butiken: https://payhip.com/MASKINHALLEN (en bundle-nyckel låser upp alla MASKINHALLEN-maskiner).
- Gratis demo: https://phunkshunz.github.io/maskinhallen/#lackaget
- Manual (svenska och engelska): [docs/LACKAGET-manual.html](docs/LACKAGET-manual.html), följer med i varje zip.

## Bygga zipparna (för Phunkshunz)

Actions → **Bygg LACKAGET-zippar** → *Run workflow*. Efter ca 15 minuter finns sex zippar som artefakter i 3 dagar:
`LACKAGET-macOS/Windows/Linux` (fullversionen, till Payhip) och `LACKAGET-DEMO-macOS/Windows/Linux` (till hemsidan).
Utan nyckel släpper fullversionen igenom ljudet utan effekt.

Nya nycklar: `python3 tools/licens_gen.py --help` (nyckellistan i klartext läggs aldrig i repot). Repot hette tidigare Motstand-VSTi och Faslaset-VSTi; den gamla koden finns i git-historiken.

## Testa motorn

```
g++ -std=c++17 -O2 -Isrc -Itests tests/core_test.cpp -o core_test && ./core_test
g++ -std=c++17 -O2 -Isrc tests/render_demo.cpp -o render_demo && ./render_demo .
```
