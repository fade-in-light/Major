"""Reference photometrique independante (etape 16).

Relit les fixtures IES/LDT du projet avec un parseur Python distinct du code C++,
puis imprime les candelas, faisceau/champ et eclairements utilises dans les tests
Sceno.Photo.*. Aucune dependance externe.

Usage : python Tests/Tools/photo_reference.py
"""

import json
import math
from pathlib import Path

TESTS = Path(__file__).resolve().parents[1]
FIXTURES = TESTS / "Fixtures"

IES = {
    "s4_19": FIXTURES / "IES/ETC_SourceFour_19deg_750W.ies",
    "s4_36": FIXTURES / "IES/ETC_SourceFour_36deg_750W.ies",
    "s4_par_nsp": FIXTURES / "IES/ETC_SourceFourPAR_NSP_750W.ies",
    "s4_fresnel_spot": FIXTURES / "IES/ETC_SourceFourFresnel_Spot_750W.ies",
    "cs_par_ml": FIXTURES / "IES/ETC_ColorSourcePAR_ML.ies",
}
DIST = {"s4_19": 5.0, "s4_36": 5.0, "s4_par_nsp": 4.0, "s4_fresnel_spot": 6.0, "cs_par_ml": 3.0}
H_TEST = {"s4_19": 44.0, "s4_36": 44.0, "s4_par_nsp": 44.0, "s4_fresnel_spot": 45.0, "cs_par_ml": 45.0}
V_TEST = {"s4_19": 6.0, "s4_36": 10.0, "s4_par_nsp": 6.0, "s4_fresnel_spot": 10.5, "cs_par_ml": 10.5}


def parse_ies(path):
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    lines = raw.decode("latin-1").splitlines()
    i = 0
    while i < len(lines) and not lines[i].strip():
        i += 1
    assert lines[i].strip().upper().startswith("IESNA")
    i += 1
    tilt = None
    while i < len(lines):
        s = lines[i].strip()
        if s.upper().startswith("TILT="):
            tilt = s[5:].strip()
            i += 1
            break
        i += 1
    assert tilt and tilt.upper() == "NONE"
    while i < len(lines) and not lines[i].strip():
        i += 1
    c = lines[i].split()
    i += 1
    lamps, lumens, mult = int(c[0]), float(c[1]), float(c[2])
    nv, nh = int(c[3]), int(c[4])
    if i < len(lines):
        b = lines[i].strip().split()
        if len(b) == 3:
            try:
                [float(x) for x in b]
                i += 1
            except ValueError:
                pass
    toks = " ".join(lines[i:]).split()
    ang = [float(x) for x in toks]
    vert = ang[:nv]
    horiz = ang[nv:nv + nh]
    cd = [v * mult for v in ang[nv + nh:nv + nh + nv * nh]]
    assert len(cd) == nv * nh
    return dict(nv=nv, nh=nh, vert=vert, horiz=horiz, cd=cd, lamp_flux=lumens, lamps=lamps)


def parse_ldt(path):
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    lines = raw.decode("latin-1").replace("\r\n", "\n").replace("\r", "\n").split("\n")
    pos = 0

    def raw_line():
        nonlocal pos
        v = lines[pos].strip() if pos < len(lines) else ""
        pos += 1
        return v

    def num_line():
        nonlocal pos
        v = ""
        while pos < len(lines) and v == "":
            v = lines[pos].strip()
            pos += 1
        return v

    def numbers(n):
        nonlocal pos
        vals = []
        while len(vals) < n and pos < len(lines):
            ln = lines[pos].strip()
            pos += 1
            if ln:
                vals += [float(x.replace(",", ".")) for x in ln.split()]
        return vals[:n]

    company = raw_line()
    ityp = int(raw_line())
    isym = int(raw_line())
    mc = int(raw_line())
    dc = float(raw_line())
    ng = int(raw_line())
    dg = float(raw_line())
    report = raw_line()
    name = raw_line()
    number = raw_line()
    fname = raw_line()
    date = raw_line()
    assert ityp in (1, 2, 3) and 0 <= isym <= 4
    for _ in range(9):
        num_line()
    for _ in range(4):
        num_line()
    n_sets = int(num_line())
    lamp_flux = 0.0
    for _ in range(max(1, n_sets)):
        n_lamps = int(raw_line())
        raw_line()
        f = float(raw_line())
        raw_line()
        raw_line()
        raw_line()
        lamp_flux += n_lamps * f
    for _ in range(10):
        num_line()
    c_ang = numbers(mc)
    g_ang = numbers(ng)
    if isym == 0:
        rows = mc
    elif isym == 1:
        rows = 1
    elif isym in (2, 3):
        rows = mc // 2 + 1
    else:
        rows = mc // 4 + 1
    vals = numbers(rows * ng)
    cd = [v * lamp_flux / 1000.0 for v in vals]
    return dict(isym=isym, mc=mc, ng=ng, c=c_ang, g=g_ang, cd=cd, flux=lamp_flux, name=name, company=company)


def cd_at(p, v, h):
    vert = p.get("vert", p.get("g"))
    horiz = p.get("horiz", p.get("c"))
    nv = p.get("nv", p.get("ng"))
    nh = p.get("nh", p.get("mc"))
    vi = min(range(nv), key=lambda k: abs(vert[k] - v))
    hi = min(range(nh), key=lambda k: abs(horiz[k] - h))
    assert abs(vert[vi] - v) < 1e-6, (vert[vi], v)
    assert abs(horiz[hi] - h) < 1e-6, (horiz[hi], h)
    return p["cd"][hi * nv + vi]


def beam_field(p):
    nv, nh = p["nv"], p["nh"]
    peak = max(p["cd"])
    hi = max(range(nh), key=lambda h: max(p["cd"][h * nv:(h + 1) * nv]))
    plane = [p["cd"][hi * nv + v] for v in range(nv)]
    ang = p["vert"]

    def crossing(level):
        idx = 0
        while idx + 1 < nv and plane[idx + 1] >= level:
            idx += 1
        if idx + 1 >= nv:
            return ang[-1]
        return ang[idx] + (plane[idx] - level) * (ang[idx + 1] - ang[idx]) / (plane[idx] - plane[idx + 1])

    return peak, 2 * crossing(0.5 * peak), 2 * crossing(0.1 * peak)


def main():
    result = {}
    for key, path in IES.items():
        p = parse_ies(path)
        peak, beam, field = beam_field(p)
        d = DIST[key]
        h = H_TEST[key]
        v = V_TEST[key]
        row = dict(
            nv=p["nv"], nh=p["nh"], peak=peak, beam=beam, field=field,
            lamp_flux=p["lamp_flux"], lamps=p["lamps"],
            cd0=cd_at(p, 0.0, 0.0),
            cd_v=cd_at(p, v, 0.0),
            cd_vh=cd_at(p, v, h),
            cd_2v=cd_at(p, 2.0 * v, 0.0),
        )
        row["E_axis"] = row["cd0"] / (d * d)
        row["E_v"] = row["cd_v"] * math.cos(math.radians(v)) / (d * d)
        row["E_vh"] = row["cd_vh"] * math.cos(math.radians(v)) / (d * d)
        row["E_2v"] = row["cd_2v"] * math.cos(math.radians(2.0 * v)) / (d * d)
        result[key] = row
        print(key, json.dumps(row))

    ldt_path = FIXTURES / "LDT/Prolicht_E30-0019_20.ldt"
    ldt = parse_ldt(ldt_path)
    ldt_profile = dict(nv=ldt["ng"], nh=ldt["mc"], vert=ldt["g"], horiz=ldt["c"], cd=ldt["cd"])
    print("LDT", json.dumps({k: ldt[k] for k in ("isym", "mc", "ng", "flux", "name", "company")}))
    print("LDT peak", max(ldt["cd"]), "beam/field", beam_field(ldt_profile))
    print("LDT cd(0,0)", cd_at(ldt_profile, 0.0, 0.0))


if __name__ == "__main__":
    main()
