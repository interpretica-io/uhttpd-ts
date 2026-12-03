/** @file
 * @brief Deployment group: artifact paths (decision D1)
 *
 * The shared build area, the pins, the source fetch and the patch live in
 * lib/tsapi_build.h. This header adds only the artifacts the deployment
 * group produces and checks.
 *
 * Copyright (C) 2026 Interpretica Unipessoal Lda
 *
 * @author Aleksandr Terentev <aleksandr.terentev@interpretica.io>
 */

#ifndef __UHTTPD_DEPLOY_H__
#define __UHTTPD_DEPLOY_H__

#include "tsapi_build.h"

/* Artifacts the group checks (REQ-DEP-1): the compiled parse-unit object,
 * the consumer that links the parse entry, and one libubox header, to show
 * libubox was fetched for its headers and never built (decision D10). */
#define DEPLOY_PARSE_OBJ    TSAPI_PARSE_OBJ
#define DEPLOY_CONSUMER     TSAPI_BUILD_OUT "/consumer"
#define DEPLOY_LIBUBOX_HDR  TSAPI_LIBUBOX_HDR

#endif /* !__UHTTPD_DEPLOY_H__ */
