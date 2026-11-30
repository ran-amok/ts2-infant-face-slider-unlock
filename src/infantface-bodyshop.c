/* infantface-bodyshop.asi — Body Shop can select, show and edit an infant.
 *
 * WHAT IT FIXES.  The Sims 2 keeps a Sim's facial structure per age, and the
 * slider work done in Create-a-Sim or Body Shop shows at every age except
 * Baby: inside the face system's modifier lookup, two `if (age == 5)` tests
 * force a slider's two scale factors to zero for Baby and for Baby only, so
 * every slider contributes exactly nothing to an infant's face.  This plugin
 * opens that gate — one byte in memory — and makes Body Shop's editor able
 * to select, show and edit the Baby age at all.
 *
 * WHAT IT IS.  A 32-bit DLL with the .asi extension, loaded into Body Shop
 * by an ASI loader (Ultimate ASI Loader); it goes beside TS2BodyShop.exe.
 * It changes nothing on disk: every patch is made in the running process's
 * memory, once, when the DLL is loaded, and is gone when Body Shop quits.
 * There is no configuration and no control channel.
 *
 * The game takes a different file, infantface-game.asi, which carries the
 * gate and nothing of the editor.  Loaded into anything but Body Shop, this
 * one says so in its log and does nothing.
 *
 * WHAT IT PATCHES:
 *
 *   gate       the age-5 test in the modifier lookup (1 byte)
 *   fmage      face-modifier rows that declare Adult also declare Baby as
 *              they are read (1 byte)
 *   models     the editor builds a Baby model beside the six other ages
 *   cycle      the age dial's centre knob rings through seven ages,
 *              Elder -> Baby -> Toddler                          (stock UI)
 *   button     window id 0x300 selects Baby     (Clean UI: its overlay
 *              package draws that button)
 *   camlow     Baby gets a face/body camera of its own
 *   sliders    the Modifiers grid lists each slider once at Baby, community
 *              sliders included
 *   thumbcam   Baby's catalogue tiles are rendered through a camera that can
 *   tilecam    see an infant, of a model that stands on the floor (one
 *   tilepose   feature, three sites)
 *   fitness    an age click landing on Baby clamps the fitness code as
 *              Toddler does
 *   scope      the body-type dial's centre knob toggles whether a face edit
 *              applies to every age and gender (stock) or only to the face
 *              on screen
 *   pad        with scope on, slider handles read centre on arrival at a
 *              face
 *   scopelamp  the knob shows which mode it is in
 *
 * Each feature's mechanism is described where its code is, below.
 *
 * NO ADDRESS IS BAKED IN.  Every patch site is located by a byte signature
 * that must occur exactly once in the executable sections of the host image
 * (two signatures legitimately occur three times, and must occur exactly
 * three times).  A signature that is missing or ambiguous means this is not
 * the Body Shop the signature was read from, and that feature is REFUSED:
 * nothing of it is written, the refusal is a line in the log, and the other
 * features are unaffected.  The gate's two signatures are tried first and
 * are the build identification: if they do not match, nothing is armed.
 *
 * The Body Shop they name is TS2BodyShop.exe 1.17.0.66 (2008), the one the
 * Ultimate Collection and the Mansion & Garden disc both install.  It is
 * linked at 0x00400000 with its relocations stripped, so it can load nowhere
 * else: an address in the log is the address a disassembler shows.
 *
 * EVERYTHING ARMS AT LOAD, in DllMain, before the engine has run a line.
 * That is a requirement, not a convenience: the modifier lookup caches its
 * records per (age, gender, lod, modifier), so a Baby record minted with the
 * gate shut keeps its zeros; the editor builds its model list once; the part
 * catalogue is read once at startup.
 *
 * THE LOG is infantface-bodyshop.log beside the .asi, rewritten at every
 * launch.  Its last line at startup is a SUMMARY of what armed and what was
 * refused.
 *
 * Build: make   (i686-w64-mingw32-gcc; see the Makefile)
 *
 * Addresses in the comments are those of that TS2BodyShop.exe; they document
 * where the signatures land and are never used by the code.
 */
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef INFANTFACE_BUILD
#define INFANTFACE_BUILD "dev"
#endif

/* AGED masks — the engine's age bitmask.  1 Toddler, 2 Child, 4 Teen,
 * 8 Adult, 0x10 Elder, 0x20 Baby, 0x40 Young Adult. */
#define BABY    0x20
#define TODDLER 0x01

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

#define ADDR(p) ((unsigned)(uintptr_t)(p))      /* an address, for the log */

/* ==================================================== the host image, patching */

static HMODULE g_mod;               /* TS2BodyShop.exe                       */

/* Count the occurrences of a byte string across every executable section,
 * storing the first `max` of them. */
static int scan(const unsigned char *sig, int len, unsigned char **out,
                int max)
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
            if (memcmp(p, sig, len))
                continue;
            if (n < max)
                out[n] = p;
            n++;
        }
    }
    return n;
}

/* The one place a site is found: exactly one match, or the feature is
 * refused.  A second candidate is not a tie to break — it means the
 * signature has stopped naming what it says it names. */
static unsigned char *find1(const char *feature, const char *what,
                            const unsigned char *sig, int len)
{
    unsigned char *p = NULL;
    int n = scan(sig, len, &p, 1);

    if (n == 1)
        return p;
    logline("%s: REFUSED — %s found %d times in this exe (exactly 1 needed)",
            feature, what, n);
    return NULL;
}

/* Overwrite bytes of the host image. */
static int put(const char *feature, unsigned char *at, const void *bytes,
               int len)
{
    DWORD old;

    if (!VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &old)) {
        logline("%s: REFUSED — cannot write at %08x (error %lu)", feature,
                ADDR(at), (unsigned long)GetLastError());
        return 0;
    }
    memcpy(at, bytes, len);
    VirtualProtect(at, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, len);
    return 1;
}

/* A code cave: a few executable bytes of our own that a patched site calls
 * or jumps out to, because the fix does not fit in the bytes it replaces. */
static unsigned char *cave(const char *feature, int len)
{
    unsigned char *c = (unsigned char *)VirtualAlloc(
        NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);

    if (!c)
        logline("%s: REFUSED — VirtualAlloc for the cave failed (%lu)",
                feature, (unsigned long)GetLastError());
    return c;
}

/* Emit a rel32 at `c` (inside a cave, i.e. at its final address) that reaches
 * `target`; returns the address after it. */
static unsigned char *rel32(unsigned char *c, const void *target)
{
    *(int32_t *)c = (int32_t)((const unsigned char *)target - (c + 4));
    return c + 4;
}

/* Build `op rel32` (E8 = call, E9 = jmp) in a scratch buffer, for the five
 * bytes that will be written at `site`. */
static void branch5(unsigned char *buf, unsigned char op,
                    const unsigned char *site, const void *target)
{
    buf[0] = op;
    *(int32_t *)(buf + 1) =
        (int32_t)((const unsigned char *)target - (site + 5));
}

/* ================================================================= the gate
 *
 * The fix itself.  The face system's modifier lookup (0x007f6a50) creates one
 * record per (age, gender, lod, modifier) and caches it.  Two tests in it
 * single out Baby:
 *
 *      007f6ca0   CMP EDI,0x5              EDI = the age index; 5 is Baby
 *      007f6ca3   JZ  007f6cb2
 *      007f6ca5   MOV EAX,0x3f800000       every other age defaults to 1.0
 *      007f6caa   MOV [ESI+0x30],EAX
 *      007f6cad   MOV [ESI+0x34],EAX
 *      007f6cb0   JMP 007f6cb8
 *      007f6cb2   MOV [ESI+0x30],EBX       EBX is zero here — Baby gets 0.0
 *      007f6cb5   MOV [ESI+0x34],EBX
 *
 *      007f6de7   CMP EDI,0x5              ...and once the matching
 *      007f6dea   JZ  007f6e04             facemodifier row is in hand,
 *      007f6dec   MOV ECX,[EAX]            Baby skips reading its real
 *      ...        CALL [EDX+0x34]          positivescale/negativescale out
 *      007f6df3   FSTP [ESI+0x30]          of it and keeps the 0.0
 *      ...        CALL [EDX+0x38]
 *      007f6e01   FSTP [ESI+0x34]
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
 * Site A is still LOCATED: this Body Shop is identified by both signatures
 * matching exactly once each, so another build fails loudly instead of being
 * half-recognised. */

#define GATE_IMM   2        /* offset of the 0x05 inside S08_B             */
#define NEVER_AGE  0x7f     /* replaces the 0x05: no age index reaches 127 */

/* cmp edi,5 / jz / mov eax,1.0f ; cmp edi,5 / jz */
static const unsigned char S08_A[10] = {
    0x83, 0xff, 0x05, 0x74, 0x0d, 0xb8, 0x00, 0x00, 0x80, 0x3f
};
static const unsigned char S08_B[5] = {
    0x83, 0xff, 0x05, 0x74, 0x18
};

static unsigned char *g_gate;               /* site B's CMP                 */

/* Identify the build and locate the gate in one act. */
static int gate_find(void)
{
    unsigned char *a = NULL;
    int na = scan(S08_A, sizeof S08_A, &a, 1);
    int nb = scan(S08_B, sizeof S08_B, &g_gate, 1);

    if (na == 1 && nb == 1)
        return 1;
    logline("gate: site A found %d times in this exe, site B %d (1 and 1 "
            "needed)", na, nb);
    return 0;
}

static int arm_gate(void)
{
    unsigned char *imm = g_gate + GATE_IMM, want = NEVER_AGE;

    if (!put("gate", imm, &want, 1))
        return 0;
    logline("gate: armed — %08x  05 -> 7f  (age 5 reads its modifier rows' "
            "own scales)", ADDR(imm));
    return 1;
}

/* ---- fmage: a face modifier's own age mask --------------------------------
 *
 * Opening the gate lets a modifier's Baby row scale an infant.  Maxis's own
 * face-modifier rows all carry the Baby bit; community sliders declare
 * Toddler..Elder (0x1F) and so have no Baby row to find.  The fix is at the
 * place the engine itself once solved the same problem: the `facemodifier`
 * reader (0x00727420) ends with a compatibility fixup for an age added after
 * the sliders were authored —
 *
 *      00727947  8b 07           MOV EAX,[EDI]          EDI = the part
 *      00727949  8b cf           MOV ECX,EDI
 *      0072794b  ff 50 38        CALL [EAX+0x38]        getSpecies()
 *      0072794e  83 f8 01        CMP EAX,1              human only
 *      00727951  75 32           JNZ  (plain epilogue)
 *      00727953  8b 17           MOV EDX,[EDI]
 *      00727955  8b cf           MOV ECX,EDI
 *      00727957  ff 52 4c        CALL [EDX+0x4c]        getAge()
 *      0072795a  a8 08           TEST AL,0x8            declares Adult?
 *      0072795c  74 3c           JZ   (plain epilogue)
 *      0072795e  8b 07 8b cf     ...
 *      00727962  ff 50 4c        CALL [EAX+0x4c]        getAge() again
 *      00727965  83 c8 40        OR  EAX,0x40           <- + Young Adult
 *      00727968  50              PUSH EAX
 *      00727969  8b cf           MOV ECX,EDI
 *      0072796b  e8 ...          CALL 0x00720bd0        setAge()
 *
 * — a human face modifier that works on an adult also works on a young
 * adult, whatever its row says.  The infant is the same argument, so the
 * patch rewrites ONE immediate, 0x40 -> 0x60: a row that declares Adult
 * declares Baby as well, as it is read.  For Maxis rows that is a no-op
 * (they already carry 0x20); the species test above excludes pet morphs.
 *
 * THE SIGNATURE IS LONG ON PURPOSE.  The 7-byte tail of this fixup also
 * closes another part reader (a section reader at 0x007269a0), and above all
 * the `facearchetype` reader must never get this patch (every adult
 * archetype would list at Baby).  The anchors below are what keeps the patch
 * on the facemodifier reader alone; do not shorten them. */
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
    0xe8                                    /* call 0x00720bd0  setAge  */
};

static int arm_fmage(void)
{
    unsigned char *at = find1("fmage", "the facemodifier age fixup", FSIG,
                              sizeof FSIG);
    unsigned char want = 0x40 | BABY;

    if (!at || !put("fmage", at + FIMM_OFF, &want, 1))
        return 0;
    logline("fmage: armed — %08x  40 -> 60  (a face modifier that declares "
            "Adult declares Baby too)", ADDR(at + FIMM_OFF));
    return 1;
}

/* ================================================================ the editor
 *
 * Body Shop will RENDER a Baby happily; what it cannot do is select one.
 * Its age dial spans Toddler..Elder and nothing in the editor has a case for
 * the seventh age.  Each feature below supplies one missing case.
 *
 * Under Smug Tomato's "Body Shop - Clean UI & Widescreen" two things differ
 * and both are chosen by `g_cleanui` (set when his d3d9.dll and
 * BodyShopHack.ini sit beside the exe): the Baby age comes from a real
 * seventh button (`button`) instead of the dial's knob (`cycle`), and Baby's
 * camera numbers are retuned for his framing. */

static int g_cleanui;               /* Clean UI's proxy is installed        */

/* ---- models: a Baby in the editor's model list ----------------------------
 *
 * An age change does not set an age on the edited Sim — it SELECTS one of a
 * set of Sim models built up front, one per (age, gender), by FUN_00468170 at
 * editor-panel init.  The age list is six inline immediates:
 *
 *      004681a9  ...  MOV [EBP-0x24],EBX (=1)   push_back  Toddler
 *      004681bc  ...  MOV [EBP-0x24],EDI (=2)   push_back  Child
 *      004681cb  ...  MOV [EBP-0x24],0x4        push_back  Teen
 *      004681de  ...  MOV [EBP-0x24],0x40       push_back  Young Adult
 *      004681f1  ...  MOV [EBP-0x24],0x8        push_back  Adult
 *      00468204  ...  MOV [EBP-0x24],0x10       push_back  Elder
 *
 * Six ages by two genders is twelve models, none of them a Baby, so a request
 * for age 0x20 searches the list, finds nothing and silently does nothing.
 *
 * A seventh age needs a seventh push_back and the six blocks are packed, so
 * the Elder block becomes a CALL out to a cave holding two relocated copies
 * of itself — the second with its immediate changed to 0x20:
 *
 *      00468204  E8 <rel32 to cave>              (5 bytes)
 *      00468209  90 x14                          (the rest of the Elder block)
 *
 *      cave+0    <the Elder block, rel32 re-based>               push_back 0x10
 *      cave+19   <the same block, immediate 0x10 -> 0x20>        push_back 0x20
 *      cave+38   C3                                              ret
 *
 * The cave is the engine's own 19 bytes twice, so it inherits the frame
 * offsets rather than restating them; EBP is still FUN_00468170's frame
 * because a plain CALL does not touch it, and push_back is __thiscall with
 * RET 4, so the stack is balanced exactly as at the original site.  Baby
 * goes last so the existing six keep their indices.  Result: 14 models.
 *
 * The call's target (push_back) is read back out of the located bytes. */
#define MBLK_LEN  19
#define MBLK_IMM  10            /* the 0x10 immediate                     */
#define MBLK_REL  15            /* the rel32 of `call push_back`          */

static const unsigned char MSIG[MBLK_LEN] = {
    0x8d, 0x45, 0xdc,                       /* lea eax,[ebp-0x24]       */
    0x50,                                   /* push eax                 */
    0x8d, 0x4d, 0xc8,                       /* lea ecx,[ebp-0x38]       */
    0xc7, 0x45, 0xdc, 0x10, 0x00, 0x00, 0x00, /* mov [ebp-0x24],0x10    */
    0xe8, 0x4e, 0xac, 0xfa, 0xff            /* call 0x00412e65          */
};

static int arm_models(void)
{
    unsigned char *at, *cv, *c, *pushback, patch[MBLK_LEN];
    int i;

    if (!(at = find1("models", "the model list's Elder block", MSIG, MBLK_LEN))
        || !(cv = cave("models", MBLK_LEN * 2 + 1)))
        return 0;
    pushback = at + MBLK_REL + 4 + *(int32_t *)(at + MBLK_REL);
    for (i = 0, c = cv; i < 2; i++, c += MBLK_LEN) {
        memcpy(c, at, MBLK_LEN);
        if (i)
            c[MBLK_IMM] = BABY;
        rel32(c + MBLK_REL, pushback);
    }
    *c = 0xc3;                                  /* ret */

    memset(patch, 0x90, MBLK_LEN);
    branch5(patch, 0xe8, at, cv);
    if (!put("models", at, patch, MBLK_LEN))
        return 0;
    logline("models: armed — %08x -> cave %08x (push_back %08x); the editor "
            "builds 14 Sim models", ADDR(at),
            ADDR(cv), ADDR(pushback));
    return 1;
}

/* ---- cycle: the age dial's centre knob (stock UI) --------------------------
 *
 * The six lamps around the age dial's centre are a BUTTON: clicking one
 * advances the Sim to the next age.  The Sim-editor panel's window procedure
 * (0x004150b1) handles ids 0x311..0x316 by reading the current age and
 * picking the next from a decrement ladder with no Baby in it:
 *
 *      00415242  8b 01        MOV EAX,[ECX]        ECX = the Sim model
 *      00415244  ff 50 58     CALL [EAX+0x58]      -> its AGED mask
 *      00415247  48 74 3c     DEC/JZ  -> PUSH 0x2      Toddler   -> Child
 *      0041524a  48 74 27     DEC/JZ  -> PUSH 0x4      Child     -> Teen
 *      0041524d  48 48 ...74  DEC/DEC/JZ -> PUSH 0x40  Teen      -> Young Adult
 *      00415257  83 e8 04 74  SUB 4  /JZ -> PUSH 0x10  Adult     -> Elder
 *      0041525c  83 e8 08 74  SUB 8  /JZ -> PUSH 0x1   Elder     -> Toddler
 *      00415261  6a 08        PUSH 0x8                 anything else -> Adult
 *      ...       the pushed mask is the argument to setAge at 0041527e
 *
 * The patch splices Baby in between Elder and Toddler.  The ladder is packed,
 * so its whole 50 bytes are replaced with a call that returns the next mask:
 *
 *      00415242  E8 <rel32 to cave>      (5)   cave: current age -> next age
 *      00415247  50                      (1)   PUSH EAX — setAge's argument
 *      00415248  EB 2C                   (2)   JMP 0x00415276
 *      0041524a  90 x42                        the rest of the ladder
 *
 * 0x00415276 is the engine's own setAge tail, which five other legs of the
 * same search already jump to.  The cave is a flat run of
 * `cmp eax,<cur> / jne +6 / mov eax,<next> / ret` generated from CYCLE[], so
 * the ring is a table.  Every stock button keeps its meaning; Baby is one
 * more stop on the ring, and needs no UI file. */
static const unsigned char YSIG[50] = {
    0x8b, 0x01,                             /* mov eax,[ecx]            */
    0xff, 0x50, 0x58,                       /* call [eax+0x58]  the age */
    0x48, 0x74, 0x3c,                       /* dec/jz -> push 2         */
    0x48, 0x74, 0x27,                       /* dec/jz -> push 4         */
    0x48, 0x48,                             /* dec/dec                  */
    0x8d, 0x8e, 0x14, 0xff, 0xff, 0xff,     /* lea ecx,[esi-0xec]       */
    0x74, 0x19,                             /* jz     -> push 0x40      */
    0x83, 0xe8, 0x04, 0x74, 0x10,           /* sub 4  / jz -> push 0x10 */
    0x83, 0xe8, 0x08, 0x74, 0x07,           /* sub 8  / jz -> push 1    */
    0x6a, 0x08,                             /* push 8      the default  */
    0x83, 0xe8, 0x30,                       /* sub eax,0x30   dead      */
    0xeb, 0x14,                             /* jmp 0041527c             */
    0x6a, 0x01, 0xeb, 0x10,                 /* push 1  / jmp            */
    0x6a, 0x10, 0xeb, 0x0c,                 /* push 0x10 / jmp          */
    0x6a, 0x40, 0xeb, 0x08                  /* push 0x40 / jmp          */
};

/* The ring, current AGED mask -> next.  Anything not listed falls to
 * CYCLE_DEFAULT, which is what the stock ladder does too. */
static const unsigned char CYCLE[][2] = {
    { 0x01, 0x02 },     /* Toddler     -> Child        */
    { 0x02, 0x04 },     /* Child       -> Teen         */
    { 0x04, 0x40 },     /* Teen        -> Young Adult  */
    { 0x40, 0x08 },     /* Young Adult -> Adult        */
    { 0x08, 0x10 },     /* Adult       -> Elder        */
    { 0x10, 0x20 },     /* Elder       -> BABY         */
    { 0x20, 0x01 }      /* BABY        -> Toddler      */
};
#define CYCLE_N       (int)(sizeof(CYCLE) / sizeof(CYCLE[0]))
#define CYCLE_DEFAULT 0x08
/* per entry: cmp eax,imm32 (5) + jne +6 (2) + mov eax,imm32 (5) + ret (1) */
#define YCAVE_LEN     (2 + 3 + CYCLE_N * 13 + 6)

/* ...and the lamp that keeps the knob clickable at Baby.  The knob is six
 * stacked indicator windows, 0x311..0x316, of which the dial refresh
 * (0x004169be) shows exactly the one matching the current age:
 *
 *      00416a47  ff 50 58        CALL [EAX+0x58]        the age
 *      00416a4a  8b e8           MOV EBP,EAX
 *      00416a4c  83 fd 01        CMP EBP,0x1            <- Toddler
 *      00416a4f  53              PUSH EBX
 *      00416a50  0f 94 44 24 18  SETZ [ESP+0x18]        ...the visible flag
 *
 * At Baby none of the six matches, the knob goes dark — and a dark knob has
 * no window under the cursor, so the ring could reach Baby but not leave it.
 * `TEST AL,0x21` is true for exactly the masks 1 and 0x20, so the Toddler
 * lamp (a crawling infant, as it happens) is shown for Toddler OR Baby:
 *
 *      00416a4c  a8 21           TEST AL,0x21
 *      00416a4e  90              NOP
 *      00416a4f  53              PUSH EBX
 *      00416a50  0f 95 44 24 18  SETNZ [ESP+0x18]       94 -> 95
 *
 * The click handler reads the age from the model, not from the window, so
 * the Toddler lamp clicked at Baby rings Baby -> Toddler correctly. */
static const unsigned char ISIG[18] = {
    0x83, 0xfd, 0x01,                       /* cmp ebp,1                */
    0x53,                                   /* push ebx                 */
    0x0f, 0x94, 0x44, 0x24, 0x18,           /* setz [esp+0x18]          */
    0xff, 0x74, 0x24, 0x18,                 /* push [esp+0x18]          */
    0x68, 0x11, 0x03, 0x00, 0x00            /* push 0x311               */
};
static const unsigned char IPATCH[9] = {
    0xa8, 0x21,                             /* test al,0x21             */
    0x90,                                   /* nop                      */
    0x53,                                   /* push ebx                 */
    0x0f, 0x95, 0x44, 0x24, 0x18            /* setnz [esp+0x18]         */
};

static int arm_cycle(void)
{
    unsigned char *at, *lamp, *cv, *c, patch[sizeof YSIG];
    int i;

    if (!(at = find1("cycle", "the next-age ladder", YSIG, sizeof YSIG))
        || !(lamp = find1("cycle", "the Toddler lamp test", ISIG, sizeof ISIG))
        || !(cv = cave("cycle", YCAVE_LEN)))
        return 0;
    c = cv;
    *c++ = 0x8b; *c++ = 0x01;                       /* mov eax,[ecx]        */
    *c++ = 0xff; *c++ = 0x50; *c++ = 0x58;          /* call [eax+0x58]      */
    for (i = 0; i < CYCLE_N; i++) {
        *c++ = 0x3d;                                /* cmp eax,imm32        */
        *(uint32_t *)c = CYCLE[i][0]; c += 4;
        *c++ = 0x75; *c++ = 0x06;                   /* jne +6               */
        *c++ = 0xb8;                                /* mov eax,imm32        */
        *(uint32_t *)c = CYCLE[i][1]; c += 4;
        *c++ = 0xc3;                                /* ret                  */
    }
    *c++ = 0xb8;                                    /* mov eax,default      */
    *(uint32_t *)c = CYCLE_DEFAULT; c += 4;
    *c++ = 0xc3;                                    /* ret                  */

    memset(patch, 0x90, sizeof patch);
    branch5(patch, 0xe8, at, cv);                   /* call cave            */
    patch[5] = 0x50;                                /* push eax             */
    patch[6] = 0xeb;                                /* jmp +0x2c -> 415276  */
    patch[7] = 0x2c;
    if (!put("cycle", at, patch, sizeof patch))
        return 0;
    /* the ring works without the lamp; a failure here is logged by put() */
    put("cycle", lamp, IPATCH, sizeof IPATCH);
    logline("cycle: armed — ladder %08x -> cave %08x, lamp %08x; the age "
            "knob rings Elder -> Baby -> Toddler", ADDR(at),
            ADDR(cv), ADDR(lamp));
    return 1;
}

/* ---- button: a seventh age button (Clean UI) -------------------------------
 *
 * The panel's window procedure turns an age-button click into an AGED mask:
 * an ordered CMP/JZ search over window ids 0x301..0x306 that ends in one of
 * six `PUSH <mask>` and the shared setAge tail.  The Toddler leg is the last
 * comparison and occupies a closed 19-byte block that nothing branches into:
 *
 *      00415127   81 fa 01 03 00 00   CMP EDX,0x301
 *      0041512d   0f 85 78 01 00 00   JNZ 0x004152ab      (the not-mine exit)
 *      00415133   6a 01               PUSH 0x1
 *      00415135   e9 3c 01 00 00      JMP 0x00415276      (the setAge tail)
 *
 * Control reaching it already knows 0x212 < id < 0x302, so ids up to 0x300
 * are dead ones that fall out the exit.  The block is rewritten so that id
 * 0x300 means Baby and 0x301 still means Toddler:
 *
 *      00415127   81 ea 00 03 00 00   SUB EDX,0x300
 *      0041512d   74 07               JZ  0x00415136
 *      0041512f   4a                  DEC EDX
 *      00415130   75 2f               JNZ 0x00415161   (-> the exit)
 *      00415132   6a 01               PUSH 0x1         Toddler
 *      00415134   eb 61               JMP 0x00415197   (-> the tail)
 *      00415136   6a 20               PUSH 0x20        Baby
 *      00415138   eb 5d               JMP 0x00415197   (-> the tail)
 *
 * Exactly 19 bytes.  Both short jumps land on existing JMPs the original code
 * already uses for those two destinations, so nothing moves.  Without a UI
 * file that carries a button with id 0x300 the patch is inert — which is why
 * the stock UI gets `cycle` instead: Clean UI's knob is not the six-lamp
 * button, and the overlay package gives it a real Baby button. */
static const unsigned char BSIG[19] = {
    0x81, 0xfa, 0x01, 0x03, 0x00, 0x00,     /* cmp edx,0x301            */
    0x0f, 0x85, 0x78, 0x01, 0x00, 0x00,     /* jnz 0x4152ab             */
    0x6a, 0x01,                             /* push 1                   */
    0xe9, 0x3c, 0x01, 0x00, 0x00            /* jmp 0x415276             */
};
static const unsigned char BPATCH[19] = {
    0x81, 0xea, 0x00, 0x03, 0x00, 0x00,     /* sub edx,0x300            */
    0x74, 0x07,                             /* jz  +7   -> push 0x20    */
    0x4a,                                   /* dec edx                  */
    0x75, 0x2f,                             /* jnz +0x2f -> 0x415161    */
    0x6a, 0x01,                             /* push 1                   */
    0xeb, 0x61,                             /* jmp +0x61 -> 0x415197    */
    0x6a, 0x20,                             /* push 0x20                */
    0xeb, 0x5d                              /* jmp +0x5d -> 0x415197    */
};

static int arm_button(void)
{
    unsigned char *at = find1("button", "the Toddler button's dispatch block",
                              BSIG, sizeof BSIG);

    if (!at || !put("button", at, BPATCH, sizeof BPATCH))
        return 0;
    logline("button: armed — %08x; window id 0x300 selects Baby",
            ADDR(at));
    return 1;
}

/* ---- camlow: a camera of Baby's own ----------------------------------------
 *
 * The editor's camera is a named scene node, "camera_<age>_<head|body>", and
 * there is no baby node: the age word comes from a ladder in which Baby falls
 * through to "child_", whose camera stands well above an infant.  The face
 * view is empty.
 *
 * Each node is only a translation and a rotation, the rotation is the same
 * for every age, and FUN_0041a547 ("point the face camera at this age") ends
 * by reading the chosen node's transform into a stack buffer and handing
 * that buffer to the camera:
 *
 *      0041a78a  8b 10                 MOV EDX,[EAX]         the node
 *      0041a78c  8d 8d 30 ff ff ff     LEA ECX,[EBP-0xd0]    the out buffer
 *      0041a792  51                    PUSH ECX
 *      0041a793  8b c8                 MOV ECX,EAX
 *      0041a795  ff 92 d8 00 00 00     CALL [EDX+0xd8]       node -> buffer
 *      0041a79b  8b 9b a0 00 00 00     MOV EBX,[EBX+0xa0]    <- the six bytes
 *      0041a7a1  8b 03                 MOV EAX,[EBX]
 *      0041a7a3  8d 8d 30 ff ff ff     LEA ECX,[EBP-0xd0]    the same buffer
 *      0041a7a9  51                    PUSH ECX
 *      0041a7aa  8b cb                 MOV ECX,EBX
 *      0041a7ac  ff 90 fc 00 00 00     CALL [EAX+0xfc]       buffer -> camera
 *
 * Between the two calls the whole transform — seven floats, `x y z` then a
 * quaternion — sits in one buffer.  The six bytes at 0x0041a79b become a CALL
 * to a cave that hands the age, the part and the buffer to cam_fixup(), then
 * replays the displaced instruction:
 *
 *      cave+0   50 51 52              push eax/ecx/edx      (all three dead)
 *      cave+3   8d 85 <disp32>        lea eax,[ebp-0xd0]    disp copied from
 *                                                           the engine's LEA
 *      cave+9   50 / ff 75 10 / ff 75 08    buffer, part, age
 *      cave+16  e8 <rel32>            call cam_fixup        __cdecl
 *      cave+21  83 c4 0c              add esp,0xc
 *      cave+24  5a 59 58              pop edx/ecx/eax
 *      cave+27  8b 9b a0 00 00 00     the displaced instruction, verbatim
 *      cave+33  c3                    ret
 *
 * EBP is FUN_0041a547's own frame, and EBX is callee-saved across the C
 * call, which is why the displaced instruction can run after it.
 *
 * cam_fixup overwrites the three translation floats for Baby and leaves every
 * other age alone.  The engine picks the head camera when 0 < part < 3 or
 * part == 0x20 and the body camera otherwise; cam_fixup reads the same
 * argument.  x and y are the camera's ground position, z its height:
 *
 *      stock UI   head 0.550 0.550 0.485    body 1.150 1.150 0.380
 *      Clean UI   head 0.520 0.580 0.352    body 1.083 1.123 0.386
 *
 * For comparison the toddler nodes are head 0.820 0.820 0.700 and body
 * 1.700 1.700 0.620.  The stock triples were tuned on screen until an
 * infant's head sat where a toddler's sits under the toddler camera.  The
 * Clean UI triples differ — and are deliberately off the x == y diagonal —
 * because its d3d9 proxy adds per-age offsets to the position the engine
 * just wrote, and Baby falls to its default (Adult) section: a constant
 * (0.329, 0.150, 0.511).  They were solved against the Toddler face and body
 * views until both Baby views landed on the toddler reference within 4 px. */
#define QPAT_LEN   6            /* the displaced MOV EBX,[EBX+0xa0]         */
#define QDISP     10            /* offset of the LEA's disp32 inside QSIG   */
#define QCAVE_LEN 34

static const unsigned char QSIG[23] = {
    0x8b, 0x9b, 0xa0, 0x00, 0x00, 0x00,     /* mov ebx,[ebx+0xa0]       */
    0x8b, 0x03,                             /* mov eax,[ebx]            */
    0x8d, 0x8d, 0x30, 0xff, 0xff, 0xff,     /* lea ecx,[ebp-0xd0]       */
    0x51,                                   /* push ecx                 */
    0x8b, 0xcb,                             /* mov ecx,ebx              */
    0xff, 0x90, 0xfc, 0x00, 0x00, 0x00      /* call [eax+0xfc]          */
};

static const float CAM_STOCK[2][3] = {
    { 0.550f, 0.550f, 0.485f },             /* head */
    { 1.150f, 1.150f, 0.380f }              /* body */
};
static const float CAM_CLEAN[2][3] = {
    { 0.520f, 0.580f, 0.352f },
    { 1.083f, 1.123f, 0.386f }
};

static void __cdecl cam_fixup(uint32_t age, int32_t part, float *buf)
{
    int head = (part > 0 && (part < 3 || part == 0x20));
    const float *want = (g_cleanui ? CAM_CLEAN : CAM_STOCK)[head ? 0 : 1];

    if (age != BABY)
        return;
    buf[0] = want[0];
    buf[1] = want[1];
    buf[2] = want[2];
}

static int arm_camlow(void)
{
    unsigned char *at, *cv, *c, patch[QPAT_LEN];

    if (!(at = find1("camlow", "the face camera's transform pair", QSIG,
                     sizeof QSIG))
        || !(cv = cave("camlow", QCAVE_LEN)))
        return 0;
    c = cv;
    *c++ = 0x50; *c++ = 0x51; *c++ = 0x52;              /* push eax/ecx/edx     */
    *c++ = 0x8d; *c++ = 0x85;                           /* lea eax,[ebp+disp32] */
    *(int32_t *)c = *(int32_t *)(at + QDISP); c += 4;
    *c++ = 0x50;                                        /* push eax   buffer    */
    *c++ = 0xff; *c++ = 0x75; *c++ = 0x10;              /* push [ebp+0x10] part */
    *c++ = 0xff; *c++ = 0x75; *c++ = 0x08;              /* push [ebp+0x8]  age  */
    *c++ = 0xe8;                                        /* call cam_fixup       */
    c = rel32(c, (void *)cam_fixup);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x0c;              /* add esp,0xc          */
    *c++ = 0x5a; *c++ = 0x59; *c++ = 0x58;              /* pop edx/ecx/eax      */
    memcpy(c, QSIG, QPAT_LEN); c += QPAT_LEN;           /* the displaced MOV    */
    *c++ = 0xc3;                                        /* ret                  */

    branch5(patch, 0xe8, at, cv);                       /* call cave            */
    patch[5] = 0x90;                                    /* nop                  */
    if (!put("camlow", at, patch, QPAT_LEN))
        return 0;
    logline("camlow: armed — %08x -> cave %08x -> %08x; Baby's camera uses "
            "the %s triples", ADDR(at), ADDR(cv),
            ADDR(cam_fixup), g_cleanui ? "Clean UI" : "stock UI");
    return 1;
}

/* ---- sliders: the Modifiers grid's list at Baby ----------------------------
 *
 * Maxis ships a slider family as up to four `facemodifier` rows, one per age
 * tier, and every one of them carries the Baby bit; every community slider
 * declares 0x1F and carries none.  So at Baby the Modifiers grid, asking the
 * part catalogue for age 0x20, draws each stock slider up to four times and
 * no community slider at all.
 *
 * The grid is repopulated (FUN_00476105) through a filter object whose
 * predicate is `(filter.age & part.age) == filter.age`, with filter.age
 * (+0x1c) copied from the edited Sim's own AGED mask.  Ask for Toddler's
 * 0x01 instead and the grid lists what a Toddler lists: one row per stock
 * family (each has exactly one 0x01 row) and every community slider.
 *
 * The substitution is made in THIS filter class only.  The obvious place,
 * the age-index -> mask helper, also serves the archetype lookups, which
 * genuinely need 0x20; and this filter's near-twin one instruction later
 * (0x00430691) is the Faces tab's filter and must not be patched for the
 * same reason.  The ctor patched here, 0x0043066b, is the only writer of its
 * vptr and the Modifiers repopulate is its only caller.
 *
 * The fix does not fit in the ctor, so its six-byte tail becomes a jump:
 *
 *      0043068b   E9 <rel32 to cave>      (5)   was MOV EAX,ESI / POP ESI /
 *      00430690   90                      (1)       RET 8
 *      cave+0     56            PUSH ESI              the filter
 *      cave+1     E8 <rel32>    CALL slider_fixup
 *      cave+6     83 C4 04      ADD ESP,4
 *      cave+9     8B C6 5E C2 08 00   the tail, verbatim
 *
 * ESI is the filter under construction and the ctor's own return value; the
 * C callee preserves it.  This changes the grid's LIST and nothing else:
 * applying a slider goes through the modifier lookup, which does its own
 * query with the real 0x20. */
#define SBLK_TAIL  20           /* offset of `mov eax,esi / pop esi / ret 8` */
#define STAIL_LEN   6
#define SCAVE_LEN  16
#define SFLD_AGE  0x1c          /* the filter's captured AGED mask          */

static const unsigned char SSIG[26] = {
    0x8b, 0x44, 0x24, 0x0c,                 /* mov eax,[esp+0xc]        */
    0x89, 0x46, 0x50,                       /* mov [esi+0x50],eax  region */
    0xc7, 0x06, 0x40, 0x8a, 0xa7, 0x00,     /* mov [esi],0xa78a40       */
    0xc7, 0x46, 0x4c, 0x63, 0x00, 0x00, 0x00, /* mov [esi+0x4c],0x63    */
    0x8b, 0xc6,                             /* mov eax,esi              */
    0x5e,                                   /* pop esi                  */
    0xc2, 0x08, 0x00                        /* ret 8                    */
};

static void __cdecl slider_fixup(unsigned char *filter)
{
    uint32_t *age = (uint32_t *)(filter + SFLD_AGE);

    if (*age == BABY)
        *age = TODDLER;
}

static int arm_sliders(void)
{
    unsigned char *at, *cv, *c, patch[STAIL_LEN];

    if (!(at = find1("sliders", "the modifier-grid filter ctor", SSIG,
                     sizeof SSIG))
        || !(cv = cave("sliders", SCAVE_LEN)))
        return 0;
    at += SBLK_TAIL;
    c = cv;
    *c++ = 0x56;                                        /* push esi           */
    *c++ = 0xe8;                                        /* call slider_fixup  */
    c = rel32(c, (void *)slider_fixup);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x04;              /* add esp,4          */
    memcpy(c, SSIG + SBLK_TAIL, STAIL_LEN);             /* mov eax,esi/pop/ret */

    branch5(patch, 0xe9, at, cv);                       /* jmp cave           */
    patch[5] = 0x90;                                    /* nop                */
    if (!put("sliders", at, patch, STAIL_LEN))
        return 0;
    logline("sliders: armed — %08x -> cave %08x -> %08x; at Baby the "
            "Modifiers grid lists what Toddler lists", ADDR(at),
            ADDR(cv), ADDR(slider_fixup));
    return 1;
}

/* ---- fitness: the age click's fitness clamp --------------------------------
 *
 * After an age click has switched the editor to the target model, it reads
 * the model's fitness code and clamps it: a Toddler forces codes 0x200 / 0x8
 * / 0x20 to 1, a Child forces 0x200 to 1, other ages pass it through.  Baby
 * is in neither test:
 *
 *      004657c6  ff 50 58        CALL [EAX+0x58]      getAge -> AGED mask
 *      004657c9  83 f8 01        CMP  EAX,0x1         Toddler?
 *      004657cc  75 12           JNZ  004657e0        no -> the Child test
 *      004657ce  81 fb 00 02 00 00  CMP EBX,0x200     the Toddler clamp set
 *      ...
 *
 * Same idiom as the knob lamp: `CMP EAX,0x1 / JNZ` becomes
 * `TEST AL,0x21 / JZ / NOP`, true for exactly masks 0x01 and 0x20, so Baby
 * takes the Toddler branch.  Five bytes in place; the JZ's rel8 grows to
 * 0x13 because the jump sits one byte earlier, same target. */
#define ZPAT_OFF   3            /* the CMP EAX,0x1 inside ZSIG              */

static const unsigned char ZSIG[26] = {
    0xff, 0x50, 0x58,                       /* call [eax+0x58]  getAge  */
    0x83, 0xf8, 0x01,                       /* cmp  eax,0x1     Toddler */
    0x75, 0x12,                             /* jnz  <the Child test>    */
    0x81, 0xfb, 0x00, 0x02, 0x00, 0x00,     /* cmp  ebx,0x200           */
    0x74, 0x1e,                             /* jz   <force to 1>        */
    0x83, 0xfb, 0x08,                       /* cmp  ebx,0x8             */
    0x74, 0x19,                             /* jz   <force to 1>        */
    0x83, 0xfb, 0x20,                       /* cmp  ebx,0x20            */
    0xeb, 0x12                              /* jmp  <the shared jnz>    */
};
static const unsigned char ZPATCH[5] = {
    0xa8, 0x21,                             /* test al,0x21  Toddler|Baby */
    0x74, 0x13,                             /* jz   <the Child test>    */
    0x90                                    /* nop                      */
};

static int arm_fitness(void)
{
    unsigned char *at = find1("fitness", "the age click's fitness clamp",
                              ZSIG, sizeof ZSIG);

    if (!at || !put("fitness", at + ZPAT_OFF, ZPATCH, sizeof ZPATCH))
        return 0;
    logline("fitness: armed — %08x; Baby clamps as Toddler does",
            ADDR(at + ZPAT_OFF));
    return 1;
}

/* ---- thumbcam / tilecam / tilepose: Baby's catalogue tiles -----------------
 *
 * Every tile in the catalogue grids is a picture the engine RENDERS: it
 * builds a throwaway Sim model of the edited Sim's age, applies the candidate
 * part, poses it, and points a camera named
 * "camera_thumbnail_<age word>_<category>" at it.  Three things go wrong at
 * Baby, and the three patches are one feature — arm fewer and the tiles are
 * still wrong.  (The tiles also need Baby rows for the mannequin skintone
 * the tile model wears, which stock game data lacks; that is a package, not
 * something this file can patch.)
 *
 * THUMBCAM — the camera's age word.  It comes from a four-way ladder that
 * tests AGED 1 / 2 / 4 and calls everything else "adult", so a Baby's head
 * crops are framed by the adult camera and come back empty.  The ladder
 * occurs three times, once per thumbnail-generator class, byte-identical:
 *
 *      c6 45 fc 02     MOV byte [EBP-4],2       the exception-state marker
 *      ff 50 58        CALL [EAX+0x58]          the model's AGED getter
 *      48 74 1f        DEC EAX / JZ -> "toddler"
 *
 * The first seven bytes become a CALL to a shared cave that does the same
 * two things and passes the mask through thumb_fixup(), which answers
 * Toddler for Baby:
 *
 *      cave+0   c6 45 fc 02        the displaced marker, verbatim
 *      cave+4   ff 50 58           the displaced virtual call
 *      cave+7   50                 push eax   the AGED mask
 *      cave+8   e8 <rel32>         call thumb_fixup     __cdecl
 *      cave+13  83 c4 04           add esp,4
 *      cave+16  c3                 ret
 *
 * ECX is dead after the ladder and DEC EAX at the return site sets its own
 * flags, so the cave owes the site nothing but EAX.  thumb_fixup also leaves
 * a flag — THIS RENDER IS OF A BABY — for tilecam, a few calls later in the
 * same render. */
#define TPAT_LEN   7
#define TCAVE_LEN 17
#define TSITES     3

static const unsigned char TSIG[10] = {
    0xc6, 0x45, 0xfc, 0x02,                 /* mov byte [ebp-4],2       */
    0xff, 0x50, 0x58,                       /* call [eax+0x58]  the age */
    0x48,                                   /* dec eax                  */
    0x74, 0x1f                              /* jz -> push "toddler"     */
};

static int g_tileflag;              /* set by thumb_fixup, used by tile_fixup */

static uint32_t __cdecl thumb_fixup(uint32_t age)
{
    g_tileflag = (age == BABY);
    return age == BABY ? TODDLER : age;
}

static int arm_thumbcam(void)
{
    unsigned char *at[TSITES], *cv, *c, patch[TPAT_LEN];
    int i, n = scan(TSIG, sizeof TSIG, at, TSITES);

    if (n != TSITES) {
        logline("thumbcam: REFUSED — the thumbnail camera ladder found %d "
                "times in this exe (exactly %d needed)", n, TSITES);
        return 0;
    }
    if (!(cv = cave("thumbcam", TCAVE_LEN)))
        return 0;
    c = cv;
    memcpy(c, TSIG, 7); c += 7;                 /* the displaced marker and
                                                 * call [eax+0x58], the age  */
    *c++ = 0x50;                                /* push eax   the AGED mask  */
    *c++ = 0xe8;                                /* call thumb_fixup          */
    c = rel32(c, (void *)thumb_fixup);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x04;      /* add esp,4                 */
    *c++ = 0xc3;                                /* ret                       */

    patch[5] = 0x90;
    patch[6] = 0x90;
    for (i = 0; i < TSITES; i++) {
        branch5(patch, 0xe8, at[i], cv);        /* call cave                 */
        if (!put("thumbcam", at[i], patch, TPAT_LEN))
            return 0;
    }
    logline("thumbcam: armed — %08x %08x %08x -> cave %08x -> %08x; Baby "
            "tiles use the toddler cameras", ADDR(at[0]),
            ADDR(at[1]), ADDR(at[2]),
            ADDR(cv), ADDR(thumb_fixup));
    return 1;
}

/* TILECAM — where that camera points.  The toddler head crops are built
 * around a toddler's head height (about 0.70); an infant's head is lower and
 * smaller, so the borrowed camera still misses.  The thumbnail render
 * (FUN_00432412) ends with camlow's idiom exactly — the chosen camera node's
 * transform read into a stack buffer, the buffer handed to the camera:
 *
 *      004327ba  8b 01                 MOV EAX,[ECX]         the node's vptr
 *      004327bc  52                    PUSH EDX              the out buffer
 *      004327bd  ff 90 d8 00 00 00     CALL [EAX+0xd8]       node -> buffer
 *      004327c3  50                    PUSH EAX              <- the nine bytes
 *      004327c4  8b ce                 MOV ECX,ESI              the detour takes
 *      004327c6  ff 97 fc 00 00 00     CALL [EDI+0xfc]       buffer -> camera
 *
 * The nine bytes become `call cave` + four NOPs, and the cave replays them:
 *
 *      cave+0   50 51 52          push eax/ecx/edx    (eax is the buffer)
 *      cave+3   50                push eax
 *      cave+4   e8 <rel32>        call tile_fixup     __cdecl(buf)
 *      cave+9   83 c4 04          add esp,4
 *      cave+12  5a 59 58          pop edx/ecx/eax
 *      cave+15  50 8b ce ff 97 fc 00 00 00   the displaced three, verbatim
 *      cave+24  c3                ret
 *
 * One function renders every thumbnail in the application, so tile_fixup
 * acts only when thumb_fixup has just flagged a Baby render (and clears the
 * flag), and then only on a FACE crop.  What tells a face crop from the rest
 * is the camera itself: every toddler face crop stands 0.18 to 0.44 out from
 * the model, the clothing crops 0.61 to 1.14, and the full-Sim portrait
 * camera 1.42 — so the test is `hypot(x, y) < 0.5`, whoever asked.  A face
 * crop is rescaled rather than replaced, so every category keeps its own
 * offset from the head:
 *
 *      x' = x * k        y' = y * k        z' = zbaby + (z - zref) * k
 *
 * with zref 0.700 the toddler head height the stock nodes are built around,
 * zbaby 0.560 where the posed Baby model's head is, and k 0.740 the distance
 * scale for the smaller head — solved from a pixel comparison of Baby tiles
 * against the stock toddler tiles (head size and height parity).  The
 * numbers assume the STANDING model that tilepose produces; clothing crops
 * need no correction once it stands. */
#define RPAT_OFF  16            /* the displaced PUSH EAX within RSIG       */
#define RPAT_LEN   9
#define RCAVE_LEN 26

static const unsigned char RSIG[25] = {
    0x8b, 0x38,                             /* mov edi,[eax]            */
    0x8d, 0x55, 0xa8,                       /* lea edx,[ebp-0x58]       */
    0x8b, 0xf0,                             /* mov esi,eax              */
    0x8b, 0x01,                             /* mov eax,[ecx]            */
    0x52,                                   /* push edx                 */
    0xff, 0x90, 0xd8, 0x00, 0x00, 0x00,     /* call [eax+0xd8]  node    */
    0x50,                                   /* push eax   <- the nine   */
    0x8b, 0xce,                             /* mov ecx,esi              */
    0xff, 0x97, 0xfc, 0x00, 0x00, 0x00      /* call [edi+0xfc]  camera  */
};

/* ...and two same-name skips above the render, patched WITH tilecam.  The
 * render's one caller (0x0041401c) compares the requested camera NAME with
 * the active camera object's own and runs the whole setup — the render
 * function included — only when they differ.  Stock, that cache is sound:
 * same name, same transform.  With thumbcam armed the name no longer encodes
 * the age (Baby borrows the toddler word), so a Baby page would leave its
 * re-aimed transform in the camera object for the next Toddler page to
 * inherit, and the reverse.  The 6-byte JZ past the setup is NOPped: the
 * camera is re-read from its node on every render and tile_fixup decides
 * per render. */
#define NPAT_OFF 16             /* the JZ within NSIG                       */
#define NPAT_LEN  6

static const unsigned char NSIG[22] = {
    0xff, 0x50, 0x14,                       /* call [eax+0x14]  its name */
    0x50,                                   /* push eax                 */
    0xff, 0x75, 0x08,                       /* push [ebp+8]  requested  */
    0xe8, 0x57, 0xa7, 0x58, 0x00,           /* call __stricmp           */
    0x85, 0xc0,                             /* test eax,eax             */
    0x59, 0x59,                             /* pop ecx / pop ecx        */
    0x0f, 0x84, 0x8d, 0x00, 0x00, 0x00      /* jz -> skip the setup     */
};

/* The generators reach that caller through a "set scene + camera pair"
 * method (0x00413e8a) which makes the SAME name test first and on a match
 * never calls it at all; its 2-byte JZ at 0x00413fea goes too, or the NOP
 * above never gets a chance. */
#define N2PAT_OFF 21            /* the 2-byte JZ within NSIG2               */
#define N2PAT_LEN  2

static const unsigned char NSIG2[23] = {
    0x8d, 0x4e, 0x20,                       /* lea ecx,[esi+0x20] camera */
    0x8b, 0x01,                             /* mov eax,[ecx]            */
    0xff, 0x50, 0x14,                       /* call [eax+0x14] its name */
    0x50,                                   /* push eax                 */
    0xff, 0x75, 0x0c,                       /* push [ebp+0xc] requested */
    0xe8, 0xc8, 0xa7, 0x58, 0x00,           /* call __stricmp           */
    0x85, 0xc0,                             /* test eax,eax             */
    0x59, 0x59,                             /* pop ecx / pop ecx        */
    0x74, 0x0d                              /* jz -> never call vf+0x10 */
};

static const float TILE_RMAX  = 0.500f;     /* nearer than this: a face crop */
static const float TILE_K     = 0.740f;
static const float TILE_ZBABY = 0.560f;
static const float TILE_ZREF  = 0.700f;

static void __cdecl tile_fixup(float *t)
{
    int baby = g_tileflag;
    float r = sqrtf(t[0] * t[0] + t[1] * t[1]);

    g_tileflag = 0;
    if (!baby || !(r < TILE_RMAX))
        return;
    t[0] *= TILE_K;
    t[1] *= TILE_K;
    t[2] = TILE_ZBABY + (t[2] - TILE_ZREF) * TILE_K;
}

static int arm_tilecam(void)
{
    unsigned char *at, *skip, *skip2, *cv, *c;
    unsigned char patch[RPAT_LEN], nops[NPAT_LEN];

    if (!(at = find1("tilecam", "the tile render's transform pair", RSIG,
                     sizeof RSIG))
        || !(skip = find1("tilecam", "the render's same-name skip", NSIG,
                          sizeof NSIG))
        || !(skip2 = find1("tilecam", "the pair-setter's same-name skip",
                           NSIG2, sizeof NSIG2))
        || !(cv = cave("tilecam", RCAVE_LEN)))
        return 0;
    at += RPAT_OFF;
    skip += NPAT_OFF;
    skip2 += N2PAT_OFF;
    c = cv;
    *c++ = 0x50; *c++ = 0x51; *c++ = 0x52;              /* push eax/ecx/edx   */
    *c++ = 0x50;                                        /* push eax  buffer   */
    *c++ = 0xe8;                                        /* call tile_fixup    */
    c = rel32(c, (void *)tile_fixup);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x04;              /* add esp,4          */
    *c++ = 0x5a; *c++ = 0x59; *c++ = 0x58;              /* pop edx/ecx/eax    */
    memcpy(c, RSIG + RPAT_OFF, RPAT_LEN); c += RPAT_LEN;/* the displaced three */
    *c++ = 0xc3;                                        /* ret                */

    /* The skips first: with either in place a page whose camera name matches
     * the previous page's never reaches the transform pair at all. */
    memset(nops, 0x90, sizeof nops);
    if (!put("tilecam", skip, nops, NPAT_LEN))
        return 0;
    if (!put("tilecam", skip2, nops, N2PAT_LEN)) {
        put("tilecam", skip, NSIG + NPAT_OFF, NPAT_LEN);
        return 0;
    }
    branch5(patch, 0xe8, at, cv);
    memset(patch + 5, 0x90, RPAT_LEN - 5);
    if (!put("tilecam", at, patch, RPAT_LEN)) {
        put("tilecam", skip, NSIG + NPAT_OFF, NPAT_LEN);
        put("tilecam", skip2, NSIG2 + N2PAT_OFF, N2PAT_LEN);
        return 0;
    }
    logline("tilecam: armed — %08x -> cave %08x -> %08x, same-name skips "
            "%08x %08x removed", ADDR(at),
            ADDR(cv), ADDR(tile_fixup),
            ADDR(skip), ADDR(skip2));
    return 1;
}

/* TILEPOSE — the tile model's pose.  Each of the three generators poses its
 * throwaway model with an animation picked by a three-way age ladder just
 * after the camera ladder: mask 1 -> "p-cas-clothingpose_anim", mask 2 ->
 * "c-pose-neutral-stand_anim", everything else -> "a-pose-neutral-stand_anim".
 * Baby's 0x20 falls into the adult default, so the baby meshes are hung on
 * ADULT-pose bone positions: a 0.65 m figure floating with its feet 0.71 m
 * off the floor, above every camera.  The patch makes the three pose ladders
 * read a Baby as a Toddler, so the tile model stands on the floor.
 *
 * Sites are the six-byte prefix below — exactly three hits — each verified
 * against the ten-byte common tail at +7.  The byte between them is that
 * site's own LEA displacement, which differs per site and is copied into
 * that site's stub:
 *
 *      site     ff 50 58        CALL [EAX+0x58]      AGED   <- seven bytes
 *               48              DEC EAX                        become
 *               8d 4d <d8>      LEA ECX,[EBP+d8]               CALL stub, 2 NOPs
 *               74 11 ...       JZ -> the toddler pose      (reads DEC's flags)
 *
 *      stub+0   83 c4 04        add esp,4            drop the return address
 *      stub+3   ff 50 58        the displaced virtual call (EAX, ECX intact)
 *      stub+6   50              push eax             the age
 *      stub+7   e8 <rel32>      call pose_fixup      __cdecl
 *      stub+12  83 c4 04        add esp,4
 *      stub+15  48              dec eax              sets the flags the JZ reads
 *      stub+16  8d 4d <d8>      lea ecx,[ebp+d8]     (LEA and JMP touch none)
 *      stub+19  e9 <rel32>      jmp site+7 */
#define PSIG_LEN   6
#define PPAT_LEN   7
#define PTAIL_OFF  7
#define PSITES     3
#define PCAVE_ONE 32

static const unsigned char PSIG[PSIG_LEN] = {
    0xff, 0x50, 0x58,                       /* call [eax+0x58]  AGED     */
    0x48,                                   /* dec eax                   */
    0x8d, 0x4d                              /* lea ecx,[ebp+disp8]       */
};
static const unsigned char PTAIL[10] = {
    0x74, 0x11,                             /* jz  -> p-cas-clothingpose */
    0x48,                                   /* dec eax                   */
    0x74, 0x07,                             /* jz  -> c-pose-neutral     */
    0x68, 0x4c, 0x50, 0xa7, 0x00            /* push "a-pose-neutral-..." */
};

static uint32_t __cdecl pose_fixup(uint32_t age)
{
    return age == BABY ? TODDLER : age;
}

static int arm_tilepose(void)
{
    unsigned char *at[PSITES], *cv, patch[PPAT_LEN];
    int i, n = scan(PSIG, PSIG_LEN, at, PSITES);

    if (n != PSITES) {
        logline("tilepose: REFUSED — the thumbnail pose ladder found %d times "
                "in this exe (exactly %d needed)", n, PSITES);
        return 0;
    }
    for (i = 0; i < PSITES; i++)
        if (memcmp(at[i] + PTAIL_OFF, PTAIL, sizeof PTAIL)) {
            logline("tilepose: REFUSED — pose ladder %d at %08x has the wrong "
                    "tail", i, ADDR(at[i]));
            return 0;
        }
    if (!(cv = cave("tilepose", PSITES * PCAVE_ONE)))
        return 0;
    for (i = 0; i < PSITES; i++) {
        unsigned char *c = cv + i * PCAVE_ONE;
        *c++ = 0x83; *c++ = 0xc4; *c++ = 0x04;      /* drop ret-to-site  */
        memcpy(c, PSIG, 3); c += 3;                 /* call [eax+0x58]   */
        *c++ = 0x50;                                /* push eax  the age */
        *c++ = 0xe8;                                /* call pose_fixup   */
        c = rel32(c, (void *)pose_fixup);
        *c++ = 0x83; *c++ = 0xc4; *c++ = 0x04;      /* add esp,4         */
        *c++ = 0x48;                                /* dec eax           */
        *c++ = 0x8d; *c++ = 0x4d; *c++ = at[i][6];  /* lea ecx,[ebp+d8]  */
        *c++ = 0xe9;                                /* jmp site+7        */
        rel32(c, at[i] + PPAT_LEN);
    }
    patch[5] = 0x90;
    patch[6] = 0x90;
    for (i = 0; i < PSITES; i++) {
        branch5(patch, 0xe8, at[i], cv + i * PCAVE_ONE);
        if (!put("tilepose", at[i], patch, PPAT_LEN))
            return 0;
    }
    logline("tilepose: armed — %08x %08x %08x -> stubs at %08x -> %08x; Baby "
            "tile models take the toddler pose", ADDR(at[0]),
            ADDR(at[1]), ADDR(at[2]),
            ADDR(cv), ADDR(pose_fixup));
    return 1;
}

/* ---- scope: edit only the face on screen -----------------------------------
 *
 * Stock, a slider drag or an archetype click edits every (age, gender)
 * version of the Sim's face at once.  With an infant in reach that is not
 * always wanted, so `scope` gives the BODY-TYPE dial's centre knob (window
 * ids 0x411/0x412) a new job: it toggles between editing ALL faces (stock
 * behaviour, the default) and editing only the CURRENT one.  The two fan
 * wedges still set the body type; the knob only ever toggled between values
 * each wedge sets directly.
 *
 * The engine's own machinery makes this cheap:
 *
 *   - A face edit is a face-DNA RECORD.  A slider drag goes through "adjust
 *     modifier weight by name" (0x007f76c0): if the last record is a slider
 *     record (type 7) with the same name it updates that record in place,
 *     otherwise it appends a fresh one (ctor 0x007d8e70).  Every route by
 *     which a record reaches a build state other than the current
 *     (age, gender) runs through one dispatch in the replay loop 0x007f9100.
 *
 *   - The 0x34-byte record has two u16s at +0x04/+0x06 that its constructors
 *     zero, its copy constructor carries faithfully and nothing on the apply
 *     path reads.  Free tag space.
 *
 * So while the toggle is on, a freshly created record is TAGGED
 * 0xB100 | (age << 1) | gender at +0x04, and the replay dispatch SKIPS a
 * tagged record whose (age, gender) is not the state's.  The in-place-update
 * test additionally requires the last record's tag to be the one a drag
 * would mint right now, so a re-drag never mutates a record of the other
 * scope — it appends instead.  Untagged records (tag 0: everything stock)
 * behave exactly as before; the 0xB1 magic keeps any small integer from
 * reading as a tag.  Records are transient: saving bakes the morphs into
 * per-age geometry and drops them, so a scoped edit persists as plain
 * per-age vertex data and the saved Sim needs nothing from this plugin.
 *
 * Archetype clicks are scoped the same way.  A Faces-tab click goes through
 * the slider path's exact twin, "adjust archetype weight by name"
 * (0x007f9ba0, records of type 1, ctor 0x007d8ca0), and the replay loop's
 * case-1 dispatch is every route to a non-current state.
 *
 * THE LOADER GUARD.  Cloning a saved Sim installs its baked face by calling
 * that same archetype entry with a "%d:%d:%d:" resource-key name.  Tagging
 * THAT record would scope a clone's base face and flatten every other age.
 * A click's name is an archetype family GUID (dashes, never a colon), so
 * scope_tag1 refuses any name containing ':'.
 *
 * Eight windows, each found by its own byte string:
 *
 *   knob         0x004151f9  the 0x411/0x412 leg of the editor panel's window
 *                procedure; twelve bytes become PUSH ESI / CALL scope_click /
 *                POP ESI / JMP <common exit> (the exit computed from the
 *                block's own JA).  ESI is the procedure's `this`, pushed so
 *                the knob's lamp can reach the panel; POP ESI restores both
 *                the stack and the register.
 *   accept       0x007f770f  CALL _stricmp in the slider entry -> cave:
 *                forward, then on a name match also ask scope_accept
 *   ctor         0x007f780d  CALL <record ctor> in the append path -> cave:
 *                forward (parking the return address; the ctor is RET 0x14),
 *                then tag the fresh record while EDI is still the face system
 *   gate         0x007f962a  CALL <type-7 handler> in the replay loop ->
 *                cave: EDI = record, EBP = state; a mismatch returns RET 0x10
 *                in the handler's place, a match tail-jumps to the handler
 *                with ECX (its hidden base pointer) preserved
 *   arch accept  0x007f9c01  CALL _stricmp in the archetype entry -> the
 *                SAME accept cave (same registers, same arguments)
 *   arch ctor A/B 0x007f9d7d / 0x007f9dc4  both CALL <ctor-B> sites -> one
 *                cave: as `ctor`, against a RET 0x10 constructor
 *   arch gate    0x007f9611  CALL <type-1 handler>, the replay loop's case-1
 *                leg -> cave: as `gate`, the skip is RET 0x8
 *
 * Every original call target is read back out of the located E8's own rel32. */
#define XPAT_OFF  12            /* the TEST ECX,ECX the patch lands on      */
#define XPAT_LEN  12
#define XJA_DISP   8            /* the JA's rel32 — read to find the exit   */

static const unsigned char XSIG[28] = {
    0x81, 0xfa, 0x12, 0x04, 0x00, 0x00,     /* cmp edx,0x412             */
    0x0f, 0x87, 0xb2, 0x00, 0x00, 0x00,     /* ja  exit ("not mine")     */
    0x85, 0xc9,                             /* test ecx,ecx  <- patched  */
    0x0f, 0x84, 0xaa, 0x00, 0x00, 0x00,     /* jz  exit                  */
    0x8b, 0x01,                             /* mov eax,[ecx]             */
    0x81, 0xc6, 0x14, 0xff, 0xff, 0xff      /* add esi,-0xec             */
};

#define APAT_OFF  14            /* the E8 of CALL _stricmp                  */
#define ACAVE_LEN 31
static const unsigned char ASIG[15] = {
    0x83, 0x3b, 0x07,                       /* cmp dword [ebx],7  type   */
    0x0f, 0x85, 0xe1, 0x00, 0x00, 0x00,     /* jnz -> the append path    */
    0x8b, 0x43, 0x24,                       /* mov eax,[ebx+0x24] name   */
    0x56,                                   /* push esi  incoming name   */
    0x50,                                   /* push eax                  */
    0xe8                                    /* call _stricmp <- patched  */
};

#define DPAT_OFF   7            /* the E8 of CALL ctor                      */
#define DCAVE_LEN 29
static const unsigned char DSIG[8] = {
    0x6a, 0x07,                             /* push 7        type        */
    0x56,                                   /* push esi      name        */
    0x8d, 0x4c, 0x24, 0x34,                 /* lea ecx,[esp+0x34]  temp  */
    0xe8                                    /* call 0x007d8e70 <- patched*/
};

#define GPAT_OFF  18            /* the E8 of CALL handler                   */
#define GCAVE_LEN 24
static const unsigned char GSIG[19] = {
    0xd9, 0x47, 0x0c,                       /* fld [edi+0xc]    delta    */
    0x51,                                   /* push ecx         w1 slot  */
    0xd8, 0x47, 0x1c,                       /* fadd [edi+0x1c]           */
    0x8b, 0x4f, 0x1c,                       /* mov ecx,[edi+0x1c]  w0    */
    0xd9, 0x1c, 0x24,                       /* fstp [esp]       w1       */
    0x51,                                   /* push ecx                  */
    0x55,                                   /* push ebp         state    */
    0x57,                                   /* push edi         record   */
    0x8b, 0xcb,                             /* mov ecx,ebx      base     */
    0xe8                                    /* call 0x007f7470 <- patched*/
};

#define A2PAT_OFF 26            /* the E8 of CALL _stricmp                  */
static const unsigned char A2SIG[27] = {
    0x83, 0x3b, 0x01,                       /* cmp dword [ebx],1  type   */
    0x56,                                   /* push esi                  */
    0x8b, 0xb4, 0x24, 0xa0, 0x00, 0x00, 0x00, /* mov esi,[esp+0xa0] name */
    0x89, 0x5c, 0x24, 0x10,                 /* mov [esp+0x10],ebx        */
    0x0f, 0x85, 0x70, 0x01, 0x00, 0x00,     /* jnz -> the append path    */
    0x8b, 0x43, 0x24,                       /* mov eax,[ebx+0x24] name   */
    0x56,                                   /* push esi  incoming name   */
    0x50,                                   /* push eax                  */
    0xe8                                    /* call _stricmp <- patched  */
};

#define D2APAT_OFF 17           /* the E8 of CALL ctor-B                    */
static const unsigned char D2ASIG[18] = {
    0x8b, 0x84, 0x24, 0xa4, 0x00, 0x00, 0x00, /* mov eax,[esp+0xa4]  w   */
    0x50,                                   /* push eax      weight      */
    0x6a, 0x00,                             /* push 0                    */
    0x6a, 0x01,                             /* push 1        type        */
    0x56,                                   /* push esi      name        */
    0x8d, 0x4c, 0x24, 0x38,                 /* lea ecx,[esp+0x38]  temp  */
    0xe8                                    /* call 0x007d8ca0 <- patched*/
};

#define D2BPAT_OFF 24           /* the E8 of CALL ctor-B                    */
static const unsigned char D2BSIG[25] = {
    0x8b, 0x8c, 0x24, 0x9c, 0x00, 0x00, 0x00, /* mov ecx,[esp+0x9c]  w   */
    0x8b, 0x94, 0x24, 0x98, 0x00, 0x00, 0x00, /* mov edx,[esp+0x98] name */
    0x51,                                   /* push ecx      weight      */
    0x6a, 0x00,                             /* push 0                    */
    0x6a, 0x01,                             /* push 1        type        */
    0x52,                                   /* push edx      name        */
    0x8d, 0x4c, 0x24, 0x64,                 /* lea ecx,[esp+0x64]  temp  */
    0xe8                                    /* call 0x007d8ca0 <- patched*/
};

#define G2PAT_OFF 7             /* the E8 of CALL handler                   */
#define G2CAVE_LEN 24
static const unsigned char G2SIG[8] = {
    0xc2, 0x04, 0x00,                       /* ret 4  (the loop's exit)  */
    0x55,                                   /* push ebp      state       */
    0x57,                                   /* push edi      record      */
    0x8b, 0xcb,                             /* mov ecx,ebx   base        */
    0xe8                                    /* call 0x007f8800 <-patched */
};

#define DCAVE2_LEN 29           /* same shape as DCAVE, ctor-B target       */

#define XREC_TYPE   0x00        /* record: u32 type (7 slider, 1 archetype) */
#define XREC_TAG    0x04        /* record: the u16 the tag lives in         */
#define XREC_EPOCH  0x06        /* record: the u16 the visit epoch lives in */
#define XREC_WEIGHT 0x0c        /* record: float weight                     */
#define XREC_NAME   0x24        /* record: const char * name                */
#define XREC_SIZE   0x34
#define XST_AGE     0x5c        /* build state: u32 age index               */
#define XST_GENDER  0x60        /* build state: u32 gender                  */
#define XIF_RECORDS 0x1c        /* face system: -> record vector {begin,end}*/
#define XIF_AGE    0x120        /* face system: current age index           */
#define XIF_GENDER 0x124        /* face system: current gender              */
#define XTAG_MAGIC 0xB100

static int g_scope;                 /* armed                                */
static int g_pad;                   /* armed                                */
static int g_xon;                   /* the toggle: 1 = current face only    */
static uint16_t g_xepoch = 1;       /* the pad's visit counter (see `pad`)  */
static uint32_t g_xret;             /* the ctor cave's parked return addr   */
static uint32_t g_xret2;            /* the ctor-B cave's parked return addr */

static void scope_clicked(void *winproc_this);      /* scopelamp, below */

static uint16_t scope_tag_of(const unsigned char *iface)
{
    uint32_t age = *(const uint32_t *)(iface + XIF_AGE);
    uint32_t gender = *(const uint32_t *)(iface + XIF_GENDER);
    return (uint16_t)(XTAG_MAGIC | ((age & 7) << 1) | (gender & 1));
}

/* The knob.  No face-system pointer is in reach at the window-procedure
 * site, so the click can only name the mode, not the face; the tag is
 * computed at drag time anyway.  Returns int so EAX is defined at the common
 * exit. */
static int __cdecl scope_click(void *winproc_this)
{
    g_xon = !g_xon;
    logline("scope: knob click — face edits now apply to %s",
            g_xon ? "the CURRENT face only" : "ALL ages and genders");
    scope_clicked(winproc_this);
    return 0;
}

/* After the slider-record ctor: EDI is still the face system at the call
 * site, EAX the fresh record. */
static void __cdecl scope_tag(unsigned char *rec, const unsigned char *iface)
{
    if (!g_xon)
        return;
    *(uint16_t *)(rec + XREC_TAG) = scope_tag_of(iface);
    *(uint16_t *)(rec + XREC_EPOCH) = g_xepoch;
}

/* After the archetype-record ctor, with the loader guard. */
static void __cdecl scope_tag1(unsigned char *rec, const unsigned char *iface)
{
    const char *name;

    if (!g_xon)
        return;
    name = *(const char **)(rec + XREC_NAME);
    if (name && strchr(name, ':'))
        return;                 /* a loader-minted base face: never scoped */
    *(uint16_t *)(rec + XREC_TAG) = scope_tag_of(iface);
    *(uint16_t *)(rec + XREC_EPOCH) = g_xepoch;
}

/* The names matched; accept the in-place update only if the last record's
 * tag is the one a drag would mint right now — and, with the pad armed and
 * the toggle on, only if it was minted THIS visit (see `pad`).  0 = accept
 * (mimics _stricmp's equal), nonzero forces the append path.  Serves both
 * the slider site and the archetype site. */
static int __cdecl scope_accept(const unsigned char *rec,
                                const unsigned char *iface)
{
    uint16_t tag = *(const uint16_t *)(rec + XREC_TAG);
    uint16_t want = g_xon ? scope_tag_of(iface) : 0;

    if (tag == want
        && (!g_pad || !g_xon
            || *(const uint16_t *)(rec + XREC_EPOCH) == g_xepoch))
        return 0;
    return 1;
}

/* The replay dispatch.  1 = skip this record for this state. */
static int __cdecl scope_gate(const unsigned char *rec,
                              const unsigned char *state)
{
    uint32_t type = *(const uint32_t *)(rec + XREC_TYPE);
    uint16_t tag;

    if (type != 7 && type != 1)
        return 0;
    tag = *(const uint16_t *)(rec + XREC_TAG);
    if ((tag & 0xff00) != XTAG_MAGIC)
        return 0;
    if (((tag >> 1) & 7) == *(const uint32_t *)(state + XST_AGE)
        && (tag & 1) == *(const uint32_t *)(state + XST_GENDER))
        return 0;
    return 1;
}

static int arm_scope(void)
{
    static const struct {
        const unsigned char *sig;
        int len;
        const char *what;
    } W[8] = {
        { XSIG,   sizeof XSIG,   "the body-dial knob leg" },
        { ASIG,   sizeof ASIG,   "the slider accept test" },
        { DSIG,   sizeof DSIG,   "the slider record ctor call" },
        { GSIG,   sizeof GSIG,   "the slider replay dispatch" },
        { A2SIG,  sizeof A2SIG,  "the archetype accept test" },
        { D2ASIG, sizeof D2ASIG, "the archetype ctor call A" },
        { D2BSIG, sizeof D2BSIG, "the archetype ctor call B" },
        { G2SIG,  sizeof G2SIG,  "the archetype replay dispatch" },
    };
    enum { KNOB, ACC, CTOR, GATE, ACC2, CTOR2A, CTOR2B, GATE2, NWIN };
    unsigned char *at[NWIN], *stricmp_, *ctor, *handler, *ctor1, *handler1;
    unsigned char *cv, *acave, *dcave, *gcave, *d2cave, *g2cave, *c, *exit_;
    unsigned char want[NWIN][XPAT_LEN], orig[NWIN][XPAT_LEN];
    int len[NWIN], i;

    for (i = 0; i < NWIN; i++)
        if (!(at[i] = find1("scope", W[i].what, W[i].sig, W[i].len)))
            return 0;
    /* each window's patch lands on its last bytes: the E8 of a CALL (or, for
     * the knob, the twelve bytes from the TEST) */
    at[KNOB]   += XPAT_OFF;
    at[ACC]    += APAT_OFF;
    at[CTOR]   += DPAT_OFF;
    at[GATE]   += GPAT_OFF;
    at[ACC2]   += A2PAT_OFF;
    at[CTOR2A] += D2APAT_OFF;
    at[CTOR2B] += D2BPAT_OFF;
    at[GATE2]  += G2PAT_OFF;

    /* the original CALL targets, out of each E8's own rel32 */
    stricmp_ = at[ACC]    + 5 + *(int32_t *)(at[ACC] + 1);
    ctor     = at[CTOR]   + 5 + *(int32_t *)(at[CTOR] + 1);
    handler  = at[GATE]   + 5 + *(int32_t *)(at[GATE] + 1);
    ctor1    = at[CTOR2A] + 5 + *(int32_t *)(at[CTOR2A] + 1);
    handler1 = at[GATE2]  + 5 + *(int32_t *)(at[GATE2] + 1);
    /* the accept cave is shared, so the two stricmp sites must agree on the
     * target; and the two ctor-B sites must agree with each other */
    if (stricmp_ != at[ACC2] + 5 + *(int32_t *)(at[ACC2] + 1)
        || ctor1 != at[CTOR2B] + 5 + *(int32_t *)(at[CTOR2B] + 1)) {
        logline("scope: REFUSED — the slider and archetype sites disagree "
                "about their call targets");
        return 0;
    }

    if (!(cv = cave("scope", ACAVE_LEN + DCAVE_LEN + GCAVE_LEN + DCAVE2_LEN
                             + G2CAVE_LEN)))
        return 0;
    acave = cv;
    dcave = acave + ACAVE_LEN;
    gcave = dcave + DCAVE_LEN;
    d2cave = gcave + GCAVE_LEN;
    g2cave = d2cave + DCAVE2_LEN;

    /* accept: forward to _stricmp, and on a name match also require the tag
     * to be exactly what the current scope would mint.  On entry (CALLed
     * from the patched site): [esp+4] = the record's name, [esp+8] = the
     * incoming name; EBX = the record, EDI = the face system, both
     * callee-saved. */
    c = acave;
    *c++ = 0xff; *c++ = 0x74; *c++ = 0x24; *c++ = 0x08;   /* push [esp+8]   */
    *c++ = 0xff; *c++ = 0x74; *c++ = 0x24; *c++ = 0x08;   /* push [esp+8]   */
    *c++ = 0xe8;                                          /* call _stricmp  */
    c = rel32(c, stricmp_);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0x85; *c++ = 0xc0;                             /* test eax,eax   */
    *c++ = 0x75; *c++ = 0x0a;                             /* jnz done       */
    *c++ = 0x57;                                          /* push edi iface */
    *c++ = 0x53;                                          /* push ebx rec   */
    *c++ = 0xe8;                                          /* call accept    */
    c = rel32(c, (void *)scope_accept);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0xc3;                                          /* done: ret      */

    /* ctor: park the return address (the ctor is RET 0x14 and eats its five
     * arguments in place), forward, then tag the record the ctor returned in
     * EAX while EDI is still the face system.  A single-threaded UI path
     * with no recursion through this site, so one static slot is enough. */
    c = dcave;
    *c++ = 0x8f; *c++ = 0x05;                             /* pop [g_xret]   */
    *(uint32_t *)c = (uint32_t)(uintptr_t)&g_xret; c += 4;
    *c++ = 0xe8;                                          /* call ctor      */
    c = rel32(c, ctor);
    *c++ = 0x50;                                          /* push eax       */
    *c++ = 0x57;                                          /* push edi iface */
    *c++ = 0x50;                                          /* push eax rec   */
    *c++ = 0xe8;                                          /* call tag       */
    c = rel32(c, (void *)scope_tag);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0x58;                                          /* pop eax        */
    *c++ = 0xff; *c++ = 0x25;                             /* jmp [g_xret]   */
    *(uint32_t *)c = (uint32_t)(uintptr_t)&g_xret; c += 4;

    /* gate: EDI = record, EBP = state, ECX = the base both call sites load
     * (the handler's hidden this — preserved across the C call).  Skip =
     * RET 0x10 in the handler's place; apply = tail-jump, the stack already
     * holds [site ret][rec][state][w0][w1] exactly as the handler wants. */
    c = gcave;
    *c++ = 0x51;                                          /* push ecx       */
    *c++ = 0x55;                                          /* push ebp state */
    *c++ = 0x57;                                          /* push edi rec   */
    *c++ = 0xe8;                                          /* call gate      */
    c = rel32(c, (void *)scope_gate);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0x59;                                          /* pop ecx        */
    *c++ = 0x85; *c++ = 0xc0;                             /* test eax,eax   */
    *c++ = 0x75; *c++ = 0x05;                             /* jnz skip       */
    *c++ = 0xe9;                                          /* jmp handler    */
    c = rel32(c, handler);
    *c++ = 0xc2; *c++ = 0x10; *c++ = 0x00;                /* skip: ret 0x10 */

    /* archetype ctor: the ctor cave's shape against ctor-B (RET 0x10) and
     * its own park slot; both ctor-B sites call in here, sequentially on the
     * UI thread. */
    c = d2cave;
    *c++ = 0x8f; *c++ = 0x05;                             /* pop [g_xret2]  */
    *(uint32_t *)c = (uint32_t)(uintptr_t)&g_xret2; c += 4;
    *c++ = 0xe8;                                          /* call ctor-B    */
    c = rel32(c, ctor1);
    *c++ = 0x50;                                          /* push eax       */
    *c++ = 0x57;                                          /* push edi iface */
    *c++ = 0x50;                                          /* push eax rec   */
    *c++ = 0xe8;                                          /* call tag1      */
    c = rel32(c, (void *)scope_tag1);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0x58;                                          /* pop eax        */
    *c++ = 0xff; *c++ = 0x25;                             /* jmp [g_xret2]  */
    *(uint32_t *)c = (uint32_t)(uintptr_t)&g_xret2; c += 4;

    /* archetype gate: the gate cave's shape against the type-1 handler,
     * which is RET 0x8, so the skip is too. */
    c = g2cave;
    *c++ = 0x51;                                          /* push ecx       */
    *c++ = 0x55;                                          /* push ebp state */
    *c++ = 0x57;                                          /* push edi rec   */
    *c++ = 0xe8;                                          /* call gate      */
    c = rel32(c, (void *)scope_gate);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;                /* add esp,8      */
    *c++ = 0x59;                                          /* pop ecx        */
    *c++ = 0x85; *c++ = 0xc0;                             /* test eax,eax   */
    *c++ = 0x75; *c++ = 0x05;                             /* jnz skip       */
    *c++ = 0xe9;                                          /* jmp handler1   */
    c = rel32(c, handler1);
    *c++ = 0xc2; *c++ = 0x08; *c++ = 0x00;                /* skip: ret 0x8  */

    /* the knob: PUSH ESI (the window procedure's `this`, scope_click's
     * argument), CALL scope_click, POP ESI, then JMP the common exit the
     * block's own JA names — skipping the stock body-type toggle entirely */
    exit_ = at[KNOB] + *(int32_t *)(at[KNOB] - XPAT_OFF + XJA_DISP);
    want[KNOB][0] = 0x56;                                 /* push esi        */
    branch5(want[KNOB] + 1, 0xe8, at[KNOB] + 1, (void *)scope_click);
    want[KNOB][6] = 0x5e;                                 /* pop esi         */
    branch5(want[KNOB] + 7, 0xe9, at[KNOB] + 7, exit_);   /* jmp exit        */
    len[KNOB] = XPAT_LEN;
    for (i = ACC; i < NWIN; i++)
        len[i] = 5;
    branch5(want[ACC],    0xe8, at[ACC],    acave);
    branch5(want[CTOR],   0xe8, at[CTOR],   dcave);
    branch5(want[GATE],   0xe8, at[GATE],   gcave);
    branch5(want[ACC2],   0xe8, at[ACC2],   acave);
    branch5(want[CTOR2A], 0xe8, at[CTOR2A], d2cave);
    branch5(want[CTOR2B], 0xe8, at[CTOR2B], d2cave);
    branch5(want[GATE2],  0xe8, at[GATE2],  g2cave);

    /* all eight or none: a write that fails puts back the ones before it */
    for (i = 0; i < NWIN; i++) {
        memcpy(orig[i], at[i], len[i]);
        if (!put("scope", at[i], want[i], len[i])) {
            while (i-- > 0)
                put("scope", at[i], orig[i], len[i]);
            return 0;
        }
    }
    g_scope = 1;
    logline("scope: armed — knob %08x accept %08x ctor %08x gate %08x "
            "arch-accept %08x arch-ctor %08x/%08x arch-gate %08x, caves at "
            "%08x; the body-type dial's knob toggles all faces / this face",
            ADDR(at[KNOB]), ADDR(at[ACC]),
            ADDR(at[CTOR]), ADDR(at[GATE]),
            ADDR(at[ACC2]), ADDR(at[CTOR2A]),
            ADDR(at[CTOR2B]), ADDR(at[GATE2]),
            ADDR(cv));
    return 1;
}

/* ---- pad: slider handles start at centre on each face ----------------------
 *
 * `scope` splits the GEOMETRY per face, but the engine keeps ONE number per
 * slider family: the weight getter 0x007c7c10 walks the face-DNA records
 * BACKWARDS, breaks at the first archetype (type 1) record, and sums the
 * matching slider weights.  The slider handle is a live view of that sum
 * (the panel polls it every frame) AND a new record's baseline is that sum.
 * So after a scoped drag on the Baby, the handle at every OTHER age sits at
 * the Baby's position over an untouched face — and dragging it "back" there
 * applies the Baby edit inverted, at full magnitude.
 *
 * The pad closes that: with the toggle on, sliders read centre on arrival at
 * a face and a drag's TRAVEL is the edit.  The engine already implements the
 * reset — the type-1 break is why applying a face preset re-centres the
 * sliders — so the pad teaches the same walk one more barrier: records
 * minted in a previous VISIT to a face.  The visit epoch lives in the free
 * u16 at record +0x06, beside scope's tag; the ctor caves stamp it, and the
 * walk breaks at the first record whose tag or epoch is not the current
 * visit's.
 *
 * It cannot be a picture-only reset: the UI sends an ABSOLUTE target and the
 * engine applies target minus getter, so the getter must return exactly what
 * the handle shows.  Hence the getter is REPLACED outright with a C replica
 * of the stock walk — the record vector at [[iface+0x1c]], stride 0x34,
 * index 0 never examined (the stock loop is `while (0 < i)`), break at type
 * 1, sum += weight when the name matches and the type is 7 or 2, each add
 * rounded to float — plus:
 *
 *   toggle on    the epoch barrier above
 *   toggle off   scope-TAGGED records are invisible, so a global handle never
 *                shows another face's scoped travel.  Over untagged records
 *                this is stock semantics exactly.
 *
 * The face switch is detected here too: the getter runs every frame for
 * every visible slider, so comparing (face system, age, gender) with the
 * last observed triple sees a switch within a frame, before any drag can
 * mint a record at the new face.  Any change bumps the epoch; a spurious
 * bump merely re-centres handles, the safe direction.
 *
 * Armed by JMPing the getter's five entry bytes into a thunk.  At entry
 * [esp+4] is the family name and [esp+8] a second argument the stock body
 * never reads but its RET 0x8 cleans; ECX is the face system; the sum is
 * returned in ST0:
 *
 *      thunk+0   8b 44 24 04     mov eax,[esp+4]     the name
 *      thunk+4   50              push eax
 *      thunk+5   51              push ecx            the face system
 *      thunk+6   e8 <rel32>      call pad_weight     __cdecl, float in ST0
 *      thunk+11  83 c4 08        add esp,8
 *      thunk+14  c2 08 00        ret 0x8             the getter's own cleanup
 *
 * Requires `scope` — the tags and epochs are its. */
#define GLPAT_LEN   5
#define PADCAVE_LEN 17

static const unsigned char GLSIG[11] = {
    0x51,                                   /* push ecx                  */
    0x53,                                   /* push ebx                  */
    0x55,                                   /* push ebp                  */
    0x8b, 0xe9,                             /* mov ebp,ecx   the iface   */
    0x8b, 0x45, 0x1c,                       /* mov eax,[ebp+0x1c] vector */
    0x8b, 0x48, 0x04                        /* mov ecx,[eax+4]    end    */
};

static float __cdecl pad_weight(unsigned char *iface, const char *name)
{
    static const unsigned char *last_iface;
    static uint32_t last_age = ~0u, last_gender = ~0u;
    unsigned char *vec, *begin, *end;
    int i, on;
    uint16_t want = 0;
    volatile float sum = 0.0f;  /* volatile: round every add to float, like
                                 * the stock x87 fld/fadd/fstp memory local */
    uint32_t age = *(const uint32_t *)(iface + XIF_AGE);
    uint32_t gender = *(const uint32_t *)(iface + XIF_GENDER);

    if (iface != last_iface || age != last_age || gender != last_gender) {
        last_iface = iface;
        last_age = age;
        last_gender = gender;
        if (++g_xepoch == 0)    /* 0 marks "untagged": skip it on wrap */
            g_xepoch = 1;
    }

    on = g_xon;
    if (on)
        want = scope_tag_of(iface);

    vec = *(unsigned char **)(iface + XIF_RECORDS);
    begin = *(unsigned char **)vec;
    end = *(unsigned char **)(vec + 4);
    for (i = (int)((end - begin) / XREC_SIZE) - 1; i > 0; i--) {
        const unsigned char *rec = begin + (size_t)i * XREC_SIZE;
        uint32_t type = *(const uint32_t *)(rec + XREC_TYPE);
        uint16_t tag = *(const uint16_t *)(rec + XREC_TAG);
        if (on) {
            if (type == 1)
                break;          /* stock: the archetype barrier            */
            if (tag != want
                || *(const uint16_t *)(rec + XREC_EPOCH) != g_xepoch)
                break;          /* a previous visit's, another face's, or
                                 * untagged — the pad barrier              */
        } else {
            if ((tag & 0xff00) == XTAG_MAGIC)
                continue;       /* scoped records are invisible            */
            if (type == 1)
                break;
        }
        if (type == 7 || type == 2) {
            const char *rn = *(const char **)(rec + XREC_NAME);
            if (rn && !_stricmp(name, rn))
                sum = sum + *(const float *)(rec + XREC_WEIGHT);
        }
    }
    return sum;
}

static int arm_pad(void)
{
    unsigned char *at, *cv, *c, patch[GLPAT_LEN];

    if (!g_scope) {
        logline("pad: REFUSED — scope is not armed, and the pad reads "
                "scope's tags");
        return 0;
    }
    if (!(at = find1("pad", "the slider weight getter", GLSIG, sizeof GLSIG))
        || !(cv = cave("pad", PADCAVE_LEN)))
        return 0;
    c = cv;
    *c++ = 0x8b; *c++ = 0x44; *c++ = 0x24; *c++ = 0x04; /* mov eax,[esp+4] */
    *c++ = 0x50;                                        /* push eax  name  */
    *c++ = 0x51;                                        /* push ecx  iface */
    *c++ = 0xe8;                                        /* call pad_weight */
    c = rel32(c, (void *)pad_weight);
    *c++ = 0x83; *c++ = 0xc4; *c++ = 0x08;              /* add esp,8       */
    *c++ = 0xc2; *c++ = 0x08; *c++ = 0x00;              /* ret 0x8         */

    branch5(patch, 0xe9, at, cv);
    if (!put("pad", at, patch, GLPAT_LEN))
        return 0;
    g_pad = 1;
    logline("pad: armed — getter %08x -> thunk %08x -> %08x",
            ADDR(at), ADDR(cv),
            ADDR(pad_weight));
    return 1;
}

/* ---- scopelamp: the knob shows its mode ------------------------------------
 *
 * `scope` gives the body-dial knob a second job with no visual state; this
 * gives it one, and re-labels its tooltip.
 *
 * STOCK UI.  The knob is two stacked buttons (ids 0x411/0x412; the dial
 * refresh shows exactly one, by body type).  Both are re-dressed with a
 * four-cell glyph strip from the companion package scopelamp-strip.package
 * (image key group 0x5F6BA7CE instance 0xFEEF1010) in the "toggle" button
 * style, and the button's CHECKED flag is driven from the scope mode:
 * checked draws the lit cell, the convention the age wedges already use.
 * A green single figure = editing the current face only; a navy group = all
 * faces.  Without the package the knob falls back to a strip the game
 * already ships (a key glyph from Pets' UI, {0x499db772, 0xfeef0010}).
 *
 * CLEAN UI.  The overlay package's 0x411 button carries its own strip, so
 * nothing is dressed: the hook only re-asserts the checked flag, re-shows
 * the button (0x411 is also the stock "normal body" lamp id, which the stock
 * refresh hides when the Sim is fat), and keeps the overlay's Baby age
 * button (id 0x300, unknown to the stock refresh) in step: checked when the
 * model is a Baby, greyed exactly when the Toddler button is.
 *
 * DELIVERY is a vftable-slot hook, not a code patch.  The dial refresh
 * 0x004169be has exactly one reference in the image — its vftable slot — so
 * the slot is repointed at lamp_hook, which runs the original and then
 * updates the knob.  The slot is found by scanning read-only data for the
 * refresh's live address, which must occur exactly once.
 *
 * Everything goes through the UI framework's own virtual interfaces, all of
 * them __thiscall, called here as __fastcall with a dummy EDX:
 *
 *   panel  vf+0x9c (id)             -> child window (borrowed)
 *   panel  vf+0xb4 (id, iid, &out)  -> child as interface (AddRef'd; truth
 *                                      in AL), released through vf+0x08
 *   button (iid 0x8810)
 *          vf+0x14 (mask, bool)     attribute flag; mask 0x10 = "do not fill"
 *          vf+0x18 () / vf+0x1c ()  check / uncheck
 *          vf+0x30 (style, img, rect)  set image; style 3 = toggle button
 *          vf+0x8c (cIGZString *)   set tooltip text
 *   window vf+0x148 (mask)          get flag (1 visible, 2 enabled)
 *          vf+0x14c (mask, bool)    set flag
 *          vf+0x1a4 ()              repaint
 *   image  vf+0x30 ()               -> its bounds rect;  vf+0x08 release
 *   0x0083a7fa (EAX = group; instance on the stack) -> image by resource key
 *   0x00403238 cRZString::cRZString(const char *)   __thiscall, RET 4
 *   refresh `this`: vf+0x74 () -> the Sim model; model vf+0x58 () -> AGED
 *
 * UI objects are only ever touched from the UI thread: the refresh hook, the
 * knob click, and a timer callback on that same thread. */
static const unsigned char LRSIG[20] = {    /* 0x004169be — the dial refresh  */
    0x83, 0xec, 0x18,                       /* sub esp,0x18              */
    0x53, 0x56,                             /* push ebx / push esi       */
    0x8b, 0xf1,                             /* mov esi,ecx               */
    0x8b, 0x06,                             /* mov eax,[esi]             */
    0x57,                                   /* push edi                  */
    0xff, 0x50, 0x74,                       /* call [eax+0x74]  model    */
    0x33, 0xdb,                             /* xor ebx,ebx               */
    0x39, 0x5e, 0x18,                       /* cmp [esi+0x18],ebx  panel */
    0x8b, 0xf8                              /* mov edi,eax               */
};
static const unsigned char LLSIG[26] = {    /* 0x0083a7fa — image loader      */
    0x55, 0x8b, 0xec,                       /* push ebp / mov ebp,esp    */
    0x83, 0xec, 0x18,                       /* sub esp,0x18              */
    0x56, 0x57,                             /* push esi / push edi       */
    0x89, 0x45, 0xec,                       /* mov [ebp-0x14],eax  group */
    0x8b, 0x45, 0x08,                       /* mov eax,[ebp+8]  instance */
    0x33, 0xff,                             /* xor edi,edi               */
    0x8d, 0x4d, 0xf8,                       /* lea ecx,[ebp-8]           */
    0xc7, 0x45, 0xe8, 0xac, 0xdb, 0x6d, 0x85 /* mov [ebp-0x18],0x856ddbac */
};
static const unsigned char LSSIG[17] = {    /* 0x00403238 — cRZString(char*)  */
    0x55, 0x8b, 0xec,                       /* push ebp / mov ebp,esp    */
    0x56,                                   /* push esi                  */
    0x8d, 0x45, 0x0b,                       /* lea eax,[ebp+0xb]  alloc  */
    0x50,                                   /* push eax                  */
    0xff, 0x75, 0x08,                       /* push [ebp+8]  the char*   */
    0x8b, 0xf1,                             /* mov esi,ecx               */
    0x8d, 0x4e, 0x04,                       /* lea ecx,[esi+4]           */
    0xe8                                    /* call the buffer ctor      */
};

#define LIID_BTN     0x00008810u    /* the button interface                 */
#define LWF_VISIBLE  0x1u
#define LWF_ENABLED  0x2u
#define LGRP_OWN     0x5F6BA7CEu    /* scopelamp-strip.package's strip      */
#define LKEY_OWN     0xFEEF1010u
#define LGRP_UI      0x499db772u    /* the fallback: Pets' key strip        */
#define LKEY_STRIP   0xfeef0010u
#define LSTYLE_TGL   3              /* "togglebtn": checked -> the lit cell */
#define LPANEL_CLICK 0x14           /* panel, from the window procedure's this */
#define LPANEL_RFR   0x18           /* panel, from the refresh's this       */
#define LSTR_LEN     0x20           /* a cRZString is 0x14 bytes; margin    */
#define LTIP_ALL     "Face edits: ALL ages and genders"
#define LTIP_ONE     "Face edits: THIS face only"

typedef unsigned char (__fastcall *lvf_childas_t)(void *, void *, uint32_t,
                                                  uint32_t, void **);
typedef void *(__fastcall *lvf_child_t)(void *, void *, uint32_t);
typedef int   (__fastcall *lvf_setimg_t)(void *, void *, uint32_t, void *,
                                         void *);
typedef int   (__fastcall *lvf_setflag_t)(void *, void *, uint32_t, uint32_t);
typedef char  (__fastcall *lvf_getflag_t)(void *, void *, uint32_t);
typedef void  (__fastcall *lvf_void_t)(void *, void *);
typedef void *(__fastcall *lvf_getp_t)(void *, void *);
typedef uint32_t (__fastcall *lvf_geti_t)(void *, void *);
typedef void  (__fastcall *lvf_str_t)(void *, void *, void *);
typedef void *(__fastcall *lctor_t)(void *, void *, const char *);

#define LVF(obj, off) ((*(void ***)(obj))[(off) / 4])

static unsigned char *g_lrfr;       /* the dial refresh's entry             */
static unsigned char *g_llod;       /* the image loader                     */
static unsigned char *g_lctor;      /* the string constructor               */
static int g_slamp;                 /* armed                                */
static int g_lfail;                 /* failures logged (capped)             */
static int g_lready;                /* startup is over — art unblocked      */
static HWND g_lhwnd;                /* the UI thread's window, for the timer*/
static UINT_PTR g_ltimer;           /* the idle probe's timer, 0 = not set  */
static void *g_lself;               /* the refresh's `this`, for the probe  */
static unsigned g_lrun;             /* consecutive ON-TIME ticks            */
static DWORD g_ltfirst, g_ltlast;   /* probe set / last tick, GetTickCount  */
static uint32_t g_lmode[2][LSTR_LEN / 4];   /* the two tooltip strings      */
static int g_lmodeok;               /* ...built                             */

/* The loader takes the GROUP in EAX and the instance cdecl on the stack, and
 * preserves ESI/EDI, where the other operands are pinned. */
static void *limg_load(uint32_t group, uint32_t inst)
{
    void *r;
    __asm__ __volatile__(
        "push %[i]\n\t"
        "call *%[f]\n\t"
        "add  $4,%%esp"
        : "=a"(r)
        : "a"(group), [i] "S"(inst), [f] "D"(g_llod)
        : "ecx", "edx", "memory", "cc");
    return r;
}

static void *lamp_button(unsigned char *panel, uint32_t id)
{
    void *b = NULL;

    if (!((lvf_childas_t)LVF(panel, 0xb4))(panel, 0, id, LIID_BTN, &b) || !b) {
        if (g_lfail++ < 20)
            logline("scopelamp: window %03x is not a button", (unsigned)id);
        return NULL;
    }
    return b;
}

/* Stock UI, one knob button: strip on, checked driven, repaint.  The image
 * sequence mirrors the UI parser's own (load, bounds, set, release). */
static void lamp_setbtn(unsigned char *panel, uint32_t id, int checked)
{
    void *b = lamp_button(panel, id), *win, *img;
    int own = 1;

    if (!b)
        return;
    img = limg_load(LGRP_OWN, LKEY_OWN);
    if (!img) {
        own = 0;
        img = limg_load(LGRP_UI, LKEY_STRIP);
        if (g_lfail++ < 20)
            logline("scopelamp: %s", img
                    ? "scopelamp-strip.package is not installed — the knob "
                      "wears the fallback key glyph"
                    : "no glyph strip could be loaded — the knob keeps its "
                      "stock art");
    }
    if (img) {
        void *rect = ((lvf_getp_t)LVF(img, 0x30))(img, 0);
        ((lvf_setimg_t)LVF(b, 0x30))(b, 0, LSTYLE_TGL, img, rect);
        /* the fallback's cells are smaller than the knob and would tile;
         * our own strip's cells fit exactly */
        ((lvf_setflag_t)LVF(b, 0x14))(b, 0, 0x10, own ? 0 : 1);
        ((lvf_void_t)LVF(img, 0x08))(img, 0);    /* drop the load ref */
    }
    if (checked)
        ((lvf_void_t)LVF(b, 0x18))(b, 0);        /* check   */
    else
        ((lvf_void_t)LVF(b, 0x1c))(b, 0);        /* uncheck */
    ((lvf_void_t)LVF(b, 0x08))(b, 0);
    win = ((lvf_child_t)LVF(panel, 0x9c))(panel, 0, id);
    if (win)
        ((lvf_void_t)LVF(win, 0x1a4))(win, 0);
}

/* Check state and visibility only — no image work.  Under Clean UI this is
 * the whole lamp.  The flag getter takes its mask as a stack argument and
 * cleans it (RET 4); the setter takes (mask, bool). */
static void lamp_check(unsigned char *panel, uint32_t id, int checked,
                       int forceshow)
{
    void *b = lamp_button(panel, id), *win;

    if (!b)
        return;
    if (checked)
        ((lvf_void_t)LVF(b, 0x18))(b, 0);        /* check   */
    else
        ((lvf_void_t)LVF(b, 0x1c))(b, 0);        /* uncheck */
    ((lvf_void_t)LVF(b, 0x08))(b, 0);
    win = ((lvf_child_t)LVF(panel, 0x9c))(panel, 0, id);
    if (win) {
        if (forceshow
            && !((lvf_getflag_t)LVF(win, 0x148))(win, 0, LWF_VISIBLE))
            ((lvf_setflag_t)LVF(win, 0x14c))(win, 0, LWF_VISIBLE, 1);
        ((lvf_void_t)LVF(win, 0x1a4))(win, 0);
    }
}

/* The tooltip.  Stock, both knob buttons hover as "Change Body", which stops
 * being true once scope owns the knob.  The tip lives in the button, so this
 * is a virtual call handed a string built the way the UI parser builds one.
 * The two strings are built once and kept for the process's life.  String
 * work only — no resource load — so it is safe on every refresh. */
static void lamp_tip(unsigned char *panel)
{
    static const uint32_t ids[2] = { 0x411, 0x412 };
    int i;

    if (!g_lmodeok) {
        memset(g_lmode, 0, sizeof g_lmode);
        ((lctor_t)g_lctor)(g_lmode[0], 0, LTIP_ALL);
        ((lctor_t)g_lctor)(g_lmode[1], 0, LTIP_ONE);
        g_lmodeok = 1;
    }
    for (i = 0; i < 2; i++) {
        void *b;

        if (g_cleanui && ids[i] == 0x412)
            continue;                   /* Clean UI has no 0x412 twin */
        if (!(b = lamp_button(panel, ids[i])))
            continue;
        ((lvf_str_t)LVF(b, 0x8c))(b, 0, g_lmode[g_xon ? 1 : 0]);
        ((lvf_void_t)LVF(b, 0x08))(b, 0);
    }
}

/* THE READY GATE IS LOAD-BEARING.  The dial refresh fires once during
 * application startup (a hidden editor-panel init), and an image fetch from
 * inside that call deadlocks the loading engine — the application hangs at
 * the splash.  So the stock UI's glyph art must wait until startup is over,
 * and Windows will say when: WM_TIMER is a synthesised, lowest-priority
 * message that GetMessage manufactures only when the queue is otherwise
 * empty.  A timer tick that arrives on schedule is proof that the message
 * pump reached idle; while the loader is grinding inside a call, no tick can
 * be delivered at all.  The first refresh therefore sets a repeating timer
 * (from the UI thread, so it belongs to it), and the art is unblocked at the
 * first run of LPUMP_RUN consecutive on-time ticks, no earlier than
 * LPUMP_MINMS after the timer was set.  A knob click unblocks it at once —
 * a click, too, proves the application is pumping messages.
 *
 * A TimerProc is used rather than a WM_TIMER handler: DispatchMessage calls
 * it directly, for a thread timer and for one attached to the app's own
 * window alike. */
#define LPUMP_MS     250u       /* probe period                             */
#define LPUMP_SLACK  400u       /* a later tick means the pump was busy     */
#define LPUMP_RUN    4u         /* consecutive on-time ticks = app idle     */
#define LPUMP_MINMS  3000u      /* ...and never before this                 */
#define LPUMP_ID     0xba57u    /* timer id when attached to a window       */

static void lamp_update(unsigned char *panel);

static void lamp_pump_stop(void)    /* UI thread only — it owns the timer */
{
    if (g_ltimer) {
        KillTimer(g_lhwnd, g_ltimer);
        g_ltimer = 0;
    }
}

static void CALLBACK lamp_pump(HWND hw, UINT msg, UINT_PTR id, DWORD now)
{
    DWORD gap = now - g_ltlast;

    (void)hw; (void)msg; (void)id;
    g_ltlast = now;
    g_lrun = (gap <= LPUMP_SLACK) ? g_lrun + 1 : 0;
    if (g_lready || g_lrun < LPUMP_RUN || now - g_ltfirst < LPUMP_MINMS)
        return;
    lamp_pump_stop();
    g_lready = 1;
    logline("scopelamp: the application is idle %lu ms after its first dial "
            "refresh — dressing the knob",
            (unsigned long)(now - g_ltfirst));
    if (g_lself)
        lamp_update(*(unsigned char **)((unsigned char *)g_lself
                                        + LPANEL_RFR));
}

static BOOL CALLBACK lamp_pickwin(HWND h, LPARAM p)
{
    if (!IsWindowVisible(h))
        return TRUE;
    *(HWND *)p = h;
    return FALSE;
}

static void lamp_pump_arm(void)
{
    HWND hw = NULL;

    if (g_ltimer || g_lready)
        return;
    EnumThreadWindows(GetCurrentThreadId(), lamp_pickwin, (LPARAM)&hw);
    g_lhwnd = hw;
    g_ltfirst = g_ltlast = GetTickCount();
    g_lrun = 0;
    g_ltimer = SetTimer(hw, LPUMP_ID, LPUMP_MS, lamp_pump);
}

static void lamp_update(unsigned char *panel)
{
    if (!panel)
        return;
    /* With scope not armed the knob still changes body type, so it keeps the
     * tooltip the UI gave it. */
    if (g_scope)
        lamp_tip(panel);
    if (g_cleanui) {
        /* no image work, so no ready gate: the stock refresh just
         * (un)checked 0x411 by BODY TYPE and hid it at Fat — re-assert the
         * scope mode and re-show it */
        lamp_check(panel, 0x411, g_xon, 1);
        return;
    }
    if (!g_lready) {                    /* the ART waits for an idle pump */
        lamp_pump_arm();
        return;
    }
    lamp_setbtn(panel, 0x411, g_xon);
    lamp_setbtn(panel, 0x412, g_xon);
}

/* Clean UI's Baby button is unknown to whatever greys the editor's controls
 * while no Sim is loaded, so it alone would draw live against six greyed
 * neighbours.  Mirror rather than decide: copy the enabled flag from the
 * Toddler button (0x301), the one directly beside it. */
static void baby_enable(unsigned char *panel)
{
    void *w301 = ((lvf_child_t)LVF(panel, 0x9c))(panel, 0, 0x301);
    void *w300 = ((lvf_child_t)LVF(panel, 0x9c))(panel, 0, 0x300);
    int en;

    if (!w301 || !w300)
        return;
    en = ((lvf_getflag_t)LVF(w301, 0x148))(w301, 0, LWF_ENABLED) ? 1 : 0;
    if ((((lvf_getflag_t)LVF(w300, 0x148))(w300, 0, LWF_ENABLED) ? 1 : 0) == en)
        return;
    ((lvf_setflag_t)LVF(w300, 0x14c))(w300, 0, LWF_ENABLED, (uint32_t)en);
    ((lvf_void_t)LVF(w300, 0x1a4))(w300, 0);
}

/* The dial refresh, wrapped: the original first, then the knob. */
static void __fastcall lamp_hook(void *self, void *edx)
{
    unsigned char *panel;

    (void)edx;
    ((lvf_void_t)g_lrfr)(self, 0);
    if (!self)
        return;
    g_lself = self;                 /* the idle probe dresses through this */
    panel = *(unsigned char **)((unsigned char *)self + LPANEL_RFR);
    lamp_update(panel);
    /* Clean UI's Baby age button: at Baby the stock refresh unchecks all six
     * of its own age buttons and knows nothing of id 0x300.  Sync it from
     * the same source the refresh reads — the model's AGED mask. */
    if (g_cleanui && panel) {
        void *model = ((lvf_getp_t)LVF(self, 0x74))(self, 0);
        if (model) {
            uint32_t mask = ((lvf_geti_t)LVF(model, 0x58))(model, 0);
            lamp_check(panel, 0x300, mask == BABY, 0);
        }
        baby_enable(panel);
    }
}

/* From scope_click: the knob was clicked, with the window procedure's `this`
 * in hand.  Show the new mode on the spot. */
static void scope_clicked(void *winproc_this)
{
    if (!g_slamp || !winproc_this)
        return;
    g_lready = 1;               /* a click proves the app is pumping */
    lamp_pump_stop();
    lamp_update(*(unsigned char **)((unsigned char *)winproc_this
                                    + LPANEL_CLICK));
}

static int arm_scopelamp(void)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)g_mod;
    IMAGE_NT_HEADERS *nt =
        (IMAGE_NT_HEADERS *)((unsigned char *)g_mod + dos->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    unsigned char *slot = NULL;
    void *hook = (void *)lamp_hook;
    uint32_t want;
    int s, n = 0;

    if (!(g_lrfr = find1("scopelamp", "the dial refresh", LRSIG, sizeof LRSIG))
        || !(g_llod = find1("scopelamp", "the image loader", LLSIG,
                            sizeof LLSIG))
        || !(g_lctor = find1("scopelamp", "the string constructor", LSSIG,
                             sizeof LSSIG)))
        return 0;
    /* the refresh's one vftable slot: its live address as data, in a
     * read-only non-executable section, exactly once */
    want = (uint32_t)(uintptr_t)g_lrfr;
    for (s = 0; s < nt->FileHeader.NumberOfSections; s++) {
        unsigned char *b, *e, *p;
        if ((sec[s].Characteristics
             & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE))
            || !(sec[s].Characteristics & IMAGE_SCN_MEM_READ)
            || sec[s].Misc.VirtualSize < 4)
            continue;
        b = (unsigned char *)g_mod + sec[s].VirtualAddress;
        e = b + (sec[s].Misc.VirtualSize & ~3u) - 4;
        for (p = b; p <= e; p += 4)
            if (*(uint32_t *)p == want) {
                slot = p;
                n++;
            }
    }
    if (n != 1) {
        logline("scopelamp: REFUSED — the dial refresh's vftable slot found "
                "%d times in this exe (exactly 1 needed)", n);
        return 0;
    }
    if (!put("scopelamp", slot, &hook, 4))
        return 0;
    g_slamp = 1;
    logline("scopelamp: armed — vftable slot %08x -> %08x (refresh %08x, "
            "image loader %08x, string ctor %08x)", ADDR(slot),
            ADDR(hook), ADDR(g_lrfr),
            ADDR(g_llod), ADDR(g_lctor));
    return 1;
}

/* ================================================================ the driver
 *
 * The order is load-bearing in two places: the gate goes in first (it is the
 * fix, the cheapest patch here, and the build identification), and `pad`
 * follows `scope` because it refuses without it. */

enum { UI_ANY, UI_STOCK, UI_CLEAN };

static const struct {
    const char *name;
    int (*arm)(void);
    int ui;
} FEATURES[] = {
    { "models",    arm_models,    UI_ANY   },
    { "cycle",     arm_cycle,     UI_STOCK },
    { "button",    arm_button,    UI_CLEAN },
    { "camlow",    arm_camlow,    UI_ANY   },
    { "sliders",   arm_sliders,   UI_ANY   },
    { "fmage",     arm_fmage,     UI_ANY   },
    { "thumbcam",  arm_thumbcam,  UI_ANY   },
    { "tilecam",   arm_tilecam,   UI_ANY   },
    { "tilepose",  arm_tilepose,  UI_ANY   },
    { "fitness",   arm_fitness,   UI_ANY   },
    { "scope",     arm_scope,     UI_ANY   },
    { "pad",       arm_pad,       UI_ANY   },
    { "scopelamp", arm_scopelamp, UI_ANY   },
};
#define NFEATURES ((int)(sizeof FEATURES / sizeof FEATURES[0]))

static void append(char *list, size_t cap, const char *word)
{
    size_t k = strlen(list);
    snprintf(list + k, cap - k, "%s%s", k ? " " : "", word);
}

static void arm_all(void)
{
    char ok[256] = "", bad[256] = "";
    int i, gate, nok = 0, nbad = 0, tiles = 0;

    g_mod = GetModuleHandleA(NULL);
    if (!gate_find()) {
        logline("not the Body Shop this plugin knows (TS2BodyShop.exe "
                "1.17.0.66). NOTHING ARMED.");
        return;
    }
    gate = arm_gate();

    for (i = 0; i < NFEATURES; i++) {
        if (FEATURES[i].ui != UI_ANY
            && FEATURES[i].ui != (g_cleanui ? UI_CLEAN : UI_STOCK))
            continue;
        if (FEATURES[i].arm()) {
            nok++;
            append(ok, sizeof ok, FEATURES[i].name);
            if (FEATURES[i].arm == arm_thumbcam
                || FEATURES[i].arm == arm_tilecam
                || FEATURES[i].arm == arm_tilepose)
                tiles++;
        } else {
            nbad++;
            append(bad, sizeof bad, FEATURES[i].name);
        }
    }
    if (tiles != 0 && tiles != 3)
        logline("WARNING: only %d of thumbcam/tilecam/tilepose armed — "
                "Baby's catalogue tiles will be framed wrong", tiles);

    logline("SUMMARY  ui=%s  gate=%s  %d armed [%s]  %d refused [%s]",
            g_cleanui ? "cleanui" : "stock", gate ? "ARMED" : "NOT-ARMED",
            nok, ok, nbad, bad);
    if (nbad)
        logline("a refused feature's signature did not match this exe; the "
                "armed ones are unaffected");
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID reserved)
{
    char exe[MAX_PATH], path[MAX_PATH + 64], *dot, *name;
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
    logline("--- infantface-bodyshop.asi build %s ---", INFANTFACE_BUILD);
    logline("host exe: %s", exe[0] ? exe : "(unknown)");

    /* By NAME, before any scan: the face system is shared code, so most of
     * the editor's signatures also occur in the 2008 game exe, and arming
     * there would patch an editor the game does not have. */
    name = strrchr(exe, '\\');
    name = name ? name + 1 : exe;
    if (_strnicmp(name, "TS2BodyShop", 11) != 0) {
        logline("this is not Body Shop (TS2BodyShop.exe); the game takes "
                "infantface-game.asi instead of this file. NOTHING ARMED.");
        return TRUE;
    }

    /* Clean UI is a d3d9 proxy that lives beside the exe with its
     * BodyShopHack.ini; both present means his UI is in.  `exe` is cut down
     * to its folder, trailing '\\' kept. */
    name[0] = 0;
    snprintf(path, sizeof path, "%sBodyShopHack.ini", exe);
    g_cleanui = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    snprintf(path, sizeof path, "%sd3d9.dll", exe);
    g_cleanui = g_cleanui
                && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
    logline("user interface: %s", g_cleanui ? "Clean UI" : "stock");
    if (g_cleanui) {
        snprintf(path, sizeof path,
                 "%s..\\TSData\\Res\\UI\\infantface_cleanui.package", exe);
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
            logline("WARNING: Clean UI is installed (BodyShopHack.ini + "
                    "d3d9.dll beside the exe) but TSData\\Res\\UI\\"
                    "infantface_cleanui.package is missing — nothing draws "
                    "the Baby age button. See the README.");
    }

    /* Synchronously, under the loader lock: every arm here is a scan of the
     * image plus VirtualProtect/VirtualAlloc/memcpy — no LoadLibrary, no
     * call into the engine — and this is the earliest point there is. */
    arm_all();
    return TRUE;
}
