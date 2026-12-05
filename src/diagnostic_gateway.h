#ifndef ID6_DIAGNOSTIC_GATEWAY_H
#define ID6_DIAGNOSTIC_GATEWAY_H
/* OUR diagnostic_gateway.h — shadows the upstream refs copy (build/src is earlier on the -I path).
 * The upstream class fell back to a HARDCODED 169.254.21.3, which is wrong on cars whose link-local
 * gateway sits elsewhere (the whole EngineDeck "Gateway: connecting..." bug). This version delegates to
 * gw_resolve(): the file's IPv4 literal if valid, else "auto" -> hsfz_connect runs HSFZ auto-discovery
 * (and only then falls back to the default). So every app that still uses DiagnosticGateway gains the
 * self-discovering behaviour with no per-app code change. Same include guard => only one definition. */
#include "gw_resolve.h"

#ifdef __cplusplus
class DiagnosticGateway {
    char host_[16];
public:
    explicit DiagnosticGateway(const char *settings) { gw_resolve(settings, host_); }
    const char *host() const { return host_; }
};
#endif
#endif
