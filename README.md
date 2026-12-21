# PARAMA OS

## Build / Run / Install

On Windows, build from WSL2 (or Docker Desktop) with PowerShell 7+:

```powershell
pwsh -File tools/scripts/build.ps1 -Distro Ubuntu
pwsh -File tools/scripts/run_qa.ps1 -TargetMilestone BOOT
```

On Linux or inside WSL directly:

```bash
bash tools/scripts/build.sh
bash tools/scripts/check.sh
bash tools/scripts/run_qemu_qa.sh
```

The build produces the freestanding kernel `build/brahma.elf` and the hybrid BIOS/UEFI ISO `build/parama.iso`.

## License

MIT for PARAMA's own code. Third-party components (e.g. `third_party/limine_min.h`) retain their own licenses. See [LICENSE](LICENSE).
