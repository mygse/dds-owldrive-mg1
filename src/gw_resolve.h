/* Contains code from ID6 Apps (github.com/inotbarnacle/ID6_apps_prerelease), MIT licence, Copyright (c) 2026 ID6 Apps contributors.
 * Full notice: THIRD-PARTY-NOTICES.md. Adapted for OwlDrive. */
#ifndef GW_RESOLVE_H
#define GW_RESOLVE_H
/* Resolve an app's diagnostic-gateway host from its gateway-ip.txt. If the file holds a valid IPv4
 * dotted-quad, use it verbatim (a pinned gateway — hsfz_connect dials it directly). Otherwise (file
 * missing, empty, "auto", or garbage) yield "auto", which makes hsfz_connect run HSFZ auto-discovery
 * then fall back to the well-known default. This replaces the upstream DiagnosticGateway whose fallback
 * was the hardcoded 169.254.21.3 — wrong on cars whose link-local gateway sits elsewhere.
 * out must be >= 16 bytes. Header-only; used by the plugin .cpp (full stdio). READ-ONLY. */
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>

static inline void gw_resolve(const char *path, char out[16]) {
    strcpy(out, "auto");
    FILE *f = fopen(path, "r");
    if (!f) return;
    char tok[16];
    struct in_addr a;
    if (fscanf(f, "%15s", tok) == 1 && inet_pton(AF_INET, tok, &a) == 1) strcpy(out, tok);
    fclose(f);
}

#endif
