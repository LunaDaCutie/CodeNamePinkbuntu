"""Make the Plume icon theme: Humanity's folders, recolored pink.
   icons.py <usr/share/icons> <output folder>"""
import colorsys, configparser, os, re, sys
src, out = os.path.join(sys.argv[1], "Humanity"), sys.argv[2]
WANT = re.compile(r"(folder|folders|user-home|user-desktop|gnome-fs-directory"
                  r"|gnome-fs-home|gnome-fs-desktop|inode-directory)")
def pink(m):
    r, g, b = (int(m[1][i:i + 2], 16) / 255 for i in (0, 2, 4))
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    if s < .15 or .17 < h < .92:  # keep greys and non-orange details
        return m[0]
    return "#%02x%02x%02x" % tuple(round(c * 255) for c in
        colorsys.hls_to_rgb(.936, l, min(s, .72)))
index = configparser.ConfigParser(interpolation=None, strict=False)
index.optionxform = str
index.read(os.path.join(src, "index.theme"), encoding="utf8")
dirs, count = [], 0
for d in index["Icon Theme"]["Directories"].split(","):
    d = d.strip()
    if not d.startswith("places") or not os.path.isdir(os.path.join(src, d)):
        continue
    dirs.append(d)
    os.makedirs(os.path.join(out, d), exist_ok=True)
    for f in os.listdir(os.path.join(src, d)):
        path = os.path.join(src, d, f)
        if WANT.match(f) and f.endswith(".svg") and os.path.exists(path):
            svg = open(path, encoding="utf8", errors="surrogateescape").read()
            svg = re.sub(r"#([0-9a-fA-F]{6})\b", pink, svg)
            open(os.path.join(out, d, f), "w", encoding="utf8",
                 errors="surrogateescape").write(svg)
            count += 1
with open(os.path.join(out, "index.theme"), "w") as f:
    f.write("[Icon Theme]\nName=Plume\nComment=Humanity folders in pink (GPL v2)\n"
            "Inherits=Humanity-Dark,Humanity,Adwaita,hicolor\nDirectories=%s\n" % ",".join(dirs))
    for d in dirs:
        f.write("\n[%s]\n" % d + "".join("%s=%s\n" % kv for kv in index[d].items()))
print(count, "icons in", len(dirs), "sizes")
