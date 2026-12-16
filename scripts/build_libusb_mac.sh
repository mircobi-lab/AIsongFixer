#!/usr/bin/env bash
# libusb statica universale (x86_64 + arm64) per il Push 2 nello Standalone Mac.
# Brew installa una sola architettura, quindi la costruiamo a mano per entrambe e le uniamo con lipo.
# Uso: scripts/build_libusb_mac.sh <cartella di destinazione>   (poi PKG_CONFIG_PATH=<dest>/lib/pkgconfig)
set -euo pipefail

VERSION=1.0.27
DEST="${1:?cartella di destinazione}"
WORK="$(mktemp -d)"
cd "$WORK"

curl -sL "https://github.com/libusb/libusb/releases/download/v${VERSION}/libusb-${VERSION}.tar.bz2" -o libusb.tar.bz2

for ARCH in x86_64 arm64; do
    # estratto due volte: cp -R cambia i tempi dei file e il make rigenera configure (serve autoconf)
    mkdir "build-${ARCH}"
    tar xjf libusb.tar.bz2 -C "build-${ARCH}" --strip-components=1
    (
        cd "build-${ARCH}"
        ./configure --host="${ARCH}-apple-darwin" --disable-shared --enable-static --disable-udev \
            --prefix="$WORK/out-${ARCH}" \
            CC="clang -arch ${ARCH} -mmacosx-version-min=11.0" CFLAGS="-O2" >/dev/null
        make -j3 >/dev/null
        make install >/dev/null
    )
done

mkdir -p "$DEST/lib/pkgconfig" "$DEST/include/libusb-1.0"
lipo -create "$WORK/out-x86_64/lib/libusb-1.0.a" "$WORK/out-arm64/lib/libusb-1.0.a" -output "$DEST/lib/libusb-1.0.a"
cp "$WORK/out-arm64/include/libusb-1.0/libusb.h" "$DEST/include/libusb-1.0/"
sed "s|^prefix=.*|prefix=${DEST}|" "$WORK/out-arm64/lib/pkgconfig/libusb-1.0.pc" > "$DEST/lib/pkgconfig/libusb-1.0.pc"

lipo -info "$DEST/lib/libusb-1.0.a"
