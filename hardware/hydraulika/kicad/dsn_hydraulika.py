"""DSN panelu hydrauliki dla Freeroutingu 1.9 (etap 23c): eksport z KiCad bez stref, bez sieci GND i V3V3 (płaszczyzny
In1 / In2, pady łączy potem dotrasuj.py przelotkami), obie warstwy wewnętrzne jako „power” — sygnały tylko F.Cu / B.Cu
(jak panel oprysku). Użycie: /usr/bin/python3 dsn_hydraulika.py hydraulika.kicad_pcb hydraulika.dsn
Potem: xvfb-run java -jar freerouting-1.9.0.jar -de hydraulika.dsn -do hydraulika.ses -mp 20 -mt 0"""
import os, re, subprocess, sys, tempfile
import pcbnew
pcb, out = sys.argv[1:3]
SIECI = ["GND", "V3V3"]
N = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "narzedzia")
t = tempfile.mkdtemp()
pcbnew.ExportSpecctraDSN(pcbnew.LoadBoard(pcb), f"{t}/a.dsn")
subprocess.run([sys.executable, f"{N}/dsn_bez_plaszczyzn.py", f"{t}/a.dsn", f"{t}/b.dsn"], check=True)
subprocess.run([sys.executable, f"{N}/dsn_bez_sieci.py", f"{t}/b.dsn", f"{t}/c.dsn", *SIECI], check=True)
s = open(f"{t}/c.dsn").read()
for ly in ("In1.Cu", "In2.Cu"):
    s = s.replace(f"(layer {ly}\n      (type signal)", f"(layer {ly}\n      (type power)", 1)
lines = []
for l in s.split("\n"):
    if re.search(r'\(net "?(%s)"?\)' % "|".join(SIECI), l):
        l = re.sub(r'\(net "?(%s)"?\)' % "|".join(SIECI), "", l).replace("(type route)", "(type fix)")
    lines.append(l)
open(out, "w").write("\n".join(lines))
