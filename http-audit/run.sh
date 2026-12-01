#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Interpretica Unipessoal Lda
#
# Bring up a uhttpd DUT variant serving a docroot and drive http_probe at it,
# then report whether the server behaved conformantly under the request battery
# (well-formed answered, traversal blocked, server still alive). Emits the
# probe's raw key=value lines plus a derived `conformant=yes|no` for the TE
# layer. A live-conformance check of the request parser and path handling.
#
# usage: run.sh <qsdk|unpatched>

set -uo pipefail

TS_TOPDIR="${TS_TOPDIR:-$(cd "$(dirname "$0")/.." && pwd -P)}"
VARIANT="${1:?usage: $0 <qsdk|unpatched>}"
CACHE="${TS_TOPDIR}/build-dut"
UHTDIR="${CACHE}/dut-prefix/${VARIANT}"
UB="${CACHE}/ubus"
PROBE="${CACHE}/http_probe"
HERE="$(cd "$(dirname "$0")" && pwd -P)"
PORT="${HTTP_AUDIT_PORT:-18194}"
DOCROOT="$(mktemp -d)"

if [ ! -x "${UHTDIR}/sbin/uhttpd" ]; then
    echo "run.sh: DUT not built (scripts/build-dut.sh ${VARIANT})" >&2
    exit 3
fi

[ -x "${PROBE}" ] || cc -O1 -o "${PROBE}" "${HERE}/http_probe.c" || {
    echo "run.sh: failed to build http_probe" >&2; exit 4; }

UH_PID=""
cleanup() {
    [ -n "${UH_PID}" ] && kill "${UH_PID}" 2>/dev/null
    rm -rf "${DOCROOT}" 2>/dev/null
}
trap cleanup EXIT

pkill -f "127.0.0.1:${PORT}" 2>/dev/null
sleep 1
echo "<html>uhttpd-ts http-audit</html>" > "${DOCROOT}/index.html"

LD_LIBRARY_PATH="${UB}/lib" "${UHTDIR}/sbin/uhttpd" \
    -f -p "127.0.0.1:${PORT}" -h "${DOCROOT}" >/dev/null 2>&1 &
UH_PID=$!
sleep 1

OUT="$("${PROBE}" 127.0.0.1 "${PORT}")"
echo "${OUT}"

wf="$(printf '%s\n' "${OUT}" | sed -n 's/^wellformed_status=//p')"
tv="$(printf '%s\n' "${OUT}" | sed -n 's/^traversal_status=//p')"
al="$(printf '%s\n' "${OUT}" | sed -n 's/^server_alive=//p')"

if [ "${al:-no}" = yes ] && \
   [ "${wf:-0}" -ge 200 ] 2>/dev/null && [ "${wf:-0}" -lt 400 ] 2>/dev/null && \
   [ -n "${tv:-}" ] && [ "${tv:-200}" -ge 400 ] 2>/dev/null; then
    echo "conformant=yes"
else
    echo "conformant=no"
fi
