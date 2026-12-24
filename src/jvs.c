/* jvs.c -- the control panel on the sub CPU's serial port: a JVS I/O board for two players, a lever and six buttons each (Konami's "Windy2").
 * The protocol is the JAMMA Video Standard's; the board's answers are those MAME gives (windy2.cpp, BSD-3-Clause, copyright windyfairy). */
#include "board.h"

static struct { uint8_t in[300], last[300]; int n, last_n; bool escape; uint8_t address; uint16_t coins[2]; bool coin_was[2]; } J;

void jvs_reset(void) { memset(&J, 0, sizeof J); }
bool jvs_addressed(void) { return J.address != 0; }

void jvs_coins(void)                           /* once a frame: a coin counts when it goes in */
{
    const bool now[2] = { inputs.coin, inputs.coin2 };
    for (int i = 0; i < 2; i++) { if (now[i] && !J.coin_was[i]) J.coins[i] = (J.coins[i] + 1) & 0x3fff; J.coin_was[i] = now[i]; }
}

static uint16_t player(const Pad *p)
{
    uint16_t v = (uint16_t)(p->start << 15 | p->service << 14 | p->up << 13 | p->down << 12 | p->left << 11 | p->right << 10);
    static const uint8_t bit[6] = { 6, 9, 8, 7, 5, 4 };                      /* the game's SHOT1, SHOT2, SHOT3 are the fourth, first and second of the board's */
    for (int i = 0; i < 6; i++) v |= (uint16_t)(p->button[i] << bit[i]);
    return v;
}

static void send(uint8_t b, bool plain) { if (!plain && (b == 0xe0 || b == 0xd0)) { p403_spu_receive(0xd0); b--; } p403_spu_receive(b); }

static void answer(const uint8_t *d, int n)    /* status byte and reports */
{
    uint8_t sum = (uint8_t)(n + 1);
    memmove(J.last, d, (size_t)n); J.last_n = n;
    send(0xe0, true); send(0, false); send((uint8_t)(n + 1), false);
    for (int i = 0; i < n; i++) { send(J.last[i], false); sum += J.last[i]; }
    send(sum, false);
}

static void packet(const uint8_t *p, int n)    /* the commands of one packet */
{
    uint8_t o[256];
    int k = 0;
    o[k++] = 1;                                /* status: good */
    for (int i = 0; i < n && k < 128;) {
        const uint8_t *a = p + i + 1;
        const int left = n - i - 1;
        switch (p[i]) {
        case 0xf0: J.address = 0; J.coins[0] = J.coins[1] = 0; return;       /* reset: no answer */
        case 0xf1: if (left < 1) return; J.address = a[0]; o[k++] = 1; i += 2; break;
        case 0x10: { static const char id[] = "KONAMI CO.,LTD.;Windy2;Ver1.0;Windy2 I/O Ver1.0"; o[k++] = 1; memcpy(o + k, id, sizeof id); k += sizeof id; i++; break; }
        case 0x11: o[k++] = 1; o[k++] = 0x11; i++; break;
        case 0x12: o[k++] = 1; o[k++] = 0x20; i++; break;
        case 0x13: o[k++] = 1; o[k++] = 0x10; i++; break;
        case 0x14: { static const uint8_t f[] = { 1, 1, 2, 12, 0, 2, 2, 0, 0, 0 }; memcpy(o + k, f, sizeof f); k += sizeof f; i++; break; }      /* 2 players of 12 switches, 2 coin slots */
        case 0x15: o[k++] = 1; i++; while (i < n && p[i++]) { } break;       /* the main board's name */
        case 0x20: {
            if (left < 2) return;
            const int players = a[0], bytes = a[1];
            if (players > 2 || bytes > 2) { o[k++] = 2; i += 3; break; }
            o[k++] = 1; o[k++] = inputs.test ? 0x80 : 0;
            for (int j = 0; j < players; j++) { const uint16_t v = player(&inputs.pad[j]); for (int b = 0; b < bytes; b++) o[k++] = (uint8_t)(v >> (8 - 8 * b)); }
            i += 3; break; }
        case 0x21:
            if (left < 1) return;
            if (a[0] > 2) { o[k++] = 2; i += 2; break; }
            o[k++] = 1;
            for (int j = 0; j < a[0]; j++) { o[k++] = (uint8_t)(J.coins[j] >> 8); o[k++] = (uint8_t)J.coins[j]; }
            i += 2; break;
        case 0x2f: answer(J.last, J.last_n); return;
        case 0x30: if (left < 3) return; o[k++] = 1; if (a[0] >= 1 && a[0] <= 2) { uint16_t *c = &J.coins[a[0] - 1]; const int less = a[1] << 8 | a[2]; *c = (uint16_t)(*c > less ? *c - less : 0); } i += 4; break;
        case 0x32: if (left < 1) return; o[k++] = 1; i += 2 + a[0]; break;   /* lamps */
        default: board_log("jvs: command %02x", p[i]); o[0] = 2; answer(o, 1); return;
        }
    }
    answer(o, k);
}

void board_jvs(uint8_t b)                      /* a byte from the board */
{
    if (game->lan) return;                     /* the LAN board's game has its own switches: nothing is on this line */
    if (b == 0xe0) { J.n = 0; J.in[J.n++] = b; J.escape = false; return; }
    if (!J.n) return;
    if (b == 0xd0) { J.escape = true; return; }
    if (J.escape) { b++; J.escape = false; }
    J.in[J.n++] = b;
    if (J.n < 4 || J.n < J.in[2] + 3) return;
    uint8_t sum = 0;
    for (int i = 1; i < J.n - 1; i++) sum += J.in[i];
    const int n = J.n;
    J.n = 0;
    if (sum != J.in[n - 1]) { board_log("jvs: bad packet"); return; }
    if (J.in[1] == 0xff || (J.address && J.in[1] == J.address)) packet(J.in + 3, n - 4);
}
