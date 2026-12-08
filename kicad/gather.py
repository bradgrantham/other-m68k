#!/usr/bin/env python3
"""gather.py - the parts we buy and fit ourselves, as a checklist.

    python3 gather.py <netlist.xml> <out.csv> [--parts parts.json] [--boards 2]

Reads the kicad-cli XML netlist of the generated schematic (make sch-board) and the
sourcing fields board.py attached to each symbol from parts.json.  Everything the assembler
does not mount goes on the list: parts marked `customer`, each socket we solder with the chip
that goes into it, and parts marked `dnp` that have a part number (headers left off the
order).  Mounting holes, test pads and unfitted capacitor pads have none and are left out.
parts.json's "bench" list adds what is not on the board at all (adapters, jumper wires).

Columns: Ref, Part, Per board, Total, Note, In Hand, To Order; the last two are left empty to
be filled in by hand.  The file is rewritten whole, so keep the hand-filled copy elsewhere.
"""
import argparse
import csv
import json
import os
import re
import xml.etree.ElementTree as ET


def natural(ref):
    return [int(s) if s.isdigit() else s for s in re.split(r"(\d+)", ref)]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("xml"); ap.add_argument("out")
    ap.add_argument("--parts", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "parts.json"))
    ap.add_argument("--boards", type=int, default=2)
    a = ap.parse_args()
    db = json.load(open(a.parts))

    def entry(ref, value, fp):
        return (db.get("by_ref", {}).get(ref) or db.get("by_value", {}).get(f"{value}|{fp}")
                or db.get("by_value", {}).get(f"{value}|*") or {})

    rows = []                                   # (order, key, ref, part, note)
    for c in ET.parse(a.xml).getroot().iter("comp"):
        ref, value, fp = c.get("ref"), c.findtext("value") or "", c.findtext("footprint") or ""
        f = {x.get("name"): (x.text or "") for x in c.iter("field")}
        asm = f.get("Assembly", "pcba")
        dnp = any(p.get("name") == "dnp" for p in c.iter("property")) or asm == "dnp"
        e = entry(ref, value, fp)
        unchecked = "; PART NUMBER NOT CHECKED" if e.get("verify") else ""
        if asm == "socket":
            if f.get("Socket_Supply", "pcba") == "customer":
                s = e.get("socket", {})
                rows.append((1, (f.get("Socket_Manufacturer", ""), f.get("Socket_MPN", "")), ref + " socket",
                             f"{f.get('Socket_Manufacturer', '')} {f.get('Socket_MPN', '')}: {f.get('Socket_Desc', 'socket')}",
                             "Solder on" + ("; PART NUMBER NOT CHECKED" if s.get("verify") else "")
                             + ("; " + s["note"] if s.get("note") else "")))
            if f.get("Chip_Supply", "customer") == "customer":
                rows.append((3, (f.get("Manufacturer", ""), f.get("MPN", "")), ref,
                             f"{f.get('Manufacturer', '')} {f.get('MPN', '')}: {f.get('Desc', value)}",
                             "Insert into its socket" + unchecked + ("; " + f["Note"] if f.get("Note") else "")))
        elif asm == "customer" or (dnp and f.get("MPN")):
            how = "Solder on" if asm == "customer" else "Optional: not on the assembly order, solder on if wanted"
            rows.append((2, (f.get("Manufacturer", ""), f.get("MPN", "")), ref,
                         f"{f.get('Manufacturer', '')} {f.get('MPN', '')}: {f.get('Desc', value)}",
                         how + unchecked + ("; " + f["Note"] if f.get("Note") else "")))

    groups = {}
    for order, key, ref, part, note in rows:
        g = groups.setdefault((order, key), {"refs": [], "part": part, "note": note})
        g["refs"].append(ref)
        if part != g["part"]:                   # the same part in two places: keep what the texts share
            g["part"] = os.path.commonprefix([g["part"], part]).rstrip(" (,;")
    with open(a.out, "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["Ref", "Part", "Per board", f"Total for {a.boards} boards", "Note", "In Hand", "To Order"])
        for (order, key), g in sorted(groups.items(), key=lambda kv: (kv[0][0], natural(kv[1]["refs"][0]))):
            refs = sorted(g["refs"], key=natural)
            w.writerow([", ".join(refs), g["part"], len(refs), len(refs) * a.boards, g["note"], "", ""])
        for b in db.get("bench", []):
            w.writerow(["(bench) " + b["for"], b["part"], "", b["qty"], b.get("note", ""), "", ""])
    print(f"{a.out}: {len(groups)} lines for the board, {len(db.get('bench', []))} for the bench")


if __name__ == "__main__":
    main()
