# SPEC: Side-by-side check (our converted functions against the game's own code)

| | |
|---|---|
| Status | **1.0 disposition (2026-12-31, [STATUS.md](../../STATUS.md#road-to-10)): IMPLEMENTED.** Admitted by the owner on 2026-12-29. What it found is corrected (PRs #222 and #224, in v0.8.2), and the last pass over all functions (section 7) ended with nothing new |
| Base | `master` @ `82149923` (v0.8.1) |
| Related | [SPEC-matched-coverage-scaling](SPEC-matched-coverage-scaling.md) section 7 parked such a harness "unless a measured need appears"; section 1 is that measurement |
| Decision owner | Sean |

All paths are relative to the repository root. `func_X` names are USA addresses, `EU X` and `DAT_X` are addresses in the
European program, which is what the port runs.

## 1. Why

About 14,000 of the game's functions ship as C text that Ghidra made from the European program and a converter adapted.
Nothing compares them with the program they come from. What exists finds *kinds* of mistakes that somebody has already met
(`tools/indirect_args_scan.py`, `matched_abi.py`, `lost_float_scan.py`, `approach_fix.py`, ...); a mistake of a new kind is
found when a player reports it.

A trial on 2026-12-29 ran 14,077 of these functions beside the game's code in an emulator and found eleven mistakes that
ship in v0.8.1, among them the volcano of Death Mountain that never throws a rock (seen in the running game). Fixing those
eleven and searching for their siblings by hand made it 38 functions (BOOT_LOG 249). The trial itself was weak: it used the ARM build, so it
could not see what is lost only on PC, and of 59 old texts that were known to be wrong it noticed 8.

Others measured the same thing. The Software Engineering Institute compared decompiled functions of the SPEC 2006 programs
with the originals by running both: 28% of 629 functions agreed on every run in one count, 35% in a later one
([slides](https://apps.dtic.mil/sti/pdfs/AD1173815.pdf),
[2022 report](https://www.sei.cmu.edu/documents/4484/2022_017_001_889355.pdf)). Liu and Wang found wrong output in all four
decompilers they tested ([ISSTA 2020](https://dl.acm.org/doi/abs/10.1145/3395363.3397370)). Our texts do much better than
that, because the converter corrects many kinds of mistakes and others were fixed as they were found; but nobody could say
how much is left.

## 2. What it does

`tools/side_by_side.py` takes functions one by one: the converted ones, the *matched* ones (C++ that the game's own compiler turns
into the game's bytes, but on the PC another compiler reads it) and the port's native ones with a game function's name (`native`
leaves out the port's own sdk and runtime, which stand for the 3DS's system and differ on purpose). For each it

1. runs the **game's own code** of the function in an emulated ARM11 (Unicorn) on made-up memory, and writes down every call
   it makes: the function called, the registers and stack words it gets, everything it reads, writes and gives back;
2. runs **our compiled function** in an emulated 32-bit PC on the same memory. Every call of a game function stops; it is
   compared with the game's call and then gets what the game's call did;
3. compares memory and result at the end. It also counts as a difference when ours uses an address where nothing is, or does not
   come to an end, and the game's code goes on.

A difference is reported with the call or the address, both values and the place in the game's code:

```
0024E128 differs  result r0: game 00000001 ours 00000000 (no direct caller)
001E78AC differs  call 3 func_00115C54 (EU 1E7A0C) reads 7FE2FFE0 (a local): game BF7E9BFB ours 3F7E9BFB
002A2A34 differs  call 2 func_001E8440 (EU 2A2A9C) argument 3 (r2): game 00000001 ours 3F800000
```

It is a tool for developers, run by hand. It needs the program extracted from the player's own game (`build/rom/eu_code.bin`)
and a built checkout, so it is not part of CI; its own tests are (section 6). Nothing it writes is committed.

## 3. Design

### 3.1 Both sides at the game's addresses

Our objects (`build/decomp/obj/**.final.o`, `build/nobj/native/**.o`) are loaded one at a time, not the linked program. Their
references to game functions and data are resolved to the addresses these have on the 3DS, and the emulated PC has the game's
data there. So a pointer is the same number on both sides and needs no translation, and a single file can be tried without
a build (`--source`, `--object`). Only two kinds of addresses differ and are matched up as they are met: those of locals, and
those of string constants (compared by their text).

### 3.2 Replaying calls

The called functions run for real, but only on the game's side. Ours gets their effect. This has three advantages over
running them on both sides, as the trial did:

- the PC build does not have to emulate them, so the check works on PC objects at all;
- a called function that cannot finish on made-up memory no longer counts as a difference: whatever it did until then, both
  sides see it;
- "everything it reads is equal at that moment" finds a store that is missing, late, or went to the wrong field, and a
  local structure that the text split into variables that no longer lie side by side.

Where an argument sits on the PC's stack comes from clang (`-emit-llvm` of the same source with the build's flags); where it
sits in the game from a line like `// PARAM param_6 Stack[0x4]:8` in the text, else from the parameter names (`param_1` is r0, `fparam_0` is s0) or
the ARM calling convention. Only registers that the called function reads are compared: those of `native/robust/tools/livein3.json`, and what this table leaves out
and the checker finds in the code: a register that only says how far something is shifted (the disassembler does not call that reading), one that the function
pushes at its start and reads back from the stack later, and one that it hands on to such a function, or through a pointer where the code around that call tells that it is an
argument (below). Not compared are those that still hold what
the last call left in them (which registers the function writes itself is recorded), unless the code of the called function makes use of them:
then the last call gave more than one number. In the same way a register that the function hands on as it came, to one that makes use of it, or
keeps, is a parameter that our text does not know of. For a call through a pointer the target is
unknown; the registers that the game's code sets up for it (the analysis of `tools/indirect_args_scan.py`) have to be among our
arguments, in their order, and behind them the words that it puts at the end of its stack for the call and never reads
itself (between the two there may be one of ours for each register that holds something else). A register that the code has only got itself and hands on, or has used before, tells nothing by itself. But the
game's compiler puts the address of the called function into the first register that is free: one before it that was not free is an argument, too, unless the straight
code up to the call reads it for something else. (And one that only holds another argument until its place is free is none.) (Of the 9,933 calls through a pointer that adds something to 175, in 151 functions.) Our arguments end at the first
word of the stack that ours has not written since an earlier call (each place has a number of its own until then), or at its return address; what lies behind are its own
locals, or what it has got itself. (Words at the end of the game's stack that may be locals, because it uses their address elsewhere, only have to be somewhere near.) The same goes for the arguments behind the named ones of a function like `printf`; such a function itself is not tested, because on
the 3DS those arguments stand at other places.

A byte or a short that our definition of the called function takes is compared as a whole register when the game gives more: the call is run
again with what ours would see of it, and it is a difference when the function then does something else. The definition may be wrong. One that
is stopped because it takes too long is compared as far as both got; one that crashes where the other goes on does something else.

What a called function reads is compared byte by byte, but for bytes that it has written itself before. Of a local whose address it
gets, the bytes that its code may read are compared too, even if it did not get there this time: a field that ours lost would
otherwise show only by chance. An address in the game's stack stands for one local of ours in all of a call, and the other way
round: two pointers to one local are not two locals, nor are two locals one thing that the called function reads or writes in one go.

A called function that is stopped half-way, and every result that the inputs below choose, gives a number that the function can
give at all: `ldrh r0, [r0, #0xF0] ; bx lr` gives 0 to FFFF. The code of the function says so. A constructor gives its object back.

A little of the game's runtime cannot work on made-up memory and is replaced on the game's side: `new` hands out blocks of a part of
the made-up objects one after the other, because the heap that it would take them from is not there, and the words that a thread keeps
for itself are one word. The page that the 3DS shows to all programs (the 3D slider) is all zeros. A failed check that ends the
program ends the run: what the code behind it does never happens. A function of the port that our text calls (`albw_...`)
comes along with its file and runs; when no file has it, our function is not tested. What such a helper calls in turn and is not there (the window,
files) does nothing and gives 0; the report names it. A few of the port's `albw_` functions are game functions that take addresses of the PC, or
floats that the converted callers do not know of (`albw_collision_sweep` is 004A7620); a call of one counts as a call of the function,
and the function itself is tested through it.

The two compilers do not cut the work into the same functions:

- a function that our text calls and the game has written in place runs from our own object, so that the merged code is checked, too.
  Code that our text has inside and the game in a function it jumps to is followed on the game's side;
- the game uses one place of its stack for several locals in turn, ours several places, or the other way round. Which local of ours
  belongs to an address in the game's stack is settled at each call anew: first by what the call itself hands over, then by the last
  pairing seen;
- calls of functions that do nothing (`bx lr`) do not count: the game's linker left many out.

### 3.3 Inputs

Made-up memory alone takes few functions through their branches. The inputs are guided by the game's code:

- a word used as an address gets an object, one that is called gets a function, one compared as a float gets a float; a
  result that the code after the call only tests is never made an address;
- a run that goes nowhere is mended where that began and starts anew, up to 40 times: the word that the address was made of gets an
  object (a parameter, a result, a word in memory, or what a call has left, or should have left, in a local or an object), an index a small
  number, a link of a list the right place in the next object, a count that has just gone up by one, or a result that says there is none (-1), a small
  number;
- for each condition that has only gone one way, the two compared values are looked up among the words read, the arguments
  and the results of calls so far, and the matching one is changed so that the condition turns. This is the "input-to-state
  correspondence" of [REDQUEEN](https://www.ndss-symposium.org/wp-content/uploads/2019/02/ndss2019_04A-2_Aschermann_paper.pdf)
  (Aschermann et al., NDSS 2019): most compared values are copies of an input, or one plus a constant, so no symbolic execution
  is needed. A switch gets each of its cases, a walk through a list gets an end. A 0 that was chosen this way stays
  one when only a called function follows it (when the function itself does, the run starts anew without it);
- what is left is tried with random changes to the words read before the condition;
- from the inputs that get furthest, each comparison is tried with equal values and with a negative number: `<` for `<=`, a sign
  where the game has none. When the compared float is calculated, the input next to it is moved until the values are equal (a speed
  less the fall of a frame), or a factor of it is (the share of a time), also where the game compares the bits as whole numbers
  (there -0 as well, which is below 0 with a sign and big without);
- then each condition is turned alone, because a wrong one may only matter when all others hold;
- in the same runs each parameter, each called function's result and each word, short or byte that the function loads gets the values
  at the edges of its kind once: 0 and all ones, for a byte or a short also the sign bit, for a short one above FF, for a float 0, -0 and the other
  sign. That is where a sign or a width that ours has wrong shows. A byte or a short that is loaded also gets the numbers that the function compares
  something with (a letter that ours lets through and the game does not). A byte or a short in a register comes as the game's callers
  give it, with a sign or without (80 or FFFFFF80), or, where they do not say, as our definition has it. A whole word only gets numbers that they can
  give, when all of them are known and their code says which (0 or 1, the number of a state). A difference in such a run
  is marked `[edge]`: such a value may be impossible in the game. (One that only a later input shows, which was made from it, has no mark.)

Every run starts from the same memory: what a run has written, on the stack and in variables of our own objects as well, is put
back, and no answer about the game's code is kept that was only half worked out, so that a result does not depend on what was checked before.

Ours runs on every input that takes the game's code a new way, or one that was compared less than four times, and on all that are made for equal
values, for the edges or to turn one condition alone. How many of the ways were seen is part of the result: "same" with half of them seen says
little. Every function is tried on four made-up memories, and on up to 20 more (`--more`) as long as they show new ways. All ways seen, two
memories in a row that show no new one, or about 15,000 runs are the end.

Neither side runs for ever. The game's function gets 6,000 instructions between two calls (60,000 on the memory of the running game). The limits of
ours (instructions, stops, memory accesses) lie beyond what the same work can need, also for what the game does in functions whose code ours has
inside. So when ours comes to one of them, and the game's went on or came to its end, ours "does not come to an end": a difference. So are the
other ways in which ours can stop by itself: an address where nothing is, the port's own error message, a system call of the 3DS. None of them
counts when ours had called something before that does nothing here because it is not there (section 3.2).

### 3.4 What does not count

| Difference | Why |
|---|---|
| after the function used an address that cannot exist, or one on the stack above its own arguments, or a called function wrote over locals that it cannot know of | the game would have crashed or overwritten its callers. Reported apart ("wild pointers"). What differs before that counts, also when the run just takes too long: whatever the game had written by then must have been there in ours, too, at some time. When both come to such a place, ours goes on for a little: the two compilers may have put a store before it or behind it. If it comes neither to its end nor to another call then, what the game has written since their last common call is only compared where ours has written since then, too; all before that as always |
| a local that nothing has set (a called function that did not get as far as filling it) | it is 0 on both sides, as our locals start at 0 |
| a result that no caller reads and the code does not set on purpose | left over in the register; Ghidra gave most functions a result type. Who reads it is looked up in the game's code, on every way that it can go behind each call, and one caller is enough. The report of a single function mentions it: who reads the result of one that only a table names, nobody knows |
| a part of r0 that a caller keeps in a word of which it sets the other part (`orr r1, r0, #255`) | mostly nobody has set it, and it is what happened to be in the register. It counts for a function to which our text gives a result and whose code sets one on purpose |
| a truth value that is 1 in ours and an address or a large number in the game | `bool` in C; only where all callers just test it. A small number (2, 3) does count (Ravio's talk had four answers and a `bool`), unless nobody can see it: all callers are known, because no table names the function, and only test it |
| the upper bits of a result that ours gives as a byte or short | it is compared as the callers get it (`tools/boolret.py` extends it); the rest only counts when a caller looks at more than the lowest byte |
| a byte or short whose upper bits differ, when the called function does the same with ours | tried every time: the call is run again with our value. Behind a pointer nobody knows; such functions are listed as "upper bits" |
| all that comes after the game's code has compared a not-a-number, or has made an integer of a float that no integer can hold | no real input: with a not-a-number the two compilers may go different ways, and of a float without room the ARM makes the biggest or smallest number, the PC 80000000. What differs before that counts. (Tried without this rule on states that the running game really had: of 3,173 functions two meet such a number there, 0048F7D4 and 003F0080, and nothing differs behind it) |
| a definition without a result whose caller uses one, when both programs leave there, on every way out, what the last called function gave back (or the 0 for which none was called) | a byte-identical source need not say that it has a result. Otherwise the caller gets garbage, as on PC, and differs |
| the last digits of a float, tiny numbers against 0, the sign of a 0, and whatever ours has where the game gets the usual not-a-number (7FC00000, no real input), when the game's function has calculated this float itself | another order of the same calculation; the 3DS flushes tiny numbers to 0, the emulated PC does not honour the port's setting for it. What the game's float instructions calculate is marked, and the mark goes along from register to register, to memory and back, also in a register that a called function does not write (its code says so): whole numbers (the quotient of a division as well), addresses, floats that are only moved and what a called function gives have to be the same to the last bit. A difference also has to be there with tiny inputs taken as 0 and without |
| code that our text has inside the function and the game in the function it jumps to | expected of Ghidra: the game's side then follows the jump, so that the merged code is checked as well, also when the text calls that function elsewhere |
| a shift by 32 or more by a register | 0 on ARM, by the count modulo 32 on the PC. Listed apart ("wide shift"), and each has to be read. So far only two functions of the game's runtime get there, 006920B0 (its text was wrong and is corrected) and 00691F28, and nothing in the port calls them |
| a float that our definition of the called function takes and the game's code of it does not | the parameter is Ghidra's; nothing reads it. It does count when the called function leaves that register as it is, our definition gives the float back, and somebody reads it behind the call |
| a yes or no that is neither 1 nor 0 in the made-up memory | our compiler looks at one bit of a `bool`. The run is repeated with 1 in its place; when nothing differs then, the function is listed apart ("yes or no"). It still counts as a difference: which byte it is, and that nobody writes another number there, has to be read |
| what is in a register that nobody has set | the checker puts 0BADxxxx there; a number of the program itself that looks like that is none |
| what is left in s1 (once in s0) before 0068FDFC and 0069021C read it, for a track of an animation that says it has no number | the game has not set it either (`NOT_SET` in tools/sbs/reading.py) |

Differences that `tools/sbs/known.txt` explains are put aside one by one, not the function with them, and before anything else is decided about
the run. A line there is an address, an expression for the text of the difference, if need be a condition, and the reason. The condition is about the
two numbers (`when abs(g - o) == 1`, the game's and ours), the address in the text (`when a == w(r0 + 0x10) + 4`) or what the function began with:
`when w(r0 + 0x20) == 0` is a list without places, an input that the game does not have, `f(w(r0 + 8)) < 1` asks about a float. So a line does not
hide what the function does wrong on other inputs, even if the difference looks the same.
After a known difference at a call ours gets what the game's call did, at the game's addresses (a local: at the one of ours that belongs to it, or at the
place that ours handed over for it), and the run goes on, so that what comes after it is compared as well. A call that ours leaves out for a known
reason is told from one that it only makes later, and what it did has happened all the same; so it is when ours calls another function in its
place, or one more before it. A known call too many at the end is taken for one that does nothing. A line can say `end`: the game does not have such
an input. Then nothing behind the difference counts; what the game had written before still has to be there (when ours makes a call more than the game, that
is all that the game has written, and ours goes on to its end to see it; if it does not get there, nobody knows what it would have written).

A vector that the 3DS gives back in s0 to s2 is compared where the port has it (`albw_s012_get()`, native/runtime/vec3ret.c), also
when only the callers in the game show that the function gives more than one number.

### 3.5 Locals that nobody sets

The build starts every local at 0 (`-ftrivial-auto-var-init=zero`), and so does the game's stack in the emulator. A copy or a store
that a text has lost looks right wherever the lost value happens to be 0. With `--unset` the converted texts and the port's native ones are
compiled again with FF bytes in such locals, and the game's stack starts with the same: what neither side writes is equal, what only the game
writes differs. (It is not for the matched ones and for the port's sdk and runtime: those stay as they are built.)

### 3.6 On the memory of the running game

Made-up memory has no walls, no actors that belong together and no lists that make sense. Functions that need them end early in it: of the function
that moves merged Link in a wall it showed 54 of 3,522 ways. `--live` takes the memory of the running game instead:

- `tools/sbs/capture.py` stops the running port (the 32-bit Linux build) with gdb at the entrance of a function and keeps its memory and what the
  function gets: a *moment*. Pages that are the same in several moments are kept once. The names of that build's functions are kept, too, so that
  the moments also serve for later builds.
- The port has the game's heaps, stacks and lists as the game has them, only at other addresses (native/SAVESTATES.md). For the checker the program's
  data and the addresses of functions and constants go to their places in the game; all the rest stays where it is, for both sides.
- From there everything is as above, also the search for inputs: it changes single words of the moment. The game's own allocator and its thread's
  words are used, not the stand-ins of section 3.2. Where the process has no memory there is none, for both sides, nor where it has its video memory (from 1F000000 on).
- A word that looks like an address of the port (in its data, 30000000 to 30288000, or of one of its functions) becomes the game's, wherever it stands. A
  whole number may look like that as well: then both sides get another number than the port had, and what it does only for that one is not seen.
  A float that a function gets in a register is left alone.
- The function that is named is checked on every moment there is. With `--down N` every function that runs in them is checked, the named one among
  them, each on up to N moments: the game's code runs from the moment to a call, and the memory as it is then is a moment of the function called,
  and so on down. The frames of the callers go to a place of their own. Which functions run below a call is written down while it runs, and only calls are followed in which something runs that
  needs more moments (when there are many, no function gets more than a quarter of its own out of one). The port's own sdk and runtime are left out;
  functions that nothing but Thumb code calls, say, are not got to, and the report counts them.
- When a process ends at a place (the emulator crashes now and then), that place is tried once more, without those of the same moment that have been
  tested, however often the process ends elsewhere on the way there, and then reported as not tested, whatever the function did on its other moments; the exit status says so. So it is with a moment
  whose memory cannot be read, or that has some where the checker keeps something of its own.
- The report names the *place* where a function differed first, such as `tour:17>00490B60.5>004D033C.2`: what it gets from call 2 of 004D033C, which is
  call 5 of 00490B60, which runs from moment 17 of the folder `tour` (all counted from 0). `--at PLACE` goes back there, also with `--trace`.

Started at 00490B60, which calls all tasks of a frame, that reaches about 770 functions in one frame, and nearly all of the game's code runs there
as it does on the 3DS: the graphics calls and system calls that the port has its own versions of are what stops. Started at 004C4884, which makes an
actor, it reaches what runs only once in an actor's life.

A moment comes from our program. If ours had gone wrong before, the game's code starts from there as well: the comparison is of each function on its
own, as always.

### 3.7 What it cannot see

- Anything that needs a state the made-up memory never reaches. A clean result is evidence, not proof.
- A lost argument of a call through a pointer that nothing in the code around the call tells (section 3.2), or that is the same number as another one and looks as if it had only
  waited for that one's place; the function called is known on the memory of the running game only. (The other way round, a call through a pointer with words on the stack is reported
  though it is right when the function called before it has left the caller's r2 or r3 alone and they are handed on. No function of the game has either.)
- A mistake between two functions that are each right on their own: a list that both should share and each has for itself, or a parameter whose place our definition has
  wrong (that one shows at its callers).
- Timing, threads, interrupts, system calls; functions that the port replaces on purpose (graphics, sound, files).
- A mistake that the game's own rules make harmless, such as a branch that no caller can reach: it is reported all the same.
- What happens around a not-a-number is told by the calls that both sides make: between two of them it cannot see whether ours had written something
  before or after it was compared. So it reports a difference that is none where our compiler makes one store of two (`p[1] = 0; if (!(x <= y)) p[1] = 1;`) and x is none.
- The link: thunks and adapters of `tools/link.sh` are not in the objects.

## 4. Use

```
python3 -m venv build/sbs/venv && build/sbs/venv/bin/pip install -r tools/sbs/requirements.txt
build/sbs/venv/bin/python tools/side_by_side.py 0036ED40            # one function, as it is linked
... tools/side_by_side.py 0036ED40 --old                            # the converted text, where a native file replaces it
... tools/side_by_side.py 0036ED40 --source native/compilefix       # the corrected func_0036ED40.c there, not built yet
... tools/side_by_side.py 0036ED40 --trace 1                        # the first input that differs, access by access
... tools/side_by_side.py converted --jobs 8                        # all converted functions that ship (matched, native: the others)
... tools/side_by_side.py converted --unset                         # the same with FF bytes in locals that nobody sets

python3 tools/sbs/capture.py PID build/sbs/walk 001EA96C:10:40      # moments of the running game: every 10th call, up to 40 (needs gdb)
... tools/side_by_side.py 001EA96C --live build/sbs/walk            # the function on them
... tools/side_by_side.py 00490B60 --live build/sbs/frames --down 2 # and everything that runs in them, on two moments each
... tools/side_by_side.py 004D033C --live build/sbs/frames --at 'frames:17>00490B60.5>001312BC.2' --trace 1    # where the report saw a difference
```

A folder with moments is the game's memory: it stays on this computer, like `build/`.

## 5. Working through the findings

"Known" differences are judged by hand and stand in `tools/sbs/known.txt`, one line for a function or a group of them.

1. A full run on the released code. Every function that differs without wild pointers is read against the game's code by one
   reader and checked by a second one.
2. A real mistake becomes a corrected file in `native/compilefix` with a test that fails with the old text, as always. Its
   kind is then searched for in the other texts.
3. No mistake: a line in `known.txt`, or, when the same reason comes up often, a rule in the checker.
4. The run is repeated until nothing new is left. That is the 1.0 item. After that: before a release, and for any change of
   the converter or of many texts at once.

## 6. Tests

`tools/tests/side_by_side_test.py` (host suite `side_by_side`) needs no game: 303 small ARM functions written for the test are
the "program", C versions of them with and without a planted mistake are "ours". Every kind of mistake of section 1 has to be
found, for the right reason, and every correct version has to come out the same (eleven, which go astray on purpose, shift by 32 or more or ask for a
yes or no, have to be listed apart instead). No line of `known.txt` may fit any of nineteen general differences, and a condition on what the
function began with has to be one that some beginnings do not meet. Most rules of the comparison were switched off once to see that a function fails without them; the rules
of the search only change how much is seen.
It also runs the command itself (exit statuses, known differences, wrong arguments), on a small made-up "running game" too, with a process that
ends in the middle, and looks for anything that one function or run leaves behind for the next. It is skipped where Unicorn and capstone are not
installed.

Measured on real functions: the converted texts that a native file replaced because they were wrong (they should differ),
those native files (they should not), and functions that are byte-identical on ARM (they should not). Section 7 has the
numbers.

## 7. Results (2027-01-01)

The full passes led to 233 corrected functions (BOOT_LOG 250), after the 38 of the trial (BOOT_LOG 249): 147 did something else than the game on
every platform, 61 were right by luck only (a leftover register, a compiler that had not made use of a rule yet), 25 were wrong on ARM only.
The last pass ended with nothing new:

| On v0.8.2, which has the corrections, default budget | converted | matched | native |
|---|---|---|---|
| functions | 13,882 | 8,280 | 3,602 |
| the same | 13,489 | 8,216 | 3,502 |
| differences that are no mistakes (`known.txt`) | 255 | 55 | 69 |
| no run that both sides finish (what they did until then is the same) | 81 | 8 | 13 |
| not tested (Thumb code, runtime library) | 57 | 1 | 18 |
| ways of their conditions that were seen | 86% | 95% | 73% |

It takes about 75 minutes with 14 processes on a Ryzen 7 5800X3D.

**How much it finds.** Two groups of texts that were wrong on the PC, each as it was before its correction:

| | texts | default budget | `--budget 300` |
|---|---|---|---|
| corrected from v0.8.0 to v0.8.1, before there was this tool (found by players, by reading and by other scans) | 66 | 62 | 62 |
| corrected since v0.8.1 (most of them are known because this tool found them) | 184 | 164 | 165 |

The first group is the fair measure; the second only says that the tool still finds what it once found. On the first it came to 42 at the end of 2026: lost arguments
could go unnoticed in four ways, which the rules of section 3.2 close now (what a function only shifts by, what it reads back from the stack, a value that lay further up in our own
stack, and registers that a function only hands on through a pointer). In v0.8.2 they show eleven more texts that lose an argument, and none of them matters: six never run, in
four the call is never made, and in one the function called does nothing (known.txt: 001E8C2C, 001E8C74, 002A0DF4, 002A0FE8, 00355334, 00391CE8, 003F3854, 003F6F84, 00489CD8, 004963A8,
004A12E0).

What neither budget finds: ten need a state that the search does not get to (001EA96C and 00649E18, merged Link; 002500F4, 002B6FCC, 0032465C, 003D029C, 004C5F84, 004EDD4C, 0056BBE4,
00670D14); one is an argument of a call through a pointer that nothing around the call tells (00248E68); five lie in the last digits or beyond 2^31, which do not count
(section 3.4: 001D89CC, 002283D4, 002E3DF4, 00394E74, 004BA6BC); five are right on their own and go wrong with another function (0049F8F0, 00518B3C and 004B7460 show at their
callers; 0041C888 and 004ED9F4 nowhere); and of 0068010C the program has another text. So a clean result is worth about as much as the share of ways it reports.

**On the memory of the running game.** With `--live --down 8`, from 4,195 moments of the two functions that run a frame (00490B60, 2,949) and make an actor
(004C4884, 1,246), taken in eight stretches of play: 4,658 functions. On v0.8.2 that named 23, and a second time with other inputs two more. 21 of them are
no mistakes (the `live` lines of known.txt); four are (BOOT_LOG 253), two of them in the last digits only, and searches for the same kinds led to 26 corrected functions. What it shows that made-up memory does not:
an answer that our text leaves out is seen only where somebody reads it, and for a function that stands only in a table that is where the running game calls it. Repeated on the corrected program:
4,664 functions in 1.05 million runs, 4,510 the same, 75 known, 69 without a run that both sides finish, 10 not tested, and nothing new.

**Where it sees little.** The few very big functions that move Link along a wall as a painting: of the 3,522 ways of 001EA96C the pass sees 53,
and moments of the running game show 539; of 0064268C and 0063AEA8 12 out of 1,230 each; of the smaller ones (00649E18, 0064B4A0, 0064CB28,
0064E9F4, 00650A24) a sixth to a half, with moments a third to two thirds. For the rest of them reading is still the only check. The comparisons with and
without a sign were also compared by a separate scan over all three sets: 16,296 places in converted texts and 4,674 in native ones, nothing further.

**What turned out to matter** beyond section 3's first draft: a difference counts by what came *before* it (a run that goes
astray later hid some), every run and every function has to start from the same memory, and a run in which only ours goes nowhere
or does not end is a difference, too.

## 8. Later, if ever

- The ARM build (Android) as a second target. It is the same C, but what C leaves open the two compilers settle differently. Two kinds are known: `(uint)x`
  of a float below 0 is 0 there (38 places in 30 texts, which a scan of the compiler's intermediate code found, tools/signed_cast_fix.py), and a
  float that is given where a whole number is wanted has the same place on the PC's stack, but another register on ARM (tools/proto_mismatch_scan.py
  for direct calls, nothing for those through pointers).
