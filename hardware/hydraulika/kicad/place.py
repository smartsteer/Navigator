"""
Panel hydrauliki (etap 23c): obrys płytki pod obudowę ../obudowa, wycięcia, rozmieszczenie elementów.
Położenia z ../../panel/obudowa/README.md, tabela „Panel hydrauliki” (x od lewej, y od krawędzi przy operatorze)
→ KiCad: X = x, Y = 150 − y. Funkcje 1–6 = rząd przedni (y = 42), 7–12 = rząd tylny (y = 100).
Na podstawie place.py panelu oprysku (ta sama metoda rozmieszczania drobnych elementów).
Uruchomienie: /usr/bin/python3 place.py   (zmienia hydraulika.kicad_pcb)
"""
import math

import pcbnew
from shapely.geometry import Point, Polygon, box
from shapely.ops import unary_union

MM = pcbnew.FromMM
B = pcbnew.LoadBoard("hydraulika.kicad_pcb")
B.SetCopperLayerCount(4)   # 4 warstwy: In1 masa, In2 3,3 V — jak panel oprysku
D = 150.0


def P(x, y):
    """punkt z układu obudowy → płytka (mm)"""
    return x, D - y


# ---------------------------------------------------------------- obrys (wnętrze obudowy − 4 mm, minus słupki śrub pokrywy)
def rrect(x0, y0, x1, y1, r):   # r: [lewy‑przód, prawy‑przód, prawy‑tył, lewy‑tył] w układzie obudowy
    pts = []
    corners = [((x0 + r[0], y0 + r[0]), r[0], 180, 270), ((x1 - r[1], y0 + r[1]), r[1], 270, 360),
               ((x1 - r[2], y1 - r[2]), r[2], 0, 90), ((x0 + r[3], y1 - r[3]), r[3], 90, 180)]
    for (cx, cy), rr, a0, a1 in corners:
        for k in range(13):
            a = math.radians(a0 + (a1 - a0) * k / 12)
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return Polygon(pts)


outline = rrect(4, 4, 276, 146, [18, 18, 18, 18])   # obudowa R22 − 4 mm
SRUBY = [(60, 7.5), (140, 7.5), (220, 7.5), (60, 142.5), (140, 142.5), (220, 142.5), (7.5, 75), (272.5, 88)]
outline = outline.difference(unary_union([Point(p).buffer(5.5, 24) for p in SRUBY]))
# wycięcia pod korpusy elementów panelowych (głębsze niż 19 mm pod płytą)
holes = [Point(255, 108).buffer(13, 48),            # HYDR. AKTYWNA Ø22 (korpus ~Ø24)
         Point(255, 68).buffer(13, 48),             # STOP Ø22
         box(255 - 11, 28 - 8, 255 + 11, 28 + 8)]    # włącznik kołyskowy 19,2 × 12,9 (z luzem)


def edge_poly(poly):
    c = list(poly.exterior.coords)
    for (x1, y1), (x2, y2) in zip(c, c[1:]):
        s = pcbnew.PCB_SHAPE(B)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pcbnew.VECTOR2I(MM(x1), MM(D - y1)))
        s.SetEnd(pcbnew.VECTOR2I(MM(x2), MM(D - y2)))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(MM(0.1))
        B.Add(s)


for d in list(B.GetDrawings()):
    if d.GetLayer() == pcbnew.Edge_Cuts:
        B.Remove(d)
edge_poly(outline)
for h in holes:
    edge_poly(h)

fp = {f.GetReference(): f for f in B.GetFootprints()}
by_val = lambda pre: sorted([r for r, f in fp.items() if f.GetValue().startswith(pre)],
                            key=lambda r: int("".join(c for c in r if c.isdigit())))


def put(ref, x, y, rot=0, lock=True):
    f = fp[ref]
    X, Y = P(x, y)
    f.SetOrientationDegrees(rot)
    f.SetPosition(pcbnew.VECTOR2I(MM(X), MM(Y)))
    f.SetLocked(lock)


# ---------------------------------------------------------------- elementy panelowe (pozycje z obudowy)
LEV = [(30 + 38 * k, 42) for k in range(6)] + [(30 + 38 * k, 100) for k in range(6)]
funs = sorted(by_val("FUNKCJA"), key=lambda r: int(fp[r].GetValue().split()[1]))
for r, (x, y) in zip(funs, LEV):
    put(r, x, y, 0)
leds = [r for r in by_val("RGB 5mm WA F")]
leds.sort(key=lambda r: int(fp[r].GetValue().split("F")[-1]))
for r, (x, y) in zip(leds, LEV):
    put(r, x + 14, y + 14, 0)
put(by_val("RGB 5mm WA STAN")[0], 255, 140, 270)   # obrót 270°: bez kolizji ze słupkiem (262, 132)
mh = sorted([r for r in fp if r.startswith("H")], key=lambda r: int(r[1:]))
for r, (x, y) in zip(mh, [(18, 18), (262, 18), (18, 132), (262, 132), (125, 71)]):
    put(r, x, y)

# ---------------------------------------------------------------- układy (pas między rzędami i prawa kolumna)
put([r for r, f in fp.items() if "ESP32" in f.GetValue()][0], 180, 135.75, 0)   # antena do tylnej krawędzi
put(by_val("IS31FL3236A")[0], 80, 74, 0)
put(by_val("IS31FL3236A")[1], 185, 74, 0)
exps = by_val("TCA9534")
for r, (x, y) in zip(exps, [(45, 80), (105, 82), (150, 80), (210, 82)]):
    put(r, x, y, 0)
put([r for r, f in fp.items() if f.GetValue() == "TPS62177DQC"][0], 228, 50, 0)
put(by_val("BATERIA")[0], 228, 88, 90)
put(by_val("WLACZNIK")[0], 232, 28, 90)
put(by_val("HYDR. AKTYWNA")[0], 238, 125, 0)
put(by_val("STOP")[0], 234, 68, 90)
put(by_val("PROG")[0], 150, 128, 90)

# ---------------------------------------------------------------- drobne elementy: obok układu, z którym dzielą sieć
locked = {r for r, f in fp.items() if f.IsLocked()}
POWER = {"GND", "V3V3", "VIN", ""}


def bbox(f):
    b = f.GetCourtyard(pcbnew.F_CrtYd).BBox() if f.GetCourtyard(pcbnew.F_CrtYd).OutlineCount() else f.GetBoundingBox(False, False)
    return box(pcbnew.ToMM(b.GetLeft()), pcbnew.ToMM(b.GetTop()), pcbnew.ToMM(b.GetRight()), pcbnew.ToMM(b.GetBottom()))


board = Polygon([(x, D - y) for x, y in outline.exterior.coords]).buffer(-1.0)
forbid = [Polygon([(x, D - y) for x, y in h.exterior.coords]).buffer(1.0) for h in holes]
# antena ESP32 i ściany kieszeni rollera (1 mm nad płytką)
esp = fp[[r for r, f in fp.items() if "ESP32" in f.GetValue()][0]]
ex, ey = pcbnew.ToMM(esp.GetPosition().x), pcbnew.ToMM(esp.GetPosition().y)
forbid.append(box(ex - 23, ey - 30, ex + 23, ey - 5))
occupied = [bbox(fp[r]).buffer(0.4) for r in locked] + forbid


def free(shape):
    return board.contains(shape) and not any(shape.intersects(o) for o in occupied)


owner = {}
for r, f in fp.items():
    if r in locked:
        continue
    nets = {p.GetNetname() for p in f.Pads()} - POWER
    best = None
    for o in locked:
        if o.startswith(("H", "SW")):
            continue
        if nets & {p.GetNetname() for p in fp[o].Pads()}:
            best = o
            break
    if best is None:  # kondensatory odsprzęgające: najbliższy układ z tym samym zasilaniem — wg kolejności numerów
        best = [o for o in locked if o.startswith("U")][sum(map(ord, r)) % len([o for o in locked if o.startswith("U")])]
    owner[r] = best

for r, o in sorted(owner.items(), key=lambda kv: kv[1]):
    f = fp[r]
    cx, cy = pcbnew.ToMM(fp[o].GetPosition().x), pcbnew.ToMM(fp[o].GetPosition().y)
    placed = False
    for rad in [x * 0.5 for x in range(4, 120)]:
        for k in range(max(8, int(rad * 3))):
            a = 2 * math.pi * k / max(8, int(rad * 3))
            for rot in (0, 90):
                f.SetOrientationDegrees(rot)
                f.SetPosition(pcbnew.VECTOR2I(MM(cx + rad * math.cos(a)), MM(cy + rad * math.sin(a))))
                s = bbox(f).buffer(0.25)
                if free(s):
                    occupied.append(s)
                    placed = True
                    break
            if placed:
                break
        if placed:
            break
    if not placed:
        print("nie zmieściło się:", r)

B.Save("hydraulika.kicad_pcb")
print("elementów:", len(fp))
