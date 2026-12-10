# Firmware płytki Ster (etap 17)

Firmware AIO v4 z AgOpenGPS (Teensy 4.1) przeniesiony bez zmian w działaniu autosteru — płytka Ster ma ten sam
procesor (i.MXRT1062 + bootloader PJRC), te same piny i tę samą kostkę AMPSEAL. Licencja GPLv3.
Na podstawie AgOpenGPS (© Brian Tischler i współtwórcy, GPLv3), pliki `TeensyModules/AIO v4 Firmware/AIO_v4_Firmware/*`
z github.com/AgOpenGPS-Official/Boards (stan z 2025-04). Zmiany SmartSteer oznaczone w kodzie „SmartSteer” / `SS_STER`.

## Co doszło względem AIO v4

| Zmiana | Gdzie |
|---|---|
| **Mostek Navigator ↔ płytka Maszyna**: PGN 160 z UDP → CAN2 0x300 / 0x301; CAN 0x380 / 0x381 / 0x383 → PGN 161 do Navigatora co 100 ms, bit „łączność” = ramki z Maszyny w ostatnich 0,5 s. Gdy Navigator milczy > 2 s, Ster nic nie wysyła, a Maszyna sama zamyka zawory po 0,5 s. | `ss_most.*`, `zSmartSteer.ino`, `ReceiveUdp()` |
| **Prąd silnika** z wyjścia SO DRV8701E (bocznik 3 mΩ × 20 = 60 mV/A) przeliczany na jednostki ACS712 z AIO (≈ 10 na 1 A) — próg „Current” w ustawieniach działa jak dotąd | `Autosteer.ino`, `ss::pradJakAcs` |
| **nFAULT DRV8701E** (pin 33): przeciążenie / przegrzanie / za niskie zasilanie mostka wyłącza autoster jak przycisk | `Autosteer.ino` |

CAN2: piny 0 (RX) / 1 (TX), 250 kbit/s, identyfikatory 11‑bit — opis ramek w [docs/MASZYNA.md](../../docs/MASZYNA.md).

## Budowa i wgrywanie

`pio run -e ster` → `.pio/build/ster/firmware.hex` (budowa w GitHub Actions: Artifacts → `maszyna-firmware` →
`ster-firmware.hex`). Wgrywanie Teensy Loaderem przez USB‑C „procesor” — jak do Teensy 4.1 (przycisk PROGRAM na płytce).
`env:aio` = ten sam kod bez zmian prądu i nFAULT (na zwykłą płytkę AIO v4 z Teensy 4.1; mostek CAN2 nic nie robi bez
nadajnika CAN na pinach 0/1).

Testy logiki mostka na komputerze: `cd test && g++ -std=c++17 -I ../src ../src/ss_most.cpp test_most.cpp && ./a.out`.

## Czeka (17b)

**IMU TM171** — brak karty katalogowej / opisu protokołu (prędkość, ramka, przechył/kurs). Do czasu jej dostarczenia
złącze IMU obsługuje **BNO085 w trybie RVC** (Serial5, firmware AIO bez zmian). Potrzebne od właściciela: instrukcja TM171
albo zrzut kilku sekund danych z jego portu (np. z terminala).
