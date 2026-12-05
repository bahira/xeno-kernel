# XENO kernel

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

One anomaly was investigated: a boot printed
`expected 0.0000000000006f4` instead of `00000000000006f4`. It is **not** a
stale binary: re-booting the same committed `kernel_xeno.efi` several times
shows the extra `.` at random positions (`decoded 000...06f4`, `ex.pected ...`,
`decoded 0.000...6f4`), so it is a nondeterministic single-character glitch of
the serial output under QEMU `-nographic`, not a formatting bug in `khex` and
not a source mismatch. The kernel-side `MATCH bit-exact` result does not depend
on those characters.

The `kernel_xeno.efi` in this repo **was rebuilt and replaced** from source:

- `gen_chunks.py` regenerates `big.src` (1,048,576 B of deterministic text) and
  `big.xnch` (89,781 B, 64 x 16 KiB chunks) with the xeno CLI. Both files are now
  committed, so the build no longer needs the CLI for the chunked demo.
- `build_xeno_kernel.ps1` runs `nasm -f win64` on `blob.asm` and on the
  generated `kernel_pe.asm`, `gcc -ffreestanding ... -c xeno_k.c`, then MinGW
  `ld -N -e entry --subsystem 10`. The script now locates the XENO core header
  and the CLI whatever the checkout layout is.
- The rebuilt image (1,319,114 B, same size as before, different PE timestamp)
  boots under QEMU/OVMF with `MATCH bit-exact`, eager/lazy `bad=0`, and the log
  above. It is committed as the new `kernel_xeno.efi`.

## License

MIT.
