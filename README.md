# PARAMA

PARAMA is a mobile operating system in the making, on its own microkernel. It is not Linux and not Android.

The plan is a phone with a Start screen of live tiles that becomes a desktop when you connect a monitor, showing the same running apps in windows. It targets ARM64 and x86-64.

**Today it is a kernel that boots and draws a diagnostic screen**, on both CPUs, in a virtual machine. You cannot use it as a phone. [docs/status.md](docs/status.md) keeps an exact list of what works.

## Try it

On Ubuntu 24.04, or Ubuntu under WSL2 on Windows:

```bash
sudo apt-get update
sudo apt-get install -y clang lld libclang-rt-dev cmake ninja-build curl xorriso \
  build-essential python3 python3-markdown-it qemu-system-x86 ovmf
bash tools/scripts/build.sh
qemu-system-x86_64 -machine q35 -m 512M -serial stdio -cdrom build/parama.iso \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd
```

Or download the latest [nightly ISO](https://github.com/palaashatri/parama/releases/tag/nightly). ARM64, VirtualBox and Docker are covered in [docs/building.md](docs/building.md).

## Read more

- [What the phone and desktop will be like](docs/interface.md)
- [How it is kept secure](docs/security.md)
- [The milestones, and the test for each](docs/milestones.md)
- [Everything else](docs/README.md)

Coding agents should start with [AGENTS.md](AGENTS.md). PARAMA is released under the terms in [LICENSE](LICENSE).
