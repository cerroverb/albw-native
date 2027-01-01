/* What the emulators call for every access to memory and every instruction of a function under test: it is only written down
 * here; Python reads it after the run. */
#include <stdint.h>
#include <string.h>
typedef struct uc_struct uc_engine;
typedef int (*reg_fn)(uc_engine *, int, void *);

/* info: size | the marks of its first word << 4 | those of its second word << 6 | (written ? 0x100 : 0) | (the word of the copies that did it + 1) << 9 */
struct ent { uint32_t addr, lo, hi, info; };
#define SIZE(e) ((e)->info & 15)
struct op { uint8_t kind, reg, shift, by_reg; uint32_t v; };    /* kind: 0 a number, 1 r, 2 s, 3 d; shift: 0 none, 1 asr, 2 lsl, 3 lsr, 4 ror */
struct spec { uint32_t at; uint8_t cond, setter, pad[2]; struct op a, b; };
struct event { uint32_t at, out, spec, last, a, b, log, calls; };

struct state {
    uint32_t n, cap, fault_addr, fault_size, nan, last, last_a, last_b, last_log, last_calls, calls, nev, evcap, here, npages, pagecap, svc, full, nodd, stop_at, inner, wild, shift, nan_calls;
    uint32_t set, act, pos, nmem, gen, nval;                    /* set: registers the function has written since Python last made it 0 (r0..r3, s0..s15 from bit 16) */
    uint32_t odd[64];                                           /* (value, place in the log) of numbers used as floats that are none */
    struct ent *log;
    struct event *ev;
    struct spec *spec;                                          /* by index */
    uint32_t *index;                                            /* one per word of the copies: 0 or index of its spec + 1 */
    uint8_t *fload;                                             /* one per word: 1 loads a float register, 2 stores one */
    uint8_t *count;                                             /* one per word: 0 or number of the register it shifts by + 1 */
    uint32_t *writes;                                           /* one per word: the registers it writes, as in `set` */
    uint32_t *does;                                             /* one per word: what it does to the marks, see marks() */
    uint32_t *val, *tag;                                        /* a table of values: see note() */
    uint32_t *mkey, *mtag;                                      /* the marks of words in memory, by address */
    uint8_t rt[16], st[32];                                     /* those of the registers r0.. and s0.. */
    uint8_t *seen;                                              /* one per word: 1 ran, 2 its condition held, 4 it did not */
    uint8_t *pagemap;
    uint32_t *pages;
    uint32_t base, size;                                        /* the copies */
    reg_fn reg_read, reg_write;
    int (*stop)(uc_engine *);
    int cpsr, r[16], s[32], d[16];
    uint32_t quiet;                                             /* only which pages are written */
    uint8_t *real;                                              /* 0, or the pages of the running game's memory (live.py), one bit for each */
    uint8_t *ran;                                               /* 0, or one per word of the program: a called function's block that starts there has run (live.py) */
    uint32_t *blocks, nblocks, blockcap, ran_at;                /* the list of those; where the program's words begin */
};

/* could there be something at this address on the 3DS (gamecpu.py: the made-up objects, big ones reach past them; the stack; the
 * program; the thread's block; the page that the 3DS shows to all; the running game's memory), and is it a word's */
static int valid(struct state *z, uint32_t a, int size) {
    if (size >= 4 && (a & 3)) return 0;
    if (z->real && z->real[a >> 15] >> (a >> 12 & 7) & 1) return 1;
    return a - 0x10000000 < 0x01500000 || a - 0x7FE00000 < 0x40000 || a - 0x100000 < 0x6B0000 || a - 0x0F100000 < 0x1000 || a - 0x1FF80000 < 0x2000;
}
/* a number used as a float that is no usual one (not a number, tiny: a small integer, or a made-up address): written down, Python gives its place a float */
static void odd(struct state *z, uint32_t v, uint32_t at) {
    uint32_t a = v & 0x7FFFFFFF;
    if (!(a > 0x7F800000 || (a > 0 && a < 0x800000) || v - 0x10000000 < 0x04000000)) return;
    if (z->nodd < 32) { z->odd[2 * z->nodd] = v; z->odd[2 * z->nodd++ + 1] = at; }
}
/* tables of words that belong to this run: at most half of one is used */
#define V 65536
static uint32_t *find(uint32_t *key, uint32_t *tag, uint32_t gen, uint32_t *n, uint32_t v) {      /* n: 0, or how many there are when v may become one of them */
    uint32_t h = v * 2654435761u >> 16;
    for (; tag[h] >> 2 == gen; h = (h + 1) & (V - 1)) if (key[h] == v) return &tag[h];
    if (!n || *n >= V / 2) return 0;
    ++*n; key[h] = v; tag[h] = gen << 2;
    return &tag[h];
}
/* the words that the function has moved from a float register to another one */
static void note(struct state *z, uint32_t v) { find(z->val, z->tag, z->gen, &z->nval, v); }
int noted(struct state *z, uint32_t v) { return find(z->val, z->tag, z->gen, 0, v) != 0; }
/* Where a word comes from: marks that go along with it from register to register, to memory and back. 1: it is a float that the function has calculated itself, which ours may
 * round in another way (all other words have to be the same), 2: it has come out of a float register. What a called function writes or gives back has none. does[] says what an
 * instruction does to them (moves() in program.py): the kind << 28 | ... */
enum { CORE = 1, LOAD, STORE, FLOAD, FSTORE, CALC, FMOVE, OUT, IN, MOVE };
static uint32_t marked(struct state *z, uint32_t a) { uint32_t *t = find(z->mkey, z->mtag, z->gen, 0, a & ~3u); return t ? *t & 3 : 0; }
static void stored(struct state *z, uint32_t a, uint32_t m) {
    uint32_t *t = find(z->mkey, z->mtag, z->gen, m ? &z->nmem : 0, a & ~3u);
    if (t) *t = z->gen << 2 | m;
}
static void marks(struct state *z, uint32_t i) {
    uint32_t x = z->does[i], a = x & 31, b = x >> 8 & 31, n = x >> 16 & 63, j;
    uint8_t t[2];
    z->act = x; z->pos = 0;
    switch (x >> 28) {
    case CORE: case LOAD: for (j = 0; j < 16; j++) if (x >> j & 1) z->rt[j] = 0; break;    /* (a load: next() has those of the word, unless it is one of the code) */
    case FLOAD: for (j = 0; j < n; j++) z->st[(a + j) & 31] = 0; break;
    case CALC: for (j = 0; j < n; j++) z->st[(a + j) & 31] = x >> 24 & 3; break;
    case FMOVE: for (j = 0; j < n; j++) t[j] = z->st[(b + j) & 31]; for (j = 0; j < n; j++) z->st[(a + j) & 31] = t[j]; break;
    case OUT: z->rt[a & 15] = z->st[b] | 2; if (n > 1) z->rt[x >> 4 & 15] = z->st[(b + 1) & 31] | 2; break;
    case IN: z->st[b] = z->rt[a & 15]; if (n > 1) z->st[(b + 1) & 31] = z->rt[x >> 4 & 15]; break;
    case MOVE: z->rt[a & 15] = z->rt[x >> 4 & 15]; break;
    }
}
/* the marks of the register that the next word of this load or store belongs to (they come in the order of the registers, the lowest address first) */
static uint8_t *next(struct state *z) {
    uint32_t x = z->act, k = x >> 28, p = z->pos++;
    if (k == LOAD || k == STORE) { for (uint32_t j = 0; j < 16; j++) if (x >> j & 1 && !p--) return &z->rt[j]; }
    else if ((k == FLOAD || k == FSTORE) && p < (x >> 16 & 63)) return &z->st[((x & 31) + p) & 31];
    return 0;
}
/* a call has come back: what it leaves in the registers that it may change is its own (made: 3 for a helper that makes a float) */
void called(struct state *z, uint32_t made) {
    memset(z->rt, 0, 4); z->rt[12] = 0; memset(z->st, 0, 16);
    z->rt[0] = z->st[0] = made;
}
static void put(uc_engine *uc, struct state *z, uint32_t addr, int size, uint64_t v, uint32_t w) {
    if (!z->inner && !z->wild && !valid(z, addr, size)) z->wild = z->n + 1;
    if (z->stop_at && z->n >= z->stop_at) z->stop(uc);          /* a called function that goes through too much memory */
    if (z->n < z->cap) {
        struct ent *e = &z->log[z->n++];
        e->addr = addr; e->lo = (uint32_t)v; e->hi = (uint32_t)(v >> 32); e->info = (uint32_t)size | w;
        if (!z->size) return;
        if (!z->inner) e->info |= (((z->here - z->base) >> 2) + 1) << 9;
        if (z->inner && !(w && z->nmem)) return;
        for (uint32_t k = 0; 4 * k < (uint32_t)size || (addr & 3) && 4 * k < size + (addr & 3); k++) {
            uint8_t *r = z->inner ? 0 : next(z);
            uint32_t whole = size >= 4 && !(addr & 3);
            if (w) { uint32_t m = r && whole ? *r | (z->act >> 28 == FSTORE) << 1 : 0; stored(z, addr + 4 * k, m); e->info |= m << (4 + 2 * k); }
            else if (r) *r = whole ? marked(z, addr + 4 * k) : 0;
        }
    } else z->full = 1;
}
static void page(struct state *z, uint32_t p) {
    if (!(z->pagemap[p >> 3] & (1 << (p & 7)))) {
        z->pagemap[p >> 3] |= 1 << (p & 7);
        if (z->npages < z->pagecap) z->pages[z->npages++] = p << 12;
    }
}
void hk_read(uc_engine *uc, int type, uint64_t addr, int size, int64_t value, void *u) {
    uint64_t v = size == 8 ? (uint64_t)value : (uint64_t)value & (((uint64_t)1 << 8 * size) - 1);
    struct state *z = u;
    if (z->quiet) return;
    put(uc, z, (uint32_t)addr, size, v, 0);
    if (!z->inner && size == 4 && z->size && z->fload[(z->here - z->base) >> 2] == 1) odd(z, (uint32_t)v, z->n);
}
void hk_write(uc_engine *uc, int type, uint64_t addr, int size, int64_t value, void *u) {
    uint64_t v = size == 8 ? (uint64_t)value : (uint64_t)value & (((uint64_t)1 << 8 * size) - 1);
    if (!((struct state *)u)->quiet) put(uc, u, (uint32_t)addr, size, v, 0x100);
    page(u, (uint32_t)addr >> 12);
    page(u, (uint32_t)(addr + size - 1) >> 12);
}
int hk_unmapped(uc_engine *uc, int type, uint64_t addr, int size, int64_t value, void *u) {
    struct state *z = u;
    z->fault_addr = (uint32_t)addr; z->fault_size = size;
    return 0;
}
void hk_intr(uc_engine *uc, uint32_t no, void *u) {
    struct state *z = u;
    if (no == 2) { uint32_t r0 = 0; z->reg_write(uc, z->r[0], &r0); }
    else { z->svc = no + 1; z->stop(uc); }
}
static uint32_t rd(struct state *z, uc_engine *uc, int id) { uint64_t v = 0; z->reg_read(uc, id, &v); return (uint32_t)v; }
static uint32_t value(struct state *z, uc_engine *uc, const struct op *o) {
    if (o->kind == 0) return o->v;
    if (o->kind == 2) return rd(z, uc, z->s[o->reg]);
    if (o->kind == 3) {                                         /* a double: the float next to it */
        double x; float y; uint32_t w;
        z->reg_read(uc, z->d[o->reg], &x); y = (float)x; memcpy(&w, &y, 4);
        return w;
    }
    uint32_t v = rd(z, uc, z->r[o->reg]), n = o->v;
    if (o->reg == 15) v += 8;
    if (!o->shift) return v;
    if (o->by_reg) n = rd(z, uc, z->r[o->v]) & 0xFF;
    switch (o->shift) {
    case 1: return (uint32_t)((int32_t)v >> (n > 31 ? 31 : n));
    case 2: return n < 32 ? v << n : 0;
    case 3: return n < 32 ? v >> n : 0;
    case 4: n &= 31; return n ? v >> n | v << (32 - n) : v;
    }
    return v;
}
/* nan, wild and shift say when it first happened: the number of the access that came next, from 1 */
static void mark(uint32_t *m, uint32_t n) { if (!*m) *m = n + 1; }
static void not_a_number(struct state *z) { if (!z->nan) { z->nan = z->n + 1; z->nan_calls = z->calls; } }      /* (a call may touch no memory: which ones came before) */
static int holds(int cc, uint32_t f) {
    int n = f >> 3 & 1, z = f >> 2 & 1, c = f >> 1 & 1, v = f & 1, x;
    switch (cc >> 1) {
    case 0: x = z; break; case 1: x = c; break; case 2: x = n; break; case 3: x = v; break;
    case 4: x = c && !z; break; case 5: x = n == v; break; case 6: x = !z && n == v; break; default: return 1;
    }
    return x != (cc & 1);
}
/* is a, from the operand o, whose bits are compared with b's as a whole number, no number as a float (one that was in a float register), beside a usual float */
static int none(struct state *z, const struct op *o, uint32_t a, uint32_t b) {
    uint32_t x = a & 0x7FFFFFFF;
    return x > 0x7F800000 && (x == 0x7FC00000 || (b & 0x7FFFFFFF) - 0x35800000u < 0x19000000u) && o->kind == 1 && !o->shift && z->rt[o->reg];
}
/* instruction i of the copies runs */
static void runs(struct state *z, uc_engine *uc, uint32_t i) {
    uint32_t x = z->does[i];
    z->set |= z->writes[i];
    if (x >> 28 == OUT) for (uint32_t k = 0; k < (x >> 16 & 63); k++) note(z, rd(z, uc, z->s[(x >> 8 & 31) + k]));
    marks(z, i);
}
void hk_code(uc_engine *uc, uint64_t addr, uint32_t size, void *u) {
    struct state *z = u;
    uint32_t i = ((uint32_t)addr - z->base) >> 2, k;
    z->here = (uint32_t)addr;
    if (z->quiet) return;
    z->seen[i] |= 1;
    z->act = 0;
    k = z->index[i];
    int far = z->count[i] && (rd(z, uc, z->r[z->count[i] - 1]) & 0xFF) > 31;    /* 0 on ARM, by the count modulo 32 on x86 */
    if (!k) {
        if (far) mark(&z->shift, z->n);
        runs(z, uc, i);
        return;
    }
    const struct spec *s = &z->spec[k - 1];
    if (s->cond != 14) {
        int out = holds(s->cond, rd(z, uc, z->cpsr) >> 28);
        z->seen[i] |= out ? 2 : 4;
        if (z->nev < z->evcap) {
            struct event *e = &z->ev[z->nev++];
            e->at = s->at; e->out = out; e->spec = k; e->last = z->last; e->a = z->last_a; e->b = z->last_b; e->log = z->last_log; e->calls = z->last_calls;
        }
        if (!out) return;
    }
    runs(z, uc, i);
    if (far) mark(&z->shift, z->n);
    if (s->setter == 16) {                                      /* a float made an integer: does it fit (b: is it a signed one) */
        uint32_t v = value(z, uc, &s->a), a = v & 0x7FFFFFFF;
        if (a > 0x7F800000 || a >= (s->b.v ? 0x4F000000u : v >> 31 ? 0x3F800000u : 0x4F800000u)) not_a_number(z);
    } else if (s->setter) {
        z->last = k; z->last_a = value(z, uc, &s->a); z->last_b = value(z, uc, &s->b); z->last_log = z->n; z->last_calls = z->calls;
        if (s->setter == 1) {
            if (s->a.kind == 2) odd(z, z->last_a, z->n);
            if (s->b.kind == 2) odd(z, z->last_b, z->n);
            if ((z->last_a & 0x7FFFFFFF) > 0x7F800000 || (z->last_b & 0x7FFFFFFF) > 0x7F800000) not_a_number(z);
        } else if (none(z, &s->a, z->last_a, z->last_b) || none(z, &s->b, z->last_b, z->last_a)) not_a_number(z);
    }
}
void begin(struct state *z, uint32_t slots) {
    for (uint32_t i = 0; i < z->npages; i++) z->pagemap[z->pages[i] >> 15] = 0;
    memset(z->seen, 0, slots);
    z->n = z->nan = z->last = z->calls = z->nev = z->npages = z->svc = z->full = z->nodd = z->inner = z->wild = z->shift = z->set = z->act = z->nval = z->nmem = 0;
    memset(z->rt, 0, sizeof z->rt + sizeof z->st);
    z->gen++;
}
/* The effects of a called function, from log[i..j), by words: r[] the bytes it read that it had not written before, w[] those it wrote, with their
 * last values. info says which of a word's bytes. Its own stack (from `lo` up to `sp`) does not count, nor do reads of a word at an odd address. */
#define H 65536
struct words { uint32_t key[H], tag[H], slot[H]; };
static struct words had, put_;
static uint32_t gen;
/* the word at address a in the list e[] of *n words, a new one if it is not there; 0: no room */
static struct ent *word(struct words *t, uint32_t a, struct ent *e, uint32_t *n, uint32_t cap) {
    uint32_t h = (a >> 2) * 2654435761u >> 16;
    while (t->tag[h] == gen && t->key[h] != a) h = (h + 1) & (H - 1);
    if (t->tag[h] != gen) {
        if (!n || *n >= cap) return 0;
        t->tag[h] = gen; t->key[h] = a; t->slot[h] = *n;
        e[*n] = (struct ent){a, 0, 0, 0}; ++*n;
    }
    return &e[t->slot[h]];
}
int effects(struct state *z, uint32_t i, uint32_t j, uint32_t lo, uint32_t sp, struct ent *r, struct ent *w, uint32_t cap, uint32_t *nr, uint32_t *nw) {
    *nr = *nw = 0;
    gen++;
    for (; i < j; i++) {
        struct ent *e = &z->log[i], *q;
        uint32_t size = SIZE(e), wr = e->info >> 8 & 1;
        if ((e->addr >= lo && e->addr < sp) || (!wr && size >= 4 && (e->addr & 3))) continue;
        for (uint32_t k = 0; k < size; k++) {
            uint32_t x = e->addr + k, sh = 8 * (x & 3), bit = 1u << (x & 3);
            if (!wr && (q = word(&put_, x & ~3u, w, 0, 0)) && (q->info & bit)) continue;
            if (!(q = wr ? word(&put_, x & ~3u, w, nw, cap) : word(&had, x & ~3u, r, nr, cap))) return 0;
            if (!wr && (q->info & bit)) continue;
            q->lo = (q->lo & ~(255u << sh)) | ((k < 4 ? e->lo >> 8 * k : e->hi >> 8 * (k - 4)) & 255) << sh;
            q->info |= bit;
        }
    }
    return 1;
}
/* what stands in the stack from lo to hi after the first j accesses: the bytes that have been written, and which those are */
void frame(struct state *z, uint32_t j, uint32_t lo, uint32_t hi, uint8_t *val, uint8_t *set) {
    memset(set, 0, hi - lo);
    for (uint32_t i = 0; i < j; i++) {
        struct ent *e = &z->log[i];
        if (!(e->info >> 8 & 1) || e->addr >= hi || e->addr + 8 <= lo) continue;
        for (uint32_t k = 0; k < SIZE(e); k++) {
            uint32_t x = e->addr + k;
            if (x >= lo && x < hi) { val[x - lo] = (k < 4 ? e->lo >> 8 * k : e->hi >> 8 * (k - 4)) & 255; set[x - lo] = 1; }
        }
    }
}
/* the copy of n bytes from s to d, by a helper, that did the accesses from `i` on: the marks of the words go with them */
void copied(struct state *z, uint32_t i, uint32_t d, uint32_t s, uint32_t n) {
    if (!z->nmem || (d | s) & 3) return;
    for (; i < z->n; i++) {
        struct ent *e = &z->log[i];
        if (e->info >> 8 & 1 && SIZE(e) >= 4) for (uint32_t k = 0; 4 * k < SIZE(e); k++) {
            uint32_t a = e->addr + 4 * k, m = a - d < n ? marked(z, s + (a - d)) : 0;
            stored(z, a, m);
            e->info |= m << (4 + 2 * k);
        }
    }
}
/* which of the first j accesses was the last one that wrote one of the n bytes at address a; -1: none */
int last(struct state *z, uint32_t a, uint32_t n, uint32_t j) {
    if (j > z->n) j = z->n;
    while (j--) if (z->log[j].info >> 8 & 1 && z->log[j].addr < a + n && a < z->log[j].addr + SIZE(&z->log[j])) return j;
    return -1;
}
/* the first of the accesses i..j, counted from 1, to a place that is none (or none of a word), or between lo and hi; 0: there is none */
uint32_t strange(struct state *z, uint32_t i, uint32_t j, uint32_t lo, uint32_t hi) {
    for (; i < j && i < z->n; i++) if (!valid(z, z->log[i].addr, SIZE(&z->log[i])) || z->log[i].addr - lo < hi - lo) return i + 1;
    return 0;
}
/* the marks of the word at address a, as it stands there after the first j accesses */
int marks_at(struct state *z, uint32_t a, uint32_t j) {
    int i = last(z, a, 4, j);
    struct ent *e = &z->log[i];
    return i >= 0 && e->addr <= a && !((a - e->addr) & 3) ? e->info >> (4 + 2 * ((a - e->addr) >> 2)) & 3 : 0;
}
/* a block of a called function starts (live.py asks which functions a call gets to) */
void hk_block(uc_engine *uc, uint64_t addr, uint32_t size, void *u) {
    struct state *z = u;
    uint32_t i = ((uint32_t)addr - z->ran_at) >> 2;
    if (z->ran && !z->ran[i] && z->nblocks < z->blockcap) { z->ran[i] = 1; z->blocks[z->nblocks++] = i; }
}
/* the first of the accesses i..j between lo and hi that begins before one of the n addresses in `at` and ends behind it; -1: there is none */
int crosses(struct state *z, uint32_t i, uint32_t j, uint32_t lo, uint32_t hi, const uint32_t *at, uint32_t n) {
    for (; i < j && i < z->n; i++) {
        uint32_t a = z->log[i].addr, size = SIZE(&z->log[i]);
        if (size < 2 || a < lo || a >= hi) continue;
        for (uint32_t k = 0; k < n; k++) if (at[k] - a - 1 < size - 1) return (int)i;
    }
    return -1;
}
