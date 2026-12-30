"""Drive a running VM through its QEMU monitor: mon.py step...
steps: key:ctrl-alt-t  type:text  wait:secs  shot:/path.png  power  quit
       click:x,y (screen is 1280x800)  mon:any-monitor-command"""
import json, os, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(os.environ.get("MON") or
          os.path.join(os.environ.get("VMDIR") or
          os.path.expanduser("~/.local/share/customubuntu/vm"), "mon"))
NAMES = {" ": "spc", "\n": "ret", "-": "minus", ";": "semicolon", "/": "slash",
         ".": "dot", "|": "shift-backslash", "=": "equal", ",": "comma",
         "'": "apostrophe", "~": "shift-grave_accent", "_": "shift-minus",
         ">": "shift-dot", "$": "shift-4", "*": "shift-8", "&": "shift-7", "?": "shift-slash", "(": "shift-9", ")": "shift-0",
         '"': "shift-apostrophe", ":": "shift-semicolon", "`": "grave_accent"}
def cmd(c):
    s.sendall((c + "\n").encode()); time.sleep(.04); s.recv(65536)
def click(x, y):
    q = socket.socket(socket.AF_UNIX)
    q.connect(os.path.join(os.path.dirname(s.getpeername()), "qmp"))
    def ask(name, **a):
        q.sendall(json.dumps({"execute": name, "arguments": a}).encode())
        time.sleep(.1); q.recv(65536)
    ask("qmp_capabilities")
    at = [{"type": "abs", "data": {"axis": a, "value": v * 32767 // size}}
          for a, v, size in (("x", x, 1280), ("y", y, 800))]
    ask("input-send-event", events=at)
    for down in True, False:
        ask("input-send-event", events=[
            {"type": "btn", "data": {"down": down, "button": "left"}}])
    q.close()
for step in sys.argv[1:]:
    op, _, arg = step.partition(":")
    if op == "key": cmd("sendkey " + arg)
    elif op == "wait": time.sleep(float(arg))
    elif op == "type":
        for ch in arg:
            cmd("sendkey " + NAMES.get(ch, "shift-" + ch.lower() if ch.isupper() else ch))
    elif op == "shot": cmd("screendump %s -f png" % arg); time.sleep(.5)
    elif op == "click": click(*map(int, arg.split(",")))
    elif op == "mon": cmd(arg)
    elif op == "power": cmd("system_powerdown")
    elif op == "quit": cmd("quit")
