#!/usr/bin/env bash
# build_xeno_kernel.sh - rebuild the XENO-in-kernel PE32+ EFI image on Linux.
# Requires: nasm, x86_64-w64-mingw32-gcc, x86_64-w64-mingw32-ld, python3,
#           and core/xeno_core.h from bahira/xeno.
set -euo pipefail
cd "$(dirname "$0")"

CORE="${XENO_CORE_DIR:-}"
if [ -z "$CORE" ]; then
  for cand in ../xeno-ref/core ../xeno/core ../../core; do
    if [ -f "$cand/xeno_core.h" ]; then
      CORE="$cand"
      break
    fi
  done
fi
if [ -z "$CORE" ] || [ ! -f "$CORE/xeno_core.h" ]; then
  echo "ERROR: xeno_core.h not found (set XENO_CORE_DIR or clone bahira/xeno beside this repo)" >&2
  exit 1
fi

echo "Using xeno_core.h from: $CORE"

# 1. Assemble embedded payload blob (container + original + chunks)
nasm -f win64 blob.asm -o blob.obj

# 2. Generate PE kernel assembly from kernel.asm (strip flat-bin EFI header/tail)
python3 - <<'PY'
import pathlib, re
src = pathlib.Path("kernel.asm").read_text(encoding="utf-8")
src = re.sub(r'%include "efi_header\.inc"\r?\n', '', src)
src = re.sub(r'(?s)align 4096, db 0\r?\nreloc_page:.*?dq PREFERRED_BASE\+entry\r?\n', '', src)
src = re.sub(r'(?s)\r?\nalign 512, db 0\r?\ndata_end:\r?\nalign 4096, db 0\r?\nvirtual_end:\s*$', '', src)
out = "bits 64\ndefault rel\nglobal entry\nsection .text\n" + src
pathlib.Path("kernel_pe.asm").write_text(out, encoding="utf-8")
PY
nasm -f win64 -DXENO_C kernel_pe.asm -o kernel_pe.obj

# 3. Compile freestanding codec module with xeno_core.h
x86_64-w64-mingw32-gcc -O2 -mavx2 -mbmi2 -mfma -ffreestanding -fno-stack-protector \
  -mno-red-zone -fno-asynchronous-unwind-tables -I "$CORE" -c xeno_k.c -o xeno_k.obj

# 4. Link PE32+ EFI application (subsystem 10 = EFI_APPLICATION)
LIBGCC="$(x86_64-w64-mingw32-gcc -print-libgcc-file-name)"
x86_64-w64-mingw32-ld -N -e entry --subsystem 10 -o kernel_xeno.efi kernel_pe.obj xeno_k.obj blob.obj "$LIBGCC"
rm -f blob.obj kernel_pe.obj xeno_k.obj
ls -lh kernel_xeno.efi
echo "built kernel_xeno.efi"
