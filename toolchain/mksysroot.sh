#!/bin/sh
# mksysroot.sh: lay out a QNX 6.3-style tree for the CIC inside the toolchain image.
#
#   $1  inputs: qnx-libc-public/ qnx-sys-public/ qnx-crt-sh/ carlibs/
#   result:
#     /opt/qnx630/host/linux/x86/usr/bin/ntosh-*            tool names (links to our shims)
#     /opt/qnx630/host/linux/x86/usr/lib/gcc-lib/sh-unknown-nto-qnx6.3.0/3.3.5/pic/libgcc.a
#     /opt/qnx630/target/qnx6/usr/include                    openqnx public headers
#     /opt/qnx630/target/qnx6/shle/lib/                      crt objects + stubs of car libraries
# The inputs (openqnx: QNX licence, non-commercial; libraries of the CIC) stay inside the local
# image; nothing of them is written back to the repository.
set -eu
IN="$1"
ROOT=/opt/qnx630
TC=$ROOT/toolchain
HOSTBIN=$ROOT/host/linux/x86/usr/bin
TARGET=$ROOT/target/qnx6
LIB=$TARGET/shle/lib
ARCH="-m4a -ml"
mkdir -p "$HOSTBIN" "$TARGET/usr/include" "$LIB" /tmp/stubs

# 1. Headers. openqnx is QNX 6.4.1; its compiler_gnu.h aligns 64-bit integers to 8 bytes.
#    QNX 6.3.2, which built the CIC's libraries, aligned them to 4 (struct layouts such as
#    gf_surface_info_t depend on it), so the attribute is removed.
cp -r "$IN/qnx-libc-public/." "$TARGET/usr/include/"
cp -r "$IN/qnx-sys-public/." "$TARGET/usr/include/"
sed -i 's/ __attribute__((__aligned__(8)));/;/' "$TARGET/usr/include/sys/compiler_gnu.h"
if grep -q '__aligned__(8)' "$TARGET/usr/include/sys/compiler_gnu.h"; then
    echo "mksysroot: 64-bit alignment fix did not apply" >&2; exit 1
fi
# Headers openqnx lacks (the QNX maths library was not published), written for this project.
cp -r "$TC/include/." "$TARGET/usr/include/"

# 2. Tool names.
for t in ntosh-gcc-3.3.5 ntosh-gcc ntosh-g++-3.3.5 ntosh-g++; do
    ln -sf "$TC/qnx-cc" "$HOSTBIN/$t"   # qnx-cc picks C++ from a name containing "++"
done
for t in ntosh-as ntosh-ld ntosh-strip; do ln -sf "$TC/qnx-binutils" "$HOSTBIN/$t"; done

# 3. Start-up objects from openqnx (SH), and our init/fini array runners.
for f in crt1 crti crtn; do
    sh4-linux-gnu-gcc $ARCH -c "$IN/qnx-crt-sh/$f.S" -o "$LIB/$f.o"
done
for f in crtbegin crtend; do
    sh4-linux-gnu-gcc $ARCH -c "$IN/qnx-crt-sh/$f.s" -o "$LIB/$f.o"
done
"$HOSTBIN/ntosh-gcc-3.3.5" -O2 -c "$TC/crtarray.c" -o "$LIB/crtarray.o"

# 4. Link stubs of the car's libraries, under their real file names (libc.so.2) and the
#    development names the linker searches for (libc.so).
for so in "$IN"/carlibs/*; do
    base="$(basename "$so")"
    soname="$(python3 -I "$TC/mkstub.py" "$so" "/tmp/stubs/$base.S")"
    sh4-linux-gnu-gcc $ARCH -shared -nostdlib -Wl,--hash-style=sysv -Wl,--build-id=none \
        -Wl,-soname,"$soname" -o "$LIB/$soname" "/tmp/stubs/$base.S"
    dev="${soname%%.so*}.so"
    [ "$dev" = "$soname" ] || ln -sf "$soname" "$LIB/$dev"
    echo "stub: $soname"
done
rm -rf /tmp/stubs

# 5. GCC's own helper library where QNX 6.3 build scripts look for it.
PIC=$ROOT/host/linux/x86/usr/lib/gcc-lib/sh-unknown-nto-qnx6.3.0/3.3.5/pic
mkdir -p "$PIC"
cp "$(sh4-linux-gnu-gcc $ARCH -print-libgcc-file-name)" "$PIC/libgcc.a"
echo "sysroot ready"
