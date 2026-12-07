#!/bin/bash
#
# uhttpd-ts tool builder (runs on the Test Agent via tapi_job).
#
# Produces, under $WORK (default ~/aob/uhttpd-ts-build), everything the suite
# drives over the wire -- the real uhttpd, its ubus bridge, a private ubusd and
# a raw HTTP abuse client:
#
#   uhttpd-vuln     real uhttpd (-DHAVE_UBUS) from upstream master
#   uhttpd-fixed    the same, from $UHTTPD_FIX_REF (the request-body timeout
#                   branch); a copy of master until that branch exists
#   uhttpd_ubus.so  the ubus bridge plugin uhttpd dlopen()s for -u /ubus
#   uhttpd_dos      raw HTTP client used by the security group (slow-body and
#                   probe modes)
#   ubusd, lib*.so  the private ubus daemon and shared libraries, staged so a
#                   single LD_LIBRARY_PATH=$WORK resolves them
#   www/index.html  a document root
#
# Plain -O2 builds: the suite measures availability (a resource-exhaustion DoS),
# not memory errors, so a realistic single-threaded timing matters more than a
# sanitizer, and the plugin ABI stays consistent with the staged libraries.
#
# Env (all default to the lasirena layout):
#   WORK            output dir                      (~/aob/uhttpd-ts-build)
#   UHTTPD_SRC      uhttpd git checkout             (~/aob/uhttpd-src)
#   UHTTPD_FIX_REF  branch to build as "fixed"      (fix/body-read-timeout)
#   UBUS_BUILD      ubus-ts build tree with libubox/ubus/install-vuln
#
# Copyright (C) 2025-2026 Interpretica Unipessoal Lda
set -e

AOB="${AOB:-/home/mmenshikov/aob}"
WORK="${WORK:-$AOB/uhttpd-ts-build}"
UHTTPD_SRC="${UHTTPD_SRC:-$AOB/uhttpd-src}"
UHTTPD_FIX_REF="${UHTTPD_FIX_REF:-fix/body-read-timeout}"
UBUS_BUILD="${UBUS_BUILD:-$AOB/ubus-ts-build}"
CC="${CC:-clang}"
GIT="git -c safe.directory=*"

LBX="$UBUS_BUILD/libubox"
UBT="$UBUS_BUILD/ubus"
UBI="$UBUS_BUILD/install-vuln"
INST="$UBUS_BUILD/install"

mkdir -p "$WORK"
INC="$WORK/incroot"; mkdir -p "$INC"
[ -e "$INC/libubox" ] || ln -sfn "$AOB/ubus-ts-src-libubox" "$INC/libubox"

# Stage the shared libraries and the ubus daemon so LD_LIBRARY_PATH=$WORK is
# enough for every binary the suite starts.
for so in "$LBX"/*.so "$UBT"/libubus.so "$INST"/lib/*.so "$UBI"/lib/*.so; do
	[ -e "$so" ] && ln -sfn "$so" "$WORK/$(basename "$so")"
done
ln -sfn "$UBI/sbin/ubusd" "$WORK/ubusd"

mkdir -p "$WORK/www"
echo "uhttpd-ts document root" > "$WORK/www/index.html"

CORE="main.c listen.c client.c utils.c file.c auth.c cgi.c relay.c proc.c plugin.c handler.c"

build_uhttpd() { # $1 git-ref  $2 output name
	local ref="$1" out="$2" srcs="" f
	( cd "$UHTTPD_SRC" && $GIT checkout -q "$ref" )
	for f in $CORE; do srcs="$srcs $UHTTPD_SRC/$f"; done
	$CC -O2 -g -Wno-error -D_GNU_SOURCE -DHAVE_SHADOW -DHAVE_UBUS -rdynamic \
	    -I "$UHTTPD_SRC" -I "$INC" -I "$UBI/include" \
	    $srcs \
	    -L "$LBX" -lubox -lblobmsg_json -ljson_script -ljson-c -lcrypt -ldl \
	    -Wl,-rpath,"$WORK" \
	    -o "$WORK/$out"
	( cd "$UHTTPD_SRC" && $GIT checkout -q master )
	echo "  built $out ($ref)"
}

build_plugin() {
	$CC -O2 -g -fPIC -shared -Wno-error -D_GNU_SOURCE -DHAVE_UBUS \
	    -I "$UHTTPD_SRC" -I "$INC" -I "$UBI/include" \
	    "$UHTTPD_SRC/ubus.c" \
	    -L "$LBX" -L "$UBT" -lubus -lubox -lblobmsg_json -ljson-c \
	    -Wl,-rpath,"$WORK" \
	    -o "$WORK/uhttpd_ubus.so"
	echo "  built uhttpd_ubus.so"
}

fix_ref() {
	if ( cd "$UHTTPD_SRC" && $GIT rev-parse --verify -q "$UHTTPD_FIX_REF" ) >/dev/null 2>&1; then
		echo "$UHTTPD_FIX_REF"
	else
		echo master
	fi
}

ARTIFACTS="uhttpd-vuln uhttpd-fixed uhttpd_ubus.so uhttpd_dos ubusd"
all=1; for f in $ARTIFACTS; do [ -e "$WORK/$f" ] || all=0; done
if [ "$all" = 1 ] && [ -z "${REBUILD:-}" ]; then
	echo "uhttpd-ts tools present in $WORK (set REBUILD=1 to force)"
	exit 0
fi

build_uhttpd master "uhttpd-vuln"
build_uhttpd "$(fix_ref)" "uhttpd-fixed"
build_plugin

$CC -O2 -g -Wno-error -D_GNU_SOURCE "$(dirname "$0")/src/uhttpd_dos.c" -o "$WORK/uhttpd_dos"
echo "  built uhttpd_dos"

echo "uhttpd-ts tools:"
for f in $ARTIFACTS; do [ -e "$WORK/$f" ] && echo "  ok   $f" || echo "  MISS $f"; done
