# cic-sh4: QNX 6.3.2 SH-4 toolchain for the BMW CIC without the QNX SDK (docs/spec/design.md D8).
#
# Built by toolchain/build.ps1, which passes the local inputs as named build contexts, so they
# never enter the repository:
#   qnx-libc-public  openqnx trunk/lib/c/public          (QNX licence: non-commercial use)
#   qnx-sys-public   openqnx trunk/services/system/public
#   qnx-crt-sh       openqnx trunk/lib/c/startup/sh
#   carlibs          the car's libc.so.2, libm.so.2, libgf.so.1, libsocket.so.2 (stubbed only)
# Ubuntu 24.04's gcc-sh4-linux-gnu (13.x) is the compiler PCM-Forge ran on SH7785 head units.
FROM ubuntu:24.04

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        gcc-sh4-linux-gnu g++-sh4-linux-gnu binutils-sh4-linux-gnu \
        python3 make file ca-certificates git gcc libc6-dev \
 && rm -rf /var/lib/apt/lists/* \
 && git config --system --add safe.directory '*'

COPY --from=qnx-libc-public . /tmp/in/qnx-libc-public/
COPY --from=qnx-sys-public  . /tmp/in/qnx-sys-public/
COPY --from=qnx-crt-sh      . /tmp/in/qnx-crt-sh/
COPY --from=carlibs         . /tmp/in/carlibs/
COPY include/ /opt/qnx630/toolchain/include/
COPY qnx-cc qnx-binutils mkstub.py elffix.py elfcheck.py crtarray.c mksysroot.sh /opt/qnx630/toolchain/

RUN sed -i 's/\r$//' /opt/qnx630/toolchain/qnx-cc /opt/qnx630/toolchain/qnx-binutils \
        /opt/qnx630/toolchain/mksysroot.sh \
 && chmod +x /opt/qnx630/toolchain/qnx-cc /opt/qnx630/toolchain/qnx-binutils \
        /opt/qnx630/toolchain/mksysroot.sh \
 && /opt/qnx630/toolchain/mksysroot.sh /tmp/in \
 && rm -rf /tmp/in

ENV QNX_HOST=/opt/qnx630/host/linux/x86 \
    QNX_TARGET=/opt/qnx630/target/qnx6 \
    PATH=/opt/qnx630/host/linux/x86/usr/bin:/opt/qnx630/toolchain:$PATH
WORKDIR /work
