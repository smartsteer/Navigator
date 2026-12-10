"""
Skrzynka płytki Maszyna Lite (etap 16Ld): płyta montażowa do druku 3D do gotowej skrzynki IP67
oraz szablony wiercenia otworów pod dławiki. Licencja GPLv3.

Jedno źródło -> dwa wyjścia:
  * skrzynka.scad  (do podglądu/zmian w OpenSCAD; F5/F6, zmienna `czesc`)
  * plyta.stl, szablon_dlugi.stl, szablon_krotki.stl  (gotowe do druku)

Uruchomienie:  pip install manifold3d numpy  &&  python3 skrzynka.py
Wymiary skrzynki są parametrami poniżej — ZMIERZYĆ kupioną skrzynkę i poprawić przed drukiem.
Układ: X wzdłuż długiej ściany (lewa = strona ZAS/CZUJ/CAN/USB płytki), Y w głąb, Z w górę.
Współrzędne płytki z ../kicad/lite.kicad_pcb (KiCad ma Y w dół, tu odwracamy).
"""
import math
import os
import struct
import sys

# ------------------------------------------------------------------ parametry skrzynki (ZMIERZYĆ)
SKRZ_ZEW = (250.0, 200.0, 100.0)  # wymiary zewnętrzne korpusu z pokrywą [mm]
WNETRZE = (240.0, 190.0)          # wnętrze przy dnie [mm]
DNO = 3.0                         # grubość dna
SLUPKI_ROZSTAW = (220.0, 170.0)   # rozstaw osi 4 słupków skrzynki pod płytę montażową (X, Y)
SLUPKI_WYS = 10.0                 # wysokość słupków nad dnem (płyta na nich leży)
SLUPKI_OTW = 4.5                  # otwór w płycie na wkręt skrzynki (zwykle ST4,2 / M4)

# ------------------------------------------------------------------ płyta i płytka
PLYTA_GR = 4.0
PLYTA_LUZ = 1.5                   # luz do ścianek z każdej strony
NAROZE_R = 8.0                    # wycięcie w narożach płyty (zaokrąglone naroża wnętrza skrzynki)
PCB = (170.0, 105.0, 1.6)
PCB_OTWORY = [(17, 13), (166, 6), (166, 99), (4, 75)]  # H1..H4 z lite.kicad_pcb (KiCad, Y w dół)
SLUPEK_WYS = 10.0                 # dystans płytki nad płytą (miejsce na wtyki i opaski)
SLUPEK_D = 8.0
SLUPEK_OTW = 4.2                  # pod wtapiany gwint M3 (jak w obudowie pełnej Maszyny)
WTYK_NAD_PCB = 5.0                # oś przewodów we wtyku listwy 3,5 mm nad płytką

# listwy wyjść: W1–W8 górna krawędź, W9–W15 + LAMPY dolna, ten sam raster (place.py)
RASTER = 16.6
X0_LISTWY = 26.0 + 5.25

# ------------------------------------------------------------------ dławiki
# średnica otworu [mm] (gwint metryczny + 0,5): M20 = 20,5; M16 = 16,5; M12 = 12,5
OTW = {"M20": 20.5, "M16": 16.5, "M12": 12.5}

# ================================================================== mała biblioteka CSG (scad + manifold)


class N:
    def __init__(self, op, arg=None, kids=()):
        self.op, self.arg, self.kids = op, arg, list(kids)

    def __add__(self, o):
        return N("union", None, [self, o])

    def __sub__(self, o):
        return N("difference", None, [self, o])

    def at(self, x=0, y=0, z=0):
        return N("translate", (x, y, z), [self])

    def rot(self, x=0, y=0, z=0):
        return N("rotate", (x, y, z), [self])


def kostka(x, y, z):
    return N("cube", (x, y, z))


def walec(d, h):
    return N("cylinder", (d, h))


def suma(lst):
    return N("union", None, lst)


FN = 64


def scad(n, ind=0):
    p = "  " * ind
    if n.op == "cube":
        return f"{p}cube([{n.arg[0]:.3f}, {n.arg[1]:.3f}, {n.arg[2]:.3f}]);\n"
    if n.op == "cylinder":
        return f"{p}cylinder(d={n.arg[0]:.3f}, h={n.arg[1]:.3f}, $fn={FN});\n"
    if n.op in ("translate", "rotate"):
        a = n.arg
        head = f"{p}{n.op}([{a[0]:.3f}, {a[1]:.3f}, {a[2]:.3f}])"
    else:
        head = f"{p}{n.op}()"
    return head + " {\n" + "".join(scad(k, ind + 1) for k in n.kids) + p + "}\n"


def mani(n):
    import manifold3d as m
    if n.op == "cube":
        return m.Manifold.cube(n.arg)
    if n.op == "cylinder":
        return m.Manifold.cylinder(n.arg[1], n.arg[0] / 2, n.arg[0] / 2, FN)
    kids = [mani(k) for k in n.kids]
    if n.op == "translate":
        return kids[0].translate(n.arg)
    if n.op == "rotate":
        return kids[0].rotate(n.arg)
    if n.op == "union":
        out = kids[0]
        for k in kids[1:]:
            out = out + k
        return out
    if n.op == "difference":
        out = kids[0]
        for k in kids[1:]:
            out = out - k
        return out
    raise ValueError(n.op)


def zapisz_stl(n, sciezka):
    mm = mani(n)
    mesh = mm.to_mesh()
    v = mesh.vert_properties[:, :3]
    t = mesh.tri_verts
    with open(sciezka, "wb") as f:
        f.write(b"SmartSteer Maszyna Lite - skrzynka (GPLv3)".ljust(80, b" "))
        f.write(struct.pack("<I", len(t)))
        for a, b, c in t:
            p0, p1, p2 = v[a], v[b], v[c]
            u = p1 - p0
            w = p2 - p0
            nx, ny, nz = u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]
            dl = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
            f.write(struct.pack("<12fH", nx / dl, ny / dl, nz / dl, *p0, *p1, *p2, 0))
    return mm.volume(), len(t)


# ================================================================== geometria

PL_X = WNETRZE[0] - 2 * PLYTA_LUZ
PL_Y = WNETRZE[1] - 2 * PLYTA_LUZ
PCB_X0 = (PL_X - PCB[0]) / 2      # płytka na środku płyty
PCB_Y0 = (PL_Y - PCB[1]) / 2


def pcb_xy(x, y):
    """Punkt z KiCad (Y w dół) -> współrzędne płyty (Y w górę)."""
    return PCB_X0 + x, PCB_Y0 + (PCB[1] - y)


def x_wyjscia(k):
    """Oś X listwy wyjścia k (1..8 = góra, 9..15 i 16 = LAMPY dół) we współrzędnych płytki."""
    i = (k - 1) if k <= 8 else (k - 9)
    return X0_LISTWY + i * RASTER


# pary przewodów na jeden dławik M20 z wkładką 2-otworową (W1+W2, W3+W4, …; dół: W9+W10, …, W15+LAMPY)
DLAWIKI_DLUGIE = [("M20", (x_wyjscia(2 * j + 1) + x_wyjscia(2 * j + 2)) / 2) for j in range(4)]
# lewa krótka ściana: kolejność jak listwy na płytce (od góry): ZAS, CZUJ, CAN, USB
DLAWIKI_LEWE = [("M16", "ZAS"), ("M20", "CZUJ"), ("M16", "CAN"), ("M16", "USB")]
# prawa krótka ściana (strona anteny ESP32): membrana odpowietrzająca
DLAWIKI_PRAWE = [("M12", "MEMBRANA")]

# wysokość osi dławików nad dnem wewnątrz: słupki skrzynki + płyta + słupki płytki + PCB + wtyk
WYS_DLAWIKA = SLUPKI_WYS + PLYTA_GR + SLUPEK_WYS + PCB[2] + WTYK_NAD_PCB


def plyta():
    p = kostka(PL_X, PL_Y, PLYTA_GR)
    wyc = []
    # naroża
    for cx in (0, PL_X):
        for cy in (0, PL_Y):
            wyc.append(walec(2 * NAROZE_R, PLYTA_GR + 2).at(cx, cy, -1))
    # otwory na słupki skrzynki
    for sx in (-1, 1):
        for sy in (-1, 1):
            wyc.append(walec(SLUPKI_OTW, PLYTA_GR + 2).at(PL_X / 2 + sx * SLUPKI_ROZSTAW[0] / 2,
                                                         PL_Y / 2 + sy * SLUPKI_ROZSTAW[1] / 2, -1))
    # szczeliny na opaski przy każdym wyjściu (góra i dół) — odciążenie przewodów przed dławikiem
    pas = PCB_Y0 / 2  # środek pasa między płytką a krawędzią płyty
    for k in list(range(1, 9)) + list(range(9, 17)):
        x = PCB_X0 + x_wyjscia(k)
        for y in ((PCB_Y0 + PCB[1] + pas) if k <= 8 else pas,):
            for dx in (-4.0, 4.0):
                wyc.append(kostka(2.0, 5.0, PLYTA_GR + 2).at(x + dx - 1.0, y - 2.5, -1))
    # szczeliny przy lewej krawędzi (ZAS, CZUJ, CAN, USB)
    for i in range(4):
        y = PCB_Y0 + PCB[1] - [7, 26, 52, 88][i]
        for dy in (-4.0, 4.0):
            wyc.append(kostka(5.0, 2.0, PLYTA_GR + 2).at(PCB_X0 / 2 - 2.5, y + dy - 1.0, -1))
    # okno odciążające pod środkiem płytki (mniej materiału, odpływ skroplin)
    wyc.append(kostka(70.0, 30.0, PLYTA_GR + 2).at(PCB_X0 + 55, PCB_Y0 + 37.5, -1))
    p = p - suma(wyc)
    # słupki płytki z otworem pod wtapiany gwint M3
    sl = []
    for hx, hy in PCB_OTWORY:
        x, y = pcb_xy(hx, hy)
        sl.append(walec(SLUPEK_D, SLUPEK_WYS).at(x, y, PLYTA_GR) - walec(SLUPEK_OTW, SLUPEK_WYS + 1).at(x, y, PLYTA_GR + 0.6))
    # żebra usztywniające pod spodem nie są potrzebne przy 4 mm; ranty wzdłuż długich krawędzi:
    sl.append(kostka(PL_X - 2 * NAROZE_R - 2, 3.0, 6.0).at(NAROZE_R + 1, 0, PLYTA_GR))
    sl.append(kostka(PL_X - 2 * NAROZE_R - 2, 3.0, 6.0).at(NAROZE_R + 1, PL_Y - 3.0, PLYTA_GR))
    return p + suma(sl)


SZ_GR = 1.6
SZ_WYS = 60.0


def szablon(dlugosc, otwory, znacznik_lewy=True):
    """Szablon przykładany od zewnątrz do ściany; dolna krawędź z zaczepem na dnie skrzynki.
    otwory: lista (średnica, x od lewego zewnętrznego naroża ściany). Leży płasko do druku."""
    z_osi = DNO + WYS_DLAWIKA       # oś otworu od spodu skrzynki
    s = kostka(dlugosc, SZ_WYS, SZ_GR) + kostka(dlugosc, SZ_GR, 8.0)  # zaczep pod dno
    wyc = [walec(d, SZ_GR + 2).at(x, z_osi, -1) for d, x in otwory]
    if znacznik_lewy:   # ścięte naroże = strona ZAS (lewa krótka ściana)
        wyc.append(kostka(10, 10, SZ_GR + 2).rot(0, 0, 45).at(0, SZ_WYS - 7.07, -1))
    return s - suma(wyc)


def szablon_dlugi():
    sc = (SKRZ_ZEW[0] - WNETRZE[0]) / 2     # grubość ściany
    otw = [(OTW[t], sc + PLYTA_LUZ + PCB_X0 + x) for t, x in DLAWIKI_DLUGIE]
    return szablon(SKRZ_ZEW[0], otw)


def y_lewe():
    """Rozstaw dławików na krótkiej ścianie: równo, w kolejności listw, wokół środka."""
    n = len(DLAWIKI_LEWE)
    skok = 40.0
    y0 = SKRZ_ZEW[1] / 2 - skok * (n - 1) / 2
    return [y0 + i * skok for i in range(n)]


def szablon_krotki():
    otw = [(OTW[t], y) for (t, _), y in zip(DLAWIKI_LEWE, y_lewe())]
    return szablon(SKRZ_ZEW[1], otw)


def szablon_prawy():
    return szablon(SKRZ_ZEW[1], [(OTW["M12"], SKRZ_ZEW[1] / 2)], znacznik_lewy=False)


CZESCI = {"plyta": plyta, "szablon_dlugi": szablon_dlugi, "szablon_krotki": szablon_krotki,
          "szablon_prawy": szablon_prawy}


def kontrola():
    bledy = []
    if PCB[0] + 2 * 20 > PL_X or PCB[1] + 2 * 20 > PL_Y:
        bledy.append(f"za mało miejsca na przewody wokół płytki (płyta {PL_X:.0f} × {PL_Y:.0f})")
    if WYS_DLAWIKA + 15 > SKRZ_ZEW[2] * 0.6:
        bledy.append("dławiki za wysoko — oś musi być w korpusie, nie w pokrywie")
    xs = [x for _, x in DLAWIKI_DLUGIE]
    if min(b - a for a, b in zip(xs, xs[1:])) < 28:
        bledy.append("dławiki M20 na długiej ścianie bliżej niż 28 mm (nakrętka ~27 mm)")
    if min(b - a for a, b in zip(y_lewe(), y_lewe()[1:])) < 28:
        bledy.append("dławiki na krótkiej ścianie za blisko")
    if WYS_DLAWIKA - 14 < 0:
        bledy.append("dławik zahacza o dno")
    return bledy


if __name__ == "__main__":
    tu = os.path.dirname(os.path.abspath(__file__))
    b = kontrola()
    for e in b:
        print("BŁĄD:", e)
    if b:
        sys.exit(1)
    with open(os.path.join(tu, "skrzynka.scad"), "w") as f:
        f.write("// Wygenerowane przez skrzynka.py (etap 16Ld) — zmiany wymiarów rób w skrzynka.py. GPLv3.\n")
        f.write('czesc = "plyta"; // plyta | szablon_dlugi | szablon_krotki | szablon_prawy\n')
        for nazwa, fn in CZESCI.items():
            f.write(f'if (czesc == "{nazwa}")\n' + scad(fn()))
    print(f"oś dławików {WYS_DLAWIKA:.1f} mm nad dnem wewnątrz ({DNO + WYS_DLAWIKA:.1f} mm od spodu skrzynki)")
    print("dławiki długa ściana (x od lewego naroża):",
          ", ".join(f"{(SKRZ_ZEW[0] - WNETRZE[0]) / 2 + PLYTA_LUZ + PCB_X0 + x:.1f}" for _, x in DLAWIKI_DLUGIE))
    print("dławiki lewa ściana:", ", ".join(f"{t} {n} {y:.1f}" for (t, n), y in zip(DLAWIKI_LEWE, y_lewe())))
    for nazwa, fn in CZESCI.items():
        vol, tri = zapisz_stl(fn(), os.path.join(tu, nazwa + ".stl"))
        print(f"{nazwa}.stl: {vol / 1000:.1f} cm³, {tri} trójkątów")
