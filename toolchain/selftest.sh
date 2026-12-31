#!/bin/sh
# Toolchain self test (plan M0.1-M0.3). Runs inside the cic-sh4 image; output in build/sh4.
set -eu
T=/work/toolchain/test
O=/work/build/sh4
mkdir -p "$O"
cd "$O"
fail() { echo "SELFTEST FAIL: $*"; exit 1; }

echo "== versions"
ntosh-gcc-3.3.5 --version | head -1
sh4-linux-gnu-ld --version | head -1

echo "== hello program"
ntosh-gcc-3.3.5 -m4 -ml -Os -Wall -o hello "$T/hello.c"
python3 -I /opt/qnx630/toolchain/elfcheck.py hello

echo "== hello module (shared object for HmiMain)"
ntosh-gcc-3.3.5 -m4 -ml -fPIC -Os -Wall -c "$T/hello_module.c" -o hello_module.o
ntosh-ld -EL -shared -soname hello_module.so -z defs -o hello_module.so hello_module.o \
    "$QNX_TARGET/shle/lib/libc.so.2" "$QNX_HOST/usr/lib/gcc-lib/sh-unknown-nto-qnx6.3.0/3.3.5/pic/libgcc.a"
python3 -I /opt/qnx630/toolchain/elfcheck.py --module hello_module.so

echo "== a module with a constructor must be refused"
ntosh-gcc-3.3.5 -m4 -ml -fPIC -Os -c "$T/bad_module.c" -o bad_module.o
ntosh-ld -EL -shared -soname bad_module.so -o bad_module.so bad_module.o "$QNX_TARGET/shle/lib/libc.so.2"
if python3 -I /opt/qnx630/toolchain/elfcheck.py --module bad_module.so; then
    fail "elfcheck accepted a module with a constructor"
fi
echo "(refused as expected)"

echo "== reproducible: the same source gives the same bytes"
a=$(sha256sum hello | cut -d' ' -f1)
ntosh-gcc-3.3.5 -m4 -ml -Os -Wall -o hello2 "$T/hello.c"
b=$(sha256sum hello2 | cut -d' ' -f1)
[ "$a" = "$b" ] || fail "hello differs between two builds"
rm -f hello2
echo "hello sha256 $a"

echo "== details"
sh4-linux-gnu-readelf -h -l -d hello | grep -E "OS/ABI|Type:|Machine|Entry|interpreter|LOAD|NEEDED|HASH|FLAGS" || true
sh4-linux-gnu-readelf -d hello_module.so | grep -E "NEEDED|SONAME|HASH|TEXTREL|INIT|FINI" || true
echo "SELFTEST PASSED"
