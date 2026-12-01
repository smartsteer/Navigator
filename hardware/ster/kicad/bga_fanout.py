"""Wyprowadzenie BGA (etap 15c2): przelotki „dogbone” między kulkami MAPBGA‑196 0,8 mm (U5, i.MXRT1062). GPLv3.
Użycie: /usr/bin/python3 bga_fanout.py ster.kicad_pcb

- Dwa zewnętrzne pierścienie kulek: sygnały bez przelotek (Freerouting wyprowadza je po F.Cu między polami).
- Kulki głębiej oraz każda kulka GND / V3V3_STER: krótka ścieżka 0,127 mm po skosie do przelotki 0,4/0,2 mm w środku
  między 4 polami, skos w stronę „swojej” ćwiartki (każde miejsce między kulkami zajmuje najwyżej jedna przelotka).
  GND i V3V3_STER schodzą przelotką prosto do płaszczyzn In1 / In2; reszta dalej po B.Cu (Freerouting).
- Ścieżki i przelotki są zablokowane, żeby router ich nie przesuwał (DSN eksportuje je jako „fix”)."""
import sys

import pcbnew

MM = pcbnew.FromMM
pcb = sys.argv[1]
b = pcbnew.LoadBoard(pcb)
u = b.FindFootprintByReference("U5")
c = u.GetPosition()
ROWS = "ABCDEFGHJKLMNP"
PLANES = ("GND", "V3V3_STER")
for t in list(b.GetTracks()):  # ponowne uruchomienie: stare wyprowadzenie z nazwą grupy znika
    if t.IsLocked() and u.GetBoundingBox().Contains(t.GetPosition()):
        b.Remove(t)
n = 0
for p in u.Pads():
    net = p.GetNetname()
    if not net:
        continue
    r, col = ROWS.index(p.GetNumber()[0]), int(p.GetNumber()[1:]) - 1
    ring = min(r, col, 13 - r, 13 - col)
    if ring < 2 and net not in PLANES:
        continue
    pp = p.GetPosition()
    sx = 1 if pp.x >= c.x else -1
    sy = 1 if pp.y >= c.y else -1
    vp = pcbnew.VECTOR2I(pp.x + sx * MM(0.4), pp.y + sy * MM(0.4))
    v = pcbnew.PCB_VIA(b)
    v.SetPosition(vp)
    v.SetWidth(MM(0.4))
    v.SetDrill(MM(0.2))
    v.SetNet(p.GetNet())
    v.SetLocked(True)
    b.Add(v)
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(pp)
    t.SetEnd(vp)
    t.SetWidth(MM(0.127))
    t.SetLayer(pcbnew.F_Cu)
    t.SetNet(p.GetNet())
    t.SetLocked(True)
    b.Add(t)
    n += 1
b.Save(pcb)
print("przelotki BGA:", n)
