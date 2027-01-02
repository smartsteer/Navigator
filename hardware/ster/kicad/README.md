# Płytka Ster — schemat jako kod (etap 15b)

Schemat płytki Ster w SKiDL → netlista KiCad. Specyfikacja: [`../README.md`](../README.md). Licencja GPLv3.
Na podstawie AgOpenGPS (© Brian Tischler i współtwórcy, GPLv3), pliki `TeensyModules/AIO Standard v4/PCB Build/AIO v4.5 Std/`
(PCB EasyEDA, „Ampseal pinout.jpg”) i `TeensyModules/AIO v4 Firmware/` z github.com/AgOpenGPS-Official/Boards.

| Plik | Co to |
|---|---|
| `ster.py` | schemat — źródło prawdy; `pip install skidl==1.2.3`, potem `python3 ster.py` → `ster.net` (bez bibliotek KiCad — wszystkie części zdefiniowane w kodzie) |
| `ster.net` | netlista KiCad (248 części, 208 sieci) do 15c |
| `imxrt1062_kulki.csv` | wszystkie 196 kulek MIMXRT1062 (MAPBGA‑196): kulka, sygnał, pin Teensy 4.1 |
| `bga196.py` → `smartsteer_ster.pretty` | obudowa MAPBGA‑196 12 × 12 mm / 0,8 mm (pola NSMD 0,40 mm); reszta obudów z bibliotek KiCad 7 |
| `place.py` | obrys 110 × 80 mm, 4 warstwy, rozmieszczenie (etap 15c1) |
| `netclass.py` | klasy połączeń: Default 0,15/0,127 mm (przelotka 0,45/0,2), Moc 1,2 mm, Zasilanie 0,4 mm, RF 0,35 mm, USB 0,2 mm |
| `bga_fanout.py` | wyprowadzenie BGA (15c2): przelotki 0,4/0,2 między kulkami, zablokowane |
| `mpn.csv` | wartość → MPN (+ LCSC) do BOM JLCPCB (`fab_jlcpcb.py`) — LCSC uzupełnić dla układów bez numeru |
| `ster.kicad_pcb`, `ster.kicad_pro` | płytka: rozmieszczenie, płaszczyzny In1 = GND, In2 = V3V3_STER, ścieżki ok. 80 % (15c2a); podgląd `../plytka_sciezki.png` |

Kolejność (narzędzia: `../../narzedzia/README.md`): `ster.py` → `kinet2pcb -i ster.net -w -l .` → `netclass.py` → `place.py`
→ `plaszczyzny.py ster.kicad_pcb In1.Cu:GND In2.Cu:V3V3_STER` → (15c2) wyprowadzenie BGA, Freerouting, `dotrasuj.py`, wylewki mocy,
`drc.py`, `fab_jlcpcb.py`.

`ster.py` przy każdym uruchomieniu sprawdza (assert): AMPSEAL 1:1 z AIO v4.5 Std (poza 13 i 19 — CAN Maszyna), piny
Teensy z firmware AIO na tych samych kulkach co w Teensy 4.1, wszystkie kulki zasilania i masy podłączone; ERC bez uwag.

**Mapa kulek** pochodzi z `bga_pinout_t41` (PJRC, w repozytorium SparkFun MicroMod Teensy) i jest zgodna z kartą NXP
IMXRT1060CEC (tabele 86–87) dla wszystkich 196 kulek. Rdzeń (DCDC 1,1 V, kondensatory, kwarce 24 MHz / 32 kHz, flash QSPI
na SD_B1, bootloader MKL02 na JTAG/POR_B/BOOT_MODE0, kluczowanie 3,3 V przez PMIC_ON_REQ) odtworzony z połączeń
otwartego projektu SparkFun MicroMod Teensy (CC BY-SA 4.0) — czyli tak jak w Teensy 4.x, więc Teensy Loader działa.

## AMPSEAL 23 — ta sama wiązka co AIO v4.5 Std

| Pin | AIO v4.5 Std | Ster |
|---|---|---|
| 1 | 5V WAS | 5 V czujnika kąta (PTC 100 mA) |
| 2 / 3 | WAS High / Low | ADS1115 AIN0 / AIN1 (5 V, adres 0x48) |
| 4, 21, 23 | GND | masa |
| 5 / 6 | LEFT / RIGHT (Cytron) | wyjścia mostka DRV8701E |
| 7 | LOCK | AOD4185 z 12 V (5 A), dioda gasząca |
| 8 / 9 | Steer / Work | transoptory → piny 32 / 34, przyciski serwisowe |
| 10 | Pres/Rem | zworka: Remote (pin 37, domyślnie) albo ciśnienie (A10) |
| 11 / 12 | A12 / A13 | piny 26 / 27 przez zworki (zwarte) |
| 13 | A14 | **zmiana:** domyślnie CAN „Maszyna” L; zworka 2‑3 → A14 (pin 38) jak AIO |
| 14 / 15 | Speed + / − | transoptor od pinu 36 (otwarty kolektor; zworki: podciągnięcie 12 V, minus do masy) |
| 16 / 17 | CAN H / L | CAN3 (ciągnik / Keya), terminator zworką |
| 18 | Alt cytron pwr | zasilanie mostka; zworka z 12 V zwarta (otworzyć przy osobnym przewodzie) |
| 19 | — (wolny) | **CAN „Maszyna” H** (CAN2, piny 0/1) |
| 20 | +12 V Board | 12 V za idealną diodą |
| 22 | +12 V in | wejście 12 V |

Silnik zostaje na **jednym styku na fazę** (5, 6) i zasilanie 18 — jak AIO, żeby wiązka pasowała (w 15a było „2 + 2”,
ale AMPSEAL 23 nie ma wolnych pinów). Sprawdzić prąd styku przy przekroju przewodu (lista niżej).

## Piny Teensy → pad i.MXRT (te używane na płytce)

| Pin Teensy | Pad i.MXRT | Kulka BGA | Na płytce Ster |
|---|---|---|---|
| 0 | GPIO_AD_B0_03 | G11 | CAN2 RX → MCP2562 „Maszyna” |
| 1 | GPIO_AD_B0_02 | M11 | CAN2 TX → MCP2562 „Maszyna” |
| 2 | GPIO_EMC_04 | F2 | PWM silnika → DRV8701E EN |
| 3 | GPIO_EMC_05 | G5 | LOCK (2N7002 → AOD4185) + zworka nSLEEP |
| 4 | GPIO_EMC_06 | H5 | kierunek → DRV8701E PH |
| 5 | GPIO_EMC_08 | H3 | dioda: zasilanie |
| 6 | GPIO_B0_10 | D9 | dioda: Ethernet |
| 7 | GPIO_B1_01 | B11 | Serial2 RX (zapas) |
| 8 | GPIO_B1_00 | A11 | Serial2 TX (zapas) |
| 9 | GPIO_B0_11 | A10 | dioda: GPS czerwona |
| 10 | GPIO_B0_00 | D7 | dioda: GPS zielona |
| 11 | GPIO_B0_02 | E8 | dioda: autoster czuwanie |
| 12 | GPIO_B0_01 | E7 | dioda: autoster aktywny |
| 13 | GPIO_B0_03 | D8 | dioda: GGA |
| 14 | GPIO_AD_B1_02 | L11 | Serial3 TX → radio RTK |
| 15 | GPIO_AD_B1_03 | M12 | Serial3 RX ← radio RTK |
| 18 | GPIO_AD_B1_01 | K11 | I²C SDA → ADS1115 (translator 5 V) |
| 19 | GPIO_AD_B1_00 | J11 | I²C SCL → ADS1115 |
| 20 | GPIO_AD_B1_10 | L13 | Serial5 TX → IMU |
| 21 | GPIO_AD_B1_11 | J13 | Serial5 RX ← IMU (TM171 / BNO085 RVC) |
| 24 | GPIO_AD_B0_12 | K14 | A10 ciśnienie (dzielnik 10k/20k, 4–20 mA zworką) |
| 26 | GPIO_AD_B1_14 | G12 | A12 ← AMPSEAL 11 |
| 27 | GPIO_AD_B1_15 | J14 | A13 ← AMPSEAL 12 |
| 28 | GPIO_EMC_32 | D5 | Serial7 RX ← ZED‑F9P TXD |
| 29 | GPIO_EMC_31 | C5 | Serial7 TX → ZED‑F9P RXD |
| 30 | GPIO_EMC_37 | E4 | CAN3 RX (ciągnik / Keya) |
| 31 | GPIO_EMC_36 | C3 | CAN3 TX |
| 32 | GPIO_B0_12 | C10 | STEERSW ← transoptor |
| 33 | GPIO_EMC_07 | H4 | nFAULT DRV8701E (nowe, firmware 17) |
| 34 | GPIO_B1_13 | D14 | WORKSW ← transoptor |
| 36 | GPIO_B1_02 | C11 | impuls prędkości → transoptor |
| 37 | GPIO_B1_03 | D11 | REMOTE ← transoptor |
| 38 | GPIO_AD_B1_12 | H12 | A14 ← AMPSEAL 13 (zworka 2‑3) |
| 41 | GPIO_AD_B1_05 | K12 | A17 prąd silnika (SO DRV8701E, 60 mV/A) |

Ethernet RMII jak Teensy 4.1: GPIO_B1_04…B1_11, B1_14/B1_15 (MDC/MDIO), B0_14 reset, B0_15 power‑down, zegar 50 MHz
z GPIO_B1_10 do XI układu PHY. Flash QSPI: GPIO_SD_B1_06…11.

## Zmiany względem specyfikacji 15a

- Procesor **MIMXRT1062DVL6A** (12 × 12 mm, raster 0,8 mm) zamiast DVJ6A (to 10 × 10 mm, 0,65 mm — trudne na 4 warstwach JLCPCB).
  Rozkład kulek identyczny; Teensy 4.1 ma DVJ6A, firmware nie widzi różnicy.
- Przetwornica **LMR33620** (2 A, rodzina i piny jak LMR33610 na płytkach Maszyna; wejście do 36 V) zamiast LMR16020.
- LOCK na **AOD4185** (P‑MOSFET D‑PAK, jak Maszyna Lite) z Zenerem na bramce zamiast IRF5305 TO‑220.
- ADS1115 zasilany 5 V z translatorami I²C (2 × BSS138) — jak AIO, żeby czujnik kąta 0–5 V nie przekraczał zasilania ADC.
- Zasilanie z USB‑C przy programowaniu bez 12 V (dioda VBUS → 5 V).
- Dioda stanu przy każdym wejściu Steer/Work/Remote.

## Rozmieszczenie (15c1, 2026-11-28)

Płytka **110 × 80 mm** (w 15a cel 100 × 75 — nie zmieściło się z AMPSEAL 23 o szerokości 61 mm i dwoma kondensatorami
1000 µF; Hammond 1455N2201 ma 103 × 160 wewnątrz — do potwierdzenia przy obudowie).
- Dół: AMPSEAL 23 (krawędź obudowy na krawędzi płytki), nad nim mostek silnika (4 × BUK7J1R4) i DRV8701E, LOCK (AOD4185) z lewej.
- Prawy dół: wejście 12 V (idealna dioda 2 × BUK7J1R4 + LM74700, TVS SMCJ24A), LMR33620 z dławikiem, 2 × 1000 µF przy krawędzi.
- Góra: RJ45 (lewy róg), USB‑C procesora, USB‑C GPS, SMA anteny (prawy róg, nad ZED‑F9P). Prawa krawędź: JST GH radio RTK i IMU.
- Środek: i.MXRT1062 (strefa 16 × 16 mm wolna od drobnych części na wyprowadzenie BGA), flash, MKL02, kwarce, DP83825I między procesorem a RJ45.

Zmiany obudów: RJ45 **HR911105A** (LCSC C12074, jest w bibliotece KiCad) zamiast HR913550A; przyciski TS‑1187A na footprincie
**TL3342** (5,2 × 5,2 mm, 4 pady — TS‑1187A ma ten sam rozstaw, sprawdzić przy zakupie); DP83825I na QFN‑24 3 × 3 mm 0,4 mm,
pole 1,75 × 1,6 mm (sprawdzić z rysunkiem RMQ0024A).

DP83825I — numery pinów z karty TI SNLS638C (tabela 4‑1). Tryb RMII „follower” jak Teensy 4.1: 50 MHz z procesora na XI (13),
XO (12) i pin 2 wolne; biblioteki NativeEthernet/QNEthernet same ustawiają rejestr RCSR (0x17) = 0x0081. Paski (piny 2, 4, 17,
18, 20, 22) zostają na wewnętrznych ściągnięciach jak w Teensy 4.1 (adres PHY 0).

## Do sprawdzenia (przed 15c i przez elektronika)

1. RJ45 HR911105A: piny diod 9–12 (zielona 11/12, żółta 9/10) z karty producenta przed zamówieniem.
2. DP83825I: pole centralne (rysunek RMQ0024A), RBIAS 6,49 kΩ, czy firmware AIO (NativeEthernet) ustawia tryb 50 MHz — jak Teensy 4.1.
3. Styk AMPSEAL dla silnika (5, 6, 18): prąd ciągły silnika na kierownicy u właściciela; w razie potrzeby grubszy przewód.
4. LMR33620 do 36 V za SMCJ24A (napięcie zacisku ok. 39 V przy pełnym udarze) — jak na płytkach Maszyna; ewentualnie TVS 22 V.
5. Lista z [`../README.md`](../README.md) (bootloader PJRC, zasilanie anteny, RF 50 Ω, TM171).

## Ścieżki (15c2a, 2026-12-01)

Kolejność: `netclass.py` (Default 0,127/0,127, przelotka 0,4/0,2; ZasilanieBGA 0,25 mm) → `bga_fanout.py` (89 przelotek:
kulki od 3. pierścienia w głąb oraz wszystkie GND / V3V3_STER; dwa zewnętrzne pierścienie wychodzą po F.Cu) → eksport DSN →
`dsn_bez_plaszczyzn.py` → `dsn_bez_sieci.py … GND V3V3_STER` + usunięcie `(net GND)` / `(net V3V3_STER)` z zablokowanych
elementów (inaczej Freerouting 1.9 staje na oknie z ostrzeżeniem) + sygnały tylko F/B → Freerouting 1.9 (`-mp 20 -mt 0`,
ok. 50 min na 2 rdzeniach) → `../../maszyna/kicad/ses2pcb.py` → `dotrasuj.py --napraw --plaszczyzny In1.Cu,In2.Cu
--mala-przelotka 0.4/0.2 --min-szer 0.127` (pady masy i 3,3 V przelotką do płaszczyzn) → `sprzatnij.py`.

Stan: **0 naruszeń odstępów**, 109 padów niepołączonych (z ok. 500 na starcie; 16 to GND / 3,3 V, reszta głównie sygnały
BGA: Ethernet RMII, JTAG/SWD, LED‑y, QSPI 07/08, kwarce, zasilania rdzenia VDD_SNVS / NVCC_PLL / VDD_USB_CAP) oraz silnik
(SILNIK_LEFT/RIGHT, MOT_BOCZNIK — i tak do zrobienia wylewkami). Druga runda Freeroutingu na samych brakach (istniejące
ścieżki jako „fix”) nie skończyła w 70 min — przerwana.

Do zrobienia (15c2b): poprawić wyprowadzenie (część kulek 2. pierścienia też przelotką; kwarce i kondensatory rdzenia bliżej
kulek), wylewki silnika i 12 V (`strefy_mocy.py`), dokończyć połączenia (Freerouting na brakach albo ręcznie w KiCad),
DRC, `fab_jlcpcb.py ster.kicad_pcb ../produkcja ster mpn.csv`. **Nie zamawiać przed DRC bez niepołączonych.**

## Próba 15c2b (2026-12-03) — sygnały także na In2

`dsn_ster.py` → Freerouting 1.9 (`-mp 30 -mt 0`, 62 min) z **In2.Cu jako warstwą sygnałową** (In1 = masa bez sygnałów),
wynik zapisany w `proba_in2.ses`. Import: przed `ses2pcb.py` zablokować ścieżki/przelotki GND i V3V3_STER (SES ich nie
zawiera — inaczej `ses2pcb.py` je usunie), po imporcie odblokować.

| Wariant | Niepołączone pady | Naruszenia odstępów | Uwagi |
|---|---|---|---|
| stan 15c2a (w `ster.kicad_pcb`, bez zmian) | 109 | 0 | sygnały tylko F/B |
| Freerouting z In2 (`proba_in2.ses`) | 63 | 78 | sygnały prawie wszystkie; błędy odstępów = ścieżki przy GND/3,3 V „bez sieci” w DSN |
| + `dotrasuj.py --napraw --wewn In2.Cu` | 81 | 6 | płaszczyzna 3,3 V na In2 pocięta na 19 wysp → 24 braki V3V3_STER |
| + `dotrasuj.py --napraw` (bez In2) | 97 | — | `--napraw` usuwa 129 elementów |

Wniosek: na 4 warstwach BGA 0,8 mm z 196 kulkami nie domyka się automatem. Sygnały na In2 prawie wystarczają, ale tną
płaszczyznę 3,3 V. Do decyzji: (a) **6 warstw** (GND / sygnał / 3,3 V / sygnał), (b) In2 jako warstwa sygnałowa, a 3,3 V
do kulek ścieżkami 0,25–0,3 mm z wysp połączonych przelotkami, (c) dokończenie ręcznie w KiCad (ok. 30 sieci). Płytka
w repozytorium zostaje w stanie 15c2a.

## 15c2b wariant 4 warstwy (decyzja 2026-12-03) — stan w `ster.kicad_pcb`

In1 = masa (płaszczyzna, bez sygnałów), **In2 = warstwa sygnałowa**, 3,3 V (V3V3_STER) prowadzona ścieżkami przez
Freerouting; strefa 3,3 V na In2 zostaje jako wypełnienie wolnych miejsc. Klasa Zasilanie: odstęp 0,127 mm (było 0,15 —
Freerouting widział masę „bez sieci” z odstępem 0,127 i robił 78 kolizji).

Kolejność: `dsn_ster.py ster.kicad_pcb ster.dsn` (domyślnie usuwa tylko GND) → Freerouting `-mp 8 -mt 0` (ok. 80 min;
przy `-mp 30` nie skończył w 3 h, a 1.9 nic nie zapisuje w trakcie) → zablokować ścieżki GND → `ses2pcb.py proba_in2.ses`
→ odblokować → `dotrasuj.py --bez-plaszczyzny V3V3_STER --wewn In2.Cu --plaszczyzny In1.Cu --siatka 0.025
--mala-przelotka 0.4/0.2 --min-szer 0.127` → `dotrasuj.py --napraw --chron GND,V3V3_STER … --max 0` → `sprzatnij.py` ×3.
Nowe opcje `dotrasuj.py`: `--chron` (napraw nie usuwa tych sieci), `--bez-plaszczyzny` (kawałki sieci łączone ścieżką).

Stan: **0 naruszeń odstępów, 63 niepołączone** (było 109): 3,3 V ×8, GND ×6 (przelotki do In1), Ethernet RMII przy
DP83825I ×10, JTAG/SWD/DEBUG ×7, diody LED ×5, kwarce, VDD_SNVS, silnik (MOT_*, LOCK, SILNIK_RIGHT — wylewkami).
Automaty się nasyciły (dotrasuj: 67 → 60). Dalej: przysunąć DP83825I i kwarce do BGA albo poluzować okolice
(`dotrasuj.py --zwolnij U?`), wylewki silnika `strefy_mocy.py`, resztę ręcznie w KiCad.

## 15c2b, kolejna runda (2026-12-05)

`dotrasuj.py` z tymi samymi opcjami co wyżej (bez `--chron`, bez `--napraw`) + `sprzatnij.py` ×3: **63 → 56 niepołączonych,
0 naruszeń odstępów** (8 × `hole_clearance` jak dotąd — do przejrzenia w KiCad). Druga runda i `--najpierw SILNIK_RIGHT,
MOT_BOCZNIK,LOCK` nic już nie dały. Próba `--zwolnij U9,Y1,Y2` (zerwanie ścieżek wokół DP83825I i kwarców) pogorszyła
wynik do 77 — odrzucona. Automat bez przesuwania części jest nasycony.

Zostało (sieć ×liczba padów, zwykle 1 połączenie): GND ×6, V3V3_STER ×5 (przelotki do płaszczyzn), Ethernet RMII przy
DP83825I (ENET_RX0/RX1/TX0/RX_ER/CRS_DV/REF_CLK_50M/MDC/RST/PWDN), JTAG/SWD/DEBUG (TDI/TDO/TCK/MOD, SWD_CLK, SWO, EN,
PROGRAM, BOOT_MODE0), LED_PIN5/6/9/11/12, XTALI/XTALO, VDD_SNVS_IN/CAP, NVCC_PLL, USB_VBUS_MCU, silnik (SILNIK_RIGHT,
MOT_BOCZNIK, LOCK, MOT_PWM_PIN2, MOT_DIR_PIN4, MOT_nFAULT), wejścia (WORK_WE, REMOTE_WE, PRESSURE_A10, A12B/A13B_MCU,
SDA, SDA_5V, SERIAL2_RX, RADIO_DO_SERIAL3_RX, PWM2_PIN3).

## 15c2b — przesunięcie części i nowa runda (2026-12-10, decyzja właściciela: „przesuń i automat”)

Kulki ENET (A12–E12) są w prawym górnym rogu BGA, a DP83825I stał z lewej — 10 sygnałów RMII szło przez całe BGA.
Zmiana w `place.py`: **RJ45 z (15; 16,5) na (66,5; 16,5)** (ta sama górna krawędź, 51,5 mm w prawo), **DP83825I tuż przy
kulkach ENET (60; 27)**, **kwarc 24 MHz pod kulkami XTALI/XTALO (50,5; 36,3)**, otwór H2 z (60; 4,5) na (4,5; 4,5).
Potem cała ścieżka od nowa: drobne elementy (`place.py`), wyprowadzenie BGA, `dsn_ster.py` → Freerouting `-mp 8`
(**15 min zamiast 80**) → `ses2pcb.py` → `dotrasuj.py` (jak wyżej) → `--napraw --chron GND,V3V3_STER --max 0` → `sprzatnij.py` ×3
→ druga runda `dotrasuj.py`.

Wynik: **35 niepołączonych (było 56), 0 naruszeń odstępów** (8 × `hole_clearance` jak dotąd). Ethernet RMII połączony prawie
cały (zostało ENET_PWDN). Zostało: **GND × ok. 10** (pady przy BGA i pod MOSFET‑ami bez miejsca na przelotkę do In1), V3V3_STER,
NVCC_PLL, DEBUG_EN, SERIAL5_RX/TX, SCL, RADIO_DO_SERIAL3_RX, ETH_LED_LINK, MOT_CPH, MOT_PRAD_A17, SILNIK_RIGHT, V12_SILNIK
(silnik — wylewkami `strefy_mocy.py`). Podgląd: `../plytka_sciezki.png`.
**Uwaga do obudowy:** RJ45 jest teraz w środku górnej krawędzi (obok USB‑C GPS), nie w lewym rogu.

## 15c2b — reguły JLCPCB „multilayer” i przelotki w padach (2026-12-20, decyzja właściciela: zostają 4 warstwy, do końca)

- Reguły zbliżone do granic JLCPCB dla 4 warstw 1 oz (strona capabilities: ścieżka/odstęp 0,09 mm, przelotka 0,15/0,25 mm,
  otwór przelotki – ścieżka 0,2 mm): klasa **Default 0,1 / 0,1 mm, przelotka 0,3/0,15 mm**, pierścień min. 0,075 mm.
  Odstęp otwór–miedź zostaje 0,2 mm (jak u JLCPCB). Przelotki 0,15 mm są u JLCPCB droższe (dopłata).
- **GND przy BGA**: 11 przelotek w padach kondensatorów (C17, C23–C26, C30, C31, C34, C36, C43, C60) do In1 —
  `../../narzedzia/przelotka_w_padzie.py --zerwij` (kolidujące ścieżki innych sieci zrywa, potem `dotrasuj.py` prowadzi je od nowa).
  **Przy zamówieniu: Via‑in‑Pad „Epoxy filled & capped”** (dla 4 warstw dopłata albo zapytanie do JLCPCB).
- Freerouting 1.9 na istniejących ścieżkach (DSN z `dsn_ster.py`, `-mp 12`, 10 min) + `ses2pcb.py` (GND zablokowane na czas importu)
  + `dotrasuj.py --napraw --chron GND` (`CLR_MIN=0.1`, `--mala-przelotka 0.3/0.15 --min-szer 0.1`) + `sprzatnij.py`.

Wynik: **23 niepołączone (było 35), wszystkie GND połączone, 0 naruszeń odstępów** (9 × `hole_clearance` 0,177–0,194 mm — do
poprawy). Zostały sygnały przy BGA i DP83825I: DEBUG_EN, ENET_PWDN, ENET_RX0, ENET_TX1, ETH_RD_P, IMU_R1OUT, JTAG_MOD, JTAG_TRST,
N$37/N$38/N$42 (LED), NVCC_PLL, RADIO_DO_SERIAL3_RX, RTC_XTALI, SCL, SERIAL3_TX_DO_RADIA, SERIAL5_TX, VDD_SOC_IN, WORK_WE,
V3V3_STER, silnik (MOT_CPH, SILNIK_RIGHT, V12_SILNIK — wylewkami `strefy_mocy.py`). Router przyrostowy jest nasycony (22–23);
dalej: Freerouting całej płytki od zera z nowymi regułami (w poprzednich przebiegach przy 0,127 mm dał najlepszy wynik).
**Pary różnicowe (USB1, Ethernet) przejrzeć po dokończeniu.** Nie zamawiać.

## 15c2b — Freerouting całej płytki od zera (2026-12-29, zgoda właściciela na Freerouting)

- Usunięte wszystkie niezablokowane ścieżki sygnałowe; zostały wyprowadzenie BGA (zablokowane) oraz ścieżki i przelotki
  GND / V3V3_STER (zablokowane na czas importu). `dsn_ster.py` → Freerouting 1.9 `-mp 10 -mt 0` (14 min na 2 rdzeniach)
  → `ses2pcb.py` → odblokowanie GND/3,3 V → `dotrasuj.py --napraw --chron GND,V3V3_STER --bez-plaszczyzny V3V3_STER
  --wewn In2.Cu --plaszczyzny In1.Cu --siatka 0.025 --mala-przelotka 0.35/0.15 --min-szer 0.1` (`CLR_MIN=0.1`)
  → `sprzatnij.py` → druga runda `dotrasuj.py` bez `--napraw`.
- **Zmiany reguł w `ster.kicad_pro`** (źródło aktualnych reguł; `netclass.py` ma jeszcze stare wartości z 15c2a):
  klasa **Zasilanie odstęp 0,127 → 0,1 mm** (Freerouting widzi masę „bez sieci” z odstępem klasy Default 0,1 —
  przy 0,127 import dawał 158 kolizji, a `--napraw` zrywał połowę płytki: 82 braki); **przelotka Default 0,3 → 0,35 mm**
  (otwór 0,15 bez zmian, pierścień 0,1 mm) — przy 0,3 odstęp otwór–ścieżka wychodził 0,175 mm < 0,2 (ok. 400 naruszeń
  `hole_clearance`), przy 0,35 zostało 18 → po naprawie 8.

Wynik: **15 niepołączonych (było 23), 0 naruszeń odstępów**, 8 × `hole_clearance` (jak dotąd, do przejrzenia).
Zostały: CAN2_TX, ENET_RX1, JTAG_TRST, MOT_PWM_PIN2, PRESSURE_A10, RTC_XTALI, SDA, V3V3_STER ×2, VDD_SNVS_CAP oraz silnik
(MOT_BOCZNIK, SILNIK_RIGHT — wylewkami `strefy_mocy.py`). Podgląd: `../plytka_sciezki.png`. Nie zamawiać.

Druga runda (2026-12-29): Freerouting 1.9 na istniejących ścieżkach (`-mp 12`, 6 min, GND zablokowane na czas importu)
→ 14; `dotrasuj.py` bez `--napraw`, `--siatka 0.02 --margines 20` → **12 niepołączonych, 0 naruszeń odstępów**
(8 × `hole_clearance`). `--napraw` w tej fazie pogarsza (14 → 15). Trzecia runda Freeroutingu staje przy wczytywaniu DSN
(„normalization of net N$34 failed”). Zostały: CAN2_TX, ENET_RX1, JTAG_TRST, RTC_XTALI, SDA, V3V3_STER, VDD_SNVS_CAP
(okolice lewej strony BGA, x 44–48 mm, y 20–30 mm) oraz silnik MOT_BOCZNIK, SILNIK_RIGHT (wylewki).

## 15c2b — przebieg 2026-12-31: router nasycony, reszta do KiCad

- **Naprawa DSN:** sieć N$34 (R59.2) miała zdublowany odcinek F.Cu w przeciwnym kierunku + odcinek 0,0002 mm — przez to
  Freerouting stawał przy wczytywaniu („normalization of net N$34 failed”). Usunięte; DSN wczytuje się poprawnie.
- **`ster.kicad_dru`:** wyjątek `hole_clearance` 0,15 mm tylko dla gniazd USB‑C J2/J5 (kołki NPTH od padów A1/A12/B1/B12
  0,194 mm — z obudowy biblioteki KiCad). DRC: **0 naruszeń miedzi**, zostały tylko sitodruk i `lib_footprint_issues`.
- Próby bez poprawy (płytka zostawiona jak po 2026-12-29 + powyższe): Freerouting 1.9 na istniejących ścieżkach
  (`-mp 20`, 9 min) → 12; `dotrasuj.py` `--siatka 0.02 --margines 25` → 12; automatyczne „wyrwij i poprowadź od nowa”
  (`--wokol` na końcach każdej z 12 sieci, 36 prób) — każda próba 12–21, czyli gorzej albo bez zmian.
- **Zostało 12 połączeń — do ręcznego dokończenia w KiCad** (współrzędne końców w mm):
  CAN2_TX (46,8; 29,6)→U20.1, ENET_RX1 (48,0; 22,8)→(61,8; 26,4), JTAG_TDI U5.F14→U7.7, JTAG_TRST (46,4; 25,2)→(52,8; 20,4),
  RTC_XTALI (45,2; 30,4)→C40.1, SDA (46,8; 28,0)→(35,4; 11,5), SERIAL5_RX U5.J13→JP16.2, V3V3_STER (46,0; 24,8)↔(46,0; 27,2),
  VDD_SNVS_CAP (46,0; 29,6)→C31.1 — wnętrze BGA, lewa/środkowa część; **MOT_BOCZNIK U12.21 i SILNIK_RIGHT U12.23** (górny rząd
  DRV8701E zasłonięty przez SILNIK_LEFT na B.Cu i N$16 na In2); **V12 → JP15.1** (pad odcięty przez V12_FILTR 1,2 mm na B.Cu
  i VIN_12V na In2 — najprościej przesunąć JP15 albo poprowadzić V12 do JP15.1 od strony Q1).

## 15c2b — przebieg 2027-01-02: 12 → 10 niepołączonych (poprawki ręczne skryptem)

- **V12 → JP15.1:** JP15 (zworka „IMU 12 V”) obrócona o 180° — pad V12 od strony U1, N$27 na dole (ścieżka N$27
  przełożona do nowego padu). V12: krótka ścieżka 0,4 mm z padu do przelotki 0,45/0,2 (78,0; 44,8) i B.Cu do istniejącej
  przelotki V12 (80,26; 42,73).
- **MOT_BOCZNIK (SP, U12.21):** SILNIK_LEFT na B.Cu nad U12 poprowadzone prosto do x 67,2 (zamiast skosu nad pinami 19–21);
  przelotka 0,35/0,15 nad pinem 21 → In2 równolegle do N$16 → przelotka (63,85; 46,0) → B.Cu do grubej ścieżki bocznika.
- **`ster.kicad_dru`:** reguła „DRV8701E odprowadzenia pomiarowe” — dla cienkich (≤ 0,2 mm) ścieżek i małych przelotek
  (≤ 0,35 mm) sieci MOT_BOCZNIK / SILNIK_LEFT / SILNIK_RIGHT odstęp 0,1 mm zamiast 0,2 mm klasy Moc (to wejścia pomiarowe
  12 V, nie prąd silnika; grube ścieżki zachowują 0,2 mm).
- DRC: **10 niepołączonych, 0 naruszeń miedzi**. `dotrasuj.py` (z `--najpierw MOT_BOCZNIK,SILNIK_RIGHT`) nic nie dołożył.
- **SILNIK_RIGHT (SH2, U12.23)** — bez drogi: przelotka nad pinem 23 jest możliwa (65,2; 48,3), ale na In2 odcina ją N$15
  i pionowe ścieżki MOT_CPH/VREF/CPL/N$14/N$32, a na B.Cu gruba ścieżka SILNIK_LEFT oddziela ją od sieci SILNIK_RIGHT
  (przelotka 60,98; 56,31). Do KiCad: np. przełożyć N$15 na F.Cu albo poprowadzić SH2 cienko po In2 pod U12 po przesunięciu N$15.
- Zostało (jak wcześniej, wnętrze BGA / DP83825I): CAN2_TX, ENET_RX1, JTAG_TDI, JTAG_TRST, RTC_XTALI, SDA, SERIAL5_RX,
  V3V3_STER, VDD_SNVS_CAP + SILNIK_RIGHT. Nie zamawiać.
