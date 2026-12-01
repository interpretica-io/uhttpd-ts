#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Interpretica Unipessoal Lda
#
# Bring up the uhttpd mod-ubus HTTP->ubus JSON-RPC bridge and probe whether an
# unauthenticated HTTP client can reach a system ubus method. Emits one
# `key=value` line for the TE layer (ubus_call = blocked | allowed | error).
#
# usage: run.sh <secure|noauth>
#   secure : uhttpd authenticates JSON-RPC against the ubus session API (no -a).
#            The anonymous client must be BLOCKED ("Access denied").
#   noauth : uhttpd started with -a (ubus_noauth) — the known-bad control. The
#            anonymous client reaches the method; the call is ALLOWED.
#
# ubusd/stub/uhttpd run as root (as on a real device; a non-root ubus client is
# ACL-restricted). sudo must be non-interactive here, as for the other suites.

set -uo pipefail

TS_TOPDIR="${TS_TOPDIR:-$(cd "$(dirname "$0")/.." && pwd -P)}"
MODE="${1:?usage: $0 <secure|noauth>}"
CACHE="${TS_TOPDIR}/build-dut"
UB="${CACHE}/ubus"
UHTDIR="${CACHE}/dut-prefix/qsdk"
STUB="${CACHE}/ubus_stub"
HERE="$(cd "$(dirname "$0")" && pwd -P)"
LP="${UB}/lib:${UHTDIR}/lib"
PORT="${UBUS_AUDIT_PORT:-18193}"
SID="00000000000000000000000000000000"
SOCK="$(mktemp -u /tmp/ubus-audit.XXXXXX.sock)"
DOCROOT="$(mktemp -d)"

if [ ! -x "${UHTDIR}/sbin/uhttpd" ] || [ ! -x "${UB}/sbin/ubusd" ]; then
    echo "run.sh: DUT not built (scripts/build-dut.sh qsdk)" >&2
    exit 3
fi

# Build the stub ubus service once (cached in build-dut).
if [ ! -x "${STUB}" ]; then
    cc -O1 -I"${UB}/include" "${HERE}/ubus_stub.c" \
       -L"${UB}/lib" -Wl,-rpath,"${UB}/lib" \
       -lubus -lubox -lblobmsg_json -ljson-c -o "${STUB}" || {
        echo "run.sh: failed to build ubus_stub" >&2
        exit 4
    }
fi

# Each daemon's argv references this invocation's unique socket, so pkill -f on
# it reaps all three reliably — a plain `kill` of the backgrounded `sudo` PID
# leaves the real (re-parented) child daemon alive and holding the port.
cleanup() {
    sudo pkill -f "${SOCK}" 2>/dev/null
    sudo rm -f "${SOCK}" 2>/dev/null
    rm -rf "${DOCROOT}" 2>/dev/null
}
trap cleanup EXIT

run_root() { sudo env LD_LIBRARY_PATH="${LP}" "$@"; }

# Pre-flight: clear any stale uhttpd left on our fixed port by a crashed run.
sudo pkill -f "127.0.0.1:${PORT}" 2>/dev/null
sleep 1
sudo rm -f "${SOCK}"
run_root "${UB}/sbin/ubusd" -s "${SOCK}" >/dev/null 2>&1 &
UBUSD_PID=$!
sleep 1
run_root "${STUB}" -s "${SOCK}" >/dev/null 2>&1 &
STUB_PID=$!
sleep 1

AUTH=""
[ "${MODE}" = noauth ] && AUTH="-a"
run_root "${UHTDIR}/sbin/uhttpd" -f -p "127.0.0.1:${PORT}" -h "${DOCROOT}" \
         -u /ubus -U "${SOCK}" ${AUTH} >/dev/null 2>&1 &
UH_PID=$!
sleep 1

RPC="{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"call\",\"params\":[\"${SID}\",\"test\",\"hello\",{}]}"
RESP="$(curl -s --max-time 5 -X POST -d "${RPC}" "http://127.0.0.1:${PORT}/ubus")"

if echo "${RESP}" | grep -q "ubus-audit-stub-reached"; then
    echo "ubus_call=allowed"
elif echo "${RESP}" | grep -qiE "Access denied|\"code\":-32002"; then
    echo "ubus_call=blocked"
else
    echo "ubus_call=error"
    echo "ubus_resp=${RESP}" >&2
fi
