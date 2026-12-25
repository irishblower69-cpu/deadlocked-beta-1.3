/* cflags: -O2 -G8 @divpad */
#include "common.h"
#include "ee_timer.h"

typedef struct { u8 pad0[0x56C]; s32 active; u8 pad570[0x5C0 - 0x570]; } Player;
typedef struct { s32 offset, size; } Range;
typedef struct { u8 pad0[0x1A0]; s32 buttons; } Pad;
typedef struct { u8 pad0[0x20]; u8 *base; } Heap;
typedef struct { u8 pad0[0x90]; s32 handles[0x84]; } Sounds;
typedef struct {
    u8 pad0[7]; u8 f07; u8 pad8[0x24 - 8]; s32 f24; u8 pad28[0x3C - 0x28]; s16 f3C; u8 pad3E[2];
    u8 f40, f41, f42, f43; s32 f44; u8 pad48[6]; s16 f4E; u8 pad50[0x6C - 0x50]; s32 f6C; u8 pad70[6]; s16 f76;
    u8 pad78[0xBC - 0x78]; s32 fBC; u8 padC0[6]; s16 fC6;
} Display;
typedef struct { u8 pad0[0x64C]; s32 start; u8 pad650[8]; s32 f658, f65C; u8 pad660[0x28]; s32 f688, f68C; } Table;
typedef struct { s32 language; u8 pad4[0xB3 - 4]; u8 fB3; u8 padB4[9]; u8 fBD; } Options;

typedef struct {
    u8 pad00[8];
    s32 f08;
    u8 pad0C[4];
    s32 f10;
    u8 pad14[0x1B0 - 0x14];
    s32 selectedRecord;
    u8 pad1B4[0x10];
    s32 f1C4;
    s32 f1C8;
    s32 f1CC;
    s32 f1D0;
    s32 f1D4;
    u8 pad1D8[0x1E4 - 0x1D8];
    s32 f1E4;
} PalCardState;

extern PalCardState D_00171948[];
extern Player D_001EE600[];
extern s32 D_001DFCF0[];
extern s32 D_001DFC60[];
extern Display D_00206948;
extern Heap D_FB_0023A900;
extern Table D_001C2040;
extern u8 *D_003365B8[];
extern Options D_00171D38;
extern s32 D_FB_0023A600[];
extern u8 D_FB_003D4CC0[];
extern s32 D_001170D0[];
extern Sounds D_001D2200;
extern u8 D_0021EF00;
extern u8 D_0021EE08;
extern s32 *D_0021DDA4;
extern s32 D_0021DA34, D_0021DA30, D_0021EDB4, D_0021DDB4, D_0021EDB0, D_002212E4, D_002211CC, D_0021EDD0;
extern u8 *D_0022130C;
extern u8 *volatile D_0021DA24; /* volatile: retail leaves the call after its store with an empty delay slot */
extern s32 D_0021DE80, D_0021EDAC, D_0021DAD8, D_002212E0;
extern void *D_0021DD70;
extern Pad *D_0021DDCC, *D_0021DDD0;
extern u64 D_0021DA00;
extern f32 D_0021DE04, D_002212E8;

extern s32 func_FB_004E15E0(void);
extern void func_001637F0(void);
extern void func_001634A8(s32);
extern u32 func_00163808(s32, u32, u32, u32, u32, s32, s32);
extern s32 func_00138D70(s32);
extern void func_00159A00(s32, s32, s32);
extern void func_001634F0(f32);
extern void func_00158598(s32);
extern void func_FB_00458A58(s32, s32, s32);
extern s32 func_FB_00468A00(void *, void *);
extern void func_FB_00487C40(void *, s32);
extern u8 *func_FB_00437BF0(s32);
extern void func_FB_00495920(s32, s32);
extern void func_FB_0045C0E0(s32, s32, s32);
extern void func_FB_00452CD8(void *, s32);
extern void func_FB_004E60E0(void *);
extern void func_FB_004E6AE8(void *, s32, s32, s32);
extern void func_FB_00449518(s32, s32, s32, s32, u32);
extern s32 func_FB_00499E10(s32);
extern void func_FB_0045BED0(s32 *, s32);
extern void func_FB_0045C010(s32 *);
extern void func_FB_004E3D00(s32, s32, s32, s32, s32, s32);
extern void func_FB_004E61B0(void);
extern void func_FB_0045ED80(void);
extern void func_FB_00447090(void);
extern void func_FB_004E62C8(void);
extern void func_FB_004E6CF8(void);
extern void func_FB_00463070(void);
extern void func_FB_0045F080(void);
extern void func_FB_00458AB0(void);
extern void func_FB_00447E08(void);
extern void func_FB_00458A88(void);
extern void func_FB_00461308(void);
extern void func_FB_0047DD68(void);
extern void func_FB_004952D8(void);
extern void func_FB_00495310(void);
extern void func_FB_0045FD08(void);
extern void func_FB_00460038(void);
extern void func_FB_004600E8(void);
extern void func_FB_00460090(void);
extern void func_FB_004E6398(void);
extern void func_FB_004E6318(void);
extern void func_FB_00458D60(void);
extern void func_FB_0048F568(void);
extern void func_FB_004462F0(void);
extern void func_FB_004955D8(void);
extern void func_FB_004956F8(void);
extern void func_FB_00495730(void);
extern void func_FB_00448418(void);
extern void func_FB_00488490(void);
extern void func_FB_004DF548(void);
extern void func_FB_00465158(void);
extern void func_FB_00463B48(void);
extern void func_FB_00447FE0(void);
extern void func_FB_004E12D8(void);
extern void func_FB_0045F0F0(void);
extern void func_FB_00453918(void);
extern void func_FB_00458B48(s32);
extern void func_FB_00488978(s32);
extern void func_FB_00437A58(s32);
extern void func_FB_0045FD50(void *);
extern void func_FB_00458E38(s32);
extern void func_FB_004482E8(s32);
extern void func_FB_00504768(s32);
extern void func_FB_00495618(s32);
extern void func_FB_00495768(s32);
extern void func_FB_004E64C0(s32);
extern void func_FB_0045FCA8(void *);
extern void func_FB_004539D0(s32);
extern void func_FB_004384C0(void);

u8 *D_FB_0021E1C8 = 0;
u8 *D_FB_0021E1CC = 0;
u8 *D_FB_0021E1D0 = 0;
u8 *D_FB_0021E1D4 = 0;
s32 D_FB_0021E1D8 = 0;
s32 D_FB_0021E1EC[1] = {0};
s32 D_FB_0021E1F0 = 7;
s32 D_FB_0021E1F4 = 0;
s32 D_FB_0021E2E4 = 0;
u32 D_FB_0021E2E8 = 0x80000000;



/* The front end: set up its memory, textures and menus, run its frames until it is told to stop, then shut down. */
void func_FB_00437C30(void)
{
    s32 player, slot, part, entry, sound;
    s32 state;
    u8 *work;
    u8 *bundle;
    Range *range;

    D_0021EF00 = 0;
    *D_0021DDA4 = 1;
    D_0021EE08 = 1;
    *D_0021DDA4 = 1;
    D_FB_0021E1EC[0] = 1;
    func_FB_00453918();
    for (player = 0; player < 8; player++) {
        D_001EE600[player].active = 0;
        /* FAKEMATCH: dead store; without a use of player in the loop GCC counts it down, and retail counts up. */
        state = player & 3;
    }
    func_FB_004E15E0();
    func_001637F0();
    func_FB_004E61B0();
    func_FB_0045ED80();

    D_0021DA34 = D_0021DA30 = D_001DFCF0[11];
    D_001DFCF0[12] = 0;
    D_001DFCF0[13] = 0x50000;
    D_001DFCF0[14] = 0xA0000;
    D_001DFCF0[15] = 0xC0000;
    D_001DFCF0[16] = 0xE0000;
    D_001DFCF0[17] = 0x110000;
    D_001DFCF0[18] = 0x1C0000;
    D_001DFCF0[19] = 0x1D0000;
    D_001DFCF0[20] = 0x1E0000;
    D_001DFC60[0] = -1;
    D_001DFC60[8] = -1;
    D_001DFC60[16] = -1;
    D_001DFC60[22] = -1;
    D_001DFC60[28] = -1;
    D_00206948.f24 = -1;
    D_00206948.f40 = 0x20;
    D_00206948.f41 = 0;
    D_00206948.f42 = 0;
    D_00206948.f43 = 0;
    D_00206948.f44 = 0;
    D_00206948.f4E = 0;
    D_00206948.f6C = 0;
    D_00206948.f76 = 0;
    D_00206948.fBC = 0;
    D_00206948.fC6 = 0;
    D_00206948.f3C = -1;
    func_FB_00447090();
    func_FB_004E62C8();
    func_FB_004E6CF8();
    func_FB_00463070();
    func_FB_0045F080();

    D_FB_0021E1C8 = D_FB_0023A900.base;
    D_FB_0021E1CC = D_FB_0021E1C8 + 0x400000;
    D_FB_0021E1D0 = D_FB_0021E1CC + 0x300000;
    D_FB_0021E1D4 = D_FB_0021E1D0 + 0x100000;
    func_001634A8(1);
    func_00163808(0, (u32)D_FB_0021E1CC, D_001C2040.f688 + D_001C2040.start,
                  D_001C2040.f68C, 0, 0, 0);
    func_FB_00458A58(0, 0, 0);
    func_FB_00458AB0();
    func_FB_00458B48(0);
    func_FB_00447E08();
    { u8 **list = D_003365B8; u8 *obj = D_003365B8[0]; for (slot = 0; slot < 10; slot++) { if (obj) { *(f32 *)(obj + 0x2E20) = 1.0f; } list++; obj = *list; } }
    D_00206948.f07 = 0;
    D_0021EDB4 = -2;
    D_0021DDB4 = 0;
    D_0021EDB0 = 0;
    D_002212E4 = 0;
    D_002211CC = 0;
    func_00138D70(0);
    func_FB_00458A88();
    D_002211CC = 0;
    func_00138D70(0);
    func_FB_00458A88();
    func_FB_00488978(1);

    bundle = D_FB_0021E1CC;
    func_FB_00468A00(bundle + *(s32 *)(bundle + 0x78), D_FB_0023A900.base);
    func_FB_00487C40(D_FB_0023A900.base, 0);
    D_0021EDD0 = 0x52;
    D_0022130C = D_FB_003D4CC0;
    range = (Range *)(bundle + 0x58);
    for (part = 0; part < 4; part++) {
        u8 *packed = bundle + range[part].offset;
        func_FB_00468A00(packed, func_FB_00437BF0(part));
    }
    range = (Range *)(bundle + 0x28);
    for (entry = 0; entry < 6; entry++) {
        range[entry].offset -= 8;
    }
    D_0021DA24 = bundle + 8;
    func_FB_00461308();
    func_FB_00437A58(D_00171D38.fBD);
    func_FB_0047DD68();
    func_FB_004952D8();
    func_FB_00495310();
    func_FB_00495920(0, 2);
    func_FB_0045FD08();
    func_FB_00460038();
    func_FB_004600E8();
    func_FB_00460090();
    work = D_FB_0021E1D4;
    func_00159A00(D_001C2040.f658 + D_001C2040.start, D_001C2040.f65C, (s32)work);
    func_FB_00468A00(work, D_FB_0021E1D0);
    if (D_0021DE80 == 2) {
        *D_0021DDA4 = 1;
        func_FB_0045C0E0(0, 1, -1);
        func_FB_0045FD08();
        func_FB_0045FD50(D_FB_0021E1D0);
    }
    if (D_0021DD70) {
        func_FB_00452CD8(D_0021DD70, 0x10000);
    }

    while (D_0021EDAC == 0) {
        if (D_0021DDCC->buttons || D_0021DDD0->buttons) {
            D_FB_0021E1D8 = 0;
        }
        D_0021DA00 += T1_COUNT;
        T1_COUNT = 0;
        func_FB_004E60E0(D_001170D0);
        func_FB_004E6398();
        func_FB_004E6318();
        func_FB_00458D60();
        func_FB_00458E38(1);
        func_FB_00458AB0();
        func_FB_00458B48(0);
        state = D_0021DDB4;
        D_0021DA30 = D_001DFCF0[11];
        switch (state) {
        case -1:
        case 0:
            if (D_FB_0021E1EC[0]) {
                func_FB_0048F568();
                func_FB_004384C0();
                break;
            }
            func_FB_004E6AE8(func_FB_00437BF0(D_FB_0021E2E4) + 0x10, D_001DFCF0[1], 0x200, 0x1A0);
            func_FB_00449518(0, 0x1A0, 0, 0x200, D_FB_0021E2E8);
            func_FB_0048F568();
            if (D_FB_0021E2E8) {
                D_FB_0021E2E8 -= 0x1000000;
            }
            func_FB_004462F0();
            func_FB_004482E8(0);
            func_FB_004462F0();
            func_FB_00504768(0);
            func_FB_004462F0();
            func_FB_004955D8();
            func_FB_004462F0();
            func_FB_00495618(0);
            func_FB_004462F0();
            func_FB_004956F8();
            func_FB_004462F0();
            func_FB_00495768(0);
            func_FB_004462F0();
            func_FB_00495730();
            func_FB_004462F0();
            func_FB_00448418();
            func_FB_004462F0();
            if (func_FB_00499E10(0) == 0x20) {
                D_FB_0021E1D8++;
                if (D_FB_0021E1D8 > 7200) {
                    D_0021DAD8 = 0;
                    D_FB_0023A600[0] = 1;
                    if (D_00171D38.fB3) {
                        func_FB_0045BED0(D_FB_0023A600, 0x17);
                    } else {
                        func_FB_0045BED0(D_FB_0023A600, 0x18);
                    }
                    func_FB_0045C010(D_FB_0023A600);
                    D_FB_0021E1D8 = 0;
                }
            }
            break;
        case 1:
            func_FB_004E3D00(0, 0, 0, 0, 0, 0);
            break;
        case 3:
        case 4:
        case 16:
            func_FB_0048F568();
            func_FB_00488978(0);
            func_FB_00488490();
            break;
        }
        D_002212E4++;
        func_FB_004DF548();
        func_001634F0(D_0021DE04);
        func_FB_00465158();
        func_FB_00463B48();
        func_FB_004E64C0(1);
        D_002212E8 = (f32)T1_COUNT
                   / (D_00171D38.language == 1 ? 11520.0f : (D_00171D38.language / 2) * 9600.0f + 9600.0f);
        func_FB_00447FE0();
        func_FB_0047DD68();
        if (D_0021DDB4 != state) {
            D_002212E4 = 0;
        }
        D_002211CC++;
        func_00138D70(0);
    }

    for (sound = 0; sound < 0x84; sound++) {
        if (D_001D2200.handles[sound]) {
            func_00158598(D_001D2200.handles[sound]);
            D_001D2200.handles[sound] = 0;
        }
    }
    func_FB_004600E8();
    if ((D_002212E0 >= 0x29 && D_002212E0 <= 0x37) || (D_002212E0 >= 0x3D && D_002212E0 <= 0x4B) || D_002212E0 == 0) {
        func_FB_0045FD50(D_FB_0021E1D0);
    } else {
        func_FB_0045FCA8(D_FB_0021E1D0);
    }
    func_FB_004E12D8();
    func_FB_0045F0F0();
}

static inline void advanceBanner(s32 state)
{
    D_FB_0021E1F4 = 0;
    D_FB_0021E1F0 = state;
}

/* Advance the frontend banner and request the pending card operation. */
void func_FB_004384C0(void)
{
    u8 buf[0x20];
    s32 v;

    if (D_FB_0021E1F4 < 0x96) {
        v = (D_FB_0021E1F4 - 12) * 0xE0 / 50;
    } else {
        v = (0xEE - D_FB_0021E1F4) * 0xE0 / 50;
    }
    if (v < 0) {
        v = 0;
    }
    D_FB_0021E1F4++;
    if (v > 0xE0) {
        v = 0xE0;
    }
    v = 0x80000000 | (v << 16) | (v << 8) | v;
    func_FB_004539D0(1);

    switch (D_FB_0021E1F0) {
    case 7:
        advanceBanner(8);
        break;
    case 8:
        D_FB_0021E1EC[0] = 0;
        if (D_00171948[0].f1C4 == 2 && D_00171948[0].f1CC < 0) {
            D_00171948[0].f1D0 = 0;
            D_00171948[0].f1CC = 0x18;
        }
        break;
    }
}
