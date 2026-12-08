# Firmware płytki Maszyna (ESP32) — etap 18a + wersja Lite (16Lc)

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

## Jeszcze nie (18b)

Tryb zgodny z AgOpenGPS (PGN 239 z AgIO przez Wi‑Fi), silnik 15 A (PWM, kierunek, prąd — dopisać do PGN 160/161), ustawienia czujnika ciśnienia z Navigatora, prąd lamp (IS BTS50015).

## Budowa i wgrywanie

```
pio run -d firmware/maszyna                          # obie płytki
pio run -d firmware/maszyna -e maszyna -t upload      # pełna, przez USB-C
pio run -d firmware/maszyna -e maszyna-lite -t upload # Lite
```

Gotowy plik `maszyna-firmware.bin` jest w każdej budowie GitHub Actions (Artifacts). Bez PlatformIO: `esptool.py write_flash 0x10000 maszyna-firmware.bin` (bootloader i partycje — pierwsze wgranie przez PlatformIO).

Testy logiki na komputerze: `cd test && g++ -std=c++17 -I ../src ../src/protocol.cpp ../src/machine.cpp ../src/sensors.cpp test_main.cpp -o t && ./t`.
Wektory ramek są wspólne z Navigatorem (`SprayerFirmwareVectorTest.kt`).

## Próba bez płytki (płytka ESP32 DevKit)

Zwykły ESP32 DevKit z wgranym firmware: Navigator → Oprysk → Ustawienia → USB (port COM) albo Bluetooth. Powinno być „Łączność z płytką: OK”, prędkość „brak” (bez GPS), ciśnienie „brak”. Wyjęcie kabla → po 0,5 s zabezpieczenie.
