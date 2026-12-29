#!/usr/bin/env python3
"""Windows flasher (windows/flash.ps1) against a pseudo-terminal that plays FNIRSI's bootloader.

    test/win_flash_test.py <pwsh> <app.bin>        (PowerShell 7 on Linux; the port search needs Windows)
"""
import os, pty, select, struct, subprocess, sys, tempfile, threading, time, tty
PWSH, BIN = sys.argv[1:3]
PS1 = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'windows', 'flash.ps1')
MARK, fails = b'\x78\x56\x34\x12', []


def run(path, mode='ok', extra=()):
    m, s = pty.openpty()
    tty.setraw(m); tty.setraw(s)
    got, stop = bytearray(), threading.Event()

    def meter():
        last = 0
        while not stop.is_set():
            if mode == 'running' and time.time() - last > 0.5:
                os.write(m, b'#A t=85 bat=3982mV\r\n'); last = time.time()
            if select.select([m], [], [], 0.05)[0]:
                got.extend(os.read(m, 4096))
                if len(got) > 4 and (len(got) - 4) % 512 == 0 and got[-4:] == MARK:
                    os.write(m, bytes.fromhex('ac550304' if mode == 'ok' else 'ac550401'))
    t = threading.Thread(target=meter); t.start()
    p = subprocess.run([PWSH, '-NoProfile', '-File', PS1, '-File', path, '-Port', os.ttyname(s), '-Yes', *extra],
                       capture_output=True, text=True, timeout=90, env=dict(os.environ, DOTNET_SYSTEM_GLOBALIZATION_INVARIANT='1'))
    stop.set(); t.join(); os.close(m); os.close(s)
    return p.returncode, p.stdout + p.stderr, bytes(got)


def check(name, good, info=''):
    print(('PASS ' if good else 'FAIL ') + name + ('' if good else f'   {info}'))
    if not good:
        fails.append(name)


def expected(img):
    out = b'\xac\x55\x02\x03'
    for o in range(0, len(img), 512):
        c = img[o:o + 512]
        b = bytearray(b'\xff' * 508 + MARK); b[:len(c)] = c; out += bytes(b)
    return out + (b'\xff' * 508 + MARK if len(img) % 512 == 0 or len(img) % 512 >= 509 else b'')


img = open(BIN, 'rb').read()
with tempfile.TemporaryDirectory() as d:
    def tmp(data):
        p = os.path.join(d, 'x.bin'); open(p, 'wb').write(data); return p
    rc, out, got = run(BIN)
    check('image sent byte for byte as BootTool.exe does, success reported', rc == 0 and got == expected(img) and 'successful' in out, (rc, out, len(got)))
    for r in (0, 508, 509, 511):
        x = img[:512 * 20 + r]
        x = x[:4] + struct.pack('<I', 0x08001801 + 200) + x[8:]
        rc, out, got = run(tmp(x))
        check(f'last block of {r} bytes: end marker right', rc == 0 and got == expected(x), (rc, out, len(got), len(expected(x))))
    rc, out, got = run(BIN, 'error')
    check('error reply: failure reported', rc == 1 and 'ac 55 04' in out, (rc, out))
    rc, out, got = run(BIN, 'running')
    check('meter runs its firmware: refused, nothing sent', rc == 1 and not got and 'not in update mode' in out, (rc, out, got[:20]))
    for name, x in (('random data', bytes(range(256)) * 40), ('too large', img + b'\0' * 20000), ('empty', b'')):
        rc, out, got = run(tmp(x))
        check(f'{name}: refused, nothing sent', rc == 1 and not got, (rc, out))
    rc, out, got = run(BIN, extra=['-Check'])
    check('-Check sends nothing', rc == 0 and not got, (rc, out))
print(f'{len(fails)} failed' if fails else 'all passed')
sys.exit(bool(fails))
