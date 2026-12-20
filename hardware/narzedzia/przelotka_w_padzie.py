"""Przelotka w padzie (via-in-pad, do zalania i zaślepienia — JLCPCB „Epoxy filled & capped”) dla padów,
których nie da się połączyć z płaszczyzną inaczej. Próbuje środek padu i przesunięcia wzdłuż padu; zostawia tylko
przelotki bez nowych naruszeń odstępów (DRC KiCad).
Użycie: /usr/bin/python3 przelotka_w_padzie.py plytka.kicad_pcb REF:PAD[,REF:PAD…] [--przelotka 0.3/0.15]"""
import argparse, re, sys
import pcbnew
ap = argparse.ArgumentParser()
ap.add_argument("pcb"); ap.add_argument("pady")
ap.add_argument("--przelotka", default="0.3/0.15")
ap.add_argument("--zerwij", action="store_true", help="kolidujące ścieżki innych sieci usunąć (potem dotrasuj.py je poprowadzi od nowa)")
a = ap.parse_args()
vd, vh = map(float, a.przelotka.split("/"))
MM, TM = pcbnew.FromMM, pcbnew.ToMM
cele = [p.split(":") for p in a.pady.split(",") if p]


def bledy(b, kolizje=None):
    pcbnew.WriteDRCReport(b, "/tmp/vip.rpt", pcbnew.EDA_UNITS_MILLIMETRES, False)
    s = open("/tmp/vip.rpt").read()
    zle = set()
    for blk in s.split("\n["):
        if blk.startswith(("clearance]", "hole_clearance]", "shorting_items]", "hole_near_hole]", "tracks_crossing]", "copper_edge_clearance]")):
            vias = re.findall(r"@\(([-\d.]+) mm, ([-\d.]+) mm\): Via", blk)
            for x, y in vias:
                zle.add((round(float(x), 3), round(float(y), 3)))
            if kolizje is not None and vias:
                kolizje.append(blk)
    return zle


import math
b = pcbnew.LoadBoard(a.pcb)
przed = bledy(b)
for ref, num in cele:
    ok = False
    pad = [p for p in b.FindFootprintByReference(ref).Pads() if p.GetNumber() == num][0]
    c = pad.GetPosition(); s = pad.GetSize(); ang = pad.GetOrientation().AsRadians()
    dl = max(0.0, (TM(max(s.x, s.y)) - vd) / 2)
    ux, uy = (math.cos(ang), -math.sin(ang)) if s.x >= s.y else (math.sin(ang), math.cos(ang))
    for k in (0, 1, -1, 0.5, -0.5):
        x, y = TM(c.x) + ux * dl * k, TM(c.y) + uy * dl * k
        v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(x), MM(y))); v.SetWidth(MM(vd)); v.SetDrill(MM(vh))
        v.SetNet(pad.GetNet()); b.Add(v)
        kol = []
        if not (bledy(b, kol) - przed):
            print(f"{ref}:{num} przelotka w padzie ({x:.3f}; {y:.3f})"); ok = True; break
        moje = [k_ for k_ in kol if f"@({x:.4f} mm, {y:.4f} mm): Via" in k_]
        inne = [re.findall(r"@\(([-\d.]+) mm, ([-\d.]+) mm\): (\w+) \[([^\]]*)\] on ([\w.]+)", k_) for k_ in moje]
        inne = [e for k_ in inne for e in k_ if e[2] != "Via" or (abs(float(e[0]) - x) > 1e-3 or abs(float(e[1]) - y) > 1e-3)]
        if a.zerwij and inne and all(e[2] == "Track" and e[3] not in ("GND", "V3V3_STER") for e in inne):
            # kolidujące odcinki usunąć (nie wracają — dotrasuj.py poprowadzi te sieci od nowa)
            usun = [t for t in b.GetTracks() if t.GetClass() == "PCB_TRACK" and not t.IsLocked()
                    and any(t.GetNetname() == net and t.GetLayerName() == lay and t.HitTest(pcbnew.VECTOR2I(MM(float(ex)), MM(float(ey))), MM(0.01))
                            for ex, ey, _, net, lay in inne)]
            for t in usun:
                b.Remove(t)
            if not (bledy(b) - przed):
                print(f"{ref}:{num} przelotka w padzie ({x:.3f}; {y:.3f}), zerwane do ponownego poprowadzenia: " + ", ".join(sorted({e[3] for e in inne})))
                ok = True; break
        b.Remove(v)
    if not ok:
        print(f"{ref}:{num} — nie mieści się")
b.Save(a.pcb)
