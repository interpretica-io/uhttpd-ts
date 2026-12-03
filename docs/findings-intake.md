# Step 3.2 / 3.3: findings intake (uhttpd-ts)

## Known bugs

No memory-safety defect reproduces in the request-line parser at this pin, so
the `known-bugs` group holds no reproduction. This is a recorded result, not an
omission, and no crashing input is invented.

- **The pin is the QSDK-hardened uhttpd.** The request-parser patches are
  applied (0002 base-10 Content-Length, 0003 transfer_chunked overflow guard,
  0010 safe Content-Length). The request-line tokenization checks every `strtok`
  result and the `find_idx` index before use. The parse-safety group proves these
  controls hold at the pin rather than reproducing a past defect.
- **The QSDK memory-safety fixes are in utils.c, out of scope.** The QSDK patch
  set fixes a one-byte overflow write in `uh_urldecode` (patch 0007) and an
  off-by-one out-of-bounds read in `uh_b64decode` (patch 0009). Both are in
  `utils.c`, in the URL-decode and base64-decode helpers, not in the request-line
  parser under test. They are not reachable from `client_parse_request`. The
  earlier uhttpd-ts suite reproduced them with an unpatched control
  (`mem-safety/decode`, preserved on `main`). They are out of scope for this
  request-parser rebuild (`decisions.md` D11), so they are not reproduced here.
- **The live ubus-acl and http-conf findings are out of scope.** The earlier
  suite's `ubus-acl` and `http-conf` groups checked dynamic behaviours of the
  live daemon with mod-ubus. Those are daemon properties, not request-parser
  memory safety, and they need a live-daemon rig (the script-driven pattern this
  rebuild removes). They do not map to the parse entry under test
  (`decisions.md` D12), so they are not reproduced here.
- **Local validation.** The parse entry was driven locally over crafted request
  lines during the rebuild (a valid line, the root URL, HTTP/0.9, a line missing
  a token, an unknown method and version, collapsed and trailing spaces, a long
  URL, and non-printable bytes). Each was handled under AddressSanitizer with no
  out-of-bounds access. These are the deterministic `parse-safety/parse_drive`
  iterations, not reproductions of a defect.

If a memory-safety defect is later found in the request-parse path at this pin
(for example by the fuzz campaign, decision D7), it is triaged here, reproduced
deterministically in the `known-bugs` group with a stable verdict and a
`conf/trc.xml` `FAILED` entry, and its crashing input is generated at run time
and never committed (decision D5).

## Analyzer findings

INPUT NOT PROVIDED. No static-analyzer report for the pinned revision was
supplied, and this suite runs no analyzer (`inputs.md` item 8). The `analyzer`
security group therefore has no tests and states this reason in its
`package.xml`. The final report counts this as "analyzer intake: not provided",
not as "no findings". If an analyzer report arrives later, each finding is
triaged here (reachability, dynamic confirmation, verdict) and the group fills.
