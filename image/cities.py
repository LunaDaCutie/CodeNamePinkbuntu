#!/usr/bin/env python3
"""Makes config/cities.txt, the city list of the first-start window.

  image/cities.py folder    (with cities5000.zip, admin1CodesASCII.txt and
                             countryInfo.txt from download.geonames.org)
Biggest cities first; each line is "City, Region, Country<tab>time zone".
"""
import sys
import zipfile

d = sys.argv[1] + "/"
regions = {r[0]: r[2] for r in (l.split("\t") for l in open(d + "admin1CodesASCII.txt", encoding="utf8"))}
lands = {r[0]: r[4] for r in (l.split("\t") for l in open(d + "countryInfo.txt", encoding="utf8")
                              if not l.startswith("#"))}
rows = []
for line in zipfile.ZipFile(d + "cities5000.zip").read("cities5000.txt").decode().splitlines():
    c = line.split("\t")
    # districts of a city (PPLX) and places that are gone would only confuse
    if c[7] in ("PPLX", "PPLH", "PPLQ", "PPLW") or not c[17]:
        continue
    region, land = regions.get(c[8] + "." + c[10], ""), lands[c[8]]
    parts = [c[2]] + ([region] if region not in ("", c[2]) else []) + [land]
    rows.append((-int(c[14] or 0), ", ".join(parts), c[17]))
seen = set()
with open("config/cities.txt", "w", encoding="ascii", errors="ignore", newline="\n") as f:
    for _, name, zone in sorted(rows):
        if name not in seen:
            seen.add(name)
            f.write(f"{name}\t{zone}\n")
    f.write("UTC, no summer time\tEtc/UTC\n")
