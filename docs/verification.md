# Verification (uhttpd-ts)

The final gate of the internal-create-ts standard is a dispatcher run that
matches `conf/trc.xml`. That run is serial and central (one suite at a time on
the native host) and is not performed by this rebuild. This file records what
was verified during the rebuild and what remains for the central run.

## Verified during the rebuild (local, macOS)

- **The parse entry isolates cleanly (decision D10).** The pinned uhttpd source
  checks out at the commit QSDK pins, all ten QSDK patches apply in order, and
  `client.c` compiles against only the uhttpd tree headers and the libubox
  headers, without `-DHAVE_UBUS`, `-DHAVE_TLS` and `-DHAVE_UCODE`. No libubus and
  no json-c header is needed. libubox is used for its headers only; it is never
  built.
- **Dead-code strip keeps only the parse entry.** A consumer that `#include`s
  `client.c` and calls `client_parse_request` links against the patched
  translation unit with dead-code strip and resolves, with one stubbed symbol
  (`blobmsg_add_field`) and no reference to the daemon, to `ustream`, to `uloop`
  or to the TLS path. Every other function in `client.c` is dropped. On Linux the
  same is done with `-Wl,--gc-sections`; locally it was validated with the macOS
  equivalent `-dead_strip`. The coverage-allowlist step that the fuzz build needs
  (so SanitizerCoverage does not root the dropped functions) is described in
  decision D10 and `parse-safety/cov-allowlist.txt`.
- **The parse entry survives the crafted inputs.** Driven over a valid request
  line, the root URL, an HTTP/0.9 line, a line missing a token, an unknown method
  and version, collapsed and trailing spaces, a 4000-byte URL, and non-printable
  bytes, `client_parse_request` returned without any AddressSanitizer error (a
  valid line classified as `CLIENT_STATE_HEADER`, a malformed one as
  `CLIENT_STATE_DONE`). These are the deterministic `parse_drive` iterations.

## Pending the central native run

- The TE build of the suite (the `tsf-*` chain, the agent, the groups) and the
  end-to-end dispatcher run against `conf/trc.xml`.
- The host-baseline audit iterations report the verification host's own posture
  (decision D8); the control iterations are the guarantee and are expected to
  pass.
- The `parse-safety/fuzz_parse` campaign is expected to pass its progress check
  with no crash on the hardened pin (decision D7).
- The macOS validation used `-dead_strip` and did not exercise
  `-fsanitize=fuzzer` or `-fsanitize-coverage-allowlist` (Apple clang ships no
  libFuzzer); the coverage-allowlist link behaviour is reproduced from the
  dnsmasq-ts and umdns-ts native runs and is confirmed by the central run.

## Expected result shape

All iterations pass, except that the host-baseline audit iterations may report
the verification host's posture as unexpected findings (decision D8). There are
no expected-`FAILED` iterations in `conf/trc.xml`: no memory-safety defect
reproduces in the request-parse path at this pin (`findings-intake.md`), so there
is no known-bug reproduction, and the parser survives every `parse_drive` input.
