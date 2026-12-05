/* infantface-game.asi — face sliders reach infants in The Sims 2 (the game).
 *
 * WHAT IT FIXES.  The Sims 2 keeps a Sim's facial structure per age, and the
 * slider work done in Create-a-Sim shows at every age except Baby: inside
 * the face system's modifier lookup, two `if (age == 5)` tests force a
 * slider's two scale factors to zero for Baby and for Baby only, so every
 * slider contributes exactly nothing to an infant's face.  This plugin opens
 * that gate — one byte in memory — and lets downloaded sliders through it
 * with a second.
 *
 * WHAT IT IS.  A 32-bit DLL with the .asi extension, loaded into the game by
 * an ASI loader (Ultimate ASI Loader); it goes beside the game's exe.  It
 * changes nothing on disk: both patches are made in the running process's
 * memory, once, when the DLL is loaded, and are gone when the game quits.
 * There is no configuration and no control channel.
 *
 * Body Shop takes a different file, infantface-bodyshop.asi, which carries
 * these two patches and the changes Body Shop's editor needs.  Loaded into
 * Body Shop, this one says so in its log and does nothing.
 *
 * WHAT IT PATCHES:
 *
 *   gate    the age-5 test in the modifier lookup                   (1 byte)
 *   fmage   face-modifier rows that declare Adult also declare
 *           Baby as they are read                                   (1 byte)
 *
 * Each one's mechanism is described where its code is, below.
 *
 * NO ADDRESS IS BAKED IN.  Each patch site is located by a byte signature
 * that must occur exactly once in the executable sections of the game's
 * image.  A signature that is missing or ambiguous means this is not a build
 * the signature names, and that patch is REFUSED: nothing of it is written
 * and the refusal is a line in the log.  Two build families are known:
 *
 *   "2008"     the original build — the game exe of the Ultimate Collection
 *              / Mansion & Garden era (1.17.0.66)
 *   "legacy"   the 2025 Legacy Collection recompile, which shares no byte of
 *              the 2008 sites and carries its own signatures
 *
 * Which family's gate signatures match IS the build identification.
 *
 * BOTH ARM AT LOAD, in DllMain, before the engine has run a line.  That is a
 * requirement, not a convenience: the modifier lookup caches its records per
 * (age, gender, lod, modifier), so a Baby record minted with the gate shut
 * keeps its zeros; and the part catalogue is read once at startup.
 *
 * DRM-WRAPPED EXES.  The Legacy Collection exes as sold (Steam, EA app) keep
 * their code encrypted until their own entry stub has run, so at load no
 * signature is visible.  A thread then polls every 50 ms, for up to two
 * minutes, and arms the moment the gate's signatures appear.
 *
 * THE LOG is infantface-game.log beside the .asi, rewritten at every launch.
 * Its last line at startup is a SUMMARY of what armed and what was refused.
 *
 * Build: make   (i686-w64-mingw32-gcc; see the Makefile)
 *
 * Addresses in the comments are those of the Ultimate Collection's
 * Sims2EP9.exe (2008) and of the Legacy Collection's patch 8 (image base
 * 0xa0000000); they document where the signatures land and are never used by
 * the code.
 */
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef INFANTFACE_BUILD
#define INFANTFACE_BUILD "dev"
#endif

#define WAIT_MS 120000      /* how long to wait for a wrapped exe's code */
#define POLL_MS 50

/* ====================================================================== log */

static char g_log[MAX_PATH];

static void logline(const char *fmt, ...)
{
    SYSTEMTIME t;
    va_list ap;
    FILE *f = g_log[0] ? fopen(g_log, "a") : NULL;

    if (!f)
        return;
    GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond,
            t.wMilliseconds);
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

/* ==================================================== the host image, patching */

static HMODULE g_mod;               /* the game exe                          */
static uintptr_t g_base;            /* where it is loaded                    */
static uintptr_t g_image_base;      /* where its header says it wants to be  */

/* A live address as the address the exe has on disk — what a disassembler
 * shows — so a log line means the same thing whether or not the image was
 * relocated. */
static uintptr_t native_of(const void *live)
{
    return (uintptr_t)live - g_base + g_image_base;
}

static void image_init(void)
{
    IMAGE_DOS_HEADER *dos;

    g_mod = GetModuleHandleA(NULL);
    g_base = (uintptr_t)g_mod;
    dos = (IMAGE_DOS_HEADER *)g_mod;
    if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
        IMAGE_NT_HEADERS *nt =
            (IMAGE_NT_HEADERS *)((unsigned char *)g_mod + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE)
            g_image_base = (uintptr_t)nt->OptionalHeader.ImageBase;
    }
}

/* Count the occurrences of a byte string across every executable section,
 * storing the first.  A zero in `mask` (when there is one) means "any byte
 * here" — for the one signature that contains an absolute address, which
 * relocation moves.  A site is used only when the count is exactly one: a
 * second candidate is not a tie to break — it means the signature has
 * stopped naming what it says it names. */
static int scan(const unsigned char *sig, const unsigned char *mask, int len,
                unsigned char **first)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)g_mod;
    IMAGE_NT_HEADERS *nt;
    IMAGE_SECTION_HEADER *sec;
    int s, n = 0;

    if (!g_mod || dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    nt = (IMAGE_NT_HEADERS *)((unsigned char *)g_mod + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;
    sec = IMAGE_FIRST_SECTION(nt);
    for (s = 0; s < nt->FileHeader.NumberOfSections; s++) {
        unsigned char *b, *e, *p;
        if (!(sec[s].Characteristics & IMAGE_SCN_MEM_EXECUTE)
            || (int)sec[s].Misc.VirtualSize < len)
            continue;
        b = (unsigned char *)g_mod + sec[s].VirtualAddress;
        e = b + sec[s].Misc.VirtualSize - len;
        for (p = b; p <= e; p++) {
            if (mask) {
                int k;
                for (k = 0; k < len; k++)
                    if (mask[k] && p[k] != sig[k])
                        break;
                if (k != len)
                    continue;
            } else if (memcmp(p, sig, len)) {
                continue;
            }
            if (!n)
                *first = p;
            n++;
        }
    }
    return n;
}

/* Overwrite one byte of the host image. */
static int put(const char *what, unsigned char *at, unsigned char byte)
{
    DWORD old;

    if (!VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        logline("%s: REFUSED — cannot write at %08x (error %lu)", what,
                (unsigned)native_of(at), (unsigned long)GetLastError());
        return 0;
    }
    *at = byte;
    VirtualProtect(at, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    return 1;
}

/* ================================================================= the gate
 *
 * The fix itself.  The face system's modifier lookup creates one record per
 * (age, gender, lod, modifier) and caches it.  Two tests in it single out
 * Baby:
 *
 *      010804e0   CMP EDI,0x5              EDI = the age index; 5 is Baby
 *      010804e3   JZ  010804f2
 *      010804e5   MOV EAX,0x3f800000       every other age defaults to 1.0
 *      010804ea   MOV [ESI+0x30],EAX
 *      010804ed   MOV [ESI+0x34],EAX
 *      010804f0   JMP 010804f8
 *      010804f2   MOV [ESI+0x30],EBX       EBX is zero here — Baby gets 0.0
 *      010804f5   MOV [ESI+0x34],EBX
 *
 *      01080627   CMP EDI,0x5              ...and once the matching
 *      0108062a   JZ  01080644             facemodifier row is in hand,
 *      0108062c   MOV ECX,[EAX]            Baby skips reading its real
 *      ...        CALL [EDX+0x34]          positivescale/negativescale out
 *      01080633   FSTP [ESI+0x30]          of it and keeps the 0.0
 *      ...        CALL [EDX+0x38]
 *      01080641   FSTP [ESI+0x34]
 *
 * A slider drag is stored as a face-DNA record whose handler multiplies its
 * weight by one of those two scales (by the sign of the weight).  At age 5
 * both are 0, so the morph amount is 0 and the slider does nothing.  Face
 * archetypes never touch these fields, which is why archetypes have always
 * reached infants and sliders never have.
 *
 * THE PATCH is one byte, at the SECOND test ("site B"): the `0x05` immediate
 * becomes `0x7f`, an age index that cannot occur, so Baby reads its
 * modifier row's own positive/negative scale like every other age.  Nothing
 * moves and no instruction changes length.  The first test ("site A") is
 * left alone on purpose: opening it would scale Baby by a flat 1.0 for
 * modifiers whose row does not declare Baby at all.  With B alone a modifier
 * with no Baby row still does nothing, and one with a Baby row moves the
 * infant by the row's real scale — measured at the same magnitude the same
 * slider moves a toddler.
 *
 * Site A is still LOCATED: a build is identified by both of a family's
 * signatures matching exactly once each, so an unknown build fails loudly
 * instead of being half-recognised.
 *
 * The Legacy recompile has the same two tests in none of the same bytes
 * (SSE constant-pool floats, the age an argument at [EBP+0xc], the scales at
 * +0x3c/+0x40):
 *
 *      a0cf0d5d   CMP dword ptr [EBP+0xc],0x5      site A
 *      a0cf0d61   JZ  a0cf0d6d
 *      a0cf0d63   MOVSS XMM0,[a0d9c698]            1.0f from the pool
 *      a0cf0d6b   JMP a0cf0d70
 *      a0cf0d6d   XORPS XMM0,XMM0                  Baby gets 0.0
 *      a0cf0d74   MOVSS [EDI+0x3c],XMM0
 *      a0cf0d79   MOVSS [EDI+0x40],XMM0
 *
 *      a0cf0e9b   CMP dword ptr [EBP+0xc],0x5      site B
 *      a0cf0e9f   JZ  a0cf0ebc
 *      a0cf0ea5   CALL EAX  (row vf 0x34)
 *      a0cf0eaa   FSTP [EDI+0x3c]
 *      a0cf0eb4   CALL EAX  (row vf 0x38)
 *      a0cf0eb9   FSTP [EDI+0x40]
 *
 * Its site A carries the 1.0f constant's absolute address, which relocation
 * moves, so that signature masks those four bytes out. */

#define NEVER_AGE  0x7f     /* replaces the 0x05: no age index reaches 127 */

/* --- 2008: cmp edi,5 / jz / mov eax,1.0f ; cmp edi,5 / jz --- */
static const unsigned char S08_A[10] = {
    0x83, 0xff, 0x05, 0x74, 0x0d, 0xb8, 0x00, 0x00, 0x80, 0x3f
};
static const unsigned char S08_B[5] = {
    0x83, 0xff, 0x05, 0x74, 0x18
};

/* --- 2025 Legacy: cmp [ebp+0xc],5 / jz / movss xmm0,[pool] --- */
static const unsigned char S25_A[33] = {
    0x83, 0x7d, 0x0c, 0x05, 0x74, 0x0a, 0xf3, 0x0f, 0x10, 0x05,
    0x00, 0x00, 0x00, 0x00,                          /* the pool address */
    0xeb, 0x03, 0x0f, 0x57, 0xc0, 0x80, 0x7d, 0x1c, 0x00,
    0xf3, 0x0f, 0x11, 0x47, 0x3c, 0xf3, 0x0f, 0x11, 0x47, 0x40
};
static const unsigned char M25_A[33] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};
/* --- 2025 Legacy: cmp [ebp+0xc],5 / jz over both vf 0x34 / vf 0x38 reads --- */
static const unsigned char S25_B[33] = {
    0x83, 0x7d, 0x0c, 0x05, 0x74, 0x1b, 0x8b, 0x09, 0x8b, 0x01,
    0x8b, 0x40, 0x34, 0xff, 0xd0, 0x8b, 0x45, 0xc0, 0xd9, 0x5f,
    0x3c, 0x8b, 0x08, 0x8b, 0x01, 0x8b, 0x40, 0x38, 0xff, 0xd0,
    0xd9, 0x5f, 0x40
};

/* ---- fmage: a face modifier's own age mask --------------------------------
 *
 * Opening the gate lets a modifier's Baby row scale an infant.  Maxis's own
 * face-modifier rows all carry the Baby bit; community sliders declare
 * Toddler..Elder (0x1F) and so have no Baby row to find.  The fix is at the
 * place the engine itself once solved the same problem: the `facemodifier`
 * reader ends with a compatibility fixup for an age added after the sliders
 * were authored —
 *
 *      00ce84f7  8b 07           MOV EAX,[EDI]          EDI = the part
 *      00ce84f9  8b cf           MOV ECX,EDI
 *      00ce84fb  ff 50 38        CALL [EAX+0x38]        getSpecies()
 *      00ce84fe  83 f8 01        CMP EAX,1              human only
 *      00ce8501  75 32           JNZ  (plain epilogue)
 *      00ce8503  8b 17           MOV EDX,[EDI]
 *      00ce8505  8b cf           MOV ECX,EDI
 *      00ce8507  ff 52 4c        CALL [EDX+0x4c]        getAge()
 *      00ce850a  a8 08           TEST AL,0x8            declares Adult?
 *      00ce850c  74 3c           JZ   (plain epilogue)
 *      00ce850e  8b 07 8b cf     ...
 *      00ce8512  ff 50 4c        CALL [EAX+0x4c]        getAge() again
 *      00ce8515  83 c8 40        OR  EAX,0x40           <- + Young Adult
 *      00ce8518  50              PUSH EAX
 *      00ce8519  8b cf           MOV ECX,EDI
 *      00ce851b  e8 ...          CALL 0x00ce1960        setAge()
 *
 * — a human face modifier that works on an adult also works on a young
 * adult, whatever its row says.  The infant is the same argument, so the
 * patch rewrites ONE immediate, 0x40 -> 0x60: a row that declares Adult
 * declares Baby as well, as it is read.  For Maxis rows that is a no-op
 * (they already carry the Baby bit, 0x20); the species test above excludes
 * pet morphs.
 *
 * THE SIGNATURE IS LONG ON PURPOSE.  The 7-byte tail of this fixup also
 * closes other part readers — in the Legacy build the skin/outfit reader —
 * and above all the `facearchetype` reader must never get this patch (every
 * adult archetype would list at Baby).  The anchors below are what keeps the
 * patch on the facemodifier reader alone; do not shorten them. */
#define FMAGE_NEW  0x60     /* replaces the 0x40: Young Adult | Baby       */

#define FIMM_OFF   13           /* the 0x40 of `or eax,0x40`               */
static const unsigned char FSIG[18] = {
    0xa8, 0x08,                             /* test al,0x8              */
    0x74, 0x3c,                             /* jz   <plain epilogue>    */
    0x8b, 0x07,                             /* mov  eax,[edi]           */
    0x8b, 0xcf,                             /* mov  ecx,edi             */
    0xff, 0x50, 0x4c,                       /* call [eax+0x4c]  getAge  */
    0x83, 0xc8, 0x40,                       /* or   eax,0x40            */
    0x50,                                   /* push eax                 */
    0x8b, 0xcf,                             /* mov  ecx,edi             */
    0xe8                                    /* call 0x00ce1960  setAge  */
};

/* The same fixup in the Legacy recompile (patch 8: the facemodifier reader at
 * 0xa0b7f610), now `OR AL,0x40 / MOVZX`.  The 36 bytes from `cmp eax,1` to
 * the setAge opcode occur twice there — the second copy closes the
 * skin/outfit reader — and the nine bytes in front (the species call, as
 * `mov eax,[esi] / mov ecx,esi`; the other copy orders them the other way
 * round) are what make it one hit. */
#define FIMM25_OFF 37           /* the 0x40 of `or al,0x40`                */
static const unsigned char FSIG25[45] = {
    0x8b, 0x06,                             /* mov  eax,[esi]           */
    0x8b, 0xce,                             /* mov  ecx,esi             */
    0x8b, 0x40, 0x38,                       /* mov  eax,[eax+0x38]      */
    0xff, 0xd0,                             /* call eax        species  */
    0x83, 0xf8, 0x01,                       /* cmp  eax,1               */
    0x75, 0x23,                             /* jnz  <epilogue>          */
    0x8b, 0x06, 0x8b, 0xce,                 /* mov eax,[esi]/mov ecx,esi*/
    0x8b, 0x40, 0x4c,                       /* mov  eax,[eax+0x4c]      */
    0xff, 0xd0,                             /* call eax        getAge   */
    0xa8, 0x08,                             /* test al,0x8              */
    0x74, 0x16,                             /* jz   <epilogue>          */
    0x8b, 0x06, 0x8b, 0xce,
    0x8b, 0x40, 0x4c,
    0xff, 0xd0,                             /* call eax        getAge   */
    0x0c, 0x40,                             /* or   al,0x40             */
    0x8b, 0xce,                             /* mov  ecx,esi             */
    0x0f, 0xb6, 0xc0,                       /* movzx eax,al             */
    0x50,                                   /* push eax                 */
    0xe8                                    /* call 0xa0b81770  setAge  */
};

/* The two build families.  Everything that differs between them is here. */
struct profile {
    const char *name;
    const char *what;
    const unsigned char *gate_a, *gate_a_mask;
    int gate_a_len;
    const unsigned char *gate_b;
    int gate_b_len;
    int gate_b_imm;                 /* offset of the 0x05 inside gate_b     */
    const unsigned char *fmage;
    int fmage_len;
    int fmage_imm;                  /* offset of the 0x40 inside fmage      */
};

static const struct profile PROFILES[] = {
    { "2008", "Ultimate Collection / Mansion & Garden era game",
      S08_A, NULL, sizeof S08_A, S08_B, sizeof S08_B, 2,
      FSIG, sizeof FSIG, FIMM_OFF },
    { "legacy", "Legacy Collection 2025 recompile",
      S25_A, M25_A, sizeof S25_A, S25_B, sizeof S25_B, 3,
      FSIG25, sizeof FSIG25, FIMM25_OFF },
};
#define NPROFILES ((int)(sizeof PROFILES / sizeof PROFILES[0]))

static const struct profile *g_profile;     /* the family that matched      */
static unsigned char *g_gate;               /* live address of site B's CMP */

/* Identify the build and locate the gate in one act: the family whose two
 * gate signatures each occur exactly once.  Quiet unless `verbose`, because
 * a DRM-wrapped exe is polled with this every 50 ms until its code shows. */
static int gate_find(int verbose)
{
    int i;

    for (i = 0; i < NPROFILES; i++) {
        const struct profile *pr = &PROFILES[i];
        unsigned char *a = NULL, *b = NULL;
        int na = scan(pr->gate_a, pr->gate_a_mask, pr->gate_a_len, &a);
        int nb = scan(pr->gate_b, NULL, pr->gate_b_len, &b);

        if (na == 1 && nb == 1) {
            g_profile = pr;
            g_gate = b;
            return 1;
        }
        if (verbose)
            logline("gate: build family %s does not match (site A found %d "
                    "times, site B %d; 1 and 1 needed)", pr->name, na, nb);
    }
    return 0;
}

static int arm_gate(void)
{
    unsigned char *imm = g_gate + g_profile->gate_b_imm;

    if (!put("gate", imm, NEVER_AGE))
        return 0;
    logline("gate: armed — %08x  05 -> 7f  (age 5 reads its modifier rows' "
            "own scales)", (unsigned)native_of(imm));
    return 1;
}

static int arm_fmage(void)
{
    unsigned char *at = NULL;
    int n = scan(g_profile->fmage, NULL, g_profile->fmage_len, &at);

    if (n != 1) {
        logline("fmage: REFUSED — the facemodifier age fixup found %d times "
                "in this exe (exactly 1 needed)", n);
        return 0;
    }
    at += g_profile->fmage_imm;
    if (!put("fmage", at, FMAGE_NEW))
        return 0;
    logline("fmage: armed — %08x  40 -> 60  (a face modifier that declares "
            "Adult declares Baby too)", (unsigned)native_of(at));
    return 1;
}

/* ================================================================ the driver */

static const char *g_exename = "";  /* the host exe's base name             */

/* One pass: 0 = the code is not visible yet (poll again), 1 = done, whatever
 * the outcome — every decision is in the log. */
static int attempt(int final)
{
    int gate, fmage;

    if (!g_mod)
        image_init();
    if (!gate_find(final)) {
        if (final)
            logline("no build family matches this exe after %d s — not a "
                    "build this plugin knows, or its code never decrypted. "
                    "NOTHING ARMED.", WAIT_MS / 1000);
        return final;
    }
    logline("build family %s (%s), image at %08x (header says %08x)",
            g_profile->name, g_profile->what, (unsigned)g_base,
            (unsigned)g_image_base);
    gate = arm_gate();
    fmage = arm_fmage();
    logline("SUMMARY  exe=%s build=%s  gate=%s  fmage=%s", g_exename,
            g_profile->name, gate ? "ARMED" : "NOT-ARMED",
            fmage ? "ARMED" : "NOT-ARMED");
    return 1;
}

static DWORD WINAPI worker(LPVOID p)
{
    DWORD t0 = GetTickCount();

    (void)p;
    for (;;) {
        Sleep(POLL_MS);
        if (attempt(0)) {
            logline("armed %lu ms after load", (unsigned long)(GetTickCount() - t0));
            return 0;
        }
        if (GetTickCount() - t0 > WAIT_MS) {
            attempt(1);
            return 0;
        }
    }
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID reserved)
{
    static char exe[MAX_PATH];
    char *dot, *slash;
    FILE *f;

    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(mod);

    /* the log beside the .asi, one launch per file */
    if (GetModuleFileNameA(mod, g_log, sizeof g_log)
        && (dot = strrchr(g_log, '.')) != NULL && strchr(dot, '\\') == NULL)
        strcpy(dot, ".log");
    else
        g_log[0] = 0;
    if (g_log[0] && (f = fopen(g_log, "w")) != NULL)
        fclose(f);

    if (!GetModuleFileNameA(NULL, exe, sizeof exe))
        exe[0] = 0;
    slash = strrchr(exe, '\\');
    g_exename = slash ? slash + 1 : exe;
    logline("--- infantface-game.asi build %s ---", INFANTFACE_BUILD);
    logline("host exe: %s", exe[0] ? exe : "(unknown)");

    /* Body Shop is TS2BodyShop.exe in every edition that ships one; anything
     * else is treated as the game — if it is not The Sims 2 at all, the
     * gate's signatures find nothing and the log says so. */
    if (_strnicmp(g_exename, "TS2BodyShop", 11) == 0) {
        logline("this is Body Shop, which takes infantface-bodyshop.asi "
                "instead of this file. NOTHING ARMED.");
        return TRUE;
    }

    /* Synchronously, under the loader lock: arming is a scan of the image
     * plus VirtualProtect and two one-byte writes — no LoadLibrary, no call
     * into the engine — and this is the earliest point there is.  The thread
     * is only for an exe whose code is not decrypted yet. */
    if (!attempt(0)) {
        logline("no signature visible at load (a DRM-wrapped exe?) — "
                "polling every %d ms for up to %d s", POLL_MS,
                WAIT_MS / 1000);
        CreateThread(NULL, 0, worker, NULL, 0, NULL);
    }
    return TRUE;
}
