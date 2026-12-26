#!/usr/bin/env python3
"""One cold UEFI boot of a PARAMA ISO under QEMU, with evidence and checks.

Called by run_qemu_qa.sh once per run. Exit 0 only if every check passes:
  * the serial log (COM1, or PL011 on arm64) shows the M1 markers in order and no [kernel][FATAL]
  * the kernel reports its framebuffer mode, matching --expect-resolution if given
    (Limine silently falls back when a mode is unavailable, so this fails closed)
  * a screendump was captured (PPM for checking, PNG kept as evidence)
  * the screendump equals the host reference render pixel-for-pixel
  * --expect-cpu: the kernel names that CPU and privilege level
  * --expect-protections: the kernel reports exactly those CPU protections
  * --expect-fault KIND: after booting, the kernel catches that bad access and
    describes it: read (an unmapped address, with two planted register values),
    write (its own code), alias (its code through the direct map), run (its own
    data), stack (into the guard page under
    the stack), stale (a page it has just unmapped)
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
    b'[memory] Kernel page tables in use',
    b'[kernel] Boot diagnostic framebuffer drawn',
    b'[kernel] BOOT_OK',
]
# What PARAMA_FAULT_TEST kernels must print: the access they are about to make,
# then one report of the fault. Groups: error code or syndrome, faulting address,
# instruction address.
TARGET_RE = re.compile(rb'\[kernel\] Fault test: (\w+) at 0x([0-9a-f]{16})\r?\n')
FAULTS = {
    # Vector 4 is a synchronous exception from the kernel itself.
    'arm64': (re.compile(rb'\[kernel\]\[FATAL\] CPU fault: synchronous, vector 4\r?\n'
                         rb'\[kernel\] ESR 0x([0-9a-f]{16}) FAR 0x([0-9a-f]{16}) ELR 0x([0-9a-f]{16})\r?\n'),
              [b'[kernel] SP 0xffff']),
    # CS 8 shows that PARAMA's own descriptor table is in use.
    'x86_64': (re.compile(rb'\[kernel\]\[FATAL\] CPU fault: page fault, vector 14\r?\n'
                          rb'\[kernel\] ERR 0x([0-9a-f]{16}) CR2 0x([0-9a-f]{16}) RIP 0x([0-9a-f]{16})\r?\n'),
               [b'[kernel] CS 0x0000000000000008', b' RSP 0xffff']),
}
PLANTED = {
    'arm64': [b'X00 0x00005ead00000000', b'X20 0x1111111111111111', b'X21 0x2222222222222222'],
    'x86_64': [b'RAX 0x00005ead00000000', b'R12 0x1111111111111111', b'R13 0x2222222222222222'],
}
# x86-64 page fault error bits: 1 present, 2 write, 16 instruction fetch.
X86_CODES = {'read': 0, 'write': 3, 'alias': 3, 'run': 0x11, 'stack': 2, 'stale': 0}
# ARM64 syndrome: class (0x25 data, 0x21 instruction abort, same level), fault
# kind without the table level (0x04 nothing mapped, 0x0c not allowed), and
# whether it was a write.
ARM64_CODES = {'read': (0x25, 0x04, 0), 'write': (0x25, 0x0c, 1), 'alias': (0x25, 0x0c, 1), 'run': (0x21, 0x0c, 0),
               'stack': (0x25, 0x04, 1), 'stale': (0x25, 0x04, 0)}


# Where each CPU's kernel half starts, as arch_kernel_base() says.
KERNEL_HALF = {'arm64': 0xffff000000000000, 'x86_64': 0xffff800000000000}
IMAGE = 0xffffffff80000000


def check_fault(log, arch, kind):
    pattern, lines = FAULTS[arch]
    target = TARGET_RE.search(log)
    if not target or target.group(1).decode() != kind:
        return f'the kernel did not announce the {kind} test'
    fault = pattern.search(log, target.end())
    if not fault or log.count(b'[FATAL]') != 1 or b'Fault report complete' not in log:
        return f'the deliberate {kind} fault was not reported exactly once as expected'
    at = int(target.group(2), 16)
    code, address, instruction = (int(g, 16) for g in fault.groups())
    if kind == 'read' and at != 0x00005ead00000000:
        return f'the read test used another address, {at:#x}'
    if kind != 'read' and at < KERNEL_HALF[arch]:
        return f'the {kind} test did not use a kernel address: {at:#x}'
    if kind == 'alias' and at >= IMAGE:
        return f'the alias test used the kernel image itself, {at:#x}'
    if not (at <= address < at + 4096 if kind == 'stack' else address == at):
        return f'fault address {address:#x} is not the tested {at:#x}'
    if kind == 'run' and instruction != at:
        return f'the fault was not on fetching {at:#x} but at {instruction:#x}'
    if kind != 'run' and not IMAGE <= instruction < IMAGE + 0x10000000:
        return f'the faulting instruction {instruction:#x} is not the kernel'
    if arch == 'arm64':
        seen = (code >> 26, code & 0x3c, 0 if code >> 26 == 0x21 else code >> 6 & 1)
        if seen != ARM64_CODES[kind]:
            return f'unexpected syndrome {code:#x} for {kind}'
    elif code != X86_CODES[kind]:
        return f'unexpected error code {code:#x} for {kind}'
    lines = lines + (PLANTED[arch] if kind == 'read' else [])
    missing = [r.decode() for r in lines if r not in log[fault.end():]]
    if missing:
        return f'fault report lacks {", ".join(missing)}'
    return None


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
    ap.add_argument('--expect-protections', default='')
    ap.add_argument('--expect-fault', choices=sorted(X86_CODES), default='')
    ap.add_argument('--cpu', default='', help='QEMU CPU model, instead of the default')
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
                       '-cpu', a.cpu or ('max' if a.el2 else 'cortex-a57'), '-device', 'ramfb',
                       '-bios', a.firmware, '-device', 'virtio-scsi-pci',
                       '-drive', f'if=none,id=cd,media=cdrom,format=raw,readonly=on,file={a.iso}',
                       '-device', 'scsi-cd,drive=cd,bootindex=0']
        else:
            machine = ['qemu-system-x86_64', '-machine', 'q35', '-device', 'VGA',
                       '-drive', f'if=pflash,format=raw,readonly=on,file={a.firmware}',
                       '-cdrom', a.iso, '-boot', 'order=d'] + (['-cpu', a.cpu] if a.cpu else [])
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
            problem = check_fault(log, a.arch, a.expect_fault)
            if problem:
                return fail(problem)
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
        if a.expect_protections and f'[cpu] Protections: {a.expect_protections}\r\n'.encode() not in log:
            return fail(f'kernel did not report protections {a.expect_protections!r}')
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
              + (f', bad {a.expect_fault} reported' if a.expect_fault else ''))
        return 0


if __name__ == '__main__':
    sys.exit(main())
