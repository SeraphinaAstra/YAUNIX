#!/usr/bin/env python3
"""Boot the kernel in QEMU and check it.

The console is the framebuffer, so keys are typed through the QEMU monitor and
the kernel's log buffer is read out of guest memory.
"""
import os
import socket
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ELF = os.path.join(ROOT, "build", "yaunix-qemu.elf")
KERNEL = os.path.join(ROOT, "build", "kernel.elf")     # symbols, linked at KERNEL_BASE
KERNEL_BASE = 0xC0000000
LOG_SIZE = 16384
TIMEOUT = 90


def check(what, ok, output):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        print(output)
        sys.exit(1)


def symbol(name):
    out = subprocess.check_output(["llvm-nm", KERNEL], text=True)
    for line in out.splitlines():
        parts = line.split()
        if parts[-1] == name:
            return int(parts[0], 16) - KERNEL_BASE      # physical address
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
                    send("sendkey " + {" ": "spc", "/": "slash", ".": "dot"}.get(ch, ch))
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
            run("ver", "free pages")   # the boot banner is already there
            time.sleep(4)           # USB keyboard enumeration
            check("device tree copied", "device tree: " in log(), log())
            run("test", "proc self-test: ")
            check("page allocator self-test", "page allocator self-test: ok" in log(), log())
            check("vm self-test", "vm self-test: ok" in log(), log())
            check("aspace self-test", "aspace self-test: ok" in log(), log())
            check("user mode: exit(42) twice, ENOSYS, user faults killed", "proc self-test: ok" in log(), log())
            check("a killed process is reported", "process " in log() and " killed: " in log(), log())
            check("uaccess self-test", "uaccess self-test: ok" in log(), log())
            check("user write reaches the log", "uwrite ok" in log(), log())
            run("fuzz", "fuzz: ok")
            check("initrd self-test", "initrd self-test: ok" in log(), log())
            check("elf loader self-test", "elf self-test: ok" in log(), log())
            run("run /init", "init: type a line")
            type_line("hello yaunix")
            check("init echoes what was typed", "init: you typed: hello yaunix" in log(), log())
            check("init exits with status 0", "exited with status 0" in log(), log())
            run("run /bin/badptr", "badptr ok")
            run("run /bin/fault", "exited with status 131")
            run("run /bin/illegal", "exited with status 135")
            run("run /nothing", "run: /nothing: no such file")
            run("run /etc/motd", "not an executable")
            run("panic", "halted.")
            check("backtrace has names", "kmain+0x" in log(), log())
        finally:
            qemu.kill()
            qemu.wait()


after_takeover(256)
after_takeover(768)
print("all tests passed")
