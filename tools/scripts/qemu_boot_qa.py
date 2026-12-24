#!/usr/bin/env python3
"""One cold UEFI boot of a PARAMA ISO under QEMU, with evidence and checks.

Called by run_qemu_qa.sh once per run. Exit 0 only if every check passes:
  * the serial log (COM1, or PL011 on arm64) shows the M1 markers in order and no [kernel][FATAL]
  * the kernel reports its framebuffer mode, matching --expect-resolution if given
    (Limine silently falls back when a mode is unavailable, so this fails closed)
  * a screendump was captured (PPM for checking, PNG kept as evidence)
  * the screendump equals the host reference render pixel-for-pixel
  * --expect-cpu: the kernel names that CPU and privilege level
  * --expect-fault: after booting, the kernel catches a bad read and describes it,
    including the two register values the test planted
This is QEMU evidence only; it does not replace the VirtualBox gate.
"""
import argparse
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

MARKERS = [
    b'[kernel] PARAMA OS starting',
    b'[memory] Boot frame smoke test passed',
    b'[memory] Frame manager self-test passed',
    b'[kernel] Boot diagnostic framebuffer drawn',
    b'[kernel] BOOT_OK',
]
# What PARAMA_FAULT_TEST kernels must print: the fault, its address, and the
# registers the test filled in. The captured group is the error code or syndrome.
FAULTS = {
    # Vector 4 is a synchronous exception from the kernel itself.
    'arm64': (re.compile(rb'\[kernel\]\[FATAL\] CPU fault: synchronous, vector 4\r?\n'
                         rb'\[kernel\] ESR 0x([0-9a-f]{16}) FAR 0x00005ead00000000 ELR 0xffffffff8[0-9a-f]{7}\r?\n'),
              [b'X00 0x00005ead00000000', b'X20 0x1111111111111111', b'X21 0x2222222222222222',
               b'[kernel] SP 0xffff']),
    # CS 8 shows that PARAMA's own descriptor table is in use.
    'x86_64': (re.compile(rb'\[kernel\]\[FATAL\] CPU fault: page fault, vector 14\r?\n'
                          rb'\[kernel\] ERR 0x([0-9a-f]{16}) CR2 0x00005ead00000000 RIP 0xffffffff8[0-9a-f]{7}\r?\n'),
               [b'RAX 0x00005ead00000000', b'R12 0x1111111111111111', b'R13 0x2222222222222222',
                b'[kernel] CS 0x0000000000000008', b' RSP 0xffff']),
}
FB_RE = re.compile(rb'\[kernel\] Framebuffer: (\d+)x(\d+)x(\d+) pitch (\d+)')


def fail(msg):
    print(f'[QEMU][FAIL] {msg}', file=sys.stderr)
    return 1


def read_ppm(path):
    data = open(path, 'rb').read()
    tokens, pos = [], 0
    while len(tokens) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            pos = data.index(b'\n', pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        tokens.append(data[pos:end])
        pos = end
    if tokens[0] != b'P6' or tokens[3] != b'255':
        raise ValueError(f'{path}: unsupported PPM header {tokens}')
    w, h = int(tokens[1]), int(tokens[2])
    pixels = data[pos + 1:pos + 1 + w * h * 3]
    if len(pixels) != w * h * 3:
        raise ValueError(f'{path}: truncated PPM')
    return w, h, pixels


def monitor(sock_path, commands):
    """Drive the HMP monitor. Input sent before the first prompt is dropped, so
    wait for '(qemu) ' before every command; screendump is synchronous, so the
    next prompt means the file has been written."""
    s = socket.socket(socket.AF_UNIX)
    s.connect(sock_path)
    s.settimeout(10)

    def wait_prompt():
        buf = b''
        while not buf.endswith(b'(qemu) '):
            chunk = s.recv(4096)
            if not chunk:
                raise ConnectionError('monitor closed')
            buf += chunk
        return buf

    try:
        wait_prompt()
        for cmd in commands:
            s.sendall(cmd.encode() + b'\n')
            if cmd != 'quit':
                reply = re.sub(rb'\x1b\[[0-9;]*[A-Za-z]', b'', wait_prompt())
                if b'Try "help' in reply or b'rror' in reply or b'invalid' in reply:
                    raise RuntimeError(f'monitor rejected {cmd!r}: '
                                       f'{reply.decode(errors="replace").strip()[-200:]}')
        # Closing immediately can drop 'quit'; QEMU closes the socket on exit.
        try:
            while s.recv(4096):
                pass
        except (socket.timeout, ConnectionError):
            pass
    finally:
        s.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--iso', required=True)
    ap.add_argument('--firmware', required=True)
    ap.add_argument('--log', required=True)
    ap.add_argument('--png', required=True)
    ap.add_argument('--renderer', required=True, help='host render_splash binary')
    ap.add_argument('--expect-resolution', default='')
    ap.add_argument('--arch', choices=['x86_64', 'arm64'], default='x86_64')
    ap.add_argument('--el2', action='store_true', help='arm64: start at EL2, like many real boards')
    ap.add_argument('--expect-cpu', default='')
    ap.add_argument('--expect-fault', action='store_true')
    ap.add_argument('--timeout', type=float, default=35)
    a = ap.parse_args()

    for path in (a.log, a.png):
        if os.path.exists(path):
            os.remove(path)
    with tempfile.TemporaryDirectory() as tmp:
        sock = os.path.join(tmp, 'mon.sock')
        ppm = os.path.join(tmp, 'screen.ppm')
        ref = os.path.join(tmp, 'reference.ppm')
        png_tmp = os.path.join(tmp, 'screen.png')
        if a.arch == 'arm64':
            # acpi=off makes the firmware pass on the device tree instead.
            # EL2 entry needs a CPU with VHE, which cortex-a57 lacks.
            machine = ['qemu-system-aarch64', '-machine',
                       'virt,gic-version=3,acpi=off' + (',virtualization=on' if a.el2 else ''),
                       '-cpu', 'max' if a.el2 else 'cortex-a57', '-device', 'ramfb',
                       '-bios', a.firmware, '-device', 'virtio-scsi-pci',
                       '-drive', f'if=none,id=cd,media=cdrom,format=raw,readonly=on,file={a.iso}',
                       '-device', 'scsi-cd,drive=cd,bootindex=0']
        else:
            machine = ['qemu-system-x86_64', '-machine', 'q35', '-device', 'VGA',
                       '-drive', f'if=pflash,format=raw,readonly=on,file={a.firmware}',
                       '-cdrom', a.iso, '-boot', 'order=d']
        qemu = subprocess.Popen(machine + [
            '-m', '512M', '-smp', '1', '-nodefaults', '-display', 'none',
            '-serial', f'file:{a.log}', '-no-reboot', '-no-shutdown',
            '-monitor', f'unix:{sock},server,nowait',
        ], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        log = b''
        deadline = time.monotonic() + a.timeout
        try:
            while time.monotonic() < deadline:
                if qemu.poll() is not None:
                    return fail(f'emulator exited early ({qemu.returncode}): '
                                f'{qemu.stderr.read().decode(errors="replace").strip()}')
                if os.path.exists(a.log):
                    log = open(a.log, 'rb').read()
                    if a.expect_fault:
                        if b'Fault report complete' in log:
                            break
                    elif MARKERS[-1] in log or b'[kernel][FATAL]' in log:
                        break
                time.sleep(0.25)
            # The kernel halts after BOOT_OK, so the framebuffer is final here.
            # HMP syntax: screendump FILENAME [-f FORMAT] (PPM is the default).
            # Dump into the temp dir: HMP cannot quote paths containing spaces.
            cmds = [f'screendump {ppm}', f'screendump {png_tmp} -f png'] if MARKERS[-1] in log else []
            try:
                monitor(sock, cmds + ['quit'])
            except (RuntimeError, OSError) as exc:
                return fail(str(exc))
            try:
                qemu.wait(timeout=10)
            except subprocess.TimeoutExpired:
                print('[QEMU][WARN] emulator ignored quit; killing it', file=sys.stderr)
        finally:
            if qemu.poll() is None:
                qemu.kill()
                qemu.wait()
        log = open(a.log, 'rb').read() if os.path.exists(a.log) else b''
        if os.path.exists(png_tmp):
            shutil.move(png_tmp, a.png)

        if a.expect_fault:
            pattern, registers = FAULTS[a.arch]
            fault = pattern.search(log)
            if not fault or log.count(b'[FATAL]') != 1 or b'Fault report complete' not in log:
                return fail('the deliberate bad read was not reported exactly once as expected')
            code = int(fault.group(1), 16)
            # ARM64: class 0x25 is a data abort from the same level. x86-64: a
            # kernel read of a page that is not present has no error bits set.
            if (code >> 26 != 0x25) if a.arch == 'arm64' else (code != 0):
                return fail(f'unexpected fault code 0x{fault.group(1).decode()}')
            missing = [r.decode() for r in registers if r not in log[fault.end():]]
            if missing:
                return fail(f'fault report lacks {", ".join(missing)}')
        elif b'[kernel][FATAL]' in log:
            return fail('kernel reported [kernel][FATAL]')
        pos = 0
        for marker in MARKERS:
            found = log.find(marker, pos)
            if found < 0:
                return fail(f'serial marker missing or out of order: {marker.decode()}')
            pos = found + len(marker)
        if a.expect_cpu and f'[kernel] CPU: {a.expect_cpu}\r\n'.encode() not in log:
            return fail(f'kernel did not report CPU {a.expect_cpu!r}')
        m = FB_RE.search(log)
        if not m:
            return fail('kernel did not report its framebuffer mode')
        fb_w, fb_h, bpp, pitch = (int(g) for g in m.groups())
        if a.expect_resolution and f'{fb_w}x{fb_h}' != a.expect_resolution:
            return fail(f'requested {a.expect_resolution} but firmware/Limine granted '
                        f'{fb_w}x{fb_h} (mode unavailable on this platform)')
        if not os.path.exists(ppm) or not os.path.exists(a.png) or os.path.getsize(a.png) == 0:
            return fail('screendump was not captured')
        w, h, shot = read_ppm(ppm)
        if (w, h) != (fb_w, fb_h):
            return fail(f'screendump is {w}x{h} but kernel framebuffer is {fb_w}x{fb_h}')
        subprocess.run([a.renderer, str(w), str(h), ref], check=True)
        _, _, expected = read_ppm(ref)
        if shot != expected:
            diff = sum(1 for i in range(0, len(shot), 3) if shot[i:i + 3] != expected[i:i + 3])
            return fail(f'screen differs from reference render in {diff} of {w * h} pixels')
        print(f'[QEMU][PASS] {fb_w}x{fb_h}x{bpp} pitch {pitch}: markers ordered, '
              f'screen matches reference pixel-for-pixel'
              + (', bad read reported' if a.expect_fault else ''))
        return 0


if __name__ == '__main__':
    sys.exit(main())
