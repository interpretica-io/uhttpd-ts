# uhttpd-ts — status (2026-12-07)

A TE suite that drives the real OpenWrt uhttpd over the wire and regresses the
unauthenticated slow-body denial of service (no timeout while a request body
is read; stalled `POST /ubus` bodies exhaust the client slots).

## Done

- `tools/build.sh` builds uhttpd from master (`uhttpd-vuln`) and from the fix
  branch `fix/body-read-timeout` (`uhttpd-fixed`), the ubus bridge plugin, the
  `uhttpd_dos` raw-HTTP client, and stages `ubusd` with its libraries.
- `security/body_timeout_dos.c` is a live-daemon A/B: it starts `ubusd` and
  uhttpd as TE jobs with a small slot cap and short `network_timeout`, measures
  baseline availability, pins every slot with stalled `POST /ubus` bodies,
  waits past the timeout, measures availability again and charts it.
  - `vuln`: availability drops to 0 under the stall (known-bad control).
  - `fixed`: availability stays at 100%; the slots are reclaimed.
- `http/http_basic.c` checks GET/HEAD/404 at the socket level and charts the
  served size of GET /.
- `http/http_wire_tad.c` confirms the HTTP exchange on the wire with a TAD
  TCP/IPv4/Ethernet sniffer on loopback and charts the captured packet count.
- The fix is on the branch `fix/body-read-timeout` of the uhttpd fork.

## Notes

- The abuse path (`POST /ubus` body) is unauthenticated: the body is read
  before any ubus session/ACL check, so no credentials are needed.
- The agent runs as root (`conf/rcf.conf` sudo) because `ubusd` denies
  `PUBLISH` to a non-root client.
