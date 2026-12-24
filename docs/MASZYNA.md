# Protokół opryskiwacza SmartSteer (płytki Ster i Maszyna)

Implementacja w Navigatorze: `core/sprayer/SprayerProtocol.kt` (kodowanie/dekodowanie), `core/sprayer/SprayerSim.kt` (symulator), testy w `commonTest/.../sprayer`.

## Układ

```
Tablet (Navigator) ──UDP 192.168.5.x──► płytka Ster ──CAN 250 kbit/s──► płytka Maszyna (opryskiwacz)
```

Wersja **bez autosteru** (mniejsze gospodarstwa): tylko płytka Maszyna, podłączona do tabletu **kablem USB‑C** (port szeregowy, te same ramki co po UDP). Port: USB CDC ACM (Windows: port COM bez sterowników, Android: USB host — zgoda w okienku systemu przy pierwszym podłączeniu), 115200 8N1 (przy CDC prędkość i tak nie ma znaczenia). Navigator wybiera źródło w Oprysk → Ustawienia → Połączenie: Symulator / USB / Płytka Ster (sieć). **Albo Bluetooth (SPP)** — płytka zostaje na opryskiwaczu, z ciągnika idzie tylko zasilanie: Android łączy się ze sparowaną płytką „BT: nazwa — adres”, Windows przez port COM Bluetooth. Te same ramki; przy zerwaniu łącza płytka po 0,5 s zamyka zawory. GPS z tabletu/telefonu albo z odbiornika na Bluetooth — Navigator już to obsługuje. Do kontroli sekcji zalecany odbiornik z dokładnością ≤ 1 m (GPS telefonu ~3–5 m da zakładki i luki na granicy).

## Ramki Navigator ↔ Ster (UDP) / Navigator ↔ Maszyna (USB)

Ramka jak w AgOpenGPS: `0x80 0x81 źródło PGN długość dane CRC`, CRC = młodszy bajt sumy od bajtu źródła do końca danych. Liczby little-endian. PGN 160/161 nie są używane przez AgOpenGPS.

### PGN 160 (0xA0) — polecenie, Navigator → maszyna, co 100 ms (8 bajtów)

| bajt | znaczenie |
|---|---|
| 0 | licznik 0–255, rośnie z każdą ramką |
| 1 | bit0 zawór główny otwarty, bit1 oświetlenie robocze, bit2 zawory Arag 3‑pin (0 = 2‑pin), bit3 zawory z silniczkiem — krańcówka albo stop po prądzie (wtedy bit2 = 0; tylko płytka Lite, inne płytki sterują jak 2‑pin) |
| 2–3 | maska sekcji, bit0 = sekcja 1 … bit12 = sekcja 13; 1 = otwarta |
| 4 | liczba sekcji 1–13 (ustawiana w Navigatorze; płytka uniwersalna ma 13 kanałów) |
| 5 | czas zasilania zaworu 2‑pin po przestawieniu ×100 ms (0 = 3 s); przy silniczku czas maksymalny ruchu (Navigator wysyła 12 s) |
| 6–7 | impuls zaworu regulacyjnego w ms (int16): + więcej cieczy, − mniej; wykonywany **raz na licznik** |
| 8 | *(opcjonalnie, ramka 10 bajtów — etap 18b)* silnik 15 A płytki Maszyna: −100…100 % (int8), + = kierunek A; ramka 8‑bajtowa = silnik stoi |
| 9 | rezerwa (0) |

Regulacja dawki (PID, uczenie zaworu) liczy się w Navigatorze — płytka tylko wykonuje impulsy.

### PGN 161 (0xA1) — stan, maszyna → Navigator, co 100 ms (24 bajty od 18b; starsze 16 / 20 bajtów też czytane)

| bajt | znaczenie |
|---|---|
| 0 | licznik ostatnio wykonanego polecenia |
| 1 | bit0 łączność z płytką Maszyna, bit1 zawór główny otwarty, bit2 oświetlenie wł., bit3 zabezpieczenie aktywne |
| 2–5 | licznik impulsów przepływomierza (uint32, przekręca się) |
| 6–9 | czas między dwoma ostatnimi impulsami, µs (uint32; 0 = brak impulsów od 2 s) |
| 10–11 | ciśnienie ×0,01 bar (0xFFFF = brak czujnika) |
| 12–13 | maska błędów wyjść sekcji (przerwa / zwarcie) |
| 14 | błędy: bit0 zawór główny, bit1 zawór regulacyjny, bit2 oświetlenie, bit3 napięcie zasilania |
| 15 | napięcie zasilania ×0,1 V |
| 16–17 | prędkość z modułu GPS na płytce ×0,01 km/h (0xFFFF = brak fixu) — do pracy bez GPS w tablecie |
| 18 | liczba satelitów GPS płytki |
| 19 | fix GPS płytki: 0 brak, 1 GPS, 2 DGPS/SBAS |
| 20–21 | *(etap 18b, ramka 24 bajty)* prąd silnika 15 A ×0,1 A (0xFFFF = brak pomiaru, np. Lite) |
| 22 | prąd lamp roboczych ×0,1 A (0xFF = brak pomiaru) |
| 23 | bit0: steruje AgOpenGPS przez Wi‑Fi (PGN 239 albo Rate Control) |

Przepływ [l/min] = 60 000 000 / (czas między impulsami µs × impulsy na litr). Impulsy na litr wpisywane w Navigatorze (różne u producentów, np. Arag Wolf 255).

## CAN Ster ↔ Maszyna

250 kbit/s, identyfikatory 11‑bit, 8 bajtów danych. Przewód 4 żyły: 12 V, masa, CAN‑H, CAN‑L (terminatory 120 Ω na obu płytkach, zworka). Moc zaworów osobnym grubym przewodem z ciągnika.

| ID | kierunek | dane |
|---|---|---|
| 0x300 | Ster → Maszyna | bajty 0–5 PGN 160, 6–7 zarezerwowane |
| 0x301 | Ster → Maszyna | bajt 0 licznik, 1–2 impuls zaworu regulacyjnego (int16 ms) |
| 0x380 | Maszyna → Ster | bajty 2–9 PGN 161 (impulsy, czas między impulsami) |
| 0x381 | Maszyna → Ster | bajt 0 licznik, 1 flagi, 2–3 ciśnienie, 4–5 błędy sekcji, 6 błędy, 7 napięcie |
| 0x383 | Maszyna → Ster | bajty 16–19 PGN 161 (GPS płytki) |
| 0x302 | Ster → Maszyna | bajt 0 licznik, 1 moc silnika 15 A (int8 %; wysyłana z każdym poleceniem, 0 = stop) |
| 0x384 | Maszyna → Ster | bajty 20–23 PGN 161 (prąd silnika, prąd lamp, tryb) |
| 0x385 | Maszyna → Ster | PGN 162 — raport panelu przełączników |
| 0x386 / 0x387 | Ster → Maszyna | PGN 163 — wyświetlanie panelu, bajty 0–7 / 8–11 |
| 0x303 | Ster → Maszyna | PGN 164 — zasuwy rozsiewacza (bajty 0–5) |
| 0x382 | Maszyna → Ster | PGN 165 — stan zasuw rozsiewacza (bajty 0–3) |

Płytka Ster składa 0x380 + 0x381 w PGN 161 (bit0 „łączność” = ramki z płytki Maszyna w ostatnich 0,5 s).

## Tryb zgodny z AgOpenGPS (etap 18b)

Płytka Maszyna (pełna i Lite) może pracować jako **moduł maszyny AgOpenGPS** przez Wi‑Fi — np. u klienta, który jeździ
na AgOpenGPS, albo jako zapas. Sieć ustawia się raz przez USB (monitor portu 115200, koniec linii LF):
`WIFI nazwa_sieci haslo` (`WIFI -` kasuje). Płytka łączy się jako **192.168.5.123**, słucha UDP 8888, odpowiada na 9999:
hello (PGN 200 → 123) i skan podsieci (PGN 202 → 203). **PGN 239**: sekcje z bajtów 11–12 (sekcja 1 = bit0), zawór główny
otwarty, gdy włączona jakakolwiek sekcja; typ zaworów, liczba sekcji i czas 2‑pin — ostatnie ustawienia z Navigatora
(zapamiętane w płytce). Zawór regulacyjny stoi (dawka z AgOpenGPS Rate Control — etap 21), silnik 15 A stoi.
**Navigator ma pierwszeństwo**: przez 1 s po jego poleceniu PGN 239 jest ignorowane. Brak PGN 239 przez 0,5 s →
to samo zabezpieczenie co bez Navigatora. Stan PGN 161 bajt 23 bit0 = „steruje AgOpenGPS”.

**Rate Control (etap 21):** w tej samej sieci płytka jest modułem „ESP Rate” programu Rate Controller (UDP 28888 → 29999,
`RC ID n` przez USB) — dawka, zawór regulacyjny i sekcje z RC; szczegóły w firmware/maszyna/README.md.

**Ustawienia czujnika ciśnienia** (typ sygnału, zakres, zero) zostają w Navigatorze: płytka podaje ciśnienie jak dla
czujnika 0,5–4,5 V / 0–10 bar, a Navigator przelicza je na prawdziwy czujnik (`SprayerConfig.sensorBar`) — dzięki temu
zmiana czujnika nie wymaga wgrywania niczego do płytki.

## Panel przełączników (etap 22d)

Panel (hardware/panel, firmware/panel) łączy się przez **Bluetooth LE** z płytką Maszyna (usługa
`8f2a1600-5c1e-4b8a-9d6e-53534d415a00`; cecha raportu `…1601` — zapis 8 bajtów, cecha wyświetlania `…1602` — powiadomienia
12 bajtów). Płytka przekazuje dalej tą samą drogą co PGN 161 (USB / Bluetooth SPP / CAN przez płytkę Ster).
Navigator jest jedynym „szefem” stanu — panel zgłasza tylko położenia, Navigator zamienia zmiany na działania.

### PGN 162 (0xA2) — raport panelu, płytka → Navigator, co 100 ms (8 bajtów)

| bajt | znaczenie |
|---|---|
| 0–1 | dźwignie w górę teraz (bit0 = sekcja 1 … bit12 = sekcja 13), bit13 panel hydrauliki, **bit15 panel połączony** (ustawia płytka: raport w ostatniej 1 s) |
| 2–3 | dźwignie w dół teraz |
| 4 | bit0 START/STOP wciśnięty (panel hydrauliki: HYDR. AKTYWNA), bit1 przełącznik AUTO = auto, bit2 przełącznik ŚWIATŁO = wł., bit3 roller wciśnięty, bit4 STOP (panel hydrauliki) |
| 5 | kroki rollera od startu (int8, przekręca się) |
| 6 | bateria % (0xFF = nieznana) |
| 7 | licznik raportów |

Navigator: dźwignia w górę = sekcja AUTO (albo WŁ. w trybie ręcznym), **w dół = wyłączona (zawsze wygrywa)**, START = START/STOP,
AUTO / ŚWIATŁO = położenie przełącznika, roller = dawka ±1 % na krok, wciśnięcie rollera = dawka zadana. Pierwszy raport po
połączeniu tylko zapamiętuje położenia (bez fałszywych przełączeń).

### PGN 163 (0xA3) — wyświetlanie, Navigator → płytka → panel, co 0,5 s albo przy zmianie (12 bajtów)

| bajt | znaczenie |
|---|---|
| 0–3 | kolory diod sekcji, 2 bity na sekcję: 0 zgaszona, 1 zielona (pryska), 2 żółta (wyłączona przez automat), 3 czerwona (wyłączona / błąd zaworu) |
| 4 | bit0 oprysk START, bit1 dawka AUTO, bit2 oświetlenie, bit3 alarm |
| 5 | jasność diod % |
| 6–7 / 8–9 | dawka zadana / rzeczywista, l/ha |
| 10 | ciśnienie ×0,1 bar (0xFF = brak) |
| 11 | zbiornik % (0xFF = brak) |

CAN (przez płytkę Ster): **0x385** Maszyna → Ster = dane PGN 162; **0x386 / 0x387** Ster → Maszyna = bajty 0–7 / 8–11 PGN 163.

## Bezpieczeństwo

- Brak polecenia (PGN 160 / CAN 0x300) przez **0,5 s** → płytka Maszyna zamyka zawór główny i wszystkie sekcje, zawór regulacyjny zostaje w miejscu, flaga „zabezpieczenie”.
- Zawór 2‑pin zasilany tylko przez ustawiony czas po zmianie stanu (zawory Arag mają wyłączniki krańcowe, ale nie trzymamy prądu bez potrzeby).
- Każde wyjście z diagnostyką przerwy i zwarcia → alarm w Navigatorze (pełna płytka: nFAULT DRV8962; Lite: pomiar prądu każdego mostka).
- Płytka Lite kończy ruch 2‑pin / silniczka po prądzie: krańcówka rozłączyła (był prąd, potem < 50 mA przez 100 ms) albo silniczek zablokowany na końcu (≥ 1,7 A przez 300 ms → hamowanie 100 ms i wyłączenie); zawsze najpóźniej po czasie z bajtu 5.

## Rozsiewacz — zasuwy (etap 20: Navigator 20a/20b, firmware płytki 20c)

### PGN 164 (0xA4) — polecenie zasuw, Navigator → płytka, co 100 ms (6 bajtów)

| bajt | znaczenie |
|---|---|
| 0 | licznik |
| 1 | bit0 lewa otwarta, bit1 prawa otwarta |
| 2 / 3 | otwarcie lewej / prawej ×0,5 % (0–200 = 0–100 %) |
| 4–5 | rezerwa |

Brak ramki przez 0,5 s → płytka zamyka obie zasuwy. CAN przez płytkę Ster: 0x303.

### PGN 165 (0xA5) — stan zasuw, płytka → Navigator, co 100 ms (4 bajty)

| bajt | znaczenie |
|---|---|
| 0 | licznik ostatniego polecenia |
| 1 | bit0 łączność, bit1 błąd lewej, bit2 błąd prawej, bit3 zabezpieczenie |
| 2 / 3 | położenie lewej / prawej ×0,5 % (0xFF = brak czujnika położenia) |

CAN przez płytkę Ster: 0x382. Kodowanie / dekodowanie: `core/spreader/Spreader.kt`.

### Płytka Maszyna (pełna i Lite) — siłowniki zasuw (20c)

- Siłownik (silnik DC 12 V, np. liniowy z krańcówkami) na mostku: **lewa = wyjście sekcji 1, prawa = wyjście sekcji 2**
  (kostka A), A = otwieraj, B = zamykaj, po zatrzymaniu hamowanie 150 ms. Zmiana mostków: `ZASUWY MOSTKI l p` przez USB.
- Mostki zasuw są zajęte, dopóki przychodzi PGN 164; po PGN 160 (z powrotem opryskiwacz) zasuwy się zamykają
  i dopiero potem wyjścia wracają do sekcji.
- **Bez czujnika położenia** (domyślnie): położenie liczone z czasu pracy (`ZASUWY SKOK ms` = pełny skok, domyślnie 8 s).
  Po starcie najpierw zamknięcie do oporu (bazowanie), przy 0 % i 100 % dojazd z zapasem (20 % skoku, min. 1 s) — siłownik
  staje na krańcówce i położenie się zeruje. Płytka Lite kończy ruch wcześniej po prądzie (krańcówka rozłączyła / blokada)
  i zgłasza przerwę (ruch z połowy skoku bez prądu) oraz blokadę w połowie skoku. W PGN 165 położenie = 0xFF.
- **Z czujnikiem** (potencjometr lewej zasuwy na wejściu czujnika ciśnienia — w rozsiewaczu wolne; prawa nie ma wolnego
  wejścia w tej wersji płytek): `ZASUWY CZUJNIK 1`, kalibracja `ZASUWY KAL 0` (zamknięta) i `ZASUWY KAL 100` (otwarta);
  dojazd do ±1 %, brak ruchu czujnika przez 1,5 s = błąd, napięcie poza zakresem = błąd czujnika.
- Błąd zasuwy (bit1/bit2 PGN 165) kasuje się nowym poleceniem innego otwarcia. Pełna płytka: także nFAULT mostka.

#### Siłowniki przez przekaźniki (domyślnie, decyzja właściciela 2026-12-24: siłowniki nieznane — przekaźniki na zapas)

Na każdą zasuwę **2 przekaźniki samochodowe 12 V, przełączne 5‑pin (SPDT, 30/40 A, najlepiej z diodą lub rezystorem
na cewce)** w wiązce, w puszce przy rozsiewaczu. Wyjście płytki zasila tylko cewki (~0,15 A), więc prąd siłownika
może być dowolny.

| przekaźnik | 85 (cewka) | 86 (cewka) | 30 (wspólny) | 87a (rozwierny) | 87 (zwierny) |
|---|---|---|---|---|---|
| OTWÓRZ | wyjście płytki A | masa | przewód 1 siłownika | masa | +12 V z bezpiecznika |
| ZAMKNIJ | wyjście płytki B | masa | przewód 2 siłownika | masa | +12 V z bezpiecznika |

- +12 V do styków 87 grubym przewodem prosto z akumulatora przez bezpiecznik dobrany do siłownika (np. 15–20 A),
  nie z płytki.
- Oba przekaźniki puszczone = oba przewody siłownika na masie = siłownik hamowany (tak samo stoi po zaniku sygnału).
  Firmware nigdy nie włącza obu naraz, przed zmianą kierunku robi przerwę 150 ms.
- Przy przekaźnikach koniec ruchu jest liczony tylko z czasu skoku (albo z czujnika położenia): prąd na płytce to prąd
  cewek, więc wykrywanie krańcówki / przerwy po prądzie (Lite) jest wyłączone. Siłownik musi mieć własne krańcówki
  albo sprzęgło przeciążeniowe — na końcach firmware dojeżdża z zapasem czasu.
- Siłownik małego prądu (≤ 2 A) można podłączyć wprost do płytki: `ZASUWY PRZEKAZNIK 0` (wtedy płytka Lite kończy
  ruch po prądzie).
