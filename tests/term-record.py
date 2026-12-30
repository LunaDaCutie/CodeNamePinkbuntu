"""Records what real programs send to a 100x28 terminal, and random codes."""
import fcntl, os, pty, random, select, struct, sys, termios, time

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
os.chdir(out)
with open("text", "w") as f:
    for i in range(200):
        f.write(f"line {i} " + "wörds ♥ 日本 " * (i % 9) + "\n")


def record(name, cmd, keys):
    pid, fd = pty.fork()
    if not pid:
        time.sleep(.1)
        os.environ.update(TERM="xterm-256color", LANG="C.UTF-8", LC_ALL="C.UTF-8")
        os.execvp(cmd[0], cmd)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("4H", 28, 100, 0, 0))
    data = b""

    def take(t):
        nonlocal data
        while select.select([fd], [], [], t)[0]:
            try:
                b = os.read(fd, 65536)
            except OSError:
                return
            if not b:
                return
            data += b

    take(.5)
    for k in keys:
        os.write(fd, k)
        take(.12)
    os.close(fd)
    open(name + ".rec", "wb").write(data)


D, U, L, R = b"\x1bOB", b"\x1bOA", b"\x1bOD", b"\x1bOC"
record("nano", ["nano", "-I", "text"], [D * 30, b"hello ", b"\x0b", b"\x0b", U * 25,
       b"typed", b"\r", b"\x15", b"\x17", b"line 150", b"\r", b"x" * 130])
record("vim", ["vim", "-u", "NONE", "-N", "text"], [b"20j", b"dd", b"p", b"iabc\x1b",
       b":split\r", b"\x06", b"\x06", b"G", b"O" + b"wide " * 30 + b"\x1b", b"ggdG", b"u",
       b":set nu\r", b"\x04"])
record("less", ["less", "text"], [b" ", b" ", b"j", b"j", b"k", b"b", b"/line 9\r", b"n", b"G"])
record("bash", ["bash", "--norc", "--noprofile", "-i"], [b"PS1='$ '\r", b"ls -la --color /etc | tail -40\r",
       b"echo " + b"long " * 40, b"\x01", b"\x1b[C" * 12, b"mid", b"\x05\r", b"\x1b[A", b"\x15",
       b"printf 'a\\tb\\tc\\n'\r", b"clear\r", b"seq 40\r", b"tput cup 5 5; tput el; echo x\r"])
random.seed(7)
C = "\x1b["
for n in range(40):
    s = []
    for _ in range(400):
        a, b = random.randint(1, 30), random.randint(1, 102)
        s.append(random.choice([
            lambda: "".join(random.choice("abc XYZ") for _ in range(random.randint(1, 60))),
            lambda: random.choice(["\r\n", "\r", "\n", "\b", "\t"]),
            lambda: f"{C}{a};{b}H", lambda: f"{C}{a % 9}{random.choice('ABCDEFGdXP@ST')}",
            lambda: f"{C}{random.randint(0, 2)}{random.choice('JK')}",
            # differs on purpose: like xterm, only inside the scrolling area, and
            # the cursor goes to the first column
            lambda: f"{C}r{C}{a};{b}H{C}{a % 9}{random.choice('LM')}\r",
            lambda: f"{C}{min(a, 27)};{random.randint(min(a, 27) + 1, 28)}r",
            lambda: f"{C}{random.choice([0, 1, 4, 7, 31, 42, 97])}m",
            lambda: random.choice(["\x1bM", "\x1bD", "\x1bE", "\x1b7", "\x1b8"]),
            lambda: "\x1b(0" + "LQKX" + "\x1b(B",
        ])())
    open(f"random{n}.rec", "w", newline="").write("".join(s))
junk = random.Random(3)
bits = [b"\x1b[", b"\x1b", b";", b"?", b"9999999999", b"\x1b]0;", b"\x07", "日".encode(), "é".encode(),
        b"\xff", b"\x1bP", b"\x1b\\", b"\x1b[?1049h", b"\x1b[?1049l", b"\x1b[r", b"\x1b[4h", b"\r\n", b"b",
        b"\x1b[3J", b"\x1bc", b"\x1b[38;2;1;2;3m", b"\x1b[?7l", b"\x1b[?6h", b"\xf0\x9f\x98\x80", b"\t"]
open("junk.rec", "wb").write(b"".join(junk.choice(bits) if junk.random() < .5 else
     bytes([junk.randrange(256)]) for _ in range(400000)))
