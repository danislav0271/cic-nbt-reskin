# cic-sh4: building for the CIC without the QNX SDK

Docker image that compiles C for the CIC: QNX 6.3.2, SH7785 (SH-4A), little endian.

- `.\toolchain\build.ps1 image` makes the image `cic-sh4`. It needs an openqnx checkout (QNX licence, non-commercial use; its folder `trunk` in `$env:OPENQNX`)
  and the car's `libc.so.2`, `libm.so.2`, `libgf.so.1`, `libsocket.so.2` (only their names are used, for link stubs).
- `.\toolchain\build.ps1 test` builds a program and a module and checks them.

## How it works

| File | Role |
|---|---|
| `Dockerfile` | Ubuntu 24.04 + `gcc-sh4-linux-gnu` 13.3 + binutils 2.42 + python3 + git |
| `mksysroot.sh` | QNX 6.3-style tree: `ntosh-*` names, openqnx headers (64-bit types aligned to 4 as in 6.3.2) and SH crt objects, stubs of the car libraries, `libgcc.a` where QNX scripts look |
| `qnx-cc` | the compiler driver behind `ntosh-gcc-3.3.5` / `ntosh-g++-3.3.5`: QNX defines and headers, SH-4A with LL/SC atomics, QNX program or shared-object link, then `elffix.py` |
| `qnx-binutils` | `ntosh-as` / `ntosh-ld` / `ntosh-strip` → `sh4-linux-gnu-*`, DT_HASH only, no build-id |
| `mkstub.py` | link stub from a car library's dynamic table (names, kinds, data sizes only) |
| `elffix.py` | after every link: OSABI → System V, GNU_UNIQUE → GLOBAL; refuses IFUNC, TLS, GNU hash |
| `elfcheck.py` | gate before the car: SH, LE, DT_HASH, no TEXTREL, NEEDED only CIC libraries; `--module`: no constructors (HmiMain does not run them) |
| `crtarray.c` | `_preinit_array` / `_init_array` / `_fini_array` the QNX crt1 calls |
| `include/` | headers openqnx lacks, written from the standards: `math.h` (only functions the car's libm exports), `sys/socket.h` (NetBSD values; AF_UNIX/SOCK_DGRAM not yet proven on the car) |

Ideas, no code, from PCM-Forge `tools/sh4-toolchain` (MIT).
