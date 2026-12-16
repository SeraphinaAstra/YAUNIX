#!/usr/bin/env python3
"""Boot the kernel in QEMU and check it, before and after `takeover`.

Before takeover the console is the serial line. Afterwards it is the
framebuffer, so keys are typed through the QEMU monitor and the kernel's log
buffer is read out of guest memory.
"""
import os
import socket
import subprocess
import sys
import tempfile
import time

import pexpect

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ELF = os.path.join(ROOT, "build", "yaunix-qemu.elf")
LOG_SIZE = 16384
TIMEOUT = 90


def check(what, ok, output):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        print(output)
        sys.exit(1)


def before_takeover():
    qemu = pexpect.spawn(
        "qemu-system-ppc", ["-M", "mac99", "-cpu", "g4", "-m", "256",
                            "-nographic", "-kernel", ELF],
        encoding="utf-8", codec_errors="replace", timeout=TIMEOUT)
    qemu.expect("# ")
    for command, wanted in [
        ("ver", "YAUNIX ppc32, build "),
        ("test", "printk self-test: ok"),
        ("mem", "bad free rejected: ok"),
        ("ls", "README"),
        ("cat etc/motd", "Welcome to YAUNIX."),
    ]:
        qemu.send(command + "\r")
        qemu.expect("\r\n# ")
        check(command, wanted in qemu.before, qemu.before)
    qemu.terminate(force=True)


def symbol(name):
    out = subprocess.check_output(["llvm-nm", ELF], text=True)
    for line in out.splitlines():
        parts = line.split()
        if parts[-1] == name:
            return int(parts[0], 16)
    sys.exit("no symbol " + name)


def after_takeover(megabytes):
    logbuf = symbol("logbuf")
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "monitor")
        dump = os.path.join(tmp, "log")
        qemu = subprocess.Popen(
            ["qemu-system-ppc", "-M", "mac99,via=pmu", "-cpu", "g4",
             "-m", str(megabytes), "-display", "none", "-serial", "null",
             "-monitor", "unix:%s,server,nowait" % path, "-kernel", ELF])
        try:
            monitor = socket.socket(socket.AF_UNIX)
            for _ in range(100):
                try:
                    monitor.connect(path)
                    break
                except OSError:
                    time.sleep(0.1)
            monitor.setblocking(False)

            def send(line):
                monitor.sendall((line + "\n").encode())
                time.sleep(0.15)
                try:
                    while monitor.recv(4096):
                        pass
                except BlockingIOError:
                    pass

            def type_line(text):
                for ch in text:
                    send("sendkey " + {" ": "spc"}.get(ch, ch))
                send("sendkey ret")

            def log():
                if os.path.exists(dump):
                    os.remove(dump)
                send('pmemsave 0x%x %d "%s"' % (logbuf, LOG_SIZE, dump))
                time.sleep(0.5)
                try:
                    with open(dump, "rb") as f:
                        return f.read().rstrip(b"\0").decode(errors="replace")
                except FileNotFoundError:
                    return ""

            def run(command, wanted):
                type_line(command)
                end = time.time() + TIMEOUT
                while wanted not in log() and time.time() < end:
                    time.sleep(1)
                check("%s (%d MB)" % (command, megabytes), wanted in log(), log())

            time.sleep(8)           # firmware boot; nothing to wait on here
            run("takeover", "free pages")
            time.sleep(4)           # USB keyboard enumeration
            run("test", "page allocator self-test: ok")
            run("panic", "halted.")
            check("backtrace has names", "kmain+0x" in log(), log())
        finally:
            qemu.kill()
            qemu.wait()


before_takeover()
after_takeover(256)
after_takeover(768)
print("all tests passed")
