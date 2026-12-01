#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Interpretica Unipessoal Lda
#
# Build a uhttpd device-under-test the way Qualcomm QSDK ships it.
#
# Usage: build-dut.sh <variant> [<prefix>]
#
# Variants:
#   qsdk        uhttpd at the commit QSDK pins (git.openwrt.org/project/uhttpd
#               @ 7e64e8bad241, PKG_RELEASE 5) + all 10 QSDK patches, built with
#               mod-ubus (UBUS_SUPPORT=ON), no Lua/TLS, and OpenWrt's default
#               hardening (PIE, SSP, FORTIFY_SOURCE=1, full RELRO). This is the
#               shipped, hardened server. libubox + ubus + json-c are built at
#               the commits QSDK pins, into a private prefix.
#   unpatched   The same pinned uhttpd source with NO QSDK patches, built with
#               AddressSanitizer + UBSan. The QSDK patch set includes memory-
#               safety fixes — 0007 (one-byte overflow in uh_urldecode) and
#               0009 (off-by-one OOB read in uh_b64decode) among them — so this
#               build still contains those defects. Used as the known-vuln
#               control: the probe trips ASan here and stays clean on qsdk.
#
# Default prefix: /opt/uhttpd-ts/<variant>. Sources/build trees cached under
# $TS_TOPDIR/build-dut. Provenance of every input is written to <prefix>/PROVENANCE.

set -euo pipefail

TS_TOPDIR="${TS_TOPDIR:-$(cd "$(dirname "$0")/.." && pwd -P)}"
VARIANT="${1:?usage: $0 <qsdk|unpatched> [prefix]}"
CACHE="${TS_TOPDIR}/build-dut"
# Prefixes default under the (user-writable) suite tree, so no sudo / no /opt.
PREFIX="${2:-${CACHE}/dut-prefix/${VARIANT}}"
QSDK_DIR="${TS_TOPDIR}/dut/qsdk-r50"
JOBS="${JOBS:-2}"

# --- pins --------------------------------------------------------------------
# QSDK win_qsdk.common.1.0.r50, clo/qsdk/oss/system/openwrt_repo @ 16fe32f0:
# package/network/services/uhttpd (Makefile + 10 patches), package/libs/libubox,
# package/system/ubus, package/libs/libjson-c.
QSDK_REF="win_qsdk.common.1.0.r50@16fe32f05e3168d07f95ec4c3dd2a94488b99848"
UHTTPD_URL="https://git.openwrt.org/project/uhttpd.git"
UHTTPD_REF="7e64e8bad2415cec0a6d9770ec379db54273c7a7"
LIBUBOX_URL="https://git.openwrt.org/project/libubox.git"
LIBUBOX_REF="49056d178f42da98048a5d4c23f83a6f6bc6dd80"
UBUS_URL="https://git.openwrt.org/project/ubus.git"
UBUS_REF="60e04048a0e2f3e33651c19e62861b41be4c290f"
JSONC_VER="0.18"
JSONC_SHA256="602cdefc1d2aab8318fc0814b7ce7d59e72514d4276ca3eff92f35f86cf1c160"

# Same pins as dnsmasq-ts; built once into the suite tree (user-writable, no sudo).
# Override UBUS_PREFIX to reuse an existing identical prefix if desired.
UBUS_PREFIX="${UBUS_PREFIX:-${CACHE}/ubus}"

# OpenWrt default hardening for a PKG_ASLR_PIE_REGULAR package.
HARD_CFLAGS="-Os -pipe -fPIE -fstack-protector -D_FORTIFY_SOURCE=1"
HARD_LDFLAGS="-pie -Wl,-z,now -Wl,-z,relro"
# AddressSanitizer + UBSan for the known-vuln control.
ASAN_CFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined"
ASAN_LDFLAGS="-fsanitize=address,undefined"

log() { echo "build-dut[${VARIANT}]: $*"; }

git_at() {
    local url="$1" ref="$2" dir="$3"
    if [ ! -d "${dir}/.git" ]; then
        git clone -q "${url}" "${dir}"
    fi
    git -C "${dir}" checkout -q "${ref}" 2>/dev/null || {
        git -C "${dir}" fetch -q origin "${ref}" 2>/dev/null || git -C "${dir}" fetch -q origin
        git -C "${dir}" checkout -q "${ref}"
    }
}

build_ubus() {
    local ubus_prefix="$1"
    if [ -x "${ubus_prefix}/sbin/ubusd" ]; then
        return 0
    fi
    log "building json-c ${JSONC_VER} + libubox ${LIBUBOX_REF:0:12}" \
        "+ ubus ${UBUS_REF:0:12} into ${ubus_prefix}"

    local jsonc_tgz="${CACHE}/json-c-${JSONC_VER}-nodoc.tar.gz"
    mkdir -p "${CACHE}"
    if [ ! -f "${jsonc_tgz}" ]; then
        curl -fsSL -o "${jsonc_tgz}.part" \
            "https://s3.amazonaws.com/json-c_releases/releases/json-c-${JSONC_VER}-nodoc.tar.gz"
        mv "${jsonc_tgz}.part" "${jsonc_tgz}"
    fi
    echo "${JSONC_SHA256}  ${jsonc_tgz}" | sha256sum -c --quiet -
    rm -rf "${CACHE}/json-c"; mkdir -p "${CACHE}/json-c"
    tar -xzf "${jsonc_tgz}" -C "${CACHE}/json-c" --strip-components=1

    git_at "${LIBUBOX_URL}" "${LIBUBOX_REF}" "${CACHE}/libubox"
    git_at "${UBUS_URL}" "${UBUS_REF}" "${CACHE}/ubus"

    local common=(
        -DCMAKE_INSTALL_PREFIX="${ubus_prefix}"
        -DCMAKE_INSTALL_LIBDIR=lib
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_PREFIX_PATH="${ubus_prefix}"
        -DCMAKE_C_FLAGS="-I${ubus_prefix}/include"
        -DCMAKE_EXE_LINKER_FLAGS="-L${ubus_prefix}/lib -Wl,-rpath,${ubus_prefix}/lib"
        -DCMAKE_SHARED_LINKER_FLAGS="-L${ubus_prefix}/lib -Wl,-rpath,${ubus_prefix}/lib"
    )
    export PKG_CONFIG_PATH="${ubus_prefix}/lib/pkgconfig"

    cmake -S "${CACHE}/json-c" -B "${CACHE}/json-c/_build" "${common[@]}" \
        -DBUILD_TESTING=OFF -DDISABLE_WERROR=ON -DBUILD_STATIC_LIBS=OFF >/dev/null
    make -s -C "${CACHE}/json-c/_build" -j"${JOBS}" install >/dev/null

    rm -rf "${CACHE}/libubox/_build" "${CACHE}/ubus/_build"
    cmake -S "${CACHE}/libubox" -B "${CACHE}/libubox/_build" "${common[@]}" \
        -DBUILD_LUA=OFF -DBUILD_EXAMPLES=OFF -DBUILD_TESTS=OFF >/dev/null
    make -s -C "${CACHE}/libubox/_build" -j"${JOBS}" install >/dev/null

    cmake -S "${CACHE}/ubus" -B "${CACHE}/ubus/_build" "${common[@]}" \
        -DBUILD_LUA=OFF -DBUILD_EXAMPLES=OFF -DBUILD_TESTS=OFF >/dev/null
    make -s -C "${CACHE}/ubus/_build" -j"${JOBS}" install >/dev/null
}

case "${VARIANT}" in
    qsdk)
        PATCHES=("${QSDK_DIR}"/patches/*.patch)
        CFLAGS="${HARD_CFLAGS}"; LDFLAGS="${HARD_LDFLAGS}"
        ;;
    unpatched)
        PATCHES=()
        CFLAGS="${ASAN_CFLAGS}"; LDFLAGS="${ASAN_LDFLAGS}"
        ;;
    *)
        echo "build-dut: unknown variant '${VARIANT}'" >&2; exit 2
        ;;
esac

if [ -x "${PREFIX}/sbin/uhttpd" ]; then
    log "already installed at ${PREFIX}"; exit 0
fi

build_ubus "${UBUS_PREFIX}"
git_at "${UHTTPD_URL}" "${UHTTPD_REF}" "${CACHE}/uhttpd"

SRC="${CACHE}/src-${VARIANT}"
rm -rf "${SRC}"; mkdir -p "${SRC}"
git -C "${CACHE}/uhttpd" archive "${UHTTPD_REF}" | tar -x -C "${SRC}"
for p in "${PATCHES[@]}"; do
    log "applying $(basename "${p}")"
    patch -s -d "${SRC}" -p1 < "${p}"
done

CFLAGS+=" -I${UBUS_PREFIX}/include"
LDFLAGS+=" -L${UBUS_PREFIX}/lib -Wl,-rpath,${UBUS_PREFIX}/lib"

log "building uhttpd ${UHTTPD_REF:0:12} (mod-ubus, no lua/tls)"
rm -rf "${SRC}/_build"
cmake -S "${SRC}" -B "${SRC}/_build" \
    -DCMAKE_INSTALL_PREFIX="${PREFIX}" \
    -DCMAKE_BUILD_TYPE=None \
    -DCMAKE_PREFIX_PATH="${UBUS_PREFIX}" \
    -DCMAKE_LIBRARY_PATH="${UBUS_PREFIX}/lib" \
    -DCMAKE_INCLUDE_PATH="${UBUS_PREFIX}/include" \
    -DCMAKE_C_FLAGS="${CFLAGS}" \
    -DCMAKE_EXE_LINKER_FLAGS="${LDFLAGS}" \
    -DCMAKE_MODULE_LINKER_FLAGS="${LDFLAGS}" \
    -DUBUS_SUPPORT=ON -DLUA_SUPPORT=OFF -DTLS_SUPPORT=OFF -DUCODE_SUPPORT=OFF \
    >/dev/null
make -s -C "${SRC}/_build" -j"${JOBS}" >/dev/null

# uhttpd's CMake has no install target wired for a bare prefix; place by hand.
mkdir -p "${PREFIX}/sbin" "${PREFIX}/lib"
install -m755 "${SRC}/_build/uhttpd" "${PREFIX}/sbin/uhttpd"
[ -f "${SRC}/_build/uhttpd_ubus.so" ] && install -m644 "${SRC}/_build/uhttpd_ubus.so" "${PREFIX}/lib/"

{
    echo "variant=${VARIANT}"
    echo "uhttpd=${UHTTPD_REF}"
    echo "cflags=${CFLAGS}"
    echo "ldflags=${LDFLAGS}"
    if [ "${#PATCHES[@]}" -gt 0 ]; then
        echo "qsdk=${QSDK_REF}"
        for p in "${PATCHES[@]}"; do
            echo "patch=$(basename "${p}") sha256=$(sha256sum "${p}" | cut -d' ' -f1)"
        done
    else
        echo "patches=none (known-vuln control)"
    fi
    echo "json-c=${JSONC_VER} libubox=${LIBUBOX_REF} ubus=${UBUS_REF}"
    echo "built=$(date -u +%Y-%m-%dT%H:%M:%SZ) host=$(uname -srm)"
} > "${PREFIX}/PROVENANCE"

file "${PREFIX}/sbin/uhttpd" | cut -d, -f1-2
ls "${PREFIX}/lib/" 2>/dev/null | sed 's/^/  plugin: /'
log "installed at ${PREFIX}"
