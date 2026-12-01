#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Interpretica Unipessoal Lda
#
# Build mem-audit/harness.c against a DUT variant's real utils.c and run each
# memory-safety trigger under AddressSanitizer. Emits one `key=value` line per
# check (value: trip | clean | error) for the TE layer to score against the TRC.
#
# usage: run.sh <qsdk|unpatched>
#   A `trip` means ASan caught the defect; `clean` means the build is safe.
#   Expected: qsdk -> clean on both; unpatched -> trip on both.

set -uo pipefail

TS_TOPDIR="${TS_TOPDIR:-$(cd "$(dirname "$0")/.." && pwd -P)}"
VARIANT="${1:?usage: $0 <qsdk|unpatched>}"
HERE="$(cd "$(dirname "$0")" && pwd -P)"
CACHE="${TS_TOPDIR}/build-dut"
UBUS_PREFIX="${UBUS_PREFIX:-${CACHE}/ubus}"
SRC="${CACHE}/src-${VARIANT}/utils.c"
CC="${CC:-clang}"

if [ ! -f "${SRC}" ]; then
    echo "run.sh: ${SRC} not found; build the DUT first (scripts/build-dut.sh ${VARIANT})" >&2
    exit 3
fi

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
BIN="${WORK}/harness-${VARIANT}"

"${CC}" -fsanitize=address,undefined -g -O1 \
    -I"${UBUS_PREFIX}/include" \
    "${HERE}/harness.c" "${SRC}" \
    -L"${UBUS_PREFIX}/lib" -Wl,-rpath,"${UBUS_PREFIX}/lib" \
    -lubox -lblobmsg_json -ljson-c \
    -Wl,--unresolved-symbols=ignore-all \
    -o "${BIN}" 2>"${WORK}/cc.log" || {
        echo "run.sh: harness build failed" >&2
        tail -5 "${WORK}/cc.log" >&2
        exit 4
    }

for check in urldecode b64decode; do
    if ASAN_OPTIONS=detect_leaks=0:abort_on_error=0:exitcode=77 \
            "${BIN}" "${check}" >"${WORK}/out" 2>"${WORK}/err"; then
        echo "${check}=clean"
    elif grep -q "AddressSanitizer:" "${WORK}/err"; then
        echo "${check}=trip"
    else
        echo "${check}=error"
    fi
done
