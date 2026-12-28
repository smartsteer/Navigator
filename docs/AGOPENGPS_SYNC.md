# Zmiany z AgOpenGPS — dziennik cotygodniowego sprawdzania

Zaplanowane zadanie „Navigator – zmiany z AgOpenGPS” (poniedziałki rano) sprawdza nowe zmiany w
github.com/AgOpenGPS-Official/AgOpenGPS w plikach, z których przenosiliśmy kod, i:
- bezpieczne poprawki (obliczenia, NMEA, protokół płytek, NTRIP, import pól) przenosi samo, z testem;
- zmiany w sterowaniu, sekcjach, zawrotach i nadzorze tylko opisuje niżej — wchodzą po zgodzie właściciela.

**Ostatnie sprawdzenie: 2026-12-28**

## Czeka na decyzję

1. **Import ISOXML: dziury w polu (oczka wodne, kępy drzew) jako przeszkody** — 2026-12-28
   - Co zmienili w AgOpenGPS: przy wczytywaniu pola z pliku ISOXML (TASKDATA.XML) zachowują wewnętrzne granice,
     które są dziurami w obrysie pola (dotąd je gubili). Commit d8719b1 (PR #1267):
     https://github.com/AgOpenGPS-Official/AgOpenGPS/commit/d8719b1 , https://github.com/AgOpenGPS-Official/AgOpenGPS/pull/1267
   - Jak jest u nas: Navigator przy imporcie ISOXML bierze tylko obrys zewnętrzny i linie prowadzenia — dziury pomija
     (to nasz własny kod w core/io/FieldImport.kt, nie przeniesiony z AgOpenGPS).
   - Propozycja: wczytywać wewnętrzne granice pola z ISOXML (w obrysie pola linia typu 2) jako przeszkody pola,
     tak jak przeszkody zaznaczane ręcznie; z testem w ImportTest.
   - Dlaczego czeka: przeszkody wyłączają sekcje — po tej zmianie na polach z importu maszyna zacznie sama
     zamykać sekcje nad dziurami. To zmiana zachowania sekcji, więc potrzebna Twoja zgoda.
   - Co sprawdzić w polu: zaimportować pole z oczkiem/kępą z programu biurowego, zobaczyć czy przeszkoda leży
     we właściwym miejscu na mapie i czy sekcje zamykają się i otwierają na jej krawędzi.
   - Uwaga: treści commita nie dało się otworzyć (WebFetch bez zgody) — ocena z opisu commita.

Żeby zatwierdzić pozycję, dopisz przy niej „ZGODA” (albo napisz do Claude’a) — wejdzie w następnym przebiegu.

## Historia

- 2026-11-13 — uruchomienie zadania.
- 2026-11-16 — sprawdzono 4 zmiany (13–16.11). Przeniesiono: nic. Czeka: nic. Pominięto:
  - GPS_Out (osobny program na Windows do wysyłania pozycji NMEA na zewnątrz; PR #1254, commit 2e367b0) — nie mamy go w Navigatorze;
  - poprawka testu „radio fallback” w AgLibrary.Ntrip.Tests (commit 6b609b1) — zmiana tylko w teście, nie w kodzie NTRIP;
  - 2 commity scalające (2634365, e9e5635) — bez własnej treści.
  - Uwaga: w tym przebiegu nie dało się otworzyć stron commitów (WebFetch odmówił); ocena na podstawie opisów commitów i ścieżek zmienionych plików (wyszukiwarka kodu GitHub).
- 2026-11-23 — brak nowych zmian w AgOpenGPS od 16.11 (wyszukiwarka commitów GitHub). Przeniesiono: nic. Czeka: nic. Pominięto: nic.
  - Uwaga: strony commitów i wydań znów nie dały się otworzyć (WebFetch bez zgody); wynik tylko z wyszukiwarki.
- 2026-11-30 — brak nowych zmian w AgOpenGPS od 23.11 (wyszukiwarka commitów GitHub). Przeniesiono: nic. Czeka: nic. Pominięto: nic.
- 2026-12-07 — brak nowych zmian w AgOpenGPS od 30.11 (wyszukiwarka commitów GitHub). Przeniesiono: nic. Czeka: nic. Pominięto: nic.
- 2026-12-14 — sprawdzono 2 zmiany (11–12.12). Przeniesiono: nic. Czeka: nic. Pominięto:
  - ponowne wysyłanie prędkości do modułu ISOBUS co sekundę (PR #1261, commit 2a502e0; najpewniej SourceCode/GPS/Classes/CISOBUS.cs) — Navigator nie ma wyjścia prędkości ISOBUS, plik spoza naszej listy;
  - commit scalający 23274b4 — bez własnej treści.
  - Uwaga: strony commitów znów nie dały się otworzyć (WebFetch bez zgody); ocena na podstawie opisu commita i wyszukiwarki kodu GitHub.
- 2026-12-21 — brak nowych zmian w AgOpenGPS od 14.12 (wyszukiwarka commitów GitHub). Przeniesiono: nic. Czeka: nic. Pominięto: nic.
- 2026-12-28 — sprawdzono 5 zmian (24–25.12). Przeniesiono: nic. Czeka: 1 (dziury w polu z importu ISOXML, commit d8719b1 — patrz wyżej). Pominięto:
  - nowe tłumaczenia urdu i katalońskie z Weblate (d9dd781, d64d86b) — tłumaczenia programu na Windows;
  - 2 commity scalające (f180138, f4f05fd) — bez własnej treści.
