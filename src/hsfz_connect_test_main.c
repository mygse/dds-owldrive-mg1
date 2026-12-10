/* Host test for the hsfz_core connect path (slow-gateway fix, 2026-11-28).
 * Models the 2026-11-27 at-car failure: the HU<->gateway link-local TCP reached
 * ESTABLISHED (netstat) but connect_ipv4 bailed at its 1000ms poll window and
 * discarded the live socket, so the app reported "gateway unavailable".
 *
 * These are deterministic, no kernel-timing tricks:
 *   - a real loopback pair gives a genuinely-connected non-blocking socket,
 *   - a closed loopback port gives an immediate ECONNREFUSED,
 *   - 192.0.2.1 (RFC5737 TEST-NET-1) is a clean blackhole: stays SYN-SENT,
 *     so it models "never connects within the window" (verified on this host).
 * Build: gcc -O2 -std=gnu11 -I build/src build/src/hsfz_core.c \
 *            build/src/hsfz_connect_test_main.c -o out/hsfz-connect-test */
#define _POSIX_C_SOURCE 200112L
#include "hsfz_core.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fails = 0, checks = 0;
static void check(int cond, const char *msg) {
    checks++;
    if (cond) printf("  ok   : %s\n", msg);
    else { fails++; printf("  FAIL : %s\n", msg); }
}

/* Listening socket on 127.0.0.1:0; returns fd, fills *port. */
static int make_listener(int *port) {
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    struct sockaddr_in a; socklen_t al = sizeof a;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
    bind(s, (struct sockaddr *)&a, sizeof a); listen(s, 1);
    getsockname(s, (struct sockaddr *)&a, &al); *port = ntohs(a.sin_port);
    return s;
}
/* Non-blocking client connect() to ip:port; returns the (connecting) socket. */
static int nb_client(const char *ip, int port) {
    struct sockaddr_in a; int c = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port);
    inet_pton(AF_INET, ip, &a.sin_addr);
    fcntl(c, F_SETFL, O_NONBLOCK);
    connect(c, (struct sockaddr *)&a, sizeof a);   /* EINPROGRESS on loopback */
    return c;
}

int main(void) {
    printf("hsfz_core connect-path host tests\n");

    /* T1: a genuinely connected socket + a generous deadline -> success, promptly. */
    { int lp, L = make_listener(&lp), c = nb_client("127.0.0.1", lp);
      uint64_t t0 = hsfz_mono_ms();
      int r = hsfz_wait_connected(c, hsfz_mono_ms() + 3000);
      uint64_t el = hsfz_mono_ms() - t0;
      check(r == 1, "T1 connected socket -> wait_connected returns 1");
      check(el < 1000, "T1 returns promptly (<1000ms)");
      int sc = accept(L, 0, 0); if (sc >= 0) close(sc);
      close(c); close(L); }

    /* T2 (THE FIX): connected socket but the deadline has ALREADY expired -> still
       success. Old logic bailed on the clock (POLLOUT window) and threw away the
       live socket == the at-car bug. accept() first so the handshake is complete,
       then a direct poll (test harness, not the code under test) confirms the client
       side is writable before we probe with a past deadline. */
    { int lp, L = make_listener(&lp), c = nb_client("127.0.0.1", lp);
      int sc = accept(L, 0, 0);                       /* completes the handshake */
      struct pollfd p; p.fd = c; p.events = POLLOUT; p.revents = 0;
      poll(&p, 1, 1000);                              /* ensure client is connected */
      uint64_t past = hsfz_mono_ms();                 /* a deadline already in the past */
      int r = hsfz_wait_connected(c, past);
      check(r == 1, "T2 connected socket + expired deadline -> still success (keeps live socket)");
      if (sc >= 0) close(sc);
      close(c); close(L); }

    /* T3: connection refused -> returns 0, fast (no 5s hang). */
    { int dead, s = make_listener(&dead); close(s);   /* free the port -> refused */
      int c = nb_client("127.0.0.1", dead);
      uint64_t t0 = hsfz_mono_ms();
      int r = hsfz_wait_connected(c, hsfz_mono_ms() + 5000);
      uint64_t el = hsfz_mono_ms() - t0;
      check(r == 0, "T3 refused -> returns 0");
      check(el < 1000, "T3 bails fast on SO_ERROR (no 5s hang)");
      close(c); }

    /* T4: blackhole (stays SYN-SENT) + a 700ms deadline -> returns 0 AT the deadline;
       proves the window is honored (it waits, doesn't bail at 0, doesn't hang). */
    { int c = nb_client("192.0.2.1", 80);
      uint64_t t0 = hsfz_mono_ms();
      int r = hsfz_wait_connected(c, hsfz_mono_ms() + 700);
      uint64_t el = hsfz_mono_ms() - t0;
      check(r == 0, "T4 blackhole -> returns 0 (not connected within window)");
      check(el >= 600 && el < 1500, "T4 honors the deadline (~700ms: waits, no early bail, no hang)");
      close(c); }

    /* T5: end-to-end hsfz_connect() to a live listener still returns a socket. */
    { int lp, L = make_listener(&lp);
      int fd = hsfz_connect("127.0.0.1", (unsigned)lp);
      check(fd >= 0, "T5 hsfz_connect to a live listener returns a socket (>=0)");
      int sc = accept(L, 0, 0);
      if (sc >= 0) close(sc);
      if (fd >= 0) close(fd);
      close(L); }

    /* T6: the discovery fallback gateway is the real one, not the dead default. */
    { const char *fb = hsfz_fallback_gw();
      check(strcmp(fb, "169.254.110.80") == 0, "T6 fallback gateway = 169.254.110.80");
      check(strcmp(fb, "169.254.21.3") != 0, "T6 fallback is NOT the dead 169.254.21.3"); }

    /* T7: a link that still answers is not dead (car 2026-12-10). No reply frame has arrived in this process, so the
     * "last reply" time is 0: with now far from 0 only the two time rules decide. */
    { uint64_t now = hsfz_mono_ms() + 100000u;
      check(hsfz_link_dead(now, now - 3000u, 4000u) == 0, "T7 a read succeeded 3 s ago -> keep the link");
      check(hsfz_link_dead(now, now - 5000u, 4000u) == 1, "T7 nothing arrived and no success for 5 s -> reconnect");
      check(hsfz_link_dead(now, now - 25000u, 4000u) == 1, "T7 no success for 25 s -> reconnect in any case"); }
    printf("\n%d/%d checks passed\n", checks - fails, checks);
    printf("%s\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return fails ? 1 : 0;
}
