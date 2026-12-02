#!/usr/bin/env python3
"""ECE 3301 Lab 10 host: sends 'H' every 250 ms and logs every PIC line to CSV."""
import sys, time, threading
import serial

if len(sys.argv) != 3:
    sys.exit("usage: host.py <port> <output.csv>")
port, out_name = sys.argv[1], sys.argv[2]

ser = serial.Serial(port, 115200, timeout=0.1)
lock = threading.Lock()
stop = threading.Event()
hb_on = threading.Event(); hb_on.set()

def send(b):
    with lock:
        ser.write(b)

def heartbeat():
    while not stop.is_set():
        if hb_on.is_set():
            send(b"H")
        time.sleep(0.25)

def keyboard():
    cmds = {"x": b"X", "z": b"Z", "?": b"?", "!": b"!"}
    for line in sys.stdin:
        c = line.strip().lower()
        if c == "p":
            hb_on.clear(); print("# heartbeat PAUSED")
        elif c == "r":
            hb_on.set(); print("# heartbeat RESUMED")
        elif c in cmds:
            send(cmds[c]); print(f"# sent {cmds[c].decode()}")
        elif c == "q":
            stop.set(); break

threading.Thread(target=heartbeat, daemon=True).start()
threading.Thread(target=keyboard, daemon=True).start()

t0 = time.monotonic()
with open(out_name, "w", newline="") as f:
    f.write("pc_s,pic_line\n")
    buf = b""
    while not stop.is_set():
        buf += ser.read(256)
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            text = raw.decode("ascii", "replace").strip()
            if not text:
                continue
            stamp = f"{time.monotonic() - t0:.3f}"
            print(stamp, text)
            f.write(f'{stamp},"{text}"\n')
            f.flush()

ser.close()
