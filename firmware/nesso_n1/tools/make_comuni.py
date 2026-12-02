#!/usr/bin/env python3
"""Confini dei comuni italiani -> comuni.bin per il Nesso N1 (vista GPS > COMUNE, senza internet).

Sorgente: openpolis/geojson-italy, topojson/limits_IT_municipalities.topo.json
(confini ISTAT, licenza CC-BY 4.0). Uso:

    python make_comuni.py limits_IT_municipalities.topo.json comuni.bin

Il file si scrive cosi' com'e' nella partizione dati "ffat" (0x610000) del Nesso:

    esptool --chip esp32c6 --port COM6 write-flash 0x610000 comuni.bin

Formato (little endian), coordinate nelle unita' quantizzate del topojson
(lon = tx + x*sx, lat = ty + y*sy, circa 15 m):
  header 48 byte: "CMN1", u32 versione, u32 n comuni, u32 off indice, u32 off nomi,
                  u32 dimensione totale, f64 sx, f64 sy, f64 tx, f64 ty -> poi riempito a 64
  indice: n voci da 24 byte: i32 minx, miny, maxx, maxy, u32 off geometria, u32 off nome
  geometria: u16 anelli; per anello: u16 punti, i32 x0, y0, poi (punti-1) x (i16 dx, i16 dy)
             (regola pari/dispari su tutti gli anelli: buchi e isole vengono da se')
  nomi: "nome\\0SIGLA\\0Regione\\0" in UTF-8
"""
import json
import struct
import sys


def main(src, dst):
    t = json.load(open(src, encoding="utf-8"))
    sx, sy = t["transform"]["scale"]
    tx, ty = t["transform"]["translate"]

    # archi: delta -> assoluti (unita' quantizzate)
    arcs = []
    for a in t["arcs"]:
        x = y = 0
        pts = []
        for dx, dy in a:
            x += dx
            y += dy
            pts.append((x, y))
        arcs.append(pts)

    def ring(idx_list):
        out = []
        for i in idx_list:
            pts = arcs[i] if i >= 0 else arcs[~i][::-1]
            out.extend(pts if not out else pts[1:])
        if len(out) > 1 and out[0] == out[-1]:
            out.pop()                      # chiusura implicita
        return out

    geoms = t["objects"]["comuni"]["geometries"]
    recs = []
    for g in geoms:
        p = g["properties"]
        if g["type"] == "Polygon":
            polys = [g["arcs"]]
        elif g["type"] == "MultiPolygon":
            polys = g["arcs"]
        else:
            continue
        rings = [ring(r) for poly in polys for r in poly]
        rings = [r for r in rings if len(r) >= 3]
        if not rings:
            continue
        recs.append((p["name"], p.get("prov_acr") or "", p.get("reg_name") or "", rings))

    HEADER = 64
    n = len(recs)
    off_index = HEADER
    geo = bytearray()
    names = bytearray()
    index = bytearray()
    off_geo0 = off_index + n * 24
    geo_parts = []
    name_offs = []
    for name, prov, reg, rings in recs:
        name_offs.append(len(names))
        names += (name + "\0" + prov + "\0" + reg + "\0").encode("utf-8")
        b = bytearray(struct.pack("<H", len(rings)))
        for r in rings:
            # salti troppo lunghi per un i16: inserisco punti intermedi
            pts = [r[0]]
            for (x, y) in r[1:]:
                px, py = pts[-1]
                while abs(x - px) > 32000 or abs(y - py) > 32000:
                    px += max(-32000, min(32000, x - px))
                    py += max(-32000, min(32000, y - py))
                    pts.append((px, py))
                pts.append((x, y))
            if len(pts) > 65535:
                raise SystemExit("anello troppo lungo")
            b += struct.pack("<Hii", len(pts), pts[0][0], pts[0][1])
            for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                b += struct.pack("<hh", x1 - x0, y1 - y0)
        geo_parts.append(b)

    off = off_geo0
    geo_offs = []
    for b in geo_parts:
        geo_offs.append(off)
        off += len(b)
    off_names = off
    for (name, prov, reg, rings), go, no in zip(recs, geo_offs, name_offs):
        xs = [x for r in rings for x, _ in r]
        ys = [y for r in rings for _, y in r]
        index += struct.pack("<iiiiII", min(xs), min(ys), max(xs), max(ys), go, off_names + no)
    total = off_names + len(names)
    header = b"CMN1" + struct.pack("<IIIII", 1, n, off_index, off_names, total) + struct.pack("<dddd", sx, sy, tx, ty)
    header = header.ljust(HEADER, b"\0")
    data = header + index + b"".join(geo_parts) + names
    assert len(data) == total
    open(dst, "wb").write(data)
    npts = sum(len(r) for *_, rings in recs for r in rings)
    print(f"{n} comuni, {npts} punti, {total/1024:.0f} KB -> {dst}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
