# Firmware płytki Maszyna (ESP32) — etapy 18a, 18b + wersja Lite (16Lc)

Płytka: [hardware/maszyna](../../hardware/maszyna) (piny z `kicad/maszyna.py`). Protokół: [docs/MASZYNA.md](../../docs/MASZYNA.md). Licencja GPLv3.

## Co robi (18a)

- Odbiera **PGN 160** z Navigatora przez **USB‑C** (CH340C, 115200) i **Bluetooth SPP** („SmartSteer Maszyna”), a z płytki Ster przez **CAN** 0x300/0x301 (250 kbit/s; zworka JP_CAN założona = CAN wyłączony).
- Co 100 ms wysyła **PGN 161** (USB, Bluetooth, a po CAN 0x380/0x381/0x383 — tylko gdy płytka Ster coś nadaje).
- **Zabezpieczenie:** brak poleceń przez 0,5 s → zawór główny i sekcje zamknięte, impuls zaworu regulacyjnego skasowany (zawór zostaje w miejscu), zielona dioda miga. Oświetlenie zostaje, jak było (nie gaśnie nagle w nocy).
- Po starcie: mostki uśpione, rejestry wyzerowane; potem wszystkie zawory przestawiane na **zamknięte** (2‑pin też, bo ich położenie po zaniku zasilania jest nieznane).
- Zawory **3‑pin**: wyjście A = sygnał na stałe. **2‑pin**: biegunowość przez czas z Navigatora (domyślnie 3 s), potem wyłączone.
- Zawory przestawiane **kolejno co 50 ms** (najpierw główny) — mniejszy szczyt prądu.
- Sekcje na mostkach w kolejności płytki (`BRIDGE_SECTION` w `src/machine.h` = ta sama tabela co w `hardware/maszyna/kicad/maszyna.py`) — kostka A ma sekcje 1–13 na pinach 1–26 bez zmian.
- **Zawór regulacyjny:** impulsy ms z Navigatora wykonywane raz na licznik, zaległe się sumują (jak w symulatorze), po impulsie 100 ms hamowania.
- Przepływomierz: przerwanie na GPIO35, czas między impulsami (gdy przerwa > 1,5 × ostatni okres — podawana przerwa, szybsza reakcja na zamknięcie).
- ADS1115: ciśnienie (0,5–4,5 V albo 4–20 mA, zakres w `src/config.h`, domyślnie 10 bar) i napięcie zasilania (alarm < 10,5 V i > 16 V).
- GPS L76K: prędkość z RMC, satelity i fix z GGA.
- Błędy mostków: nFAULT 8 × DRV8962 przez 74HC165 (jeden układ = 2 mostki — błąd zgłaszany dla obu). **Przerwy w obwodzie DRV8962 nie wykrywa** (tylko zwarcie, przegrzanie, za niskie napięcie).
- Watchdog 2 s.

## Płytka Maszyna Lite (`env:maszyna-lite`, etap 16Lc)

Ten sam kod logiki (`machine.cpp`, `protocol.cpp`, `sensors.cpp`), osobny `src/main_lite.cpp` i `src/config_lite.h`
(piny z `hardware/maszyna-lite/kicad/lite.py`). Plik: `.pio/build/maszyna-lite/firmware.bin`, w Actions `maszyna-lite-firmware.bin`.

- Wyjścia: 4 × 74HC595, 2 bity na mostek DRV8870 (bit 2k = IN1, 2k+1 = IN2; wyjście k = sekcja k+1, 13 główny, 14 regulacyjny), nOE trzymane w 1 do pierwszego zapisu.
- Prąd każdego mostka (bocznik 0,15 Ω → 74HC4067 → GPIO34, ADC 0 dB): co 3 ms następny kanał, obieg ~45 ms. Kanały multipleksera wg `LITE_MUX_CH` (kanał 10 wolny).
- **Typ zaworu „silniczek”** (bit3 PGN 160): koniec ruchu, gdy krańcówka rozłączy (prąd < 50 mA przez 100 ms po ruchu) albo silnik stanie na końcu (≥ 1,7 A przez 300 ms → hamowanie 100 ms, wyłączenie); najpóźniej po czasie maksymalnym.
- 2‑pin: koniec po zaniku prądu (krańcówki Arag) zamiast pełnych 3 s. 3‑pin: sygnał na stałe (zamknięty = IN1 0, IN2 1).
- Błędy wyjść z prądu: **przerwa** = ruch ze znanego położenia bez prądu przez 0,5 s; **zwarcie** = 2‑pin / 3‑pin na ograniczeniu ≥ 1 s. Pierwszy ruch po starcie nie zgłasza przerwy (zawór mógł już stać w miejscu).
- Ciśnienie (GPIO36) i zasilanie (GPIO39, dzielnik 100k/15k) z ADC1 ESP32 z kalibracją eFuse; brak GPS (prędkość w PGN 161 = brak).
- **Ryzyko do sprawdzenia:** ESP32 przy 0 dB słabo mierzy poniżej ~50–100 mV (≈ 0,3–0,7 A na boczniku). Próg „płynie” 100 mA może nie zadziałać przy bardzo słabych zaworach — wtedy ruch kończy się po czasie (jak dotąd), a przerwa może być zgłaszana fałszywie. Rozwiązanie sprzętowe: wzmacniacz ×10 przed multiplekserem (lista elektronika, pkt 5).

## Etap 18b

- **Tryb AgOpenGPS przez Wi‑Fi** (obie płytki): `WIFI nazwa haslo` przez USB, potem płytka = moduł maszyny 192.168.5.123
  (PGN 239 → sekcje, hello, skan). Navigator ma pierwszeństwo. Opis: [docs/MASZYNA.md](../../docs/MASZYNA.md#tryb-zgodny-z-agopengps-etap-18b).
  Logika w `aog.cpp` (testy), Wi‑Fi/UDP w `net_aog.h`. Na podstawie AgOpenGPS Machine_UDP_v5 (GPLv3).
- **Silnik 15 A** (pełna płytka): PGN 160 bajt 8 (−100…100 %) / CAN 0x302, PWM 20 kHz na EN DRV8701E, kierunek PH,
  łagodny rozruch 4 %/10 ms, zmiana kierunku przez 0, stop przy zabezpieczeniu i w trybie AgOpenGPS.
- **Prądy**: lampy z IS BTS50015 (AIN2, 0,1 V/A), silnik z SO DRV8701E (AIN3, 60 mV/A) → PGN 161 bajty 20–22 (CAN 0x384).
- **Czujnik ciśnienia**: ustawienia (sygnał, zakres, zero) są w Navigatorze — płytka bez zmian (patrz docs/MASZYNA.md).

## Panel przełączników (22d)

Obie płytki są serwerem **Bluetooth LE** dla panelu (`ble_panel.h`, obok Bluetooth SPP): raport panelu → PGN 162 do
Navigatora (USB / SPP, CAN 0x385), PGN 163 z Navigatora (albo CAN 0x386/0x387) → powiadomienie do panelu. Logika
przekaźnika (`PanelRelay`) w `protocol.cpp`, testy w `test/`.

## Tryb „Hydraulika” (23b)

Płytka (pełna albo Lite) przełączana raz przez USB: `TRYB HYDRAULIKA` / `TRYB OPRYSK` (restart). W trybie hydrauliki
wyjścia sterowane **tylko panelem hydrauliki** przez BLE (Navigator nie steruje zaworami, lampy i silnik 15 A wyłączone),
nazwa BLE „SmartSteer Hydraulika” (panel hydrauliki łączy się tylko z nią, panel oprysku nigdy):

- dźwignia f w górę = cewka A mostka, w dół = cewka B (cewki do wspólnej masy), oba naraz = nic;
- przycisk **HYDR. AKTYWNA** (START panelu) włącza tylko przy puszczonych dźwigniach, ponowne naciśnięcie = STOP;
  sama gaśnie po 60 s bez ruchu;
- **brak raportu z panelu 0,3 s → wszystkie zawory zamknięte i hydraulika nieaktywna**;
- przypisanie dźwignia → mostek: `HYDR f m` (f 1–13, m 0–15, −1 = nieużywana), `HYDR` wypisuje; domyślnie dźwignia k =
  wyjścia sekcji k (kostka A). Logika w `hydraulics.cpp` (testy), ustawienia w `hydr_cfg.h`.

## AgOpenGPS Rate Control (21)

W tej samej sieci Wi‑Fi co tryb AgOpenGPS płytka (pełna i Lite) jest też modułem **„ESP Rate”** programu Rate Controller
(github.com/SK21/AOG_RC): słucha UDP 28888, wysyła na 29999 (adres rozgłoszeniowy sieci). Numer modułu przez USB: `RC ID n`
(0–15, domyślnie 0). Obsługiwane: PGN 32500 (dawka, kalibracja przepływomierza, Master/Auto, ręczne PWM), 32501 (sekcje),
32502 (ustawienia regulatora), raporty 32400 (dawka rzeczywista, ilość, PWM, Hz), 32401 (ciśnienie ×0,1 bar), 32403
(identyfikacja). Jeden produkt, zawór typu „Standard Valve”: regulator `PIDvalve` przeniesiony z AOG_RC, PWM zamieniane na
impulsy silnika zaworu regulacyjnego (|PWM|/255 × 100 ms co 100 ms). Pierwszeństwo: Navigator > Rate Control > PGN 239.
Bez ramki 32500 przez 4 s RC przestaje sterować (jak w module RC), a po kolejnych 0,5 s działa zwykłe zabezpieczenie.
Logika w `rc.cpp` (testy). Pochodzenie: AOG_RC © SK21 i współtwórcy, GPLv3 (Receive/Send/PID/Rate.ino).

## Zasuwy rozsiewacza (20c)

Obie płytki: **PGN 164** (USB / Bluetooth, z płytki Ster CAN 0x303) → siłowniki zasuw na mostkach sekcji 1 (lewa)
i 2 (prawa), **PGN 165** co 100 ms (CAN 0x382). Brak PGN 164 przez 0,5 s → obie zamykane. Położenie z czasu pracy
(bazowanie do oporu po starcie, dojazd z zapasem na końcach; Lite: koniec ruchu po prądzie) albo z potencjometru lewej
na wejściu ciśnienia. Polecenia USB: `ZASUWY`, `ZASUWY MOSTKI l p`, `ZASUWY SKOK ms`, `ZASUWY CZUJNIK 0|1`,
`ZASUWY KAL 0` / `ZASUWY KAL 100`. Logika w `gates.cpp` (testy), ustawienia w `gates_cfg.h`, opis w docs/MASZYNA.md.
Domyślnie siłowniki przez **2 przekaźniki na zasuwę w wiązce** (`ZASUWY PRZEKAZNIK 1`, schemat w docs/MASZYNA.md) —
koniec ruchu tylko z czasu / czujnika. Siłownik do 2 A wprost na mostku: `ZASUWY PRZEKAZNIK 0`.

## Budowa i wgrywanie

```
pio run -d firmware/maszyna                          # obie płytki
pio run -d firmware/maszyna -e maszyna -t upload      # pełna, przez USB-C
pio run -d firmware/maszyna -e maszyna-lite -t upload # Lite
```

Gotowy plik `maszyna-firmware.bin` jest w każdej budowie GitHub Actions (Artifacts). Bez PlatformIO: `esptool.py write_flash 0x10000 maszyna-firmware.bin` (bootloader i partycje — pierwsze wgranie przez PlatformIO).

Testy logiki na komputerze: `cd test && g++ -std=c++17 -I ../src ../src/protocol.cpp ../src/machine.cpp ../src/sensors.cpp ../src/aog.cpp ../src/hydraulics.cpp ../src/rc.cpp test_main.cpp -o t && ./t`.
Wektory ramek są wspólne z Navigatorem (`SprayerFirmwareVectorTest.kt`).

## Próba bez płytki (płytka ESP32 DevKit)

Zwykły ESP32 DevKit z wgranym firmware: Navigator → Oprysk → Ustawienia → USB (port COM) albo Bluetooth. Powinno być „Łączność z płytką: OK”, prędkość „brak” (bez GPS), ciśnienie „brak”. Wyjęcie kabla → po 0,5 s zabezpieczenie.
