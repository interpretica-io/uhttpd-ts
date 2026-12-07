# uhttpd-ts

A [Test Environment](https://github.com/interpretica-io/test-environment)
test suite for the OpenWrt **uhttpd** web server.

It builds the real uhttpd from source in two variants — the upstream master
(`uhttpd-vuln`) and a patched branch (`uhttpd-fixed`) — runs each behind a
private `ubusd` with the ubus bridge mounted, and drives it over the wire. The
suite has two groups:

- **http** — functional coverage: GET / HEAD / 404 at the socket level, plus a
  packet-level confirmation that the server answers on the wire, captured with
  a TAD TCP/IPv4/Ethernet sniffer on loopback.
- **security** — an A/B regression for the unauthenticated slow-body denial of
  service.

Every test drives the daemon from the engine through `tapi_job` (the agent
acts, the test only drives) and emits a native TE MI line-graph.

## The bug

uhttpd bounds the request **header** phase with `network_timeout`, but arms no
timeout while a request **body** is read. The ubus bridge (`POST /ubus`)
accepts a body with no deadline of its own, so a client that completes its
headers, announces a `Content-Length` (or chunked) body and then stalls keeps
its connection — and its client slot — open indefinitely.

uhttpd is single threaded with a fixed `max_connections` slot cap and no
per-peer connection limit, and the body is read before any ubus session/ACL
check, so a handful of stalled, unauthenticated connections exhaust every slot
and deny service to everyone until the attacker leaves.

The fix re-arms `network_timeout` while an incomplete body is being read and
cancels it once the body completes. It is published as the branch
`fix/body-read-timeout` on the uhttpd fork.

## The security test

`uhttpd-ts/security/body_timeout_dos.c` runs one iteration per build
(`vuln`, `fixed`):

1. build the tools once (`tools/build.sh`): uhttpd from master (`uhttpd-vuln`),
   uhttpd from the fix branch (`uhttpd-fixed`), the ubus bridge plugin, the
   `uhttpd_dos` client, and a staged `ubusd`;
2. start a private `ubusd` and the selected uhttpd as TE jobs (`tapi_job`),
   with a small slot cap and a short `network_timeout`;
3. measure baseline availability with honest `GET /` probes;
4. pin every client slot with stalled `POST /ubus` bodies (`uhttpd_dos hold`);
5. wait past `network_timeout` and measure availability again;
6. chart the availability percentage and assert the A/B verdict:
   - `vuln`: service is fully denied (known-bad control);
   - `fixed`: service stays up; the stalled slots are reclaimed.

## Layout

```
uhttpd-ts/
  lib/uhttpd_ts.{c,h}       context, job helpers, server bring-up, MI charts
  http/http_basic.c         socket-level GET/HEAD/404
  http/http_wire_tad.c      TAD loopback sniffer (on-the-wire confirmation)
  security/body_timeout_dos.c  the slow-body DoS A/B test
  tools/build.sh            builds uhttpd (vuln + fixed), the bridge, the client
  tools/src/uhttpd_dos.c    raw HTTP hold / probe / req client
conf/                       tester, rcf, trc, builder, run configs
scripts/run.sh              dispatcher.sh wrapper
```

## Running

The suite expects TE cloned as a sibling directory:

```bash
git clone https://github.com/interpretica-io/test-environment ../test-environment
./scripts/run.sh docker guess --cfg=localhost
```

The agent is started as root (`conf/rcf.conf` sudo option) because `ubusd`
denies `PUBLISH` to a non-root client.
