/* lan.c -- the GN676 network board. No other cabinet is on the line: what the games ask of it at the start, and the security chip of Thrill Drive (X76F041).
 * After MAME's konami_gn676_lan.cpp and x76f041.cpp (BSD-3-Clause, copyright windyfairy and smf); see THIRD_PARTY.md. */
#include "nwk.h"
#include <stdio.h>
#include <stdlib.h>

/* ---- the X76F041: 512 bytes behind passwords, on two wires */
enum { STOP, RESPONSE, COMMAND, ADDRESS, PASSWORD, VERIFY, READ, WRITE, CONF_WRITE, READ_REGS, WRITE_REGS, NEW_PASSWORD, DEAD };
static struct { uint8_t answer[4], pw[3][8], reg[8], data[512]; } key;        /* as MAME's file holds them; pw: write, read, configuration */
static struct { bool there, cs, rst, scl, sdaw, sdar, good; int state, bit, byte; uint8_t shift, cmd, adr, buf[16], *to; } X;

static void x_stop(void) { X.state = STOP; X.sdar = true; X.byte = 0; }
static void x_ok(void)
{
    if (key.reg[2] & 8) key.reg[4] = 0;
    X.byte = 0;
    switch (X.cmd & 0xe0) {
    case 0x00: X.state = WRITE; return; case 0x20: case 0x60: X.state = READ; return; case 0x40: X.state = CONF_WRITE; return;
    case 0x80: switch (X.adr) {
        case 0x00: X.to = key.pw[0]; X.state = NEW_PASSWORD; return; case 0x10: X.to = key.pw[1]; X.state = NEW_PASSWORD; return; case 0x20: X.to = key.pw[2]; X.state = NEW_PASSWORD; return;
        case 0x50: X.state = WRITE_REGS; return; case 0x60: X.state = READ_REGS; return;
        }
    }
    X.state = DEAD;
}
static void x_address(void)
{
    const int cmd = X.cmd & 0xe0;
    const bool spent = key.reg[2] & 4 && key.reg[3] == key.reg[4];
    X.adr = X.shift; X.byte = 0;
    if (spent && ((key.reg[2] & 0xc0) == 0x80 || cmd != 0x80)) { x_stop(); return; }
    if (cmd == 0x80) { if (X.adr == 0x30 || X.adr == 0x40 || X.adr == 0x70 || X.adr == 0x80) x_ok(); else X.state = PASSWORD; return; }
    const int b = key.reg[X.cmd & 1] >> (X.adr & 0x80 ? 4 : 0);
    if ((cmd == 0x20 && b & 2 && b & 1) || (cmd == 0 && b & 2)) { x_stop(); return; }
    if ((cmd == 0 && !(b & 8)) || (cmd == 0x20 && !(b & 4))) x_ok(); else X.state = PASSWORD;
}
static int x_at(void) { const int a = (X.cmd & 1) << 8 | X.adr; return (a & 0x180) | ((a + X.byte) & 0x7f); }
static void x_byte(void)                       /* a byte has come in; the ninth clock */
{
    X.sdar = false;
    switch (X.state) {
    case COMMAND: X.cmd = X.shift; X.state = ADDRESS; break;
    case ADDRESS: x_address(); break;
    case PASSWORD:
        X.buf[X.byte++] = X.shift;
        if (X.byte == 8) {
            const int c = X.cmd & 0xe0; const uint8_t *const p = c == 0 ? key.pw[0] : c == 0x20 ? key.pw[1] : c == 0x80 && X.adr == 0 ? key.pw[0] : c == 0x80 && X.adr == 0x10 ? key.pw[1] : key.pw[2];
            X.good = !memcmp(p, X.buf, 8); X.state = VERIFY;
            if (!X.good && key.reg[2] & 4) key.reg[4]++;
        }
        break;
    case VERIFY: if (X.shift == 0xc0) { if (X.good) x_ok(); else X.sdar = true; } break;
    case WRITE: X.buf[X.byte++] = X.shift; if (X.byte == 8) { for (X.byte = 0; X.byte < 8; X.byte++) key.data[x_at()] = X.buf[X.byte]; X.byte = 0; } break;
    case CONF_WRITE: key.data[x_at()] = X.shift; X.byte++; break;
    case WRITE_REGS: key.reg[X.byte++ & 7] = X.shift; break;
    case NEW_PASSWORD: X.buf[X.byte++] = X.shift; if (X.byte == 16) { if (!memcmp(X.buf, X.buf + 8, 8)) memcpy(X.to, X.buf, 8); else X.sdar = true; X.byte = 0; } break;
    }
}
static void x_scl(bool on)
{
    if (!X.cs) switch (X.state) {
    case STOP: case DEAD: break;
    case RESPONSE: if (X.scl && !on) { X.sdar = key.answer[X.byte] >> X.bit & 1; if (++X.bit == 8) { X.bit = 0; X.byte = (X.byte + 1) & 3; } } break;
    case READ: case READ_REGS:
        if (!X.scl && on) {
            if (X.bit < 8) { if (!X.bit) X.shift = X.state == READ ? key.data[x_at()] : key.reg[X.byte & 7]; X.sdar = X.shift >> 7; X.shift = (uint8_t)(X.shift << 1); X.bit++; }
            else { X.bit = 0; X.sdar = false; if (!X.sdaw) X.byte++; }
        }
        break;
    default: if (!X.scl && on) { if (X.bit < 8) { X.shift = (uint8_t)(X.shift << 1 | X.sdaw); X.bit++; } else { x_byte(); X.bit = 0; X.shift = 0; } }
    }
    X.scl = on;
}
static void x_sda(bool on)
{
    if (!X.cs && X.scl) {
        if (!X.sdaw && on) { X.state = STOP; X.sdar = false; }
        if (X.sdaw && !on) { if (X.state == STOP) X.state = COMMAND; else if (X.state == READ) X.state = ADDRESS; X.bit = X.byte = 0; X.shift = 0; X.sdar = false; }
    }
    X.sdaw = on;
}

/* ---- the two programmable chips */
static struct { uint8_t ram[0x8000], reg[32]; uint32_t rd, wr, size, crc; bool line, waiting, receiving, stub, key_on, key_read, key_reset; } L;
static uint32_t crc32(const uint8_t *p, uint32_t n) { uint32_t c = 0xffffffffu; while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0); } return ~c; }

void lan_init(const uint8_t *k, bool with_key) { X.there = with_key; if (k) memcpy(&key, k, sizeof key); }
void lan_restart(bool line)
{
    if (line == L.line) return;
    L.line = line; L.waiting = true; L.receiving = L.stub = L.key_on = L.key_read = L.key_reset = false; L.size = L.crc = L.rd = L.wr = 0; memset(L.reg, 0, sizeof L.reg);
}
void lan_reset(void) { memset(&L, 0, sizeof L); const bool there = X.there; memset(&X, 0, sizeof X); X.there = there; L.line = true; lan_restart(false); }

uint8_t lan_r(int chip, uint32_t a)
{
    if (!chip) { uint8_t v = 0xff; if (a == 0x40) { v = (uint8_t)(L.receiving << 6 | L.waiting << 5); L.receiving = true; } return v; }        /* the program is only sent after "not receiving" was seen once */
    if (L.waiting) return a == 0 ? 0x80 : 0;
    a &= 31;
    switch (a) {
    case 1: return (uint8_t)(L.rd >> 8);
    case 2: return (uint8_t)L.rd;
    case 3: { const uint8_t v = L.ram[L.rd & 0x7fff]; L.rd = (L.rd + 1) & 0x7fff; return L.stub ? v : 0xff; }
    case 6: case 7: if (L.stub) return (uint8_t)((L.reg[a]++ + 3) & 0x7f); return 0x55;       /* the others are not there */
    case 9: { const uint8_t v = (uint8_t)(L.reg[9] + 6); if (L.stub) L.reg[9]++; return (uint8_t)((v >> 4 & v >> 5 & v >> 6 & 3) << 4 | (v & 15)); }
    case 16: if (X.there && L.key_on && L.key_read) return X.sdar; break;
    }
    return L.reg[a];
}
void lan_w(int chip, uint32_t a, uint8_t v)
{
    if (!chip) {
        if (a == 0x20 && v & 0x80) {
            L.waiting = L.receiving = false; L.crc = crc32(L.ram, L.size);
            L.key_on = L.crc == 0xa8c97a75 || L.crc == 0xdfc74cc9 || L.crc == 0x93b86e35; L.stub = L.crc == 0x3760e3ce;
            if (getenv("NWK_LOG")) fprintf(stderr, "[lan] program %08x, %u bytes\n", L.crc, L.size);
        }
        return;
    }
    if (L.waiting) { if (a == 0 && L.size < sizeof L.ram) L.ram[L.size++] = v; return; }
    a &= 31; L.reg[a] = v;
    switch (a) {
    case 1: L.rd = (L.rd & 0xff) | (uint32_t)(v & 0x7f) << 8; L.wr = (L.wr & 0xff) | (uint32_t)(v & 0x7f) << 8; break;
    case 2: L.rd = (L.rd & 0x7f00) | v; L.wr = (L.wr & 0x7f00) | v; break;
    case 3: L.ram[L.wr] = v; L.wr = (L.wr + 1) & 0x7fff; break;
    case 16:
        if (!X.there || !L.key_on) break;
        if (v & 2) L.key_reset = true;
        L.key_read = v >> 4 & 1;
        if (!X.rst && v & 2 && !X.cs) { X.state = RESPONSE; X.bit = X.byte = 0; }
        X.rst = v >> 1 & 1;
        x_scl(v >> 3 & 1);
        if (!L.key_read) { if (L.key_reset && !(v & 2)) { X.state = STOP; X.sdar = false; L.key_reset = false; } x_sda(v & 1); }
        break;
    }
}
