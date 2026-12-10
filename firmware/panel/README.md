# Firmware panelu przełączników (etap 22d)

Panel: [hardware/panel](../../hardware/panel) (ESP32‑S3‑MINI‑1, piny w `kicad/README.md`). Protokół: [docs/MASZYNA.md](../../docs/MASZYNA.md#panel-przełączników-etap-22d). Licencja GPLv3.

- **Bluetooth LE** do płytki Maszyna (nie do tabletu): co 100 ms i przy każdej zmianie raport 8 bajtów (PGN 162), z płytki
  powiadomienia 12 bajtów (PGN 163) → diody sekcji jak na ekranie Navigatora, pierścień START, e‑papier.
- **Parowanie:** START przytrzymany przy włączaniu (albo pierwsze uruchomienie) → panel łączy się z pierwszą płytką
  SmartSteer w zasięgu i ją zapamiętuje; potem łączy się tylko z nią. Dioda stanu: biała miga = parowanie, niebieska miga =
  szuka, zielona = połączony, żółta = słaba bateria (< 15 %), czerwona miga = alarm w Navigatorze.
- **Wejścia:** 4 × TCA9534 (0x20–0x23) — sekcja k: w górę bit 2(k−1), w dół 2(k−1)+1, AUTO bit 26, ŚWIATŁO 27; START IO2,
  roller TMAG5111 (IO5/IO6, 4 zmiany = 1 krok), wciśnięcie rollera IO4.
- **Diody:** 2 × IS31FL3236A (0x3C, 0x3F), kanały R, G, B kolejno: sekcje 1–13, dioda stanu, pierścień START.
- **E‑papier 4,2"** (GDEY042T81, biblioteka GxEPD2): dawka zadana / rzeczywista, ciśnienie, zbiornik, START, AUTO, bateria —
  odświeżany najwyżej co 5 s i tylko przy zmianie; moduł bez zasilania między odświeżeniami.
- **Bateria** 6 × AA: pomiar co minutę (dzielnik 1 M / 220 k włączany na chwilę), 9,0 V = 100 %, 6,0 V = 0 %.
- **Uśpienie:** 5 min bez połączenia i bez ruchu → deep sleep; budzi dźwignia, START albo roller.
- **Panel hydrauliki** (ten sam firmware): rozpoznany po braku rezystora na IO41, bit13 w raporcie — tryb „Hydraulika” w etapie 23b.

Budowa: `pio run -d firmware/panel` (w Actions plik `panel-firmware.bin`). Testy logiki:
`cd test && g++ -std=c++17 -I ../src ../src/panel_core.cpp test_panel.cpp && ./a.out` (wektory wspólne z Navigatorem i płytką Maszyna).

Do sprawdzenia na prototypie: kierunek rollera (w razie odwrotnego — zamienić A/B), który styk dźwigni to „góra”
(`hardware/panel/kicad/panel.py`), jasność diod pod soczewką, pobór w uśpieniu.
