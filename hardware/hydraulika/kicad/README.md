# Panel hydrauliki — płytka KiCad 7 (etap 23c)

Płytka pod obudowę z `../obudowa` („włóż, skręć, działa”): 12 dźwigni, 12 diod przy dźwigniach i dioda stanu
wlutowane na pozycjach z tabeli „Panel hydrauliki” w `../../panel/obudowa/README.md`. Ten sam schemat bloków i firmware
co panel oprysku (`../../panel/kicad`, `../../../firmware/panel`). Licencja GPLv3.

| Plik | Co to |
|---|---|
| `hydraulika.py` | schemat jako kod (SKiDL) — kopia `panel.py` z różnicami w nagłówku; `/usr/bin/python3 hydraulika.py` → `hydraulika.net` |
| `place.py` | obrys (wnętrze obudowy 280 × 150 − 4 mm, wycięcia na słupki śrub pokrywy, HYDR. AKTYWNA, STOP i włącznik), rozmieszczenie |
| `netclass.py` | klasy połączeń (jak panel oprysku) |
| `dsn_hydraulika.py` | DSN dla Freeroutingu: bez GND / V3V3 (płaszczyzny In1 / In2), sygnały tylko na F.Cu / B.Cu |
| `fp-lib-table` | biblioteka dźwigni wspólna z panelem oprysku (`../../panel/kicad/smartsteer_panel.pretty`) |
| `../produkcja` | Gerber, BOM (MPN z `../../panel/kicad/mpn.csv`), CPL dla JLCPCB |

Kolejność: `hydraulika.py` → `kinet2pcb -i hydraulika.net -w -nb -l /usr/share/kicad/footprints ../../panel/kicad` → `netclass.py`
→ `place.py` → `przelotki_ep.py hydraulika.kicad_pcb U7 U8` → `tie_pins.py` → `do_padu_ep.py hydraulika.kicad_pcb U7 U8`
→ `plaszczyzny.py hydraulika.kicad_pcb In1.Cu:GND In2.Cu:V3V3` → `dsn_hydraulika.py` → Freerouting 1.9 (`-mp 20 -mt 0`, ok. 1 min)
→ `ses2pcb.py` → `dotrasuj.py --napraw --plaszczyzny In1.Cu,In2.Cu` (+ `--zwolnij U4,U3` na resztki) → `sprzatnij.py` → `drc.py` → `fab_jlcpcb.py`.

## Stan (2026-12-10)

Schemat (ERC 0 błędów), rozmieszczenie (DRC bez kolizji), ścieżki: **6 niepołączonych, 0 naruszeń odstępów** —
wszystkie przy ekspanderach U3/U4 i rezystorach obok (zasilanie 3,3 V i masa do płaszczyzn: brak miejsca na przelotkę
między ścieżkami diod): U4 pad 8 (GND), ścieżka GND przy (80; 80), C8, R22, R29 (V3V3), U3 pad 16 (V3V3).
Do dokończenia ręcznie w KiCad (kilka minut — przesunąć przelotki diod) i dopiero potem Gerber (`fab_jlcpcb.py`). **Nie zamawiać.**
Podgląd: `../plytka_sciezki.png`.

## Połączenia panelu (różnice względem panelu oprysku)

- Dźwignie: funkcje 1–6 = rząd przedni (y = 42), 7–12 = rząd tylny (y = 100); wejścia ekspanderów jak sekcje 1–12
  panelu oprysku (w górę 2(f−1), w dół 2(f−1)+1). Wejścia 24–25 wolne, **STOP** (JST‑XH 2 pin) na wejściu 26.
- **HYDR. AKTYWNA** Ø22 z pierścieniem RGB na złączu 6‑pin jak START w panelu oprysku (IO2 + kanały pierścienia).
- Diody: kanały IS31FL3236A jak w panelu oprysku (diody 1–12, kanały „sekcji 13” wolne, potem STAN i pierścień) — firmware bez zmian.
- Bez rollera, czujnika światła, e‑papieru; IO41 bez rezystora = firmware rozpoznaje panel hydrauliki.
- Dioda stanu w (255, 140) obrócona o 270° (inaczej koliduje ze słupkiem (262, 132)).

## Do sprawdzenia przez elektronika (przed zamówieniem)

1. Jak w panelu oprysku: rozstaw nóżek dźwigni, diody RGB (kolejność nóżek), R_EXT, pobór w uśpieniu.
2. Przyciski Ø22 (HYDR. AKTYWNA z podświetleniem 3 V, STOP bez) — głębokość korpusu w wycięciach płytki.
3. Paski z opisem funkcji (wgłębienia 34 × 8 w pokrywie) nie kolidują z diodami (dioda w (x + 14, y + 14)).
