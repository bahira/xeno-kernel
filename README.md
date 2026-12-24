<div align="center">

# `xeno-kernel`

**Bare-Metal UEFI x86-64 Microkernel Decoding `XENO` Containers Directly**

[![CI](https://github.com/bahira/xeno-kernel/actions/workflows/ci.yml/badge.svg)](https://github.com/bahira/xeno-kernel/actions/workflows/ci.yml)
[![GitHub Pages](https://img.shields.io/badge/GitHub%20Pages-Live%20Site-1f6feb?logo=github)](https://bahira.github.io/xeno-kernel/)
[![Host Bench](https://img.shields.io/badge/bench__host-59.4%20MiB%2Fs-3fb950.svg)](#verified-host-benchmarks-2026-12-21)
[![Freestanding](https://img.shields.io/badge/xeno__k.c-0%20warnings-6366f1.svg)](#verified-host-benchmarks-2026-12-21)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](#license)

**[Live Boot Pipeline & Telemetry](https://bahira.github.io/xeno-kernel/)** · **[PR #1 (`83d6ed9`)](https://github.com/bahira/xeno-kernel/pull/1)**

</div>

```mermaid
flowchart LR
  UEFI["UEFI Entry<br/>(BOOTX64.EFI)"] --> Asm["kernel.asm<br/>ExitBootServices + New CR3"]
  Asm --> K["xeno_k.c<br/>bench=1 before sti (race fix)"]
  K --> Core["core/xeno_core.h<br/>64x16 KiB eager & lazy (bad=0)"]
```

**A bare-metal x86-64 kernel that runs the XENO codec.** It takes over from
UEFI (`ExitBootServices`), owns its GDT/IDT, page tables, PIC/PIT and keyboard,
and decodes a real XENO container with the actual codec (`core/xeno_core.h`),
with no OS and no libc.

[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)

## Verified here (QEMU + OVMF)

```
XENO kernel: UEFI entry
XENO kernel: boot services exited
XENO kernel: paging OK (new CR3, identity map at 0x8000000000)
XENO kernel: interrupts on, hlt loop
XENO: container 0000000000000078 bytes, decoding...
XENO: decoded 00000000000006f4 bytes, expected 00000000000006f4
XENO: MATCH bit-exact with the original
XENO bench: 1000 decodes, 29 ticks (10 ms each) = 290 us/decode
XENO chunks: 64 x 16384 bytes, container 89781
  eager: 1048576 bytes, 17 ticks, bad=0
  lazy : 1572864 bytes (16 chunks x 6 passes), 30 ticks, bad=0
XENO: done
qemu exit=3   (isa-debug-exit)
```

The XN27 container is **120 bytes for 1780 original bytes** (mode 4, BWT + LZP +
tANS), decoded and compared bit-exact inside the kernel.

## Components

| File | What |
|---|---|
| `kernel.asm` | UEFI entry, memory map + ExitBootServices, GDT/IDT, PIC/PIT, keyboard, VGA text, page tables, FPU/AVX, then `xeno_run()` |
| `xeno_k.c` | freestanding runtime (memcpy/memset/memmove, bump allocator) + the call to `xeno_decompress_auto()` |
| `blob.asm` | embeds `payload.xn27` (compressed) and `payload.txt` (original) |
| `build_xeno_kernel.ps1` | full build (nasm + gcc + MinGW ld) |
| `run_kernel.ps1` | boots it in QEMU |
| `kernel_xeno.efi` | the built PE EFI application, included so it can be booted without a toolchain |
| `min.asm`, `efi_header.inc` | the earlier minimal UEFI stub |

## Boot

Needs QEMU + OVMF, `-cpu max` for AVX2/BMI2:

```bash
qemu-system-x86_64 -machine q35 -m 256 -cpu max \
  -drive if=pflash,format=raw,readonly=on,file=edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,file=vars.fd \
  -drive format=raw,file=fat:rw:esp -nographic -monitor none \
  -device isa-debug-exit,iobase=0x501,iosize=0x04 -no-reboot -net none
```

with `esp/EFI/BOOT/BOOTX64.EFI` = `kernel_xeno.efi`. `run_kernel.ps1` automates
the ESP setup on Windows.

## Benchmarks (QEMU, this machine)

| where | per decode |
|---|---|
| native Windows host | 27.5 us (62 MiB/s) |
| QEMU guest, TCG (`-cpu max`) | 140-190 us (290 us in the latest run) |

Pure emulation is ~5-7x slower. WHPX crashes on this setup.

Chunked lazy vs eager (64 x 16 KiB chunks, 1 MiB source): eager 1,048,576 bytes
in 17 ticks; lazy 1,572,864 bytes (16 chunks x 6 passes) in 30 ticks, `bad=0`.
Time tracks the bytes actually decoded, which is the point of a lazy VFS.

## Limits

- One XN27 container, one decode at boot; bump allocator only.
- Math stubs (`log2`, `exp`, `sqrt`) are placeholders for router paths that are
  linked but never executed for a mode-4 container.
- Verified under QEMU/OVMF, **not on physical hardware**.
- Timings are TCG emulation, not silicon.

## Verified here (Windows, MinGW gcc 15.2)

- `bench_host.c` builds against `core/xeno_core.h` (`-I ../xeno/core`) and runs:
  `native: 20000 decodes of 120 bytes -> 47165 ns/decode, 36.0 MiB/s (out 1780)`.
  The README reports 27.5 us / 62 MiB/s for the author's machine; this run is
  slower, so only the decode count and output size are comparable.
- `xeno_k.c` compiles freestanding:
  `gcc -ffreestanding -fno-stack-protector -fno-builtin -c xeno_k.c -I ../xeno/core`
  exits 0.

Boot re-run in WSL Ubuntu (root): `apt install qemu-system-x86 ovmf nasm`
(QEMU 8.2.2, NASM 2.16.01), ESP with `EFI/BOOT/BOOTX64.EFI = kernel_xeno.efi`,
OVMF 4M code + vars, `-machine q35 -m 256 -cpu max -device
isa-debug-exit,iobase=0x501,iosize=0x04 -no-reboot -net none`. It boots and
exits with the expected `qemu exit=3`:

```
XENO kernel: UEFI entry
XENO kernel: boot services exited
XENO kernel: paging OK (new CR3, identity map at 0x800000000000)
XENO kernel: interrupts on, hlt loop
XENO: container 0000000000000078 bytes, decoding...
XENO: decoded 00000000000006f4 bytes, expected 00000000000006f4
XENO: MATCH bit-exact with the original
XENO bench: 1000 decodes, 24 ticks (10 ms each) = 240 us/decode
XENO chunks: 64 x 16384 bytes, container 89781
  eager: 1048576 bytes, 12 ticks, bad=0
  lazy : 1572864 bytes (16 chunks x 6 passes), 14 ticks, bad=0
XENO: done
```

Everything functional matches the README (bit-exact decode, `bad=0` for both
paths; ticks differ because TCG timing is host-dependent).

One anomaly was investigated and its root cause fixed on branch `fix/bounds-and-sti-order`:
a boot printed `expected 0.0000000000006f4` (or `ex.pected ...`) instead of
`00000000000006f4`. This was **not** a QEMU `-nographic` serial glitch — it was a
real **interrupt race condition** in `kernel.asm`: `sti` enabled the PIT timer
interrupt (`isr_timer`, 100 Hz) *before* `xeno_run()` set `bench = 1`, so
`isr_timer` interleaved `.` characters onto COM1 right inside `kputs()` (and could
also trigger `isa-debug-exit` at 30 ticks). `kernel.asm` now keeps interrupts
disabled on the `XENO_C` path, and `xeno_run()` sets `bench = 1` *before* executing
`sti` (so `ticks` still advances for timing while serial dots stay suppressed).

Additional hardening applied on `fix/bounds-and-sti-order`:
- `xeno_k.c`: overflow- and bounds-checked bump `malloc()` (`1 MiB` arena, returns
  `NULL` instead of corrupting `.bss`), plus header/table/chunk/offset bounds
  validation in `xeno_chunks()` (against `chunk_end - chunk_start`, `sizeof(outbuf)`,
  and `bsrc_end - bsrc_start` via `uintptr_t`).
- `bench_host.c`: added missing `#include <stdlib.h>` for `atoi`.

Note: the committed `kernel_xeno.efi` (1,319,114 B) is the previously built PE32+
image from `build_xeno_kernel.ps1` (`nasm -f win64`, MinGW `gcc`/`ld`); it has not
been rebuilt on Linux hosts lacking `nasm`, MinGW `ld`, and QEMU+OVMF.

## Verified Host Benchmarks (2026-12-21)

Merged in [PR #1](https://github.com/bahira/xeno-kernel/pull/1) (`83d6ed9`, host CI green):
- `xeno_k.c` freestanding compile (`-ffreestanding -fno-stack-protector -fno-builtin`): **`0` warnings, exit `0`**.
- `bench_host` (7 runs, Xeon 2.0 GHz): median **`28 588 ns/decode` (`59.4 MiB/s`)**, range `16 121–42 197 ns`.
- Hardened bump `malloc()` (`1 MiB` arena, overflow/bounds checked) and `xeno_chunks()` (`uintptr_t` bounds validation).
- Real PIT timer race fixed in `kernel.asm` (`sti` deferred until `xeno_run()` sets `bench = 1`).

## XENO Ecosystem

| Repository | Role | Live GitHub Pages |
| :--- | :--- | :--- |
| **[`bahira/bahira.github.io`](https://github.com/bahira/bahira.github.io)** | Ecosystem Observatory Hub & Top 10 `M1`–`M10` Portal | **[bahira.github.io](https://bahira.github.io/)** |
| **[`bahira/xeno`](https://github.com/bahira/xeno)** | Lossless `BF16` codec, `XPv4-ADAPTIVE`, `XENO-PTE`, `XENO-LAZARUS`, CUDA `sm_75+`, Lean 4 | **[bahira.github.io/xeno](https://bahira.github.io/xeno/)** |
| **[`bahira/xeno-lang`](https://github.com/bahira/xeno-lang)** | `XL` v1.6.0 AI-native language → C99 / AVX-512 `vpternlogd` / CUDA `lop3` / WGSL | **[bahira.github.io/xeno-lang](https://bahira.github.io/xeno-lang/)** |
| **[`bahira/xeno-osfs`](https://github.com/bahira/xeno-osfs)** | Transparent compressed VFS (`LD_PRELOAD` / Win32 IAT), `XENO-PTE`, `XENO-LAZARUS`, `XVM` | **[bahira.github.io/xeno-osfs](https://bahira.github.io/xeno-osfs/)** |
| **[`bahira/SpearVM`](https://github.com/bahira/SpearVM)** | CPU SIMD math, `SPUR-64` & `SPUR-TERNLOG` W^X JIT, `SPUR-KAN`, `XPv4` | **[bahira.github.io/SpearVM](https://bahira.github.io/SpearVM/)** |
| **[`bahira/xeno-browser`](https://github.com/bahira/xeno-browser)** | Auto-hybrid browser, `PDF-SHIELD`, `GSUB-SHIELD`, `XMVP`, `H264-BIPRED-CNN` | **[bahira.github.io/xeno-browser](https://bahira.github.io/xeno-browser/)** |
| **[`bahira/kernel-forge`](https://github.com/bahira/kernel-forge)** | Certified minimax kernels (Bernstein + exact rational) & `KILO-PDF` `/FunctionType 4` | **[bahira.github.io/kernel-forge](https://bahira.github.io/kernel-forge/)** |
| **[`bahira/xeno-kernel`](https://github.com/bahira/xeno-kernel)** | Bare-metal UEFI x86-64 microkernel decoding `XENO` containers (`xeno_core.h`) + `XENO-BARE-BRAIN` (`B11`+`B12`) | **[bahira.github.io/xeno-kernel](https://bahira.github.io/xeno-kernel/)** |

## License

MIT.

## S8 Rebuilt `kernel_xeno.efi` & Automated QEMU/OVMF CI (`2026-12-21`)

Added [`build_xeno_kernel.sh`](build_xeno_kernel.sh) and the `qemu-uefi-boot` job in [`.github/workflows/ci.yml`](.github/workflows/ci.yml).
Rebuilt **`kernel_xeno.efi`** (`1 315 620 B`, SHA-256 `a8993201f53f3475d07790ead7c5fb8d413b2a5c3b3dc59180cad07376986bc3`) with the `sti`/`bench=1` race fix and booted headless in `qemu-system-x86_64 8.2.2` + `OVMF`:
- Exact serial output: `XENO: decoded 00000000000006f4 bytes, expected 00000000000006f4` (**no stray `.` dots**)
- `XENO: MATCH bit-exact with the original`
- `XENO bench: 1000 decodes, 11 ticks (10 ms each) = 110 us/decode` (down from 24 ticks / 240 us)
- `eager: 1048576 bytes, 7 ticks, bad=0` · `lazy : 1572864 bytes (16 chunks x 6 passes), 10 ticks, bad=0`
- **QEMU exit code: `3`** (`isa-debug-exit`)

## XENO-BARE-BRAIN (Ring-0 UEFI `B11` + `B12`, `2026-12-24`)

Self-contained freestanding header [`bare_brain_qt.h`](bare_brain_qt.h) wired into [`xeno_k.c`](xeno_k.c) (`xeno_bare_brain()`), executing directly inside Ring-0 UEFI with **zero OS, zero libc, zero `libm`, zero `malloc`, and zero `long double`** (all contexts/matrices in static BSS, reusing the existing `1 MiB` `arena` as scratch):
- **`B11 QUANTUM-THERMO-EBM` (`NQ=16`, `SEED=0x243F6A8885A308D3`, `beta=2.0`, `eps=0.01`):** `arg=47236`, `e_gs=-11.874159`, `519` nodes, **`99.90%` pruned**, `width=0.009985 <= 0.01`, `target_met=1`, `cert=1`, `hit=1`, `bracket_ok=1`, `bound_viol=0`.
- **`B12 OMEGA-BOLTZMANN` (`64` exact zero-MCMC i.i.d. samples):** **`64` samples in `65` trials (`98.46%` acceptance)**, `18` ground-state hits.
- CI (`qemu-uefi-boot`, run [`51487399952`](https://github.com/bahira/xeno-kernel/actions/runs/51487399952) / job `159114540180`, exit code `3`) rebuilds `kernel_xeno.efi`, boots headless in QEMU/OVMF, and strictly asserts both verbatim serial lines alongside all existing `XENO:` decode/chunk checks:
  - `XENO-BARE-BRAIN: B11 Ising NQ=16 arg=47236 hit=1 bracket_ok=1 target_met=1 bound_viol=0 pruned=99.90%`
  - `XENO-BARE-BRAIN: B12 OMEGA-BOLTZMANN samples=64 trials=65 acc=98.46% PASS`
