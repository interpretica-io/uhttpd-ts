# uhttpd-ts: uhttpd web server security test suite

Target: uhttpd, the web server in Qualcomm QSDK, with its mod-ubus bridge. uhttpd
serves HTTP and exposes ubus over HTTP JSON-RPC. The suite has three groups:
`mem-safety`, `ubus-acl`, and `http-conf`.

## Pin

uhttpd at the commit QSDK `win_qsdk.common.1.0.r50` pins
(`git.openwrt.org/project/uhttpd`), with mod-ubus. `scripts/build-dut.sh` builds
the DUT and the mem-safety harness variants.

## Groups

- `mem-safety`. An AddressSanitizer harness (`mem-safety/`) that drives the two
  uhttpd request-decoder defects the QSDK patches fix. The shipped build is
  clean. A known-bad control (the unpatched decoder) trips under ASan.
- `ubus-acl`. A live test of uhttpd's mod-ubus bridge, the HTTP-to-ubus JSON-RPC
  path. It checks that the bridge enforces its access-control list.
- `http-conf`. A live server driven with a well-formed and malformed HTTP request
  battery. It checks that the server resists the battery and stays up.

Each group reports `conformant=yes` when the shipped build behaves as expected
and, where a control exists, the control diverges.

## Run

The suite needs the Test Environment framework as a sibling checkout:

```
git clone https://github.com/interpretica-io/test-environment ../test-environment
```

Run the suite:

```
./scripts/run.sh guess --cfg=localhost
```
