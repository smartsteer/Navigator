# Panel hydrauliki — pliki do zamówienia w JLCPCB

Wygenerowane `../../narzedzia/fab_jlcpcb.py` z `../kicad/hydraulika.kicad_pcb` (2026-12-12, etap 23c2). Stan płytki:
**wszystkie połączenia poprowadzone, DRC bez błędów elektrycznych** (zostają uwagi o sitodruku i wiszące końcówki ścieżek).

- `hydraulika_gerber_jlcpcb.zip` — Gerber 4 warstwy + wiercenia.
- `hydraulika_bom_jlcpcb.csv` — lista części z kolumną **MPN** (numery z `../../panel/kicad/mpn.csv`; dźwignie, przyciski Ø22
  i złącza bez numerów — kupić osobno albo dopasować w JLCPCB).
- `hydraulika_cpl_jlcpcb.csv` — rozmieszczenie (obroty sprawdzić w podglądzie JLCPCB).

**Parametry zamówienia:** jak panel oprysku — 4 warstwy, 1,6 mm, miedź 1 oz, przelotki 0,45/0,2 i 0,6/0,3,
odstęp/ścieżka 0,15/0,2 mm. Stos: F.Cu sygnały, In1 masa, In2 3,3 V (jeden krótki odcinek sygnału przy C15), B.Cu sygnały.

**Montaż:** SMD z wierzchu w JLCPCB; dźwignie, diody 5 mm, przyciski i złącza JST przewlekane (THT albo samemu).

**Przed zamówieniem** — lista „Do sprawdzenia przez elektronika” w `../kicad/README.md`. Najlepiej zamówić razem z panelem oprysku.
