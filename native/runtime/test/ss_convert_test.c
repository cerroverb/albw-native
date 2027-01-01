/* ss_convert.c symbol tables (GitHub #79): an unsized --defsym alias (tools/gen_names.py:
 * `func_004A12E0 sead_Framework_Run` -> STT_NOTYPE, st_size 0) took the span up to the next symbol
 * as its size, alignment padding included: 0x128 in one build, 0x12c in the next, and a state with
 * sead_Framework_Run on a saved stack was refused ("was running and changed in this build").
 *
 * Synthetic ELF32 and ELF64 symbol tables (built on -m32 and -m64 by tools/run_host_tests.sh):
 *   - a sized STT_FUNC (0x124) + co-located unsized aliases (listed BEFORE the function in the
 *     symbol table, so a stable sort keeps them first; STT_NOTYPE as GNU ld writes --defsym, and
 *     STT_FUNC st_size 0 as lld does in build/albw), next function at +0x128 / +0x12c;
 *   - a truly unsized label (no sized symbol at its address): the span to the next symbol;
 *   - an alias at a sized symbol's address but in another section: no inheritance;
 *   - an unsized STT_FUNC next to a sized STT_NOTYPE: only FUNC / OBJECT sizes are inherited;
 *   - an object alias in .rodata;
 *   - SHN_UNDEF / SHN_ABS / SHN_COMMON symbols at addresses inside a section: no symbols (they
 *     would cut the spans of the labels before them).
 * On 32-bit also end to end: the CODE writer's function size (self_func_of) and a return address
 * into the function mapped across the two builds (map_word), from a state whose CODE section
 * recorded the alias span (a build without the fix) and from one that recorded the real size;
 * a CODE record longer than the alias span (refused, not trimmed); a short CODE record whose
 * bytes end before an indirect call (after_call reads nothing past it); the state's SYMS trailer
 * at an unaligned address (old_image; the test is built with -fsanitize=alignment). */
#include "../ss_convert.c"

#include <stdio.h>

/* what ss_convert.c references from the rest of the runtime (only the 32-bit conversion) */
#if UINTPTR_MAX == 0xFFFFFFFFu
const char *albw_exe_path(void) { return "/nonexistent/albw"; }
void ss_section(SsBuf *b, uint32_t tag, const void *p, size_t n) { (void)b; (void)tag; (void)p; (void)n; }
int albw_mem_ss_region(int i, uint8_t **base, uint32_t *committed) { (void)i; (void)base; (void)committed; return -1; }
uint32_t g_ss_fp_tail_frame;
char albw_ss_fp_tail[1];
char data_006F5988[16], data_006F599C[16], albw_ro[0x5CEC0 + 16];
#endif

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fprintf(stderr, "ss_convert_test:%d: %s\n", __LINE__, #c); fails++; } } while (0)
#define CHECK_EQ(a, b, what) do { checks++; unsigned long long a_ = (a), b_ = (b); \
    if (a_ != b_) { fprintf(stderr, "ss_convert_test:%d: %s: got %#llx, want %#llx\n", __LINE__, what, a_, b_); fails++; } } while (0)

enum { TEXT = 1, RODATA = 2, TEXT2 = 3 };   /* section indices (st_shndx) */
#define TEXT_AT   0x00100000u
#define TEXT2_AT  0x00101000u
#define RODATA_AT 0x00200000u

typedef struct { const char *name; uint32_t value, size; int type, bind, shndx; } Spec;

/* one build: padding = where the function after func_004A12E0 starts (0x128 or 0x12c) */
static int specs(Spec *s, uint32_t padding) {
    int n = 0;
    s[n++] = (Spec){"", 0, 0, STT_NOTYPE, STB_LOCAL, SHN_UNDEF};
    s[n++] = (Spec){"framework.cpp", 0, 0, STT_FILE, STB_LOCAL, SHN_ABS};
    /* the aliases first: a stable sort by address alone keeps them before the function */
    s[n++] = (Spec){"sead_Framework_Run", TEXT_AT, 0, STT_NOTYPE, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"sead_Framework_Run_alt", TEXT_AT, 0, STT_NOTYPE, STB_GLOBAL, TEXT};
    /* lld's --defsym alias of a function: STT_FUNC, st_size 0 (build/albw: sead_Framework_Run) */
    s[n++] = (Spec){"sead_Framework_Run_lld", TEXT_AT, 0, STT_FUNC, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"func_004A12E0", TEXT_AT, 0x124, STT_FUNC, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"func_004A1408", TEXT_AT + padding, 0x40, STT_FUNC, STB_GLOBAL, TEXT};
    /* a truly unsized label (asm): up to the next symbol */
    s[n++] = (Spec){"asm_label", TEXT_AT + 0x200, 0, STT_NOTYPE, STB_GLOBAL, TEXT};
    /* not symbols of the image: an undefined reference, an absolute value and a common block whose
     * values fall inside .text / .rodata (they would cut asm_label / str_label short) */
    s[n++] = (Spec){"undef_ref", TEXT_AT + 0x240, 0, STT_FUNC, STB_GLOBAL, SHN_UNDEF};
    s[n++] = (Spec){"abs_value", TEXT_AT + 0x240, 0, STT_NOTYPE, STB_GLOBAL, SHN_ABS};
    s[n++] = (Spec){"common_buf", RODATA_AT + 0x100, 0x10, STT_OBJECT, STB_GLOBAL, SHN_COMMON};
    s[n++] = (Spec){"after_label", TEXT_AT + 0x280, 0x10, STT_FUNC, STB_GLOBAL, TEXT};
    /* a sized STT_NOTYPE does not give its size to an unsized STT_FUNC */
    s[n++] = (Spec){"asm_func", TEXT_AT + 0x400, 0, STT_FUNC, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"sized_notype", TEXT_AT + 0x400, 0x8, STT_NOTYPE, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"after_asm_func", TEXT_AT + 0x480, 0x10, STT_FUNC, STB_GLOBAL, TEXT};
    /* the end label of .text (section TEXT) at the start of the next section: not an alias of
     * the sized function there (another section), the span to the next symbol */
    s[n++] = (Spec){"text_end", TEXT2_AT, 0, STT_NOTYPE, STB_GLOBAL, TEXT};
    s[n++] = (Spec){"text2_func", TEXT2_AT, 0x20, STT_FUNC, STB_GLOBAL, TEXT2};
    s[n++] = (Spec){"text2_next", TEXT2_AT + 0x100, 0x20, STT_FUNC, STB_GLOBAL, TEXT2};
    /* an object and its alias in .rodata */
    s[n++] = (Spec){"obj_alias", RODATA_AT, 0, STT_NOTYPE, STB_GLOBAL, RODATA};
    s[n++] = (Spec){"obj_table", RODATA_AT, 0x30, STT_OBJECT, STB_GLOBAL, RODATA};
    s[n++] = (Spec){"str_label", RODATA_AT + 0x40, 0, STT_NOTYPE, STB_GLOBAL, RODATA};
    return n;
}

static char g_strtab[1024];
static uint32_t g_strn;
static Elf32_Sym g_t32[32];   /* the last ELF32 table build_image made (the SYMS trailer test) */
static int g_nt32 __attribute__((unused));

static uint32_t add_str(const char *s) {
    if (!g_strn) g_strn = 1;   /* index 0: the empty name */
    if (!*s) return 0;
    uint32_t o = g_strn;
    size_t l = strlen(s) + 1;
    memcpy(g_strtab + o, s, l);
    g_strn += (uint32_t)l;
    return o;
}

static void sections(Image *im, uint32_t text_at, uint32_t text2_at) {
    im->nsec = 3;
    im->sec[0] = (Sec){text_at, 0x1000, SHF_ALLOC | SHF_EXECINSTR, ".text"};
    im->sec[1] = (Sec){RODATA_AT, 0x1000, SHF_ALLOC, ".rodata"};
    im->sec[2] = (Sec){text2_at, 0x1000, SHF_ALLOC | SHF_EXECINSTR, ".text.other"};
}

/* an image of one build: ELF32 or ELF64 symbol table; text_at relocates .text (with every
 * symbol in it) - the end-to-end test puts the current build's .text in real memory */
static int build_image(Image *im, int elf64, uint32_t padding, uint32_t text_at) {
    Spec s[32];
    int n = specs(s, padding);
    memset(im, 0, sizeof *im);
    g_strn = 0;
    sections(im, text_at, text_at + (TEXT2_AT - TEXT_AT));
    Elf32_Sym *t32 = g_t32;
    static Elf64_Sym t64[32];
    for (int i = 0; i < n; i++) {
        uint32_t v = s[i].value;
        if (v >= TEXT_AT && v < RODATA_AT) v = v - TEXT_AT + text_at;
        uint32_t nm = add_str(s[i].name);
        unsigned char info = (unsigned char)((s[i].bind << 4) | s[i].type);
        if (elf64) t64[i] = (Elf64_Sym){nm, info, 0, (uint16_t)s[i].shndx, v, s[i].size};
        else t32[i] = (Elf32_Sym){nm, v, s[i].size, info, 0, (uint16_t)s[i].shndx};
    }
    if (!elf64) g_nt32 = n;
    char *str = malloc(g_strn);   /* the image's names point into it: kept for the test's life */
    if (!str) return -1;
    memcpy(str, g_strtab, g_strn);
    if (elf64) {
#ifdef SS_CONVERT_HAVE_SYMS64
        return image_syms64(im, t64, (uint32_t)n, str, g_strn);
#else
        fprintf(stderr, "ss_convert_test: no ELF64 symbol tables in this ss_convert.c\n");
        return -1;
#endif
    }
    return image_syms(im, t32, (uint32_t)n, str, g_strn);
}

static const Sym *by_name(const Image *im, const char *name) {
    for (int i = 0; i < im->nsym; i++)
        if (!strcmp(im->sym[i].name, name)) return &im->sym[i];
    return NULL;
}

static uint32_t size_of(const Image *im, const char *name) {
    const Sym *s = by_name(im, name);
    return s ? s->size : 0xDEADu;
}

/* what the CODE writer and the stack conversion see at address a: the first executable symbol
 * that holds a (self_func_of / map_word walk sym_at's aliases in order) */
static const Sym *func_at(const Image *im, uint32_t a) {
    int f, k = sym_at(im, a, &f);
    for (int i = 0; i < k; i++) {
        const Sym *s = &im->sym[f + i];
        if (s->exec && a - s->addr < s->size) return s;
    }
    return NULL;
}

static void free_image(Image *im) {
    free(im->sym);
    free(im->hash);
    im->sym = NULL;
    im->hash = NULL;
}

static void test_tables(int elf64) {
    const char *cls = elf64 ? "ELF64" : "ELF32";
    Image a, b;
    if (build_image(&a, elf64, 0x128, TEXT_AT) || build_image(&b, elf64, 0x12c, TEXT_AT)) {
        fprintf(stderr, "ss_convert_test: %s: image_syms failed\n", cls);
        fails++;
        return;
    }
    /* the aliases have the function's own size in both builds, not 0x128 / 0x12c */
    CHECK_EQ(size_of(&a, "func_004A12E0"), 0x124, "func_004A12E0 size (padding 0x128)");
    CHECK_EQ(size_of(&a, "sead_Framework_Run"), 0x124, "sead_Framework_Run size (padding 0x128)");
    CHECK_EQ(size_of(&b, "sead_Framework_Run"), 0x124, "sead_Framework_Run size (padding 0x12c)");
    CHECK_EQ(size_of(&a, "sead_Framework_Run_alt"), 0x124, "second alias size (padding 0x128)");
    CHECK_EQ(size_of(&b, "sead_Framework_Run_alt"), 0x124, "second alias size (padding 0x12c)");
    CHECK_EQ(size_of(&a, "sead_Framework_Run_lld"), 0x124, "STT_FUNC st_size 0 alias (padding 0x128)");
    CHECK_EQ(size_of(&b, "sead_Framework_Run_lld"), 0x124, "STT_FUNC st_size 0 alias (padding 0x12c)");
    CHECK_EQ(size_of(&a, "sead_Framework_Run"), size_of(&b, "sead_Framework_Run"), "alias size across builds");
    /* the function's symbol comes first at its address, whatever the symbol-table order */
    const Sym *fa = func_at(&a, TEXT_AT + 0x11), *fb = func_at(&b, TEXT_AT + 0x11);
    CHECK(fa && fb);
    if (fa && fb) {
        CHECK(!strcmp(fa->name, "func_004A12E0"));
        CHECK_EQ(fa->size, 0x124, "function at a return address (padding 0x128)");
        CHECK_EQ(fb->size, 0x124, "function at a return address (padding 0x12c)");
    }
    /* the padding after the function belongs to no function */
    CHECK(func_at(&a, TEXT_AT + 0x125) == NULL);
    CHECK(func_at(&b, TEXT_AT + 0x128) == NULL);
    /* the symbols at one address: the sized one, then the aliases in symbol-table order */
    int f, k = sym_at(&a, TEXT_AT + 4, &f);
    CHECK_EQ(k, 4, "symbols at func_004A12E0");
    if (k == 4) {
        CHECK(!strcmp(a.sym[f].name, "func_004A12E0"));
        CHECK(!strcmp(a.sym[f + 1].name, "sead_Framework_Run"));
        CHECK(!strcmp(a.sym[f + 2].name, "sead_Framework_Run_alt"));
        CHECK(!strcmp(a.sym[f + 3].name, "sead_Framework_Run_lld"));
    }
    /* truly unsized: the span to the next symbol */
    CHECK_EQ(size_of(&a, "asm_label"), 0x80, "unsized label (no sized symbol at its address)");
    /* only STT_FUNC / STT_OBJECT sizes are inherited */
    CHECK_EQ(size_of(&a, "sized_notype"), 0x8, "sized STT_NOTYPE keeps its size");
    CHECK_EQ(size_of(&a, "asm_func"), 0x80, "unsized STT_FUNC beside a sized STT_NOTYPE");
    /* another section: no inheritance */
    CHECK_EQ(size_of(&a, "text2_func"), 0x20, "text2_func size");
    CHECK_EQ(size_of(&a, "text_end"), 0x100, "label of another section at text2_func's address");
    /* an object alias */
    CHECK_EQ(size_of(&a, "obj_alias"), 0x30, "object alias size");
    const Sym *oa = by_name(&a, "obj_alias");
    CHECK(oa && oa->sized);
    CHECK_EQ(size_of(&a, "str_label"), 0x1000 - 0x40, "unsized label up to the section end");
    /* SHN_UNDEF / SHN_ABS / SHN_COMMON: not in the image */
    CHECK(by_name(&a, "undef_ref") == NULL);
    CHECK(by_name(&a, "abs_value") == NULL);
    CHECK(by_name(&a, "common_buf") == NULL);
    /* aliases are still found by name (the conversion maps by name + file) */
    Sym key = {0};
    key.name = "sead_Framework_Run";
    const Sym *ka = find_key(&a, &key), *kb = find_key(&b, &key);
    CHECK(ka && kb && ka->size == kb->size);
    free_image(&a);
    free_image(&b);
}

#if UINTPTR_MAX == 0xFFFFFFFFu
/* the function's bytes: push ebp; mov ebp, esp; sub $0x10, esp; ...; call rel32 at +0x0c
 * (return address +0x11); nops up to 0x124, int3 padding after */
static void fill_code(uint8_t *p, uint32_t len) {
    static const uint8_t pro[] = {0x55, 0x89, 0xE5, 0x83, 0xEC, 0x10};
    memset(p, 0xCC, len);
    memset(p, 0x90, 0x124);
    memcpy(p, pro, sizeof pro);
    p[0x0C] = 0xE8;
    uint32_t rel = 0x7000;   /* a callee no symbol covers: callsite_map has nothing to go by */
    memcpy(p + 0x0D, &rel, 4);
    p[0x123] = 0xC3;
}

/* the CODE writer: the function's size, not the alias span */
static void test_code_writer(void) {
    Image a;
    if (build_image(&a, 0, 0x128, TEXT_AT)) { fails++; return; }
    g_self = a;
    g_self_ok = 1;
    uint32_t st = 0, sz = self_func_of(TEXT_AT + 0x11, &st);
    CHECK_EQ(st, TEXT_AT, "self_func_of start");
    CHECK_EQ(sz, 0x124, "self_func_of size (the CODE section's bytes)");
    free_image(&g_self);
    g_self_ok = -1;
}

/* a return address into func_004A12E0 on a saved stack, old build padding 0x128, current build
 * padding 0x12c (in real memory: same_code reads the current code); recorded: the CODE size the
 * old build's writer used (0x128 = an unfixed build's alias span, 0x124 = the function) */
static void test_return_address(uint32_t recorded) {
    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    uint32_t cur_text = (uint32_t)(uintptr_t)cur_mem;
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x12c, cur_text)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    fill_code(cur_mem, 0x200);
    uint8_t rec[8 + 0x128];
    memcpy(rec, &(uint32_t){TEXT_AT}, 4);
    memcpy(rec + 4, &recorded, 4);
    fill_code(rec + 8, 0x128);
    c.old.code = rec;
    c.old.code_n = 8 + recorded;
    uint8_t slot[4];
    uint32_t v = TEXT_AT + 0x11, w = map_word(&c, slot, v, P_STACK);
    char what[96];
    snprintf(what, sizeof what, "return address mapped (CODE recorded %#x bytes)", recorded);
    CHECK_EQ(w, cur_text + 0x11, what);
    CHECK_EQ(c.err, 0, "no refusal");
    if (c.err) fprintf(stderr, "  refused: %s\n", c.why);
    free_image(&c.old);
    free_image(&cur);
}

/* a state whose CODE record of func_004A12E0 is 0x1124 bytes, the next symbol at +0x128: not an
 * unfixed build's alias span (0x128), so not trimmed to the function: a live return address into
 * it is refused */
static void test_bad_record(void) {
    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    static uint8_t rec[8 + 0x1124];
    uint32_t cur_text = (uint32_t)(uintptr_t)cur_mem, recorded = 0x1124;
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x12c, cur_text)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    fill_code(cur_mem, 0x200);
    memset(rec, 0xCC, sizeof rec);
    memcpy(rec, &(uint32_t){TEXT_AT}, 4);
    memcpy(rec + 4, &recorded, 4);
    fill_code(rec + 8, 0x128);
    c.old.code = rec;
    c.old.code_n = sizeof rec;
    uint8_t slot[4];
    uint32_t v = TEXT_AT + 0x11, w = map_word(&c, slot, v, P_STACK);
    CHECK_EQ(w, v, "return address left unmapped (CODE record 0x1124, next symbol at +0x128)");
    CHECK_EQ(c.err, 1, "refused");
    CHECK(strstr(c.why, "code record") != NULL);
    free_image(&c.old);
    free_image(&cur);
}

/* the PIC `call <next instruction>` (E8 00 00 00 00) of an oversized CODE record: a stale word,
 * passed through untouched before the record's size is judged */
static void test_pic_in_bad_record(void) {
    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    static uint8_t rec[8 + 0x1124];
    uint32_t cur_text = (uint32_t)(uintptr_t)cur_mem, recorded = 0x1124;
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x12c, cur_text)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    fill_code(cur_mem, 0x200);
    memset(rec, 0xCC, sizeof rec);
    memcpy(rec, &(uint32_t){TEXT_AT}, 4);
    memcpy(rec + 4, &recorded, 4);
    fill_code(rec + 8, 0x128);
    rec[8 + 0x20] = 0xE8;   /* call +0 at +0x20: returns to +0x25 */
    memset(rec + 8 + 0x21, 0, 4);
    c.old.code = rec;
    c.old.code_n = sizeof rec;
    uint8_t slot[4];
    uint32_t v = TEXT_AT + 0x25, w = map_word(&c, slot, v, P_STACK);
    CHECK_EQ(w, v, "PIC return word in an oversized CODE record kept");
    CHECK_EQ(c.err, 0, "no refusal for the PIC word");
    free_image(&c.old);
    free_image(&cur);
}

/* an indirect call (ff /2) ending at +0x20 lies past a 0x10-byte CODE record: after_call does not
 * read it, so the word is not a return address of the recorded code */
static void test_short_record(void) {
    uint8_t code[0x40];
    memset(code, 0x90, sizeof code);
    code[0x1E] = 0xFF;   /* call *(%eax) */
    code[0x1F] = 0x10;
    CHECK_EQ(after_call(code, 0x1000, 0x40, 0x1020), 1, "indirect call inside the record");
    CHECK_EQ(after_call(code, 0x1000, 0x10, 0x1020), 0, "indirect call past a short record");
    CHECK_EQ(after_call(code, 0x1000, 0x10, 0x1011), 0, "one byte past a short record");

    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    uint32_t cur_text = (uint32_t)(uintptr_t)cur_mem, recorded = 0x10;
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x12c, cur_text)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    fill_code(cur_mem, 0x200);
    uint8_t rec[8 + 0x40];
    memcpy(rec, &(uint32_t){TEXT_AT}, 4);
    memcpy(rec + 4, &recorded, 4);
    memcpy(rec + 8, code, sizeof code);   /* bytes after the record: what an over-read would see */
    c.old.code = rec;
    c.old.code_n = 8 + recorded;
    uint8_t slot[4];
    uint32_t v = TEXT_AT + 0x20, w = map_word(&c, slot, v, P_STACK);
    CHECK_EQ(w, v, "word past a short CODE record kept");
    CHECK_EQ(c.err, 0, "no refusal for a word past a short CODE record");
    free_image(&c.old);
    free_image(&cur);
}

/* the state's SYMS trailer at an odd address (it follows other trailer sections byte for byte) */
static void test_unaligned_syms(void) {
    Image tmp;
    if (build_image(&tmp, 0, 0x128, TEXT_AT)) { fails++; return; }
    static uint8_t buf[1 + 4 + 3 * sizeof(Sec) + 4 + sizeof g_t32 + 4 + sizeof g_strtab];
    uint8_t *p = buf + 1, *q = p;
    uint32_t nsec = (uint32_t)tmp.nsec, nsym = (uint32_t)g_nt32, strn = g_strn;
    memcpy(q, &nsec, 4); q += 4;
    memcpy(q, tmp.sec, nsec * sizeof(Sec)); q += nsec * sizeof(Sec);
    memcpy(q, &nsym, 4); q += 4;
    memcpy(q, g_t32, nsym * sizeof(Elf32_Sym)); q += nsym * sizeof(Elf32_Sym);
    memcpy(q, &strn, 4); q += 4;
    memcpy(q, g_strtab, strn); q += strn;
    static Parse ps;
    memset(&ps, 0, sizeof ps);
    ps.syms = p;
    ps.syms_n = (size_t)(q - p);
    Conv c;
    memset(&c, 0, sizeof c);
    CHECK_EQ(old_image(&c, &ps), 0, "old_image of an unaligned SYMS trailer");
    CHECK_EQ(c.old.nsym, tmp.nsym, "symbols read from the unaligned trailer");
    CHECK_EQ(size_of(&c.old, "sead_Framework_Run"), 0x124, "alias size from the unaligned trailer");
    CHECK_EQ(size_of(&c.old, "asm_label"), 0x80, "label span from the unaligned trailer");
    free_image(&c.old);
    free_image(&tmp);
}
#endif

#if UINTPTR_MAX == 0xFFFFFFFFu
/* code of the same size whose stack frame differs: never "the same but for addresses" */
static void test_frame_operands(void) {
    static const uint8_t sub_esp[] = {0x55, 0x53, 0x81, 0xEC, 0x2C, 0x08, 0, 0, 0xE8, 1, 2, 3, 0, 0x90, 0x90, 0x90};
    static const uint8_t disp[] = {0x55, 0x90, 0x89, 0x84, 0x24, 0x28, 0x08, 0, 0, 0xE8, 1, 2, 3, 0, 0x90, 0x90};
    uint8_t n[16];
    memcpy(n, sub_esp, 16); n[4] = 0x3C;
    CHECK_EQ(same_code(NULL, sub_esp, n, 16), 0, "sub $0x82c -> $0x83c, %esp");
    memcpy(n, sub_esp, 16); n[5] = 0x09;
    CHECK_EQ(same_code(NULL, sub_esp, n, 16), 0, "sub $0x82c -> $0x92c, %esp");
    memcpy(n, disp, 16); n[5] = 0x38;
    CHECK_EQ(same_code(NULL, disp, n, 16), 0, "0x828(%esp) -> 0x838(%esp)");
    memcpy(n, disp, 16); n[10] = 0x55;
    CHECK_EQ(same_code(NULL, disp, n, 16), 1, "a call target moved");
    memcpy(n, sub_esp, 16); n[9] = 0x55;
    CHECK_EQ(same_code(NULL, sub_esp, n, 16), 1, "a call target moved");
}

/* which sections of a state are searched for addresses of the old program. The renderer's op pool must not be: its
 * records are packed without alignment, so a word there is a piece of two fields; v0.8.0's states had 300 to 400
 * such words changed by a build whose data had moved, one of them a record's length ("damaged state (renderer)") */
static void test_sections(void) {
    static uint8_t b[256];
    static Parse ps;
    static const struct { char tag[5]; int pol; } S[] = {
        {"MEM0", P_HEAP}, {"VRAM", P_SKIP}, {"ARNA", P_HEAP}, {"POOL", P_SKIP}, {"LSID", P_HEAP}, {"OSK1", P_STACK}};
    const Lay L = {1, 8, 0, 4, 8, 0, 4, 4};              /* a main thread's record: its stack's length and address */
    const uint32_t head[] = {TAG('M', 'A', 'I', 'N'), 4, 0x5000, 0x11111111}, words[] = {8, 0x09000100, 0x09001000};
    size_t n = sizeof head;
    char why[160] = "";
    memcpy(b, head, sizeof head);
    for (unsigned i = 0; i < sizeof S / sizeof *S; i++) {
        uint32_t tag = TAG(S[i].tag[0], S[i].tag[1], S[i].tag[2], S[i].tag[3]);
        memcpy(b + n, &tag, 4); memcpy(b + n + 4, words, sizeof words); n += 4 + sizeof words;
    }
    CHECK_EQ(parse_body(b, n, &L, &ps, why, sizeof why), 0, why);
    CHECK_EQ(ps.n, 2 + sizeof S / sizeof *S, "parts of the state");
    for (unsigned i = 0; i < sizeof S / sizeof *S && (int)i + 2 < ps.n; i++) CHECK_EQ(ps.b[i + 2].pol, S[i].pol, S[i].tag);
}

/* a texture's address / 8 in a drawing command equals the start of a function by chance: it is no pointer and stays. Any other
 * word of the game's memory with that value is one */
static void test_texture_addresses(void) {
    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    uint32_t f = TEXT_AT + 0x128, g = (uint32_t)(uintptr_t)cur_mem + 0x128;  /* func_004A1408 in the old and in this program */
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x128, g - 0x128)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    const uint32_t was[] = {f, 0x000F0085, f, 0x000F0095, f, 0x000F009D,     /* the first, second and third texture's address */
                            f, 0x000F0082, f, 0x000F008E, f, 0, f, f, 0x000F0084, f};
    const uint32_t want[] = {f, 0x000F0085, f, 0x000F0095, f, 0x000F009D,
                             g, 0x000F0082, g, 0x000F008E, g, 0, g, g, 0x000F0084, g};
    for (int pol = P_HEAP; pol <= P_RANGE; pol += P_RANGE - P_HEAP) {
        uint32_t w[sizeof was / sizeof *was];
        memcpy(w, was, sizeof w);
        reloc(&c, (uint8_t *)w, sizeof w, 0, pol);
        for (unsigned i = 0; i < sizeof w / sizeof *w; i++) {
            char what[64];
            snprintf(what, sizeof what, "%s, word %u", pol == P_HEAP ? "the game's memory" : "a variable", i);
            CHECK_EQ(w[i], want[i], what);
        }
    }
    free_image(&c.old);
    free_image(&cur);
}

/* the flag of a layout's animation, one byte at +0x14, over the rest of an old pointer: the word is no pointer, whatever it is the
 * address of. Moved, an animation that was switched off ran. A callback in front of its argument looks the same and is one */
static void test_animation_flag(void) {
    static uint8_t cur_mem[0x3000] __attribute__((aligned(16)));
    uint32_t f = TEXT_AT, g = (uint32_t)(uintptr_t)cur_mem, vt = (uint32_t)(uintptr_t)albw_ro + 0x5CEC0;      /* func_004A12E0 */
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur;
    if (build_image(&c.old, 0, 0x128, TEXT_AT) || build_image(&cur, 0, 0x128, g)) { fails++; return; }
    c.cur = &cur;
    c.old_lo = TEXT_AT;
    c.old_hi = TEXT2_AT + 0x1000;
    enum { OBJ = 0x46E062F0 };
    const uint32_t was[] = {f, 0, vt, OBJ, OBJ, OBJ, 0, f, f, OBJ, 0, 0, 1, f, OBJ, 0, f, 0, f};
    const uint32_t want[] = {g, 0, vt, OBJ, OBJ, OBJ, 0, f, g, OBJ, 0, 0, 1, g, OBJ, 0, g, 0, g};
    uint32_t w[sizeof was / sizeof *was];
    memcpy(w, was, sizeof w);
    reloc(&c, (uint8_t *)w, sizeof w, 0, P_HEAP);
    for (unsigned i = 0; i < sizeof w / sizeof *w; i++) {
        char what[64];
        snprintf(what, sizeof what, "the flag of an animation, word %u", i);
        CHECK_EQ(w[i], want[i], what);
    }
    free_image(&c.old);
    free_image(&cur);
}

/* which labels are constants of the converted texts */
static void test_pool_labels(void) {
    static const struct { const char *n; int pool; } T[] = {
        {"DAT_0025d50c", 1}, {"_DAT_00217c28", 1}, {"PTR_001df3f4", 1}, {"iRam0022edc4", 1}, {"pfRam0016d9b0", 1}, {"uRam00153818", 1},
        {"s_Actor_002e3440", 0}, {"g_table", 0}, {"Ram0022edc4", 0}, {"pppRam0022edc4", 0}, {"iRam0022edc", 0}, {"iRam0022edc4a", 0},
        {"iRam0022edc4_x", 1}, {"iRam0022eZc4", 0}, {"iRam", 0}, {"DAT", 0}, {"_", 0}, {"", 0}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) CHECK_EQ(pool_label(T[i].n), T[i].pool, *T[i].n ? T[i].n : "an empty name");
}

/* does it read like text: two bytes of it, a character cut off by the eighth byte, no half-width kana, no numbers */
static void test_text(void) {
    static const struct { const char *b; uint32_t n; int text; } T[] = {
        {"Save\0\0\0\0", 8, 1}, {"ab\0", 3, 1}, {":\0\0\0", 4, 0}, {"\0\0\0\0", 4, 0}, {"\x83\x67\0", 3, 1}, {"\x83\x67\x83\x8B\x83\x6C\x81\x5B", 8, 1},
        {"NPC\x8B\xE1\x97V\x8E", 8, 1}, {"NPC\x8B\0", 5, 0}, {"\xB1\xB2\0", 3, 0}, {"\xCD\xCC\x4C\x3E", 4, 0}, {"\0\0\x80\x3F", 4, 0},
        {"U\0S\0", 4, 1}, {"U\0\0\0", 4, 0}, {"U\0S", 3, 0}, {"ab", 2, 1}, {"a", 1, 0}, {"\x83", 1, 0}, {"", 0, 0}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint8_t *q = malloc(T[i].n ? T[i].n : 1);                                                       /* (no byte more than n) */
        char what[32];
        if (!q) { fails++; return; }
        memcpy(q, T[i].b, T[i].n);
        snprintf(what, sizeof what, "text_at, case %u", i);
        CHECK_EQ(text_at(q, T[i].n), T[i].text, what);
        free(q);
    }
}

/* which words of the game's memory are pointers into the program's data. Its constants (the labels DAT_X) lie close together, so that
 * many a number is the address of one; only a short string is pointed to (`name = &DAT_0025d50c`, "Save"). The rest: what has a name,
 * a string, an unnamed table at a multiple of 4, a variable at a multiple of 4 */
enum { DATA = 4 };
#define DATA_AT 0x00300000u
static void test_data_words(void) {
    static uint8_t ro[2][0x1000] __attribute__((aligned(16)));               /* .rodata of the old program and of this one, 0x400 further on */
    static const struct { const char *name; uint32_t at, size, shndx; } S[] = {
        {"DAT_00217c28", 0x100, 0, RODATA}, {"DAT_0025d50c", 0x108, 0, RODATA}, {"DAT_005fd9f0", 0x110, 0, RODATA},
        {"iRam0022edc4", 0x118, 0, RODATA}, {"DAT_001dc28c", 0x120, 0, RODATA}, {"s_Actor_002e3440", 0x128, 0, RODATA},
        {"g_table", 0x140, 0x10, RODATA}, {"s_Map_004abd94", 0x300, 0, RODATA}, {"g_count", 0x20, 0x40, DATA}, {"g_flag", 0x61, 1, DATA}};
    for (uint32_t i = 0; i < 0x100; i++) memcpy(ro[0] + 4 * i, &(float){(float)(i + 1) * 0.37f}, 4);      /* no two places alike */
    memcpy(ro[0] + 0x100, "\0\0\0\0\x88\x59\x6F\0Save\0\0\0\0\x83\x67\x83\x8B\x83\x6C\x81\x5B\0\0\x80\x3F\0\0\x80\x3F:\0\0\0\x88\x59\x6F\0Actor\0\0", 0x2F);
    memcpy(ro[0] + 0x1FC, "\0\0\0\0EnemyIronBall\0", 18);
    memcpy(ro[0] + 0x220, "\0EnemyHinox\0", 12);
    memcpy(ro[1] + 0x400, ro[0], 0x400);
    memcpy(ro[0] + 0x300, "Map\0\0\0\0\0Octorok\0", 16);               /* the second one without a name: behind s_Map it is another one now */
    memcpy(ro[1] + 0x700, "Map\0\0\0\0\0Armos is here\0", 22);
    Conv c;
    memset(&c, 0, sizeof c);
    Image cur, *im[2] = {&c.old, &cur};
    memset(&cur, 0, sizeof cur);
    for (int k = 0; k < 2; k++) {
        static Elf32_Sym t[16];
        static char str[256];
        uint32_t sn = 1, n = 1;
        for (unsigned i = 0; i < sizeof S / sizeof *S; i++) {
            t[n++] = (Elf32_Sym){sn, S[i].shndx == DATA ? DATA_AT + 0x100u * k + S[i].at : RODATA_AT + 0x400u * k + S[i].at, S[i].size,
                                 ELF32_ST_INFO(STB_GLOBAL, S[i].size ? STT_OBJECT : STT_NOTYPE), 0, (uint16_t)S[i].shndx};
            sn += (uint32_t)snprintf(str + sn, sizeof str - sn, "%s", S[i].name) + 1;
        }
        im[k]->nsec = 2;
        im[k]->sec[0] = (Sec){RODATA_AT, 0x1000, SHF_ALLOC, ".rodata"};
        im[k]->sec[1] = (Sec){DATA_AT, 0x1000, SHF_ALLOC | SHF_WRITE, ".data"};
        im[k]->ro = ro[k]; im[k]->ro_addr = RODATA_AT; im[k]->ro_size = 0x1000;
        if (image_syms(im[k], t, n, str, sn)) { fails++; return; }
    }
    uint8_t rnga[32] = {0};
    memcpy(rnga, (const uint32_t[]){DATA_AT, 0x1000}, 8);
    c.cur = &cur; c.old_lo = RODATA_AT; c.old_hi = DATA_AT + 0x1000; c.rnga = rnga; c.nrng = 1;
    static const struct { const char *what; uint32_t at; uint32_t by; } W[] = {
        {"the constant 0", RODATA_AT + 0x100, 0}, {"\"Save\"", RODATA_AT + 0x108, 0x400}, {"a name in Shift-JIS", RODATA_AT + 0x110, 0x400},
        {"the constant 1.0", RODATA_AT + 0x118, 0}, {"the constant 58", RODATA_AT + 0x120, 0}, {"a string with a name", RODATA_AT + 0x128, 0x400},
        {"a table with a name", RODATA_AT + 0x140, 0x400}, {"the inside of that table", RODATA_AT + 0x144, 0},
        {"a table without a name", RODATA_AT + 0x180, 0x400}, {"a byte of that table", RODATA_AT + 0x183, 0},
        {"a string without a name", RODATA_AT + 0x200, 0x400}, {"the inside of that string", RODATA_AT + 0x204, 0},
        {"one at an odd address", RODATA_AT + 0x221, 0x400},
        {"a variable", DATA_AT + 0x20, 0x100}, {"an element of it", DATA_AT + 0x24, 0x100}, {"a byte of it", DATA_AT + 0x25, 0},
        {"a variable at an odd address", DATA_AT + 0x61, 0x100}};
    for (unsigned i = 0; i < sizeof W / sizeof *W; i++) {
        uint32_t w[2] = {W[i].at, 0};
        reloc(&c, (uint8_t *)w, sizeof w, 0, P_HEAP);
        CHECK_EQ(w[0], W[i].at + W[i].by, W[i].what);
    }
    /* an empty string, the constant 0 or the end of another string, is the text of a string object, {vtable, text} */
    uint32_t w = RODATA_AT + 0x100, vt = (uint32_t)(uintptr_t)data_006F5988, string[] = {vt, w, w, vt, RODATA_AT + 0x20D, RODATA_AT + 0x20D};
    reloc(&c, (uint8_t *)string, sizeof string, 0, P_HEAP);
    CHECK_EQ(string[1], RODATA_AT + 0x500, "the empty text of a string object");
    CHECK_EQ(string[2], RODATA_AT + 0x100, "the word after that text");
    CHECK_EQ(string[4], RODATA_AT + 0x60D, "an empty text without a name");
    CHECK_EQ(string[5], RODATA_AT + 0x20D, "the word after that text");
    uint32_t wide[] = {(uint32_t)(uintptr_t)data_006F599C, w, w};                                      /* and one of 16-bit characters */
    reloc(&c, (uint8_t *)wide, sizeof wide, 0, P_HEAP);
    CHECK_EQ(wide[1], RODATA_AT + 0x500, "the empty text of a string object with 16-bit characters");
    CHECK_EQ(wide[2], RODATA_AT + 0x100, "the word after that text");
    /* the end of a string that has no name but lies behind a label: where the label went there is another string now */
    uint32_t behind[] = {vt, RODATA_AT + 0x30F};
    reloc(&c, (uint8_t *)behind, sizeof behind, 0, P_HEAP);
    CHECK_EQ(behind[1], RODATA_AT + 0x30F, "an empty text behind a label");
    /* the program's own variables do point to constants */
    reloc(&c, (uint8_t *)&w, sizeof w, 0, P_RANGE);
    CHECK_EQ(w, RODATA_AT + 0x500, "a pointer to a constant in a variable");
    free_image(&c.old);
    free_image(&cur);
}
#endif

int main(void) {
#if UINTPTR_MAX == 0xFFFFFFFFu
    test_frame_operands();
    test_sections();
#endif
    test_tables(0);
    test_tables(1);
#if UINTPTR_MAX == 0xFFFFFFFFu
    test_code_writer();
    test_return_address(0x128);
    test_return_address(0x124);
    test_bad_record();
    test_pic_in_bad_record();
    test_short_record();
    test_unaligned_syms();
    test_texture_addresses();
    test_animation_flag();
    test_pool_labels();
    test_text();
    test_data_words();
#endif
    if (fails) {
        fprintf(stderr, "ss_convert_test (%d-bit): %d of %d checks FAILED\n", (int)(sizeof(void *) * 8), fails, checks);
        return 1;
    }
    printf("ss_convert_test (%d-bit): %d checks ok\n", (int)(sizeof(void *) * 8), checks);
    return 0;
}
