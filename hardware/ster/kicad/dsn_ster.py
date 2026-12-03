"""DSN płytki Ster dla Freeroutingu 1.9 (15c2b): eksport z KiCad, bez stref, bez sieci GND / V3V3_STER (robią je
płaszczyzny In1 / In2), ich ścieżki i przelotki jako „fix” bez sieci; In1.Cu = power (bez sygnałów), In2.Cu = sygnałowa.
Użycie: /usr/bin/python3 dsn_ster.py ster.kicad_pcb ster.dsn [SIEĆ…]   (domyślnie GND; V3V3_STER prowadzona ścieżkami, wariant 4 warstwy)
Potem: xvfb-run java -jar freerouting-1.9.0.jar -de ster.dsn -do ster.ses -mp 30 -mt 0  (ok. 60 min na 2 rdzeniach)."""
import os, re, subprocess, sys, tempfile
import pcbnew
pcb, out = sys.argv[1:3]
SIECI = sys.argv[3:] or ["GND"]   # sieci robione płaszczyznami (domyślnie tylko masa In1; 3,3 V prowadzi Freerouting)
N = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "narzedzia")
t = tempfile.mkdtemp()
pcbnew.ExportSpecctraDSN(pcbnew.LoadBoard(pcb), f"{t}/a.dsn")
subprocess.run([sys.executable, f"{N}/dsn_bez_plaszczyzn.py", f"{t}/a.dsn", f"{t}/b.dsn"], check=True)
subprocess.run([sys.executable, f"{N}/dsn_bez_sieci.py", f"{t}/b.dsn", f"{t}/c.dsn", *SIECI], check=True)
s = open(f"{t}/c.dsn").read().replace("(layer In1.Cu\n      (type signal)", "(layer In1.Cu\n      (type power)", 1)
lines = []
for l in s.split("\n"):
    if re.search(r'\(net "?(%s)"?\)' % "|".join(SIECI), l):
        l = re.sub(r'\(net "?(%s)"?\)' % "|".join(SIECI), "", l).replace("(type route)", "(type fix)")
    lines.append(l)
open(out, "w").write("\n".join(lines))
