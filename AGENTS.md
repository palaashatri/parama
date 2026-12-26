# Instructions for coding agents

This file is for agents working on PARAMA. It says how to work here, not what
PARAMA is. The design lives in [docs/](docs/README.md), the introduction in
[README.md](README.md), and licence terms in [LICENSE](LICENSE). Keep it that way:
put each fact in one place and link to it.

## Before you start

1. Read [docs/status.md](docs/status.md) for what really works today.
2. Read the milestone you are working on in [docs/milestones.md](docs/milestones.md),
   including the test it must pass.
3. Read the page for the part you are changing:

| Changing | Read |
|---|---|
| anything | [architecture.md](docs/architecture.md) |
| `kernel/`, `include/parama/abi/`, `lib/libparama/` | [kernel.md](docs/kernel.md), [security.md](docs/security.md) |
| `kernel/arch/` | [hardware.md](docs/hardware.md) |
| `ui/`, `shells/`, `apps/`, the compositor | [interface.md](docs/interface.md) |
| drivers, the Linux layer, anything third-party | [compatibility.md](docs/compatibility.md) |
| build, tests, CI | [building.md](docs/building.md) |

## Rules that are the owner's to change

- PARAMA is always written in capitals. Every part is named after what it does.
- The kernel is C23 and everything above it is C++23, with a little assembly per
  CPU. No Rust.
- No Linux code in the base system. Android support is optional and separate.
- ARM64 and x86-64 are equal. From M2 on, a gate passes only on both.
- SLOPOS is a separate project; take nothing from it.

## Commands

```bash
bash tools/scripts/build.sh            # x86-64 kernel and ISO
bash tools/scripts/build.sh arm64      # ARM64 kernel and ISO
bash tools/scripts/check.sh            # unit tests and binary checks
bash tools/scripts/check_repo.sh       # documentation checks
bash tools/scripts/test_ui.sh          # toolkit and Start screen tests, on this PC
bash tools/scripts/preview.sh          # the Start screen in a window, on this PC
bash tools/scripts/run_qemu_qa.sh --runs 3 --resolution 800x600 --resolution 640x480
bash tools/scripts/run_qemu_qa.sh --arch arm64 --runs 3 --resolution 800x600 --resolution 640x480
```

Setup and Windows instructions are in [docs/building.md](docs/building.md).

## Where things go

```text
boot/                   bootloader configuration
kernel/                 shared kernel code
  arch/x86_64, arm64    the only CPU-specific code, behind parama/arch.h
  core/                 console, devicetree, display, memory
include/parama/abi/     contracts shared between processes
ui/                     the toolkit: drawing, text, icons, motion
shells/start/           Start screen, app list, lock screen and wallpapers
shells/desktop/         windows, taskbar and Start menu for a monitor
apps/                   settings, files, notes, clock, calculator, photos
services/app-policy/    what each app may use, and the PIN's delays
third_party/            outside code and data, each with its licence
toolchain/              cross-compiler settings, one file per CPU
tools/scripts, tests    building, packaging and testing
tools/preview/          runs both shells in a window on a PC
docs/                   the design

Planned: kernel/core/{scheduler,capabilities,ipc}, lib/libparama,
services/{init,drivers,assets,compositor,linux-layer}
```

Create a planned folder only together with something in it that builds and is
tested.

## Honesty about what works

- Say something works only after running it, and record the evidence in
  [docs/status.md](docs/status.md) in the same pull request.
- `PASS` means run, with evidence kept. `CODE` means written, with host checks
  only. `PLAN` means not written. `FAIL` means it broke.
- An emulator result never stands for real hardware, a log never proves what is on
  screen, and a drawing made by the kernel is not a user-space app.
- Never make a test pass by loosening it, ignoring an error, or printing success.
- No fake screenshots, placeholder success messages or empty stubs.

## Every pull request

1. One subject, as small as it can be while still proving something.
2. Warnings are errors. Run `check.sh` and `check_repo.sh`, the boot test on both
   CPUs if the kernel or packaging changed, and `test_ui.sh` if `ui/` or `shells/`
   changed.
3. Add tests for what must fail: bad pointers, malformed input, running out of
   memory, a crash halfway through.
4. Anything that parses untrusted input gets damaged-input tests under
   AddressSanitizer and UndefinedBehaviorSanitizer.
5. Update the docs page the change affects. Do not add design text to this file or
   the README.
6. List what you did not test.
7. Do not merge with a failing check or an unanswered review comment. Merging is
   the owner's decision.

## Working alongside other agents

- Take separate folders. Shared contracts (`include/parama/abi/`,
  `kernel/include/parama/arch.h`, `CMakeLists.txt`) have one editor at a time.
- If a contract is unclear, write the test and ask. Do not invent a second version.
- Use short-lived branches into `main`.

## Outside code and data

- Pin the exact version and checksum, keep the licence beside it in
  `third_party/`, and record both in the pull request. Limine is pinned in
  `tools/scripts/build.sh`.
- MIT covers only code written for PARAMA. `doomgeneric` is GPL; decide what that
  means for distribution before combining it with anything.
- No commercial game data, Microsoft assets or Google apps.

## Safety on real machines

- Never write to a physical disk, change firmware settings, or touch a virtual
  machine that is not marked as PARAMA's own.
- Never test on a phone someone depends on.

Report security problems through GitHub private vulnerability reporting, not in a
public issue.
