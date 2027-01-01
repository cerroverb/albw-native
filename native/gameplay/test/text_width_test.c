/* 00583678, the width of a text in a font (BOOT_LOG 250): every character goes to the font as the 16-bit number it is (EU 00583718,
 * 0058373C ldrh). The converted text made it a signed one, so a font found none from 0x8000 on and gave its substitute's width.
 * Expected values from the EU code 00583650..0058375C. */
#include <stdint.h>
#include <stdio.h>
#include "lowmem.h"

float func_00583678(uint32_t text, uint32_t font, uint32_t unused, float scale);
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
static uint32_t mem(void) { return w(lowalloc(0x1000)); }
uint32_t DAT_00583760 = 0xBF800000, DAT_00583764, DAT_00583768 = 0;
static uint32_t font, ordinary; static int other;
/* the font has 'A' (7 wide), U+4E00 (12), U+8A9E (13) and U+AC00 (14); anything else gets the substitute (5) */
static int width(uint32_t f, uint32_t c) {
    CHECK(f == font || f == ordinary); if (f == ordinary) other++;
    return c == 'A' ? 7 : c == 0x4E00 ? 12 : c == 0x8A9E ? 13 : c == 0xAC00 ? 14 : 5;
}
static float measure(const uint16_t *s, int n, int limit, uint32_t f) {
    uint32_t o = mem(), p = mem();
    for (int i = 0; i < n; i++) H(p, 2 * (uint32_t)i) = s[i];
    U(o, 0) = p; U(o, 8) = (uint32_t)limit;
    return func_00583678(o, f, 0, 2);
}
#define MEASURE(limit, f, ...) measure((const uint16_t[]){__VA_ARGS__, 0}, (int)(sizeof((uint16_t[]){__VA_ARGS__}) / 2) + 1, limit, f)

int main(void) {
    uint32_t table = mem(), game = mem();
    font = mem(); ordinary = mem(); U(font, 0) = U(ordinary, 0) = table; U(table, 0x3C) = w(width);
    DAT_00583764 = mem(); U(DAT_00583764, 0) = game; U(game, 0x10) = ordinary;
    CHECK(MEASURE(100, font, 'A', 'A', 0x4E00) == 13);
    CHECK(MEASURE(100, font, 0x8A9E) == 6.5f);
    CHECK(MEASURE(100, font, 0xAC00, 'A', 0x8A9E) == 17);
    CHECK(MEASURE(100, font, 0x4E00, 10, 0xAC00, 0xAC00) == 16.5f);            /* the wider of two lines; the line feed counts to the second */
    CHECK(MEASURE(4, font, 0xAC00, 0xAC00, 0xAC00) == 14);                     /* only so many bytes */
    CHECK(MEASURE(100, font, 0xE, 0, 0, 4, 1, 2, 0xAC00) == 7);                /* a tag with 4 bytes of its own is no text */
    CHECK(other == 0); CHECK(MEASURE(100, 0, 0x8A9E, 0xAC00) == 13.5f && other == 2);     /* no font given: the game's own */
    uint32_t none = mem(); CHECK(func_00583678(none, font, 0, 2) == -1);
    if (fails) printf("text_width_test: %d checks failed\n", fails); else printf("text_width_test: ok\n");
    return fails != 0;
}
