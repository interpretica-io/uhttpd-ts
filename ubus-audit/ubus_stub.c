// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Interpretica Unipessoal Lda
//
// Minimal ubus stub service for the ubus-audit group: registers a single
// object "test" with one no-arg method "hello" that returns a marker string.
// It stands in for a real system service behind uhttpd's mod-ubus bridge, so
// the probe has something to try to call; whether the call is allowed is
// decided by uhttpd's auth mode, not by this service.
//
// usage: ubus_stub -s <ubus-socket>

#include <stdio.h>
#include <unistd.h>

#include <libubox/blobmsg_json.h>
#include <libubox/uloop.h>
#include "libubus.h"

static int
stub_hello(struct ubus_context *ctx, struct ubus_object *obj,
           struct ubus_request_data *req, const char *method,
           struct blob_attr *msg)
{
	struct blob_buf b;

	memset(&b, 0, sizeof(b));
	blob_buf_init(&b, 0);
	blobmsg_add_string(&b, "message", "ubus-audit-stub-reached");
	ubus_send_reply(ctx, req, b.head);
	blob_buf_free(&b);
	return 0;
}

static const struct ubus_method stub_methods[] = {
	UBUS_METHOD_NOARG("hello", stub_hello),
};

static struct ubus_object_type stub_type =
	UBUS_OBJECT_TYPE("test", stub_methods);

static struct ubus_object stub_object = {
	.name = "test",
	.type = &stub_type,
	.methods = stub_methods,
	.n_methods = ARRAY_SIZE(stub_methods),
};

int
main(int argc, char **argv)
{
	struct ubus_context *ctx;
	const char          *socket = NULL;
	int                  ch, rc;

	while ((ch = getopt(argc, argv, "s:")) != -1)
		if (ch == 's')
			socket = optarg;

	uloop_init();

	ctx = ubus_connect(socket);
	if (ctx == NULL) {
		fprintf(stderr, "ubus_stub: ubus_connect(%s) failed\n",
			socket ? socket : "(default)");
		return 1;
	}

	ubus_add_uloop(ctx);

	rc = ubus_add_object(ctx, &stub_object);
	if (rc != 0) {
		fprintf(stderr, "ubus_stub: add_object: %s\n", ubus_strerror(rc));
		return 1;
	}

	fprintf(stderr, "ubus_stub: registered 'test' on %s\n",
		socket ? socket : "(default)");

	uloop_run();

	ubus_free(ctx);
	uloop_done();
	return 0;
}
