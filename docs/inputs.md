# Step 1: inputs (uhttpd-ts)

This suite is generated from the inputs below. The report records which inputs
were present.

1. **Suite name.** `uhttpd-ts`. Environment suffix `TE_TS_UHTTPD`.
2. **Maintainer.** Aleksandr Terentev <aleksandr.terentev@interpretica.io>.
3. **Target configuration.** `localhost`. One IUT Test Agent runs on the engine
   host. No hardware. See `topology.md`.
4. **The DUT and how a caller reaches it.** The DUT is the HTTP request parser of
   uhttpd as Qualcomm QSDK ships it. uhttpd is the small HTTP server on QSDK's
   OpenWrt-based devices (the LuCI web interface and the ubus HTTP bridge run on
   it). The untrusted-input entry under test is `client_parse_request` in
   `client.c`: the server reads the first line of a request from the client
   socket, strips the trailing CRLF, and hands the request line to this function,
   which tokenizes the method, the URL and the HTTP version, looks the method and
   version up, stores the URL, and classifies the request. A remote client
   controls the bytes. The pin is the uhttpd upstream commit QSDK pins
   (`7e64e8bad2415cec0a6d9770ec379db54273c7a7`, PKG_RELEASE 5, 2025-07-06) with
   the QSDK `win_qsdk.common.1.0.r50` patches (`clo/qsdk/oss/system/openwrt_repo`
   @ `16fe32f0`), vendored under `dut/qsdk-r50/patches/`. The parser is built
   without `-DHAVE_UBUS`, `-DHAVE_TLS` and `-DHAVE_UCODE`, so `uhttpd.h` pulls in
   only the libubox headers, no libubus, no json-c, no ucode; see `decisions.md`
   D1 and D10.
5. **Security requirements.** The user stated none. This suite derives them from
   the threat model (`threat-model.md`). The agent (lasirena) is lab-crashable.
   This parser DUT runs in user space and needs no kernel probe.
6. **Deployment.** uhttpd ships as source. A Yocto / OpenWrt recipe compiles it
   and installs the daemon. There is no standalone parser install. The
   `deployment` group reproduces the parser build: it fetches the pinned source
   and the libubox headers, applies the QSDK patches, compiles the parse
   translation unit, and links the parse entry into a minimal consumer. It then
   checks the produced artifacts. See `decisions.md`, decision D1.
7. **Known bugs.** None reproduces in the request-line parser at this pin. The
   pin is the QSDK-hardened uhttpd: the request-parser patches are applied (0002
   base-10 Content-Length, 0003 transfer_chunked overflow guard, 0010 safe
   Content-Length), and the request-line tokenization has no bounds defect of its
   own. The QSDK set does fix two memory-safety defects, but both are in
   `utils.c`, not in the request parser under test: patch 0007 (a one-byte
   overflow write in `uh_urldecode`) and patch 0009 (an off-by-one out-of-bounds
   read in `uh_b64decode`). The earlier uhttpd-ts suite covered those two with an
   unpatched control. They are decoder-helper defects, out of scope for this
   request-parser rebuild (`decisions.md` D11). `findings-intake.md` records this
   with the reason. No crashing input is invented.
8. **Analyzer report.** INPUT NOT PROVIDED. No static-analyzer report for the
   pinned revision was supplied. This suite runs no analyzer. The report states
   that the suite was built with no analyzer intake. The `analyzer` security
   group stays empty and states the reason. It is not silently absent. See
   `findings-intake.md`, the analyzer section.
9. **Specifications.** The interface is the HTTP/1.1 request line (RFC 7230
   section 3.1.1, request-line grammar) and the uhttpd internal request
   representation (the method and version tables, the request-state enum). The
   request-line grammar and the uhttpd parse clauses are the owner specifications
   for this parser.
