# Skrzynka płytki Maszyna Lite (etap 16Ld)

Gotowa skrzynka IP67 z tworzywa + **płyta montażowa do druku 3D** + **szablony wiercenia** otworów pod dławiki.
Źródło: `skrzynka.py` (parametryczne, jedno źródło dla `skrzynka.scad` i plików STL). Licencja GPLv3.

| Plik | Co to jest |
|---|---|
| `plyta.stl` | płyta 237 × 187 × 4 mm na słupki skrzynki; 4 słupki 10 mm pod płytkę (wtapiany gwint M3, otwór Ø4,2), szczeliny na opaski przy każdym przewodzie, ranty usztywniające |
| `szablon_dlugi.stl` | szablon na **obie długie ściany**: 4 × M20 (wyjścia W1–W8 u góry płytki / W9–W15 + LAMPY u dołu, po 2 przewody na dławik) |
| `szablon_krotki.stl` | lewa krótka ściana (strona złącz zasilania): M16 ZAS, M20 CZUJ (2 przewody), M16 CAN, M16 USB |
| `szablon_prawy.stl` | prawa krótka ściana (strona anteny ESP32): M12 membrana odpowietrzająca |
| `skrzynka.scad` | to samo w OpenSCAD (podgląd, zmienna `czesc`) — **wygenerowany**, wymiary zmieniać w `skrzynka.py` |
| `podglad.png`, `render.png` | widok z góry płyty i szablonu; render 3D skrzynki z płytą i płytką |

Po zmianie wymiarów: `pip install manifold3d numpy && python3 skrzynka.py` (sprawdza też odstępy dławików i wysokość).

## Skrzynka do kupienia

**ABS/PC IP67 ok. 250 × 200 × 100 mm** (wnętrze ok. 240 × 190 mm), ze słupkami pod płytę montażową w narożach —
typowa „skrzynka hermetyczna” z Allegro, 30–60 zł. Zmiana względem specyfikacji (200 × 150 × 75): przy płytce
170 × 105 mm w mniejszej skrzynce zostaje 12–20 mm między listwą a ścianą — za mało na 19 przewodów i nakrętki
dławików. W większej jest ok. 35–40 mm z każdej strony.

**Przed drukiem zmierzyć skrzynkę i poprawić w `skrzynka.py`:** `WNETRZE`, `SLUPKI_ROZSTAW` (rozstaw osi słupków,
domyślnie 220 × 170 — strzał), `SLUPKI_WYS`, `DNO`. Jeśli skrzynka ma już płytę montażową z blachy/tworzywa —
można ją wykorzystać i wydrukować tylko słupki, ale wtedy szablony liczą oś dławików od innej wysokości.

## Montaż

1. Wydrukować płytę (PETG albo ASA, 3 obrysy, wypełnienie 25–30 %), wtopić 4 × gwint M3 lutownicą.
2. Szablon przyłożyć od zewnątrz, zaczepem pod dno skrzynki; **ścięte naroże szablonu = strona ZAS** (lewa ściana
   patrząc na płytkę napisami do siebie). Drugą długą ścianę wiercić tym samym szablonem odwróconym na drugą
   stronę — ścięte naroże nadal przy ścianie ZAS. Oś otworów: 33,6 mm od spodu skrzynki.
3. Wiercić wiertłem stopniowym: M20 → 20,5 mm, M16 → 16,5 mm, M12 → 12,5 mm. Krawędzie oczyścić (uszczelka dławika).
4. Dławiki M20 z **wkładką 2‑otworową** (przewody Ø5–7 mm, np. 4 × 0,75 mm²); nieużywane otwory zaślepić kołkami
   z kompletu. Membrana M12 × 1,5 po stronie anteny.
5. Płytka na słupkach śrubami M3 × 6, płyta wkrętami do słupków skrzynki. Każdy przewód opaską przez parę szczelin
   przed wtykiem (odciążenie — szarpnięcie wiązki nie wyrywa wtyku).
6. Skrzynkę montować **dławikami w bok albo w dół, nigdy do góry**; na przewodach pętla okapowa przed dławikiem.

Do kupienia: skrzynka, 8 × dławik M20 (z wkładkami 2‑otworowymi), 3 × M16, membrana M12, 4 × wtapiany gwint M3,
4 × śruba M3 × 6, ~20 opasek 2,5 mm.

## Do sprawdzenia

1. Wymiary kupionej skrzynki (powyżej) — ewentualnie poprawić i wygenerować STL na nowo.
2. Oś dławików 30,6 mm nad dnem zakłada wtyk listwy 5 mm nad płytką — po zakupie wtyków (15EDGK 3,5 mm) zmierzyć
   `WTYK_NAD_PCB`.
3. Bluetooth przez ściankę ABS — przed zamknięciem sprawdzić zasięg do tabletu w kabinie.
