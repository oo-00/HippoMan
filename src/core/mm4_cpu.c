/* mm4_cpu.c -- a small 6502 over the MM4 machine (the official opcodes;
 * decimal mode is the NES's: none).  See mm4_cpu.h. */
#include "core/mm4_cpu.h"

#define FC 0x01u
#define FZ 0x02u
#define FI 0x04u
#define FD 0x08u
#define FB 0x10u
#define FV 0x40u
#define FN 0x80u

static uint8_t rd(Mm4Machine *m, uint16_t a) { return mm4_rd(m, a); }
static void wr(Mm4Machine *m, uint16_t a, uint8_t v) { mm4_wr(m, a, v); }

static uint8_t nz(Mm4Cpu *c, uint8_t v)
{
    c->p = (uint8_t)((c->p & ~(FN | FZ)) | (v & FN) | (v == 0u ? FZ : 0u));
    return v;
}

static void push(Mm4Cpu *c, uint8_t v) { c->stack[c->sp--] = v; }
static uint8_t pull(Mm4Cpu *c) { return c->stack[++c->sp]; }

static uint16_t fetch16(Mm4Machine *m, Mm4Cpu *c)
{
    uint16_t lo = rd(m, c->pc), hi = rd(m, (uint16_t)(c->pc + 1u));
    c->pc = (uint16_t)(c->pc + 2u);
    return (uint16_t)(lo | (hi << 8));
}

static void adc(Mm4Cpu *c, uint8_t v)
{
    unsigned s = (unsigned)c->a + v + (c->p & FC);
    uint8_t r = (uint8_t)s;
    c->p = (uint8_t)((c->p & ~(FC | FV)) | (s > 0xFFu ? FC : 0u) |
                     ((~(c->a ^ v) & (c->a ^ r) & 0x80u) ? FV : 0u));
    c->a = nz(c, r);
}

static void cmp(Mm4Cpu *c, uint8_t r, uint8_t v)
{
    c->p = (uint8_t)((c->p & ~FC) | (r >= v ? FC : 0u));
    (void)nz(c, (uint8_t)(r - v));
}

int mm4_cpu_step(Mm4Machine *m, Mm4Cpu *c)
{
    uint8_t op = rd(m, c->pc++), v = 0u, g = 0u;
    uint16_t ea = 0u;
    int mem = 1;
    /* The addressing mode by the opcode's low bits (the regular groups). */
    switch (op) {
    /* implied, accumulator, branches, jumps, and the odd ones: done here */
    case 0x00: return -1;                                      /* BRK */
    case 0x20: ea = fetch16(m, c); c->pc--; push(c, (uint8_t)(c->pc >> 8)); push(c, (uint8_t)c->pc); c->pc = ea; return 0;
    case 0x40: c->p = pull(c); c->pc = pull(c); c->pc |= (uint16_t)(pull(c) << 8); return 0;
    case 0x60: c->pc = pull(c); c->pc |= (uint16_t)(pull(c) << 8); c->pc++; return 0;
    case 0x4C: c->pc = fetch16(m, c); return 0;
    case 0x6C: ea = fetch16(m, c);
        c->pc = (uint16_t)(rd(m, ea) | (rd(m, (uint16_t)((ea & 0xFF00u) | ((ea + 1u) & 0xFFu))) << 8)); return 0;
    case 0x08: push(c, (uint8_t)(c->p | FB | 0x20u)); return 0;
    case 0x28: c->p = (uint8_t)(pull(c) & ~FB); return 0;
    case 0x48: push(c, c->a); return 0;
    case 0x68: c->a = nz(c, pull(c)); return 0;
    case 0x18: c->p &= ~FC; return 0;
    case 0x38: c->p |= FC; return 0;
    case 0x58: c->p &= ~FI; return 0;
    case 0x78: c->p |= FI; return 0;
    case 0xB8: c->p &= ~FV; return 0;
    case 0xD8: c->p &= ~FD; return 0;
    case 0xF8: c->p |= FD; return 0;
    case 0xAA: c->x = nz(c, c->a); return 0;
    case 0xA8: c->y = nz(c, c->a); return 0;
    case 0x8A: c->a = nz(c, c->x); return 0;
    case 0x98: c->a = nz(c, c->y); return 0;
    case 0xBA: c->x = nz(c, c->sp); return 0;
    case 0x9A: c->sp = c->x; return 0;
    case 0xE8: c->x = nz(c, (uint8_t)(c->x + 1u)); return 0;
    case 0xC8: c->y = nz(c, (uint8_t)(c->y + 1u)); return 0;
    case 0xCA: c->x = nz(c, (uint8_t)(c->x - 1u)); return 0;
    case 0x88: c->y = nz(c, (uint8_t)(c->y - 1u)); return 0;
    case 0xEA: return 0;
    case 0x0A: c->p = (uint8_t)((c->p & ~FC) | (c->a >> 7)); c->a = nz(c, (uint8_t)(c->a << 1)); return 0;
    case 0x4A: c->p = (uint8_t)((c->p & ~FC) | (c->a & 1u)); c->a = nz(c, (uint8_t)(c->a >> 1)); return 0;
    case 0x2A: g = (uint8_t)(c->p & FC); c->p = (uint8_t)((c->p & ~FC) | (c->a >> 7)); c->a = nz(c, (uint8_t)((c->a << 1) | g)); return 0;
    case 0x6A: g = (uint8_t)(c->p & FC); c->p = (uint8_t)((c->p & ~FC) | (c->a & 1u)); c->a = nz(c, (uint8_t)((c->a >> 1) | (g << 7))); return 0;
    case 0x10: case 0x30: case 0x50: case 0x70: case 0x90: case 0xB0: case 0xD0: case 0xF0: {
        static const uint8_t flag[4] = { FN, FV, FC, FZ };
        int8_t d = (int8_t)rd(m, c->pc++);
        int set = (c->p & flag[op >> 6]) != 0u;
        if (set == ((op >> 5) & 1)) { c->pc = (uint16_t)(c->pc + d); }
        return 0;
    }
    default: break;
    }
    /* the operand */
    switch (op & 0x1Fu) {
    case 0x09: case 0x0B: mem = 0; v = rd(m, c->pc++); break;              /* #imm (cc = 01) */
    case 0x00: case 0x02: mem = 0; v = rd(m, c->pc++); break;              /* #imm (LDY/CPY/CPX/LDX) */
    case 0x05: case 0x04: case 0x06: ea = rd(m, c->pc++); break;           /* zp */
    case 0x0D: case 0x0C: case 0x0E: ea = fetch16(m, c); break;            /* abs */
    case 0x15: case 0x14: ea = (uint8_t)(rd(m, c->pc++) + c->x); break;    /* zp,x */
    case 0x16: ea = (uint8_t)(rd(m, c->pc++) + ((op == 0x96 || op == 0xB6) ? c->y : c->x)); break;
    case 0x1D: case 0x1C: ea = (uint16_t)(fetch16(m, c) + c->x); break;    /* abs,x */
    case 0x19: ea = (uint16_t)(fetch16(m, c) + c->y); break;               /* abs,y */
    case 0x1E: ea = (uint16_t)(fetch16(m, c) + ((op == 0xBE) ? c->y : c->x)); break;
    case 0x01: { uint8_t z = (uint8_t)(rd(m, c->pc++) + c->x);             /* (zp,x) */
        ea = (uint16_t)(rd(m, z) | (rd(m, (uint8_t)(z + 1u)) << 8)); break; }
    case 0x11: { uint8_t z = rd(m, c->pc++);                                /* (zp),y */
        ea = (uint16_t)((rd(m, z) | (rd(m, (uint8_t)(z + 1u)) << 8)) + c->y); break; }
    default: return -1;
    }
    if (mem) {
        switch (op) {
        case 0x85: case 0x95: case 0x8D: case 0x9D: case 0x99: case 0x81: case 0x91:
            wr(m, ea, c->a); return 0;
        case 0x86: case 0x96: case 0x8E: wr(m, ea, c->x); return 0;
        case 0x84: case 0x94: case 0x8C: wr(m, ea, c->y); return 0;
        default: v = rd(m, ea); break;
        }
    }
    switch (op) {
    case 0x09: case 0x05: case 0x15: case 0x0D: case 0x1D: case 0x19: case 0x01: case 0x11: c->a = nz(c, (uint8_t)(c->a | v)); return 0;
    case 0x29: case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x39: case 0x21: case 0x31: c->a = nz(c, (uint8_t)(c->a & v)); return 0;
    case 0x49: case 0x45: case 0x55: case 0x4D: case 0x5D: case 0x59: case 0x41: case 0x51: c->a = nz(c, (uint8_t)(c->a ^ v)); return 0;
    case 0x69: case 0x65: case 0x75: case 0x6D: case 0x7D: case 0x79: case 0x61: case 0x71: adc(c, v); return 0;
    case 0xE9: case 0xE5: case 0xF5: case 0xED: case 0xFD: case 0xF9: case 0xE1: case 0xF1: adc(c, (uint8_t)~v); return 0;
    case 0xA9: case 0xA5: case 0xB5: case 0xAD: case 0xBD: case 0xB9: case 0xA1: case 0xB1: c->a = nz(c, v); return 0;
    case 0xC9: case 0xC5: case 0xD5: case 0xCD: case 0xDD: case 0xD9: case 0xC1: case 0xD1: cmp(c, c->a, v); return 0;
    case 0xA2: case 0xA6: case 0xB6: case 0xAE: case 0xBE: c->x = nz(c, v); return 0;
    case 0xA0: case 0xA4: case 0xB4: case 0xAC: case 0xBC: c->y = nz(c, v); return 0;
    case 0xE0: case 0xE4: case 0xEC: cmp(c, c->x, v); return 0;
    case 0xC0: case 0xC4: case 0xCC: cmp(c, c->y, v); return 0;
    case 0x24: case 0x2C:
        c->p = (uint8_t)((c->p & ~(FN | FV | FZ)) | (v & (FN | FV)) | ((c->a & v) == 0u ? FZ : 0u)); return 0;
    case 0x06: case 0x16: case 0x0E: case 0x1E:
        c->p = (uint8_t)((c->p & ~FC) | (v >> 7)); wr(m, ea, nz(c, (uint8_t)(v << 1))); return 0;
    case 0x46: case 0x56: case 0x4E: case 0x5E:
        c->p = (uint8_t)((c->p & ~FC) | (v & 1u)); wr(m, ea, nz(c, (uint8_t)(v >> 1))); return 0;
    case 0x26: case 0x36: case 0x2E: case 0x3E:
        g = (uint8_t)(c->p & FC); c->p = (uint8_t)((c->p & ~FC) | (v >> 7)); wr(m, ea, nz(c, (uint8_t)((v << 1) | g))); return 0;
    case 0x66: case 0x76: case 0x6E: case 0x7E:
        g = (uint8_t)(c->p & FC); c->p = (uint8_t)((c->p & ~FC) | (v & 1u)); wr(m, ea, nz(c, (uint8_t)((v >> 1) | (g << 7)))); return 0;
    case 0xE6: case 0xF6: case 0xEE: case 0xFE: wr(m, ea, nz(c, (uint8_t)(v + 1u))); return 0;
    case 0xC6: case 0xD6: case 0xCE: case 0xDE: wr(m, ea, nz(c, (uint8_t)(v - 1u))); return 0;
    default: return -1;
    }
}
