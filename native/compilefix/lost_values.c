/* compilefix: five functions written from the EU ARM. Not compile failures: the converted texts lost a value that the ARM
 * keeps in a VFP register and went on with another one.
 * CLASS lost value (BOOT_LOG 241). The others of the class are converted texts with the lost value put back: 002500F4 (the
 * sand pillar), 00590570 (acosf), 00587970 .. 00587EB4 (menu sounds), 0034D780, 00554D78 (wall camera), 0050E4E8, 0050ECC8
 * (Yuga).
 *
 * 1. The result of powf (00590EC8) was dropped and its first argument used in its place:
 *   00409940 (EU 00409920) the volume of a sound at a distance: 1 up to the full-volume distance, then
 *     ratio ^ ((distance - full) / unit) (0040997C bl ; 004099B4 vstr s0). The port played every sound past the
 *     full-volume distance at `ratio`, however far away it was; the voice's priority is made from the same number
 *   0028787C (EU 002878A4) ObjIceFloating, every frame: the radius of the solid disc is base * (left / total) ^ 0.7
 *     (0028794C bl ; 00287954 vmul s16, s1, s0), like the size of the picture (0028765C, a matched source). The port's
 *     disc shrank in a straight line, so it was smaller than the ice on screen
 * 2. The height difference. The bee's three attacks (enter functions of its states 7, 6 and 11) save it (vldr s17,
 *   [sp, #4]), clear it in the vector, normalise that and spread the saved value over the flight: vdiv s2, s17, s0. The
 *   texts divided the cleared one: the bee flew level. Its state 10 (004C97C0) has the same code and a right text:
 *   004CB050 (EU 004CB028) at an enemy; 004CB360 (EU 004CB338) and 004CB7E4 (EU 004CB7BC) at Link
 * Confidence: high (instruction-level). Same memory and same calls as the EU code on random input, run in an emulator, but
 * the attacks at Link ask for his position once (00520FC0, a plain getter), the ARM three times. */
#include "ghidra_types.h"
#include "gptr.h"

#define F32(a) (*GPTR_TO(float, a))
#define U32(a) (*GPTR_TO(uint32_t, a))
#define U8(a) (*GPTR_TO(uint8_t, a))
/* vcvt.s32.f32: towards zero, too large values at the limits, NaN 0 (an x86 cast gives INT_MIN for all of these) */
#define VCVT_S32(x) ((int)VectorFloatToSigned(x, 3))

extern float func_00590EC8(float x, float y);                                       /* powf */
extern int func_00115C70(float *out, float *a, float *b);                           /* a - b */
extern int func_00115D70(float *out, float *v, float s);
extern float func_00115DC8(float *v);                                               /* normalise in place */
extern int func_0028765C(uint self);
extern int func_004356B4(uint shape);
extern int func_004ED9C8(uint body);
extern int func_004A8304(uint manager, uint body);
extern uint32_t func_0014E2A0(char *self, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, int a6);
extern uint func_004CADD8(uint self, uint handle);
extern uint func_00520FC0(void);                                                    /* Link's position */
extern int func_0054DDF4(uint32_t self, uint32_t i);
extern int func_004F88A0(uint self, uint anim);
extern int func_004FD038(uint p, uint on);
extern void func_0066A284(char *sm, uint32_t newState);                             /* native/robust: changeState */
extern uint32_t data_00709D28[];                                                    /* the collision manager */

int func_00409940(uint manager, uint listener, uint param, float *volume, int *priority, float distance)
{
    const float full = F32(listener + 0x4C), unit = F32(listener + 0x50), ratio = F32(param + 0x24);
    float v = 1.0f;
    if (distance > full) {
        if (U8(param + 0x28) == 1) {
            v = func_00590EC8(ratio, (distance - full) / unit);
        } else if (U8(param + 0x28) == 2) {
            v = 1.0f - (distance - full) / unit * (1.0f - ratio);
            if (v < 0.0f)
                v = 0.0f;
        }
    }
    *volume = v;
    *priority = (int)(0u - (uint)VCVT_S32((1.0f - v) * (float)(int)U32(manager + 0x1C)));
    return *priority;
}

void func_0028787C(uint self)
{
    func_0028765C(self);
    float left = F32(self + 0x41C) - (U8(self + 0x415) != 0 ? 10.0f : 1.0f);
    F32(self + 0x41C) = left;
    if (left <= 0.0f) {
        F32(self + 0x41C) = left = 0.0f;
        if (U8(self + 0x424) != 0) {
            func_004A8304(data_00709D28[0], U32(self + 0x428));
            U8(self + 0x424) = 0;
        }
        U8(self + 0x2D7) = 1;
    }
    const float t = left / (float)(int)U32(self + 0x420);
    float radius = 0.0f;
    if (!(t < 1.0f))                       /* the ARM compares the bits: 0 / 0 counts as 1, too */
        radius = F32(self + 0x418);
    else if (t > 0.0f)
        radius = F32(self + 0x418) * func_00590EC8(t, 0.7f);
    const uint shape = U32(self + 0x42C);
    F32(shape + 0x58) = radius;
    U32(shape + 4) = U32(self + 0x3D0);
    U32(shape + 8) = U32(self + 0x3D4);
    U32(shape + 0xC) = U32(self + 0x3D8);
    func_004356B4(shape);
    if (U8(self + 0x424) != 0)
        func_004ED9C8(U32(self + 0x428));
    func_0014E2A0(GPTR_TO(char, self), U32(self + 0x42C), self + 0x430, 0x1100, 0, 0);
    if (U8(self + 0x425) != 0) {
        func_004A8304(data_00709D28[0], U32(self + 0x428));
        U8(self + 0x424) = 0;
        U8(self + 0x425) = 0;
    }
}

/* The bee flies past `target`, 3 above it, at 0.2 a frame: +0x8E8 the point it flies to, +0x3DC the velocity, +0x9CC the
 * frames that takes, +0x9C8 the frame it is at. `near_by` and `far_by`: how far past the target, for up to 4 away and beyond. */
static void bee_attack(uint self, uint target, float near_by, float far_by)
{
    float *pos = GPTR_TO(float, self + 0x3D0), *to = GPTR_TO(float, self + 0x8E8), *velocity = GPTR_TO(float, self + 0x3DC);
    float *t = GPTR_TO(float, target), d[3];
    func_00115C70(to, pos, t);
    func_00115D70(to, to, __builtin_sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) <= 4.0f ? near_by : far_by);
    func_00115C70(to, t, to);
    to[1] = t[1] + 3.0f;
    func_00115C70(d, to, pos);
    const float frames = __builtin_sqrtf(d[0] * d[0] + d[2] * d[2]) * 5.0f;
    int n = VCVT_S32(frames);
    if ((float)n != frames && frames >= 0.0f)
        n = (int)((uint)n + 1);
    const float height = d[1];
    d[1] = 0.0f;
    func_00115DC8(d);
    velocity[0] = d[0] * 0.2f;
    velocity[1] = height / (float)n;
    velocity[2] = d[2] * 0.2f;
    U32(self + 0x9CC) = (uint)n;
    F32(self + 0x9D0) = n == 0 ? 0.0f : 1.0f / (float)(uint)n;
    U32(self + 0x9C8) = 0;
}

static void bee_stop(uint self)
{
    F32(self + 0x3DC) = F32(self + 0x3E0) = F32(self + 0x3E4) = 0.0f;
}

void func_004CB050(uint self)
{
    U32(self + 0x59C) |= 4;
    func_004FD038(self + 0x5A8, 1);
    U32(self + 0x59C) |= 0x80;
    bee_stop(self);
    const uint enemy = func_004CADD8(self, U32(self + 0x928));
    if (enemy == 0) {
        func_0066A284(GPTR_TO(char, self + 0x8BC), 5);
        return;
    }
    bee_attack(self, enemy + 0x3D0, 1.5f, 0.45f);
    U32(self + 0x954) = 0;
}

static void bee_at_link(uint self, float near_by, float far_by)
{
    const uint anim = (uint)func_0054DDF4(self, 0);
    U32(self + 0x9A4) = anim;
    func_004F88A0(self, anim);
    bee_stop(self);
    bee_attack(self, func_00520FC0(), near_by, far_by);
}

void func_004CB360(uint self)
{
    bee_at_link(self, 0.5f, 0.5f);
}

void func_004CB7E4(uint self)
{
    bee_at_link(self, 1.5f, 0.45f);
    U32(self + 0x954) = 0;
}
