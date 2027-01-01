/* compilefix: "is the button of item K up again", asked every frame by the state of an item that Link holds up while its button
 * is down, and that strikes, shoots or fires when it is let go:
 *   0054CA3C (EU 0054CA14) 4, the bow (state 0x35 of 0028E210)      0054CC2C (EU 0054CC04) 7, the sand rod (003662C8)
 *   0054CF24 (EU 0054CEFC) 5, the Bow of Light (0xAB of 0038C3F8)   0054CAB4 (EU 0054CA8C) 8, the fire rod (0x33 of 00365EE0)
 *   0054CD88 (EU 0054CD60) 6, the hammer (0x37 of 00346E10)         0054CBB4 (EU 0054CB8C) 9, the ice rod (0x56 of 00347D08)
 * 0054CE64 (EU 0054CE3C) gives the item's button (0x10 for Y, 8 for X, 0 when it is on neither); the answer is yes when it has
 * one, the button is not among those held (+0x14 -> +0x10C) and the byte +0x23 of the object at 00712468 is 0.
 * The matched sources of these six bring a made-up body of 0054CE64 along, a placeholder that only had to keep the game's
 * compiler from looking inside: ((k + 1) * 3 ^ k) + (k + 1) * 4. It gives 0x1F, 0x2F, 0x2F, 0x3F, 0x37 and 0x3F for items 4..9:
 *   - the hammer and the Bow of Light on Y, and the fire rod on X: their button is not in that number, so it counted as let go
 *     at once. Seen in the game: held for two seconds, the hammer stayed up on X and struck twice by itself on Y;
 *   - another button in it (A, B, the other item's) held at the same time kept the item up after its own was let go.
 * The seventh of the kind, 0054CEC0 (10, the tornado rod), and those that ask "is it pressed" have the right body
 * (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int func_0054CE64(int param_1,int param_2);
extern int data_00712468;

static undefined4 released(int param_1,int item)

{
  uint button;

  button = func_0054CE64(param_1,item);
  if (button == 0 || (button & *(uint *)(*(int *)(param_1 + 0x14) + 0x10c)) != 0) {
    return 0;
  }
  return *(char *)(data_00712468 + 0x23) == '\0';
}

undefined4 func_0054CA3C(int param_1) { return released(param_1,4); }
undefined4 func_0054CF24(int param_1) { return released(param_1,5); }
undefined4 func_0054CD88(int param_1) { return released(param_1,6); }
undefined4 func_0054CC2C(int param_1) { return released(param_1,7); }
undefined4 func_0054CAB4(int param_1) { return released(param_1,8); }
undefined4 func_0054CBB4(int param_1) { return released(param_1,9); }
