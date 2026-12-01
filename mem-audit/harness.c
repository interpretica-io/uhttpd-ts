// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Interpretica Unipessoal Lda
//
// Deterministic unit triggers for the two uhttpd memory-safety defects that
// QSDK's patch set fixes. Each trigger calls the real per-variant utils.c
// function with an input that drives it out of bounds, so AddressSanitizer
// aborts on the "unpatched" control and stays silent on the patched "qsdk"
// build. This isolates the defect from the HTTP path, where the stock call
// sites happen to mask it (b64decode reads an in-bounds NUL via auth.c; the
// urldecode missing-NUL only shows on an exactly-filled buffer).
//
// usage: harness <urldecode|b64decode>
//   urldecode : CVE-class fixed by patch 0007 (one-byte overflow write).
//               Fill blen bytes with plain chars so len==blen, then the
//               unpatched `buf[len]=0` writes one past the buffer.
//   b64decode : fixed by patch 0009 (off-by-one OOB read). A non-NUL buffer of
//               exactly slen bytes makes the unpatched `i<=slen` read str[slen].

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int uh_urldecode(char *buf, int blen, const char *src, int slen);
int uh_b64decode(char *buf, int blen, const void *src, int slen);

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <urldecode|b64decode>\n", argv[0]);
		return 2;
	}

	const int n = 8;
	int r = 0;

	if (!strcmp(argv[1], "urldecode")) {
		char *src = malloc(n);
		char *buf = malloc(n);              /* exactly n bytes, no slack */
		memset(src, 'A', n);                /* n plain chars, no '%' */
		r = uh_urldecode(buf, n, src, n);   /* unpatched: buf[n]=0 -> +1 write */
		printf("urldecode r=%d\n", r);
		free(src);
		free(buf);
	} else if (!strcmp(argv[1], "b64decode")) {
		unsigned char *src = malloc(n);
		char *buf = malloc(64);
		memset(src, 'A', n);                /* non-zero, not NUL-terminated */
		r = uh_b64decode(buf, 64, src, n);  /* unpatched: reads str[n] -> OOB */
		printf("b64decode r=%d\n", r);
		free(src);
		free(buf);
	} else {
		fprintf(stderr, "unknown trigger '%s'\n", argv[1]);
		return 2;
	}

	return 0;
}
