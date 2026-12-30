"""Drive a running VM through its QEMU monitor: mon.py step...
steps: key:ctrl-alt-t  type:text  wait:secs  shot:/path.png  power  quit"""
import os, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(os.environ.get("MON") or
          os.path.join(os.environ.get("VMDIR") or
          os.path.expanduser("~/.local/share/customubuntu/vm"), "mon"))
NAMES = {" ": "spc", "\n": "ret", "-": "minus", ";": "semicolon", "/": "slash",
         ".": "dot", "|": "shift-backslash", "=": "equal", ",": "comma",
         "'": "apostrophe", "~": "shift-grave_accent", "_": "shift-minus",
         ">": "shift-dot", "$": "shift-4", "*": "shift-8", "&": "shift-7"}
def cmd(c):
    s.sendall((c + "\n").encode()); time.sleep(.04); s.recv(65536)
for step in sys.argv[1:]:
    op, _, arg = step.partition(":")
    if op == "key": cmd("sendkey " + arg)
    elif op == "wait": time.sleep(float(arg))
    elif op == "type":
        for ch in arg:
            cmd("sendkey " + NAMES.get(ch, "shift-" + ch.lower() if ch.isupper() else ch))
    elif op == "shot": cmd("screendump %s -f png" % arg); time.sleep(.5)
    elif op == "power": cmd("system_powerdown")
    elif op == "quit": cmd("quit")
