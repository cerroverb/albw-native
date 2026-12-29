/* h3d_texture_word_check (native/sdk/h3d.c): the picture of merged Link is a render texture that the game writes into the
 * wall model's texture block after the file was decoded; the check puts it into the decode as well. It has to do so again when
 * the decode is a new one, although the word is the same: a file that is loaded again comes back to the same address, and so
 * does the render texture (GitHub #70: Game Over, Quit game, the same save, merge: the wall showed the file's own picture).
 * Built -m32 and -m64 by tools/run_host_tests.sh from h3d.c's ALBW_TEXWORD_BLOCK alone, with stand-ins for the decoder (one
 * word of a block is the address of its texture) and for the table of decodes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../render/h3d.h"
#include "../../render/render.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* game memory: addresses 0x1000 + offset */
static uint32_t ram[256];
#define G32(a, off) (ram[((uint32_t)(a) + (uint32_t)(off) - 0x1000u) / 4])
typedef struct { struct { ROp *v; int n; } ops; int vtx_done; } Dec;
static int dec_walk(Dec *d, uint32_t addr, uint32_t words) {
    (void)words;
    d->ops.v = calloc(1, sizeof *d->ops.v);
    d->ops.n = 1;
    d->ops.v[0].type = ROP_EXT;
    d->ops.v[0].u.ext.kind = H3D_TEXADDR;
    d->ops.v[0].u.ext.a = G32(addr, 0);
    return 0;
}
static void dec_finish(Dec *d) { (void)d; }

/* the table: one block */
static uint32_t at, size = 16, decoded, gen;
static int applied;
static void load(uint32_t addr) { at = addr; decoded = G32(addr, 0); gen++; }   /* a file is loaded: its block is decoded */
int h3d_blob_containing(uintptr_t a, uintptr_t *start, uint32_t *bytes) {
    if (!at || a < at || a >= at + size) return 0;
    *start = at; *bytes = size;
    return 1;
}
int h3d_blob_set_texaddr(uintptr_t blob, const ROp *op) { CHECK(blob == at); decoded = op->u.ext.a; applied++; return 1; }
uint32_t h3d_blob_generation(void) { return gen; }

#include "texword_block.inc"

enum { SIGN = 0x111, LINK = 0x222, YUGA = 0x333 };
int main(void) {
    h3d_texture_word_check(0);                                                  /* no model yet */
    CHECK(applied == 0);
    G32(0x1040, 0) = SIGN; load(0x1040); G32(0x1040, 0) = LINK;                 /* the game points the material at Link's picture */
    h3d_texture_word_check(0x1040);
    CHECK(applied == 1 && decoded == LINK);
    for (int i = 0; i < 3; i++) h3d_texture_word_check(0x1040);                 /* every frame: nothing to do */
    CHECK(applied == 1);
    G32(0x1040, 0) = YUGA; h3d_texture_word_check(0x1040);
    CHECK(applied == 2 && decoded == YUGA);
    G32(0x1040, 0) = SIGN; load(0x1040); G32(0x1040, 0) = YUGA;                 /* loaded again: same address, same picture */
    CHECK(decoded == SIGN);
    h3d_texture_word_check(0x1040);
    CHECK(applied == 3 && decoded == YUGA);
    decoded = SIGN; gen++;                                                      /* a save state from before the first merge */
    h3d_texture_word_check(0x1040);
    CHECK(applied == 4 && decoded == YUGA);
    /* A save state made between loading the file again and the next frame of the painting, loaded in a new process: the words
     * that were applied come back with the state, the number of the decodes does not, and it can be the one they were applied
     * at. savestate.c calls h3d_ss_loaded once everything is back (ss_load_mem_test.c). */
    gen = 10; h3d_texture_word_check(0x1040);
    CHECK(applied == 5 && decoded == YUGA);
    decoded = SIGN; gen = 11;                                                   /* loaded again; the state is made here */
    gen = 9; gen++;                                                             /* the new process, and the load */
    h3d_ss_loaded();
    h3d_texture_word_check(0x1040);
    CHECK(applied == 6 && decoded == YUGA);
    applied = 4;
    at = 0; gen++; h3d_texture_word_check(0x1040);                              /* unloaded */
    CHECK(applied == 4);
    G32(0x103C, 0) = SIGN; load(0x103C); h3d_texture_word_check(0x1040);        /* the word now lies in another block */
    CHECK(applied == 5);
    for (uint32_t w = 0; w < 12; w++) {                                         /* more words than it remembers */
        G32(0x1100 + 16 * w, 0) = SIGN; load(0x1100 + 16 * w); G32(0x1100 + 16 * w, 0) = LINK + w;
        applied = 0; h3d_texture_word_check(0x1100 + 16 * w); h3d_texture_word_check(0x1100 + 16 * w);
        CHECK(applied == 1 && decoded == LINK + w);
    }
    printf("texword_test: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
