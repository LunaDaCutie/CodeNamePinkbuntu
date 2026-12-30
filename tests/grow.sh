# A window that grows by itself after opening must stay on the screen.
[ "${BIN:-pinx}" = pinx ] || { D=:0; LOW=744; } # inside Pinx, not on the outer display
DISPLAY=${D:-$DISPLAY} LOW=${LOW:-776} python3 - <<'P' &
import ctypes as c, time
x = c.CDLL("libX11.so.6"); x.XOpenDisplay.restype = c.c_void_p
import os
d = c.c_void_p(x.XOpenDisplay(None)); r = x.XDefaultRootWindow(d)
w = x.XCreateSimpleWindow(d, r, 0, 0, 300, 200, 0, 0, 0xAA4466)
x.XStoreName(d, w, b"grower"); x.XMapWindow(d, w); x.XSync(d, 0); time.sleep(.7)
x.XResizeWindow(d, w, 900, 2000); x.XSync(d, 0); time.sleep(.5)
g = [c.c_int() for _ in range(6)]; root = c.c_ulong(); ch = c.c_ulong(); X = c.c_int(); Y = c.c_int()
x.XGetGeometry(d, w, c.byref(root), *[c.byref(v) for v in g])
x.XTranslateCoordinates(d, w, r, 0, 0, c.byref(X), c.byref(Y), c.byref(ch))
bottom = Y.value + g[3].value
print("grown:", X.value, Y.value, g[2].value, "x", g[3].value, "bottom", bottom,
      "ok" if bottom <= int(os.environ.get("LOW", 776)) and Y.value >= 25 else "OFF SCREEN", flush=True)
time.sleep(3)
P
sleep 3; shot 1-grown; alive grow
