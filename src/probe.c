//------------------------------------------------------------------------------
// probe.c:
//
// Host system information retrieval
//------------------------------------------------------------------------------
// Copyright (C) 2018-2026 The InstallerLG contributors
// Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
//------------------------------------------------------------------------------

#include "alloc.h"
#include "error.h"
#include "eval.h"
#include "file.h"
#include "probe.h"
#include "ui.h"
#include "util.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifdef AMIGA
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <graphics/gfxbase.h>
# ifdef __MORPHOS__
#  include <exec/system.h>
# endif
# ifdef __AROS__
#  include <proto/processor.h>
#  include <resources/processor.h>
# endif
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <workbench/workbench.h>
#endif

//------------------------------------------------------------------------------
// CPU ID:s
//------------------------------------------------------------------------------
typedef enum {NONE, POWERPC, ARM, M68000, M68010, M68020, M68030, M68040,
              M68060, X86, X86_64, M68080, ARM64} cpu_t;

//------------------------------------------------------------------------------
// The system InstallerLG runs on. Found at run time, not from the build: a 68k
// build runs under the 680x0 emulation of AmigaOS 4 and MorphOS too.
//------------------------------------------------------------------------------
typedef enum {SYS_NONE, SYS_MORPHOS, SYS_AROS, SYS_OS4, SYS_680X0} sys_t;

//------------------------------------------------------------------------------
// exec's AttnFlags (exec/execbase.h), here for every build. Bit 10 is the
// Apollo 68080 on a 680x0 only: on AmigaOS 4 it is AFF_750.
//------------------------------------------------------------------------------
enum {F_68010 = 1 << 0, F_68020 = 1 << 1, F_68030 = 1 << 2, F_68040 = 1 << 3,
      F_68881 = 1 << 4, F_68882 = 1 << 5, F_FPU40 = 1 << 6, F_68060 = 1 << 7,
      F_68080 = 1 << 10};

//------------------------------------------------------------------------------
// Name:        h_system
// Description: Helper for n_database. The system InstallerLG runs on, in the
//              order of h_os_name: MorphOS, AROS (its exec is 51), exec 50 or
//              above for AmigaOS 4, else a real or emulated 680x0 (AmigaOS 3,
//              UAE).
// Input:       ---
// Return:      sys_t: The running system.
//------------------------------------------------------------------------------
static sys_t h_system(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    if(FindResident("MorphOS"))
    {
        return SYS_MORPHOS;
    }

    if(FindResident("processor.resource"))
    {
        return SYS_AROS;
    }

    // SysBase is a struct Library * on OS 4.
    return ((struct Library *) SysBase)->lib_Version >= 50 ? SYS_OS4 :
           SYS_680X0;
#else
    return SYS_NONE;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_attn
// Description: Helper for n_database. exec's AttnFlags: the 680x0 and its FPU,
//              real or emulated. AmigaOS 4 and MorphOS set them for their 680x0
//              emulation.
// Input:       ---
// Return:      unsigned: AttnFlags, 0 where there are none.
//------------------------------------------------------------------------------
static unsigned h_attn(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    return ((struct ExecBase *) SysBase)->AttnFlags;
#else
    return 0;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_cpu_68k
// Description: Helper for n_database. The 680x0 from AttnFlags. CBM Installer
//              44.10 tests 68060, 68040, 68030, 68020 and 68010 in this order
//              (0x904e) and knows no 68080; so do 53.2 and MorphOS's Installer
//              with their emulation's flags.
// Input:       unsigned flags: AttnFlags.
//              bool exact:     The 68080 too (only on a real or emulated
//                              680x0).
// Return:      cpu_t: The 680x0.
//------------------------------------------------------------------------------
static cpu_t h_cpu_68k(unsigned flags, bool exact)
{
    return (exact && (flags & F_68080)) ? M68080 :
           (flags & F_68060) ? M68060 :
           (flags & F_68040) ? M68040 :
           (flags & F_68030) ? M68030 :
           (flags & F_68020) ? M68020 :
           (flags & F_68010) ? M68010 : M68000;
}

//------------------------------------------------------------------------------
// Name:        h_cpu_aros
// Description: Helper for n_database. The CPU from AROS's processor.resource:
//              the architecture first, the family for a processor.resource
//              without it (the list stops at the Pentium 4, the K10 and ARMv7).
//              An x86 that can run in 64-bit mode is an X86_64, as the K8 to
//              K10 are. A 680x0 goes by AttnFlags, as on AmigaOS 3.
// Input:       ---
// Return:      cpu_t: Host CPU ID.
//------------------------------------------------------------------------------
static cpu_t h_cpu_aros(void)
{
#if defined(__AROS__) && !defined(LG_TEST)
    APTR ProcessorBase = OpenResource("processor.resource");

    if(!ProcessorBase)
    {
        // Unknown error.
        return NONE;
    }

    ULONG fam = CPUFAMILY_UNKNOWN, arc = PROCESSORARCH_UNKNOWN;
    BOOL x64 = FALSE;
    struct TagItem tags[] = {{GCIT_Family, (IPTR) &fam},
                             {GCIT_Architecture, (IPTR) &arc},
                             {GCIT_Supports64BitMode, (IPTR) &x64},
                             {TAG_DONE, TAG_DONE}};
    GetCPUInfo(tags);

    switch(arc)
    {
        case PROCESSORARCH_X86:
            return x64 ? X86_64 : X86;

        case PROCESSORARCH_ARM:
# if defined(__aarch64__)
            // A 64-bit build runs on a 64-bit ARM only.
            return ARM64;
# else
            return ARM;
# endif

        case PROCESSORARCH_PPC:
            return POWERPC;

        case PROCESSORARCH_M68K:
            return h_cpu_68k(h_attn(), true);

        default:
            break;
    }

    switch(fam)
    {
        case CPUFAMILY_60X:
        case CPUFAMILY_7X0:
        case CPUFAMILY_74XX:
        case CPUFAMILY_4XX:
            return POWERPC;

        case CPUFAMILY_ARM_3:
        case CPUFAMILY_ARM_4:
        case CPUFAMILY_ARM_4T:
        case CPUFAMILY_ARM_5:
        case CPUFAMILY_ARM_5T:
        case CPUFAMILY_ARM_5TE:
        case CPUFAMILY_ARM_5TEJ:
        case CPUFAMILY_ARM_6:
        case CPUFAMILY_ARM_7:
            return ARM;

        case CPUFAMILY_MOTOROLA_68000:
            return h_cpu_68k(h_attn(), true);

        case CPUFAMILY_AMD_K5:
        case CPUFAMILY_AMD_K6:
        case CPUFAMILY_AMD_K7:
        case CPUFAMILY_INTEL_486:
        case CPUFAMILY_INTEL_PENTIUM:
        case CPUFAMILY_INTEL_PENTIUM_PRO:
        case CPUFAMILY_INTEL_PENTIUM4:
            return X86;

        case CPUFAMILY_AMD_K8:
        case CPUFAMILY_AMD_K9:
        case CPUFAMILY_AMD_K10:
            return X86_64;

        default:
            return NONE;
    }
#else
    // A 68k build for AmigaOS 3 on AROS m68k.
    return h_cpu_68k(h_attn(), true);
#endif
}

//------------------------------------------------------------------------------
// Name:        h_cpu_true
// Description: Helper for n_database. The CPU there is ("cpu-name").
// Input:       sys_t sys:  The running system.
// Return:      cpu_t: Host CPU ID.
//------------------------------------------------------------------------------
static cpu_t h_cpu_true(sys_t sys)
{
    switch(sys)
    {
        case SYS_MORPHOS:
        case SYS_OS4:
            return POWERPC;

        case SYS_AROS:
            return h_cpu_aros();

        case SYS_680X0:
            return h_cpu_68k(h_attn(), true);

        default:
            return NONE;
    }
}

//------------------------------------------------------------------------------
// Name:        h_is_68k
// Description: Helper for n_database. Is the CPU a 680x0?
// Input:       cpu_t cpu:  Host CPU ID.
// Return:      bool: 'true' if it is, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_is_68k(cpu_t cpu)
{
    return (cpu >= M68000 && cpu <= M68060) || cpu == M68080;
}

//------------------------------------------------------------------------------
// Name:        h_cpu_compat
// Description: Helper for n_database. The CPU as the system's own Installer
//              answers it ("cpu"), as scripts are written against it: 44.10's
//              reading of AttnFlags on AmigaOS 3 and AROS m68k, and under the
//              680x0 emulation of AmigaOS 4 (53.2: "68020") and MorphOS (its
//              Installer: "68060"). AROS's own Installer leaves "cpu"
//              unanswered, so elsewhere on AROS it is the truth.
// Input:       sys_t sys:  The running system.
//              cpu_t cpu:  The CPU there is.
// Return:      cpu_t: Host CPU ID.
//------------------------------------------------------------------------------
static cpu_t h_cpu_compat(sys_t sys, cpu_t cpu)
{
    return (sys == SYS_MORPHOS || sys == SYS_OS4 || h_is_68k(cpu)) ?
           h_cpu_68k(h_attn(), false) : cpu;
}

//------------------------------------------------------------------------------
// Name:        h_cpu_str
// Description: Helper for n_database. Name of a CPU ID.
// Input:       cpu_t cpu:  Host CPU ID.
// Return:      const char *: Its name.
//------------------------------------------------------------------------------
static const char *h_cpu_str(cpu_t cpu)
{
    const char *const nms[ARM64 + 1] = { "unknown", "PowerPC", "ARM",
                                         "68000", "68010", "68020", "68030",
                                         "68040", "68060", "X86", "X86_64",
                                         "68080", "ARM64" };
    return nms[cpu];
}

#if defined(__MORPHOS__) && !defined(LG_TEST)
//------------------------------------------------------------------------------
// Name:        h_cpu_pvr
// Description: Helper for n_database. MorphOS's PowerPC named from its
//              processor version, where SYSTEMINFOTYPE_CPUNAME gives none.
// Input:       ---
// Return:      const char *: The model, or NULL if unknown.
//------------------------------------------------------------------------------
static const char *h_cpu_pvr(void)
{
    ULONG pvr = 0;

    if(!NewGetSystemAttrs(&pvr, sizeof(pvr), SYSTEMINFOTYPE_PPC_CPUVERSION,
                          TAG_DONE))
    {
        return NULL;
    }

    // The version is the upper half of the PVR.
    switch(pvr > 0xffff ? pvr >> 16 : pvr)
    {
        case 0x0001: return "601";
        case 0x0003: return "603";
        case 0x0004: return "604";
        case 0x0006: return "603E";
        case 0x0007: return "603EV";
        case 0x0008: return "750";
        case 0x0009: return "604E";
        case 0x000a: return "604EV";
        case 0x000c: return "7400";
        case 0x0039: return "970";
        case 0x003c: return "970FX";
        case 0x0044: return "970MP";
        case 0x7000: return "750FX";
        case 0x7002: return "750GX";
        case 0x8000: return "7450";
        case 0x8001: return "7455";
        case 0x8002: return "7447";
        case 0x8003: return "7447A";
        case 0x8004: return "7448";
        case 0x800c: return "7410";
        default:     return NULL;
    }
}
#endif

//------------------------------------------------------------------------------
// Name:        h_cpu_detail
// Description: Helper for n_database. The full CPU model as the system names
//              it ("cpu-model"), to show and log rather than to compare: OS 4's
//              and AROS's GCIT_ModelString, MorphOS's SYSTEMINFOTYPE_CPUNAME,
//              else the CPU there is. A 68k build can't ask the PowerPC of OS 4
//              or MorphOS.
// Input:       sys_t sys:  The running system.
//              cpu_t cpu:  The CPU there is.
//              char *buf:  Buffer for the name.
//              size_t len: Size of the buffer.
// Return:      -
//------------------------------------------------------------------------------
static void h_cpu_detail(sys_t sys, cpu_t cpu, char *buf, size_t len)
{
    const char *nam = NULL;
    (void) sys;

#if defined(__amigaos4__) && !defined(LG_TEST)
    CONST_STRPTR mod = NULL;

    if(sys == SYS_OS4)
    {
        GetCPUInfoTags(GCIT_ModelString, &mod, TAG_DONE);
        nam = (const char *) mod;
    }
#elif defined(__MORPHOS__) && !defined(LG_TEST)
    if(sys == SYS_MORPHOS)
    {
        // exec 51.38 or later copies the name into the buffer. The pointer
        // form gave nothing on exec 51.68 (_lg_test_'s MorphOS rig).
        *buf = '\0';

        if(NewGetSystemAttrs(buf, len, SYSTEMINFOTYPE_CPUNAME, TAG_DONE) &&
           *buf && strcasecmp(buf, "Unknown") != 0)
        {
            return;
        }

        nam = h_cpu_pvr();
    }
#elif defined(__AROS__) && !defined(LG_TEST)
    APTR ProcessorBase = sys == SYS_AROS ? OpenResource("processor.resource") :
                         NULL;

    if(ProcessorBase)
    {
        CONST_STRPTR mod = NULL;
        struct TagItem tags[] = {{GCIT_ModelString, (IPTR) &mod},
                                 {TAG_DONE, TAG_DONE}};
        GetCPUInfo(tags);
        nam = (const char *) mod;
    }
#endif

    // An x86 brand string may begin with blanks.
    while(nam && isspace((unsigned char) *nam))
    {
        nam++;
    }

    snprintf(buf, len, "%s", (nam && *nam) ? nam : h_cpu_str(cpu));
}

//------------------------------------------------------------------------------
// Name:        h_os_name
// Description: Helper for n_database. Get name of host OS.
// Input:       ---
// Return:      char *: Name of host OS.
//------------------------------------------------------------------------------
static char *h_os_name(void)
{
    // Host OS or 'Unknown'.
#if defined(AMIGA)
    if(FindResident("MorphOS"))
    {
        return "MorphOS";
    }

    // TODO - Open aros.library instead?
    if(FindResident("processor.resource"))
    {
        return "AROS";
    }

    // Use AmigaOS as fallback.
    return "AmigaOS";
#else
    return "unknown";
#endif
}

//------------------------------------------------------------------------------
// Name:        h_fpu_68k
// Description: Helper for n_database. The FPU from AttnFlags.
// Input:       unsigned flags: AttnFlags.
//              bool exact:     The most exact flag first, as exec sets
//                              AFF_68881 with every FPU ("fpu-model", and
//                              MorphOS's own Installer: "FPU40"). Otherwise in
//                              the order of CBM Installer 44.10 (0x90f6):
//                              68881, 68882, FPU40, so "68881" whenever there
//                              is one, as scripts written for 44.10 expect:
//                              some take their FPU binary only on "68881".
// Return:      const char *: FPU type.
//------------------------------------------------------------------------------
static const char *h_fpu_68k(unsigned flags, bool exact)
{
    if(exact)
    {
        return (flags & F_FPU40) ? "FPU40" :
               (flags & F_68882) ? "68882" :
               (flags & F_68881) ? "68881" : "NOFPU";
    }

    return (flags & F_68881) ? "68881" :
           (flags & F_68882) ? "68882" :
           (flags & F_FPU40) ? "FPU40" : "NOFPU";
}

//------------------------------------------------------------------------------
// Name:        h_fpu_os4
// Description: Helper for n_database. The FPU of AmigaOS 4's PowerPC.
// Input:       ---
// Return:      const char *: FPU type.
//------------------------------------------------------------------------------
static const char *h_fpu_os4(void)
{
#if defined(__amigaos4__) && !defined(LG_TEST)
    uint32 fam = CPUFAMILY_UNKNOWN, typ = CPUTYPE_UNKNOWN;
    GetCPUInfoTags(GCIT_Family, &fam, GCIT_Model, &typ, TAG_DONE);

    // PowerPCs without an FPU: the e500 (P10xx), the 405s and the 440s but
    // the 440EP. OS 4 emulates one there.
    switch(typ)
    {
        case CPUTYPE_PPC405LP:
        case CPUTYPE_PPC405EP:
        case CPUTYPE_PPC405GP:
        case CPUTYPE_PPC405GPR:
        case CPUTYPE_PPC440GP:
        case CPUTYPE_PPC440GX:
        case CPUTYPE_PPC440SX:
        case CPUTYPE_PPC440SP:
        case CPUTYPE_P10XX:
            return "NOFPU";

        default:
            return fam == CPUFAMILY_E500 ? "NOFPU" : "PowerPC";
    }
#else
    // A 68k build can't ask the PowerPC. Most have an FPU.
    return "PowerPC";
#endif
}

//------------------------------------------------------------------------------
// Name:        h_fpu_arm
// Description: Helper for n_database. The FPU of AROS's ARM: VFP or none, as
//              its processor.resource tells, or 'Unknown'.
// Input:       ---
// Return:      const char *: FPU type.
//------------------------------------------------------------------------------
static const char *h_fpu_arm(void)
{
#if defined(__AROS__) && !defined(LG_TEST)
    APTR ProcessorBase = OpenResource("processor.resource");

    if(ProcessorBase)
    {
        // Neither TRUE nor FALSE: not answered.
        BOOL vfp = -1;
        struct TagItem tags[] = {{GCIT_SupportsVFP, (IPTR) &vfp},
                                 {TAG_DONE, TAG_DONE}};
        GetCPUInfo(tags);

        if(vfp == TRUE || vfp == FALSE)
        {
            return vfp ? "VFP" : "NOFPU";
        }
    }
#endif
    return "unknown";
}

//------------------------------------------------------------------------------
// Name:        h_fpu_true
// Description: Helper for n_database. The FPU there is ("fpu-model"), not that
//              of a 680x0 emulation: 'PowerPC', 'X87', 'VFP', the 680x0's, or
//              'NOFPU'.
// Input:       sys_t sys:  The running system.
//              cpu_t cpu:  The CPU there is.
// Return:      const char *: FPU type.
//------------------------------------------------------------------------------
static const char *h_fpu_true(sys_t sys, cpu_t cpu)
{
    switch(cpu)
    {
        case POWERPC:
            // Every PowerPC MorphOS and AROS run on has an FPU.
            return sys == SYS_OS4 ? h_fpu_os4() : "PowerPC";

        case X86:
        case X86_64:
            return "X87";

        case ARM:
        case ARM64:
            return h_fpu_arm();

        case NONE:
            return "unknown";

        default:
            return h_fpu_68k(h_attn(), true);
    }
}

//------------------------------------------------------------------------------
// Name:        h_fpu_compat
// Description: Helper for n_database. The FPU as the system's own Installer
//              answers it ("fpu"): 44.10's order on AmigaOS 3, AROS m68k and
//              under AmigaOS 4 (53.2: "68881"), the most exact flag under
//              MorphOS (its Installer: "FPU40"). Elsewhere on AROS, whose own
//              Installer leaves it unanswered, the truth.
// Input:       sys_t sys:  The running system.
//              cpu_t cpu:  The CPU there is.
// Return:      const char *: FPU type.
//------------------------------------------------------------------------------
static const char *h_fpu_compat(sys_t sys, cpu_t cpu)
{
    if(sys == SYS_MORPHOS || sys == SYS_OS4 || h_is_68k(cpu))
    {
        return h_fpu_68k(h_attn(), sys == SYS_MORPHOS);
    }

    return h_fpu_true(sys, cpu);
}

//------------------------------------------------------------------------------
// Name:        h_vblank
// Description: Helper for n_database. Get vblank frequency, exec's own on
//              OS 4 and AROS m68k too, not a fixed 50.
// Input:       ---
// Return:      int: vblank frequency.
//------------------------------------------------------------------------------
static int h_vblank(void)
{
#if (defined(__amigaos3__) || defined(__amigaos4__) || \
     (defined(__AROS__) && defined(__mc68000__))) && !defined(LG_TEST)
    return ((struct ExecBase *) SysBase)->VBlankFrequency;
#else
    return 50;
#endif
}

//------------------------------------------------------------------------------
// graphics.library's ChipRevBits0 (graphics/gfxbase.h), here for every build.
//------------------------------------------------------------------------------
enum {C_HR_AGNUS = 1 << 0, C_HR_DENISE = 1 << 1, C_AA_ALICE = 1 << 2,
      C_AA_LISA = 1 << 3};

//------------------------------------------------------------------------------
// Name:        h_chipbits
// Description: Helper for n_database. graphics.library's ChipRevBits0: the
//              chipset, real or emulated. AmigaOS 4 and MorphOS set it for
//              their emulation (53.2 answers "AA", MorphOS's Installer "ECS").
// Input:       ---
// Return:      unsigned: ChipRevBits0, 0 where there are none.
//------------------------------------------------------------------------------
static unsigned h_chipbits(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    return ((struct GfxBase *) GfxBase)->ChipRevBits0;
#else
    return 0;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_chipset
// Description: Helper for n_database. Is there a chipset: an Amiga, real or
//              emulated (UAE), or a Vampire, under AmigaOS 3 or AROS m68k? Not
//              under AmigaOS 4, MorphOS or AROS off the 680x0: RTG only.
// Input:       sys_t sys:  The running system.
// Return:      bool: 'true' if there is, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_chipset(sys_t sys)
{
    return sys == SYS_680X0 || (sys == SYS_AROS && h_is_68k(h_cpu_true(sys)));
}

//------------------------------------------------------------------------------
// Name:        h_chip_word
// Description: Helper for n_database. The chipset as CBM Installer 44.10 names
//              it: 'AA' (Alice), 'ECS' (ECS Agnus) or 'AGNUS'.
// Input:       unsigned bits:  ChipRevBits0.
// Return:      const char *: The chipset.
//------------------------------------------------------------------------------
static const char *h_chip_word(unsigned bits)
{
    return (bits & C_AA_ALICE) ? "AA" : (bits & C_HR_AGNUS) ? "ECS" : "AGNUS";
}

//------------------------------------------------------------------------------
// Name:        h_chiprev_compat
// Description: Helper for n_database. The chipset as the system's own Installer
//              answers it ("chiprev"): 44.10's reading of ChipRevBits0 on
//              AmigaOS 3 and AROS m68k, and the emulated chipset that AmigaOS
//              4 and MorphOS set there. AROS's own Installer leaves "chiprev"
//              unanswered, so off the 680x0 it is the truth: 'RTG'.
// Input:       sys_t sys:  The running system.
// Return:      const char *: The chipset.
//------------------------------------------------------------------------------
static const char *h_chiprev_compat(sys_t sys)
{
    switch(sys)
    {
        case SYS_680X0:
        case SYS_OS4:
        case SYS_MORPHOS:
            return h_chip_word(h_chipbits());

        case SYS_AROS:
            return h_chipset(sys) ? h_chip_word(h_chipbits()) : "RTG";

        default:
            return "unknown";
    }
}

//------------------------------------------------------------------------------
// Name:        h_chiprev_true
// Description: Helper for n_database. The chipset there is ("chiprev-name"):
//              'AA', 'ECS' or 'AGNUS' where there is one, 'RTG' where there is
//              none (AmigaOS 4, MorphOS, AROS off the 680x0).
// Input:       sys_t sys:  The running system.
// Return:      const char *: The chipset.
//------------------------------------------------------------------------------
static const char *h_chiprev_true(sys_t sys)
{
    return sys == SYS_NONE ? "unknown" :
           h_chipset(sys) ? h_chip_word(h_chipbits()) : "RTG";
}

//------------------------------------------------------------------------------
// Name:        h_chiprev_detail
// Description: Helper for n_database. The chips ("chiprev-model"), to show and
//              log rather than to compare: 'Alice', 'ECS Agnus' or 'Agnus',
//              then 'Lisa', 'ECS Denise' or 'Denise', and 'SAGA' on an Apollo
//              core (the 68080, a Vampire). 'RTG' where there is no chipset.
// Input:       sys_t sys:  The running system.
//              char *buf:  Buffer for the names.
//              size_t len: Size of the buffer.
// Return:      -
//------------------------------------------------------------------------------
static void h_chiprev_detail(sys_t sys, char *buf, size_t len)
{
    if(!h_chipset(sys))
    {
        snprintf(buf, len, "%s", h_chiprev_true(sys));
        return;
    }

    unsigned bits = h_chipbits();

    snprintf(buf, len, "%s, %s%s",
             (bits & C_AA_ALICE) ? "Alice" :
             (bits & C_HR_AGNUS) ? "ECS Agnus" : "Agnus",
             (bits & C_AA_LISA) ? "Lisa" :
             (bits & C_HR_DENISE) ? "ECS Denise" : "Denise",
             (h_attn() & F_68080) ? ", SAGA" : "");
}

//------------------------------------------------------------------------------
// Name:        h_chipmem.
// Description: Helper for n_database. Get free chipmem in bytes.
// Input:       ---
// Return:      int32_t:    Free chipmem.
//------------------------------------------------------------------------------
static int32_t h_chipmem(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    return AvailMem(MEMF_CHIP);
#else
    // In test mode / on non Amigas we shouldn't report anything but a dummy
    // value. Doing so would create dependencies between test results and host
    // system. Pretend that we have 512 KiB free chipmem.
    return (int32_t) 1 << 19;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_totalmem.
// Description: Helper for n_database. Get free chipmem + fastmem in bytes.
// Input:       ---
// Return:      int32_t:    Free chipmem + fastmem.
//------------------------------------------------------------------------------
static int32_t h_totalmem(void)
{
#if defined(AMIGA) && !defined(LG_TEST)
    return AvailMem(MEMF_ANY);
#else
    // In test mode / on non Amigas we shouldn't report anything but a dummy
    // value. Doing so would create dependencies between test results and host
    // system. Pretend that we have 1 MiB free chipmem + fastmem.
    return (int32_t) 1 << 20;
#endif
}

//------------------------------------------------------------------------------
// (database <feature> [<checkvalue>])
//    return information about the Amiga that the Installer
//    is running on.
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_database(entry_p contxt)
{
    // We need at least one argument
    C_SANE(1, NULL);

    char *feat = str(C_ARG(1));

    // Two sets (issue #399): "cpu" and "fpu" as the system's own Installer
    // answers them, "cpu-name" and "fpu-name" the truth, "cpu-model" and
    // "fpu-model" the most detailed (for the FPU, the same word). From the
    // system InstallerLG runs on, not from the build.
    if(strcasecmp(feat, "cpu") == 0 || strcasecmp(feat, "cpu-model") == 0 ||
       strcasecmp(feat, "cpu-name") == 0)
    {
        sys_t sys = h_system();
        cpu_t cpu = h_cpu_true(sys);

        if(strcasecmp(feat, "cpu-model") == 0)
        {
            h_cpu_detail(sys, cpu, buf_get(B_KEY), buf_len());
        }
        else
        {
            snprintf(buf_get(B_KEY), buf_len(), "%s", h_cpu_str(
                     strcasecmp(feat, "cpu") == 0 ? h_cpu_compat(sys, cpu) :
                     cpu));
        }
    }
    else if(strcasecmp(feat, "os") == 0)
    {
        // Get host OS name.
        snprintf(buf_get(B_KEY), buf_len(), "%s", h_os_name());
    }
    else if(strcasecmp(feat, "graphics-mem") == 0)
    {
        // Get free chipmem.
        snprintf(buf_get(B_KEY), buf_len(), "%d", (int) h_chipmem());
    }
    else if(strcasecmp(feat, "total-mem") == 0)
    {
        // Get free fast + chipmem.
        snprintf(buf_get(B_KEY), buf_len(), "%d", (int) h_totalmem());
    }
    else if(strcasecmp(feat, "fpu") == 0 || strcasecmp(feat, "fpu-name") == 0 ||
            strcasecmp(feat, "fpu-model") == 0)
    {
        sys_t sys = h_system();
        cpu_t cpu = h_cpu_true(sys);

        snprintf(buf_get(B_KEY), buf_len(), "%s",
                 strcasecmp(feat, "fpu") == 0 ? h_fpu_compat(sys, cpu) :
                 h_fpu_true(sys, cpu));
    }
    else if(strcasecmp(feat, "vblank") == 0)
    {
        // Get host vblank frequency.
        snprintf(buf_get(B_KEY), buf_len(), "%d", (int) h_vblank());
    }
    else if(strcasecmp(feat, "chiprev") == 0 ||
            strcasecmp(feat, "chiprev-name") == 0)
    {
        // Get host graphics chip: as the system's own Installer answers it,
        // or the truth ('RTG' where there is no chipset).
        sys_t sys = h_system();

        snprintf(buf_get(B_KEY), buf_len(), "%s",
                 strcasecmp(feat, "chiprev") == 0 ? h_chiprev_compat(sys) :
                 h_chiprev_true(sys));
    }
    else if(strcasecmp(feat, "chiprev-model") == 0)
    {
        // The chips by name, to show and log.
        h_chiprev_detail(h_system(), buf_get(B_KEY), buf_len());
    }
    else
    {
        // Invalid key.
        snprintf(buf_get(B_KEY), buf_len(), "%s", "unknown");
    }

    // Are we testing for a specific value?
    if(exists(C_ARG(2)))
    {
        // A number, 1 on a match and 0 if not, as CBM Installer 44.10 does
        // (0x9246): "" would be false as well, but not equal to 0. A call
        // has a check value every time or never, so the type doesn't change
        // between runs of one call. The STRING's name, 1 byte, goes with
        // it: str() of a NUMBER writes into its name if it has one.
        if(contxt->resolved->type == STRING)
        {
            free(contxt->resolved->name);
            contxt->resolved->name = NULL;
            contxt->resolved->type = NUMBER;
        }

        R_NUM(strcasecmp(buf_put(B_KEY), str(C_ARG(2))) == 0 ? 1 : 0);
    }

    // Return result as string.
    R_STR(DBG_ALLOC(strdup(buf_put(B_KEY))));
}

//------------------------------------------------------------------------------
// (earlier <file1> <file2>)
//     true if file1 earlier than file2
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_earlier(entry_p contxt)
{
    // We need two filenames.
    C_SANE(2, NULL);

    // One struct per file.
    struct stat old, new;

    // Get information about the first file.
    if(DBG_ZERO(stat(str(C_ARG(1)), &old)))
    {
        // Could not read from file / dir.
        ERR(ERR_READ, str(C_ARG(1)));
        R_NUM(LG_FALSE);
    }

    // Get information about the second file.
    if(DBG_ZERO(stat(str(C_ARG(2)), &new)))
    {
        // Could not read from file / dir.
        ERR(ERR_READ, str(C_ARG(2)));
        R_NUM(LG_FALSE);
    }

    // Is the first older than the second one?
    R_NUM(old.st_mtime < new.st_mtime ? 1 : 0);
}

//------------------------------------------------------------------------------
// (getassign <name> <opts>)
//     return value of logical name (no `:') `<opts>': 'v'-volumes,
//     'a'-assigns, 'd'-devices
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getassign(entry_p contxt)
{
    // We need one or more arguments.
    C_SANE(1, NULL);

    // On non Amiga systems, or in test mode, this is a stub.
#if defined(AMIGA) && !defined(LG_TEST)
    struct DosList *dl;
    const char *asn = str(C_ARG(1));
    size_t asnl = strlen(asn);

    if(!asnl)
    {
        // Invalid assign; an empty string is how the CBM installer fails.
        R_EST;
    }

    // The second argument is optional.
    entry_p option = C_ARG(2);

    // The bitmask must contain at least this LDF_READ.
    ULONG msk = LDF_READ;

    // Parse the option string if it exists.
    if(exists(option))
    {
        const char *o = str(option);

        if(*o)
        {
            // Translate from Installer speak to DOS speak.
            while(*o)
            {
                msk |= (*o == 'v') ? LDF_VOLUMES : 0;
                msk |= (*o == 'd') ? LDF_DEVICES : 0;
                msk |= (*o == 'a') ? LDF_ASSIGNS : 0;
                o++;
            }
        }
        else
        {
            // The CBM installer returns an empty string if option is empty.
            R_EST;
        }
    }
    else
    // The default behaviour, when no option string is present, is to look for
    // logical assignments.
    {
        msk |= LDF_ASSIGNS;
    }

    // Prepare to walk the device list.
    dl = (struct DosList *) LockDosList(msk);

    if(dl)
    {
        ULONG bits[] = { LDF_ASSIGNS, LDF_VOLUMES, LDF_DEVICES, 0 };

        // Iterate over all flags.
        for(size_t i = 0; bits[i]; i++)
        {
            // For all flags matching the option string (or its absence),
            // traverse the doslist.
            if(msk & bits[i])
            {
                struct DosList *dc = (struct DosList *)
                                      NextDosEntry(dl, bits[i]);
                while(dc)
                {
                    const char *n = B2CSTR(dc->dol_Name);

                    // Ignore case when looking for match.
                    if(!strcasecmp(asn, n))
                    {
                        // Unlock doslist and allocate memory to hold path.
                        char *r = DBG_ALLOC(calloc(PATH_MAX, 1));
                        UnLockDosList(msk);

                        // Exit on OOM.
                        LG_ASSERT(r, end());

                        // The form common to all types.
                        snprintf(r, PATH_MAX, "%s:", n);

                        // Logical assignments. Get full path from lock.
                        if(bits[i] == LDF_ASSIGNS)
                        {
                            BPTR l = (BPTR) Lock(r, ACCESS_READ);

                            if(l)
                            {
                                NameFromLock(l, r, PATH_MAX);
                                UnLock(l);
                            }
                        }
                        // Devices. Like the CBM installer, return the name
                        // of the volume in the device, e.g. "Work:" for DH1.
                        // Without one, the device name as given if the
                        // option string is "d", otherwise nothing.
                        else if(bits[i] == LDF_DEVICES)
                        {
                            struct Process *p = (struct Process *)
                                                FindTask(NULL);
                            APTR w = p->pr_WindowPtr;
                            p->pr_WindowPtr = (APTR) -1L;
                            BPTR l = (BPTR) Lock(r, ACCESS_READ);
                            p->pr_WindowPtr = w;

                            if(l && NameFromLock(l, r, PATH_MAX))
                            {
                                UnLock(l);
                            }
                            else
                            {
                                UnLock(l);

                                if((bits[i] | LDF_READ) == msk)
                                {
                                    snprintf(r, PATH_MAX, "%s", asn);
                                }
                                else
                                {
                                    // Clear.
                                    r[0] = '\0';
                                }
                            }
                        }

                        // Success.
                        R_STR(r);
                    }
                    else
                    {
                        // No match. Next list item.
                        dc = (struct DosList *) NextDosEntry(dc, bits[i]);
                    }
                }
            }
        }

        // Not found.
        UnLockDosList(msk);
    }
    else
    {
        // Could not lock doslist. I'm not sure this can happen. I believe
        // LockDosList will block until the end of time if a problem occurs.
        ERR(ERR_READ, asn);
    }
#endif /* AMIGA && !LG_TEST */

    // Return empty string on failure.
    R_EST;
}

#ifdef __amigaos4__
#  define __DMP(L) ((L)->dol_Port)
#else
#  define __DMP(L) ((L)->dol_Task)
#endif

//------------------------------------------------------------------------------
// (getdevice <path>)
//     returns name of device upon which <path> resides
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getdevice(entry_p contxt)
{
    // We need a path.
    C_SANE(1, NULL);

#if defined(AMIGA) && !defined(LG_TEST)
    // Like the CBM installer (0x61ae), take the handler of <path>, which only
    // needs the device, volume or assign part of it to exist, and look for the
    // device that has the same handler. On failure, "" and no error.
    struct DevProc *dvp = GetDeviceProc(str(C_ARG(1)), NULL);

    if(dvp)
    {
        const struct MsgPort *mp = dvp->dvp_Port;
        FreeDeviceProc(dvp);

        if(mp)
        {
            ULONG msk = LDF_READ | LDF_DEVICES;
            struct DosList *dl = (struct DosList *) LockDosList(msk);

            do
            {
                // Search for <path> handler in the list of devices.
                dl = (struct DosList *) NextDosEntry(dl, LDF_DEVICES);
            }
            while(dl && mp != __DMP(dl));

            // Did we find the device?
            if(dl && B2CSTR(dl->dol_Name))
            {
                // Copy device name before unlocking just in case.
                char *dev = DBG_ALLOC(strdup(B2CSTR(dl->dol_Name)));
                UnLockDosList(msk);
                R_STR(dev);
            }

            UnLockDosList(msk);
        }
    }
#endif /* AMIGA && !LG_TEST */

    // Return empty string on failure.
    R_EST;
}

//------------------------------------------------------------------------------
// (getdiskspace <pathname> [<unit>])                                    (V44)
//     return available space
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_getdiskspace(entry_p contxt)
{
    // We need a path.
    C_SANE(1, NULL);

#ifdef AMIGA
    // The path, evaluated before the requesters are turned off.
    const char *n = str(C_ARG(1));
#endif /* AMIGA */

    // The unit, if any. The CBM installer takes "B", "K", "M" or "G", in upper
    // or lower case, and stops at anything else ("Illegal space unit.") before
    // it looks at the disk. Only fail if we're in 'strict' mode. Otherwise, the
    // first letter counts, and one that isn't K, M or G means bytes.
    const char *u = exists(C_ARG(2)) ? str(C_ARG(2)) : "B";

    if(get_num(contxt, "@strict") && strcasecmp(u, "B") && strcasecmp(u, "K") &&
       strcasecmp(u, "M") && strcasecmp(u, "G"))
    {
        ERR(ERR_VAL_INVALID, u);
        R_NUM(LG_FALSE);
    }

#ifdef AMIGA
    // Like the CBM installer, no requesters and no error. A bad path, or one
    // that the file system can't tell about, gives 0 like CBM Installer 43.3
    // (0x86b0), not the -1 of the Installer.guide: scripts compare the result
    // with the space they need, e.g. (if (< (getdiskspace d) n) (abort ..)),
    // and must go on where 43.3 does (ShadowofTimeD, d not made yet, n 0).
    struct Process *p = (struct Process *) FindTask(NULL);
    APTR w = p->pr_WindowPtr;
    p->pr_WindowPtr = (APTR) -1L;

    // Attempt to lock path.
    BPTR lock = (BPTR) Lock(n, ACCESS_READ);
    struct InfoData id;

    // Retrieve information from lock.
    if(lock && Info(lock, &id))
    {
        long long free = (long long) (id.id_NumBlocks - id.id_NumBlocksUsed)
                                      * id.id_BytesPerBlock;
        // Release lock ASAP.
        UnLock(lock);
        p->pr_WindowPtr = w;
#else /* !AMIGA */
        long long free = 1 << 30;
#endif /* AMIGA */

        // From the Installer.guide 1.20:
        //
        // The parameter <unit> is optional and defines the unit for the
        // returned disk space: "B" (or omitted) is "Bytes", "K" is
        // "Kilobytes", "M" is "Megabytes" and "G" is "Gigabytes".
        switch(*u)
        {
            case 'K':
            case 'k':
                free >>= 10;
                break;

            case 'M':
            case 'm':
                free >>= 20;
                break;

            case 'G':
            case 'g':
                free >>= 30;
                break;
        }

        // Cap the return value.
        R_NUM(free > INT_MAX ? INT_MAX : (int32_t) free);
#ifdef AMIGA
    }

    // Lock() or Info() failed.
    UnLock(lock);
    p->pr_WindowPtr = w;
    R_NUM(0);
#endif /* AMIGA */
}

//------------------------------------------------------------------------------
// (getenv <name>)
//     return value of environment variable
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getenv(entry_p contxt)
{
    // We need a variable name.
    C_SANE(1, NULL);

    const char *var = str(C_ARG(1)), *val = NULL;
#ifdef AMIGA
    // Read the variable as it is, linefeeds included, like the CBM installer
    // does (GVF_BINARY_VAR). Without it GetVar stops at the first linefeed,
    // and scripts that cut the linefeed from a variable written by a shell
    // redirection, (substr v 0 (- (strlen v) 1)), lose the last character.
    // GetVar doesn't seem to terminate strings for binary variables (MorphOS).
    // This is probably why getenv() sometimes returns garbage. Using GetVar()
    // we can check for empty files and terminate the return value ourselves.
    // The CBM installer suffers from the same problem on MorphOS, empty files
    // will generate strange results, typically values of a non-empty variable
    // will show up later in the ones that are supposed to be blank.
    char *buf = buf_get(B_KEY);
    LONG len = GetVar(var, buf, buf_len(), GVF_BINARY_VAR);

    if(len > 0)
    {
        // A value that didn't fit is cut short.
        buf[(size_t) len < buf_len() ? (size_t) len : buf_len() - 1] = '\0';
        val = buf;
    }

    (void) buf_put(B_KEY);
#else
    // The civilized way of doing things.
    val = DBG_ADDR(getenv(var));
#endif

    if(val)
    {
        // Return what we found.
        R_STR(DBG_ALLOC(strdup(val)));
    }

    // Nothing found, return empty string.
    R_EST;
}

//------------------------------------------------------------------------------
// (getsize <file>)
//     return size
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getsize(entry_p contxt)
{
    // We need a file name.
    C_SANE(1, NULL);

    const char *name = str(C_ARG(1));

    // A drawer is 0, as in Installer 44.10, which returns the fib_Size of an
    // Examine() of a Lock() on the name (0x1a70a), 0 for a drawer on FFS, and
    // -1 when the Lock() fails. Before, a drawer was -1 (it can't be opened).
    if(h_exists(name) == LG_DIR)
    {
        R_NUM(0);
    }

    // Open file in read only mode.
    FILE *file = DBG_FOPEN(h_fopen(contxt, name, "r", true));

    if(file)
    {
        // Seek to the end of the file.
        fseek(file, 0L, SEEK_END);

        // Let the result be the position.
        int32_t res = (int32_t) ftell(file);

        // We're done.
        h_fclose(&file);

        // Return position.
        R_NUM(res);
    }

    // Don't fail in sloppy mode.
    if(get_num(contxt, "@strict"))
    {
        ERR(ERR_READ_FILE, name);
    }

    // Unknown size.
    R_NUM(-1);
}

//------------------------------------------------------------------------------
// (getsum <file>)
//     return checksum of file for comparison purposes
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getsum(entry_p contxt)
{
    // We need a filename.
    C_SANE(1, NULL);

    const char *name = str(C_ARG(1));
    FILE *file = DBG_FOPEN(h_fopen(contxt, name, "r", false));

    if(file)
    {
        // The CBM installer's checksum: the sum of the file's 32-bit big
        // endian words, modulo 2^32, the last one padded with zeroes. Scripts
        // compare it with values that the CBM installer gave (ShowConfigEnh).
        uint32_t sum = 0;
        unsigned char lwd[4];
        size_t len;

        // Like the CBM installer, stop after the first short read.
        do
        {
            uint32_t val = 0;
            len = fread(lwd, 1, sizeof(lwd), file);

            for(size_t i = 0; i < sizeof(lwd); i++)
            {
                val = (val << 8) | (i < len ? lwd[i] : 0U);
            }

            sum += val;
        }
        while(len == sizeof(lwd));

        if(!ferror(file))
        {
            // File completed.
            h_fclose(&file);

            // Return checksum, a signed number like the CBM installer's.
            R_NUM((int32_t) sum);
        }

        // I/O error. Close and bail.
        h_fclose(&file);
    }

    // Could not read from file.
    ERR(ERR_READ_FILE, name);
    R_NUM(LG_FALSE);
}

//------------------------------------------------------------------------------
// Name:        h_getversion_rsp
// Description: Helper for h_getversion_rsp and h_getversion_dev. Get resident
//              version from Resident struct.
// Input:       const struct Resident *rsp: Resident struct from FindResident.
// Return:      int32_t:                    Resident version.
//------------------------------------------------------------------------------
#if defined(AMIGA) && !defined(LG_TEST)
static int32_t h_getversion_rsp(const struct Resident *rsp)
{
    if(!rsp)
    {
        // Invalid.
        return LG_NOVER;
    }

    // Major and revision, int as %d wants.
    int maj, rev;

    // The id string may be missing. If not, start at the first digit.
    const char *ids = rsp->rt_IdString;

    // Find the revision in the id string. The major part of our parsed result
    // should match rt_Version.
    if(ids && sscanf(ids + strcspn(ids, "0123456789"), "%d.%d", &maj, &rev) == 2
       && maj == rsp->rt_Version)
    {
        // We found both major and revision.
        return (maj << 16) | rev;
    }

    // Don't trust the parsed result. Revision unknown.
    return rsp->rt_Version << 16;
}
#endif

//------------------------------------------------------------------------------
// Name:        h_getversion_res
// Description: Helper for n_getversion. Get resident version.
// Input:       char *name: Resident name.
// Return:      int32_t:    Resident version.
//------------------------------------------------------------------------------
static int32_t h_getversion_res(const char *name)
{
#if defined(AMIGA) && !defined(LG_TEST)
    int32_t ver = LG_NOVER;

    // First where the CBM installer 44.10 looks (0x8e06): the libraries and
    // devices that are open, the library list, then the device list. A
    // device that isn't in ROM, loaded from DEVS: and open, was 0 here
    // (#196).
    Forbid();

    const struct Library *lib = (struct Library *)
        FindName(&((struct ExecBase *) SysBase)->LibList, name);

    if(!lib)
    {
        lib = (struct Library *)
            FindName(&((struct ExecBase *) SysBase)->DeviceList, name);
    }

    if(lib)
    {
        ver = (lib->lib_Version << 16) | lib->lib_Revision;
    }

    Permit();

    // Then, unlike 44.10, the resident modules: ROM modules and resources
    // such as ram-handler or battclock.resource, 0 there (the user,
    // 2026-12-21, #196: "lg is better than cbm in this case").
    if(ver == LG_NOVER)
    {
        ver = h_getversion_rsp(FindResident(name));
    }

    return ver;
#else
    (void) name;
    return LG_NOVER;
#endif
}

//------------------------------------------------------------------------------
// Name:        h_strtol
// Description: Helper for h_getversion_str. Read a decimal number the way
//              StrToLong() in dos.library does: leading spaces and tabs are
//              skipped and an optional sign is allowed.
// Input:       const char *txt:    String, ending with '\0'.
//              int32_t *val:       The number.
// Return:      size_t:             Characters read, 0 if there is no number.
//------------------------------------------------------------------------------
static size_t h_strtol(const char *txt, int32_t *val)
{
    size_t pos = strspn(txt, " \t");
    bool neg = txt[pos] == '-';
    uint32_t acc = 0;

    pos += (txt[pos] == '-' || txt[pos] == '+') ? 1 : 0;

    if(!isdigit((unsigned char) txt[pos]))
    {
        return 0;
    }

    while(isdigit((unsigned char) txt[pos]))
    {
        acc = acc * 10 + (uint32_t) (txt[pos++] - '0');
    }

    *val = neg ? (int32_t) (0 - acc) : (int32_t) acc;
    return pos;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_str
// Description: Helper for h_getversion_key. Get the version from what follows
//              '$VER: ', the way the CBM installer does it: skip the first
//              word, the name, and read 'version.revision' from the first
//              word after it that begins with a digit. Words end at a space, a
//              line feed or '\0'.
// Input:       const char *txt:    What follows '$VER: ', ending with '\0'.
// Return:      int32_t:            Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_str(const char *txt)
{
    size_t pos = strspn(txt, " ");

    // Skip the name, and then words until one begins with a digit. A carriage
    // return ends the search, but not a word (as in the CBM installer).
    do
    {
        pos += strcspn(txt + pos, " \n");
        pos += strspn(txt + pos, " ");
    }
    while(txt[pos] && txt[pos] != '\n' && txt[pos] != '\r' &&
          !isdigit((unsigned char) txt[pos]));

    int32_t maj = 0, rev = 0;
    size_t len = isdigit((unsigned char) txt[pos]) ? h_strtol(txt + pos, &maj)
                 : 0;

    // A '.' must follow, spaces before it are allowed.
    if(!len || !txt[pos += len])
    {
        return LG_NOVER;
    }

    pos += strspn(txt + pos, " ");

    if(txt[pos] != '.' || !h_strtol(txt + pos + 1, &rev))
    {
        return LG_NOVER;
    }

    return (int32_t) (((uint32_t) maj << 16) | (uint32_t) rev);
}

//------------------------------------------------------------------------------
// Name:        h_getversion_key
// Description: Helper for h_getversion_file. Get file version from its version
//              string, '$VER: name version.revision'. Like the CBM installer,
//              go on to the next '$VER: ' if there is no version after one.
// Input:       FILE *file: Open file.
// Return:      int32_t:    File version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_key(FILE *file)
{
    // Version key string.
    const char *key = "$VER: ";
    size_t ndx = 0;

    for(int chr = fgetc(file); chr != EOF; chr = fgetc(file))
    {
        // A character that doesn't match may begin the key, as in '$$VER: '.
        ndx = chr == key[ndx] ? ndx + 1 : (chr == key[0] ? 1 : 0);

        if(key[ndx])
        {
            continue;
        }

        // Read what follows the key, as much as the CBM installer does.
        long top = ftell(file);
        char *buf = buf_get(B_KEY);
        size_t len = fread(buf, 1, buf_len() < 1024 ? buf_len() : 1024, file);
        buf[len] = '\0';

        int32_t ver = h_getversion_str(buf_put(B_KEY));

        // Go on after the key if there is no version.
        if(ver != LG_NOVER || top < 0 || fseek(file, top, SEEK_SET))
        {
            return ver;
        }

        ndx = 0;
    }

    // No version.
    return LG_NOVER;
}

// Hunk file reader, used by h_getversion_hunk.
struct hunk_t
{
    const unsigned char *dat;   // File contents.
    size_t len;                 // File size.
    size_t pos;                 // Read position.
    bool err;                   // Read past the end or invalid hunk.
};

//------------------------------------------------------------------------------
// Name:        h_hunk_get
// Description: Helper for h_getversion_hunk. Read a big endian word or long.
// Input:       struct hunk_t *hnk: Hunk file reader.
//              size_t siz:         Size, 2 or 4.
// Return:      uint32_t:           Value or 0 on read past the end.
//------------------------------------------------------------------------------
static uint32_t h_hunk_get(struct hunk_t *hnk, size_t siz)
{
    uint32_t val = 0;

    // Fail on read past the end.
    if(hnk->err || siz > hnk->len - hnk->pos)
    {
        hnk->err = true;
        return 0;
    }

    // Big endian word or long.
    while(siz--)
    {
        val = (val << 8) | hnk->dat[hnk->pos++];
    }

    return val;
}

//------------------------------------------------------------------------------
// Name:        h_hunk_skip
// Description: Helper for h_getversion_hunk. Skip longs.
// Input:       struct hunk_t *hnk: Hunk file reader.
//              uint32_t cnt:       Number of longs.
// Return:      -
//------------------------------------------------------------------------------
static void h_hunk_skip(struct hunk_t *hnk, uint32_t cnt)
{
    // Fail on skip past the end.
    if(hnk->err || cnt > (hnk->len - hnk->pos) / 4)
    {
        hnk->err = true;
        return;
    }

    hnk->pos += (size_t) cnt * 4;
}

//------------------------------------------------------------------------------
// Name:        h_hunk_walk
// Description: Helper for h_getversion_hunk. Read the blocks of one hunk, up to
//              and including its HUNK_END. Get the position and size of its
//              contents and, if asked, the hunk that a 32 bit relocation at a
//              given offset refers to.
// Input:       struct hunk_t *hnk: Hunk file reader, at the start of the hunk.
//              size_t *pos:        Position of the contents.
//              size_t *siz:        Size of the contents.
//              uint32_t off:       Offset of the relocation to look for.
//              uint32_t *tgt:      Hunk the relocation refers to, UINT32_MAX
//                                  if there is none at 'off'.
// Return:      bool:               'true' on success, 'false' on error.
//------------------------------------------------------------------------------
static bool h_hunk_walk(struct hunk_t *hnk, size_t *pos, size_t *siz,
                        uint32_t off, uint32_t *tgt)
{
    *pos = *siz = 0;
    *tgt = UINT32_MAX;

    while(!hnk->err)
    {
        // Block type without memory flags.
        uint32_t typ = h_hunk_get(hnk, 4) & 0x3fffffff, cnt, hnk_n;

        switch(typ)
        {
            // HUNK_NAME, HUNK_DEBUG.
            case 0x3e8:
            case 0x3f1:
                h_hunk_skip(hnk, h_hunk_get(hnk, 4));
                break;

            // HUNK_CODE, HUNK_DATA.
            case 0x3e9:
            case 0x3ea:
                cnt = h_hunk_get(hnk, 4) & 0x3fffffff;
                *pos = hnk->pos;
                h_hunk_skip(hnk, cnt);
                *siz = hnk->err ? 0 : (size_t) cnt * 4;
                break;

            // HUNK_BSS, no contents.
            case 0x3eb:
                (void) h_hunk_get(hnk, 4);
                break;

            // HUNK_RELOC32: count, hunk and offsets as longs.
            case 0x3ec:
                for(cnt = h_hunk_get(hnk, 4); cnt && !hnk->err;
                    cnt = h_hunk_get(hnk, 4))
                {
                    for(hnk_n = h_hunk_get(hnk, 4); cnt-- && !hnk->err;)
                    {
                        *tgt = h_hunk_get(hnk, 4) == off ? hnk_n : *tgt;
                    }
                }
                break;

            // HUNK_DREL32 (as LoadSeg reads it), HUNK_RELOC32SHORT: count,
            // hunk and offsets as words, padded to a long.
            case 0x3f7:
            case 0x3fc:
                for(cnt = h_hunk_get(hnk, 2); cnt && !hnk->err;
                    cnt = h_hunk_get(hnk, 2))
                {
                    for(hnk_n = h_hunk_get(hnk, 2); cnt-- && !hnk->err;)
                    {
                        *tgt = h_hunk_get(hnk, 2) == off ? hnk_n : *tgt;
                    }
                }
                (void) ((hnk->pos & 2) ? h_hunk_get(hnk, 2) : 0);
                break;

            // HUNK_SYMBOL: name length, name and value.
            case 0x3f0:
                for(cnt = h_hunk_get(hnk, 4); cnt && !hnk->err;
                    cnt = h_hunk_get(hnk, 4))
                {
                    h_hunk_skip(hnk, cnt);
                    h_hunk_skip(hnk, 1);
                }
                break;

            // HUNK_END.
            case 0x3f2:
                return true;

            // Anything else is not supported.
            default:
                hnk->err = true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_ids
// Description: Helper for h_getversion_hunk and h_getversion_elf. Get the
//              version from a RomTag ID string, as the CBM installer does it:
//              from the end, skipping text in parentheses, find the last
//              'version.revision'.
// Input:       const char *ids:    ID string.
//              size_t max:         Size of the buffer it is in.
// Return:      int32_t:            Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_ids(const char *ids, size_t max)
{
    const char *nul = memchr(ids, '\0', max);

    // The string must end inside the buffer.
    if(!nul)
    {
        return LG_NOVER;
    }

    // Look from the end, the first character is never looked at.
    for(size_t ndx = (size_t) (nul - ids); ndx-- > 1;)
    {
        if(ids[ndx] == ')')
        {
            // Skip to '(' and the character before it.
            while(ndx > 0 && ids[ndx] != '(')
            {
                ndx--;
            }

            if(ndx < 2)
            {
                break;
            }

            ndx--;
        }
        else if(ids[ndx] == '.' && isdigit((unsigned char) ids[ndx + 1]) &&
                isdigit((unsigned char) ids[ndx - 1]))
        {
            // Beginning of the version.
            size_t maj = ndx - 1;

            while(maj > 0 && isdigit((unsigned char) ids[maj - 1]))
            {
                maj--;
            }

            uint32_t ver = (uint32_t) strtoul(ids + maj, NULL, 10),
                     rev = (uint32_t) strtoul(ids + ndx + 1, NULL, 10);

            return (int32_t) (((ver & 0xffff) << 16) | (rev & 0xffff));
        }
    }

    // No version.
    return LG_NOVER;
}

//------------------------------------------------------------------------------
// Name:        h_hunk_nth
// Description: Helper for h_getversion_auto. Find a hunk of a hunk file: its
//              contents and the hunk that a long in it is relocated to.
// Input:       const unsigned char *dat:   File contents.
//              size_t len:                 File size.
//              size_t top:                 Where the first hunk begins.
//              uint32_t fst:               Number of the first hunk.
//              uint32_t ndx:               Number of the hunk to find.
//              uint32_t off:               Offset of the long in that hunk.
//              size_t *pos:                Where its contents begin.
//              size_t *siz:                Size of its contents.
//              uint32_t *tgt:              Hunk the long is relocated to,
//                                          UINT32_MAX if it isn't.
// Return:      bool:                       'true' if the hunk was found.
//------------------------------------------------------------------------------
static bool h_hunk_nth(const unsigned char *dat, size_t len, size_t top,
                       uint32_t fst, uint32_t ndx, uint32_t off, size_t *pos,
                       size_t *siz, uint32_t *tgt)
{
    struct hunk_t hnk = { dat, len, top, false };

    for(uint32_t cur = fst; cur <= ndx; cur++)
    {
        if(!h_hunk_walk(&hnk, pos, siz, cur == ndx ? off : UINT32_MAX, tgt))
        {
            return false;
        }
    }

    return true;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_init
// Description: Helper for h_getversion_auto. Get lib_Version and lib_Revision
//              of a library base made by exec's InitStruct() from a data table
//              in memory cleared before, as the CBM installer does it. Only
//              the first 24 bytes of the base are kept.
// Input:       const unsigned char *hnk:   Contents of the hunk of the table.
//              size_t siz:                 Size of the hunk.
//              size_t pos:                 Offset of the table in the hunk.
// Return:      int32_t:                    Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_init(const unsigned char *hnk, size_t siz,
                                 size_t pos)
{
    unsigned char lib[24] = { 0 };
    uint64_t dst = 0;

    // Commands until a zero byte. Hunks are long aligned in memory, so an
    // offset in the hunk is even where the address is.
    while(pos < siz && hnk[pos])
    {
        // Action, element size (long, word, byte) and count.
        unsigned act = hnk[pos] >> 6 & 3, typ = hnk[pos] >> 4 & 3,
                 cnt = (hnk[pos] & 15) + 1u;

        // Size 3 is an invalid entry, exec gives a dead end alert.
        if(typ == 3)
        {
            return LG_NOVER;
        }

        size_t esz = typ == 0 ? 4 : (typ == 1 ? 2 : 1);

        if(act == 2)
        {
            // Byte offset.
            if(pos + 2 > siz)
            {
                return LG_NOVER;
            }

            dst = hnk[pos + 1];
            pos += 2;
        }
        else if(act == 3)
        {
            // 24 bit offset.
            if(pos + 4 > siz)
            {
                return LG_NOVER;
            }

            dst = (uint64_t) hnk[pos + 1] << 16 | (uint64_t) hnk[pos + 2] << 8 |
                  hnk[pos + 3];
            pos += 4;
        }
        else
        {
            // Go on where the last command stopped.
            pos++;
        }

        // Words and longs begin at an even address.
        pos += esz > 1 ? (pos & 1) : 0;

        // Repeat (action 1) one element or copy (0, 2, 3) them all.
        size_t src = act == 1 ? esz : esz * cnt;

        if(pos + src > siz)
        {
            return LG_NOVER;
        }

        for(unsigned ndx = 0; ndx < cnt; ndx++)
        {
            const unsigned char *val = hnk + pos + (act == 1 ? 0 : ndx * esz);

            for(size_t byt = 0; byt < esz; byt++, dst++)
            {
                if(dst < sizeof(lib))
                {
                    lib[dst] = val[byt];
                }
            }
        }

        // The next command begins at an even address.
        pos += src;
        pos += pos & 1;
    }

    // The table must end inside the hunk.
    if(pos >= siz)
    {
        return LG_NOVER;
    }

    // lib_Version and lib_Revision, struct Library offsets 20 and 22.
    uint32_t ver = (uint32_t) lib[20] << 8 | lib[21],
             rev = (uint32_t) lib[22] << 8 | lib[23];

    return (ver || rev) ? (int32_t) (ver << 16 | rev) : LG_NOVER;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_auto
// Description: Helper for h_getversion_hunk. Get the version of an autoinit
//              RomTag (RTF_AUTOINIT) the way the CBM installer does when the
//              ID string has none (0xa502 in 43.3): rt_Init points to the
//              autoinit table (data size, vectors, data table, init routine),
//              the library base is made from the data table with InitStruct()
//              and its lib_Version and lib_Revision are the version.
// Input:       const unsigned char *dat:   File contents.
//              size_t len:                 File size.
//              size_t top:                 Where the first hunk begins.
//              uint32_t fst:               Number of the first hunk.
//              uint32_t lst:               Number of the last hunk.
//              uint32_t cur:               Hunk of the RomTag.
//              uint32_t off:               Offset of the RomTag in it.
// Return:      int32_t:                    Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_auto(const unsigned char *dat, size_t len,
                                 size_t top, uint32_t fst, uint32_t lst,
                                 uint32_t cur, uint32_t off)
{
    size_t pos, siz;
    uint32_t tgt;

    // The RomTag and the hunk rt_Init is relocated to.
    if(!h_hunk_nth(dat, len, top, fst, cur, off + 22, &pos, &siz, &tgt) ||
       (size_t) off + 26 > siz || !(dat[pos + off + 10] & 0x80) || tgt < fst ||
       tgt > lst)
    {
        return LG_NOVER;
    }

    const unsigned char *rtp = dat + pos + off;
    uint32_t ini = (uint32_t) rtp[22] << 24 | (uint32_t) rtp[23] << 16 |
                   (uint32_t) rtp[24] << 8 | rtp[25];

    // The autoinit table and the hunk its data table is relocated to.
    if(!h_hunk_nth(dat, len, top, fst, tgt, ini + 8, &pos, &siz, &tgt) ||
       (size_t) ini + 12 > siz || tgt < fst || tgt > lst)
    {
        return LG_NOVER;
    }

    const unsigned char *aut = dat + pos + ini;
    uint32_t dsz = (uint32_t) aut[0] << 24 | (uint32_t) aut[1] << 16 |
                   (uint32_t) aut[2] << 8 | aut[3],
             tab = (uint32_t) aut[8] << 24 | (uint32_t) aut[9] << 16 |
                   (uint32_t) aut[10] << 8 | aut[11];

    // A base smaller than lib_Revision would be read past the memory the CBM
    // installer allocates, a huge one can't be allocated.
    if(dsz < 24 || dsz > 0x1000000)
    {
        return LG_NOVER;
    }

    // The data table.
    if(!h_hunk_nth(dat, len, top, fst, tgt, UINT32_MAX, &pos, &siz, &tgt) ||
       tab >= siz)
    {
        return LG_NOVER;
    }

    return h_getversion_init(dat + pos, siz, tab);
}

//------------------------------------------------------------------------------
// Name:        h_getversion_hunk
// Description: Helper for h_getversion_seg. Get the version of a hunk file
//              (AmigaOS 3) from the ID string of its first RomTag (struct
//              Resident), as the CBM installer does it for files without a
//              version string. The CBM installer LoadSegs the file and looks
//              from the start of the first hunk as far as four times its size
//              in memory, which often reaches the hunks loaded after it. Here
//              the hunks are assumed to be in memory one after another. If the
//              ID string has no version, an autoinit RomTag gives the version
//              of the library base made from it (h_getversion_auto).
// Input:       const unsigned char *dat:   File contents.
//              size_t len:                 File size.
// Return:      int32_t:                    Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_hunk(const unsigned char *dat, size_t len)
{
    struct hunk_t hnk = { dat, len, 0, false };

    // Executables begin with a HUNK_HEADER.
    if(h_hunk_get(&hnk, 4) != 0x3f3)
    {
        return LG_NOVER;
    }

    // Skip resident library names.
    for(uint32_t cnt = h_hunk_get(&hnk, 4); cnt && !hnk.err;
        cnt = h_hunk_get(&hnk, 4))
    {
        h_hunk_skip(&hnk, cnt);
    }

    // Table size, first and last hunk.
    (void) h_hunk_get(&hnk, 4);
    uint32_t fst = h_hunk_get(&hnk, 4), lst = h_hunk_get(&hnk, 4);

    if(hnk.err || lst < fst)
    {
        return LG_NOVER;
    }

    // The hunk sizes, read again below.
    struct hunk_t tab = hnk;

    // Skip the hunk sizes. Both memory flags set means an extra long.
    for(uint32_t ndx = fst; !hnk.err; ndx++)
    {
        if((h_hunk_get(&hnk, 4) >> 30) == 3)
        {
            (void) h_hunk_get(&hnk, 4);
        }

        if(ndx == lst)
        {
            break;
        }
    }

    // The hunks begin here.
    size_t top = hnk.pos, pos, siz, rel_p, rel_s;
    uint32_t tgt;

    // How far the CBM installer looks and how far into it the current hunk
    // is. In memory, a hunk takes its size and 8 bytes, rounded up to 8.
    uint64_t rng = 0, dst = 0;
    uint32_t mem = 0;

    for(uint32_t cur = fst; cur == fst || dst < rng; cur++)
    {
        // Size and memory type of the current hunk. Both memory flags set
        // means an extra long.
        uint32_t hsz = h_hunk_get(&tab, 4), typ = hsz >> 30;
        uint64_t all = (uint64_t) (hsz & 0x3fffffff) * 4 + 8;

        if(typ == 3)
        {
            (void) h_hunk_get(&tab, 4);
        }

        // The range is four times the size of the first hunk. Hunks of
        // another memory type are somewhere else in memory.
        if(cur == fst)
        {
            mem = typ;
            rng = all * 4;
        }

        // Get the contents of the current hunk.
        size_t beg = hnk.pos;

        if(tab.err || !h_hunk_walk(&hnk, &pos, &siz, UINT32_MAX, &tgt))
        {
            return LG_NOVER;
        }

        size_t nxt = hnk.pos;

        // Find the first RomTag, a struct Resident that points to itself.
        for(uint32_t off = 0; typ == mem && (size_t) off + 26 <= siz &&
            dst + off < rng; off += 2)
        {
            const unsigned char *rtp = dat + pos + off;

            // rt_MatchWord and rt_MatchTag.
            if(rtp[0] != 0x4a || rtp[1] != 0xfc || (((uint32_t) rtp[2] << 24) |
               ((uint32_t) rtp[3] << 16) | ((uint32_t) rtp[4] << 8) |
               rtp[5]) != off)
            {
                continue;
            }

            // rt_MatchTag must be relocated to the current hunk.
            hnk.pos = beg;

            if(!h_hunk_walk(&hnk, &rel_p, &rel_s, off + 2, &tgt) || tgt != cur)
            {
                continue;
            }

            // rt_IdString, an offset in the hunk it is relocated to.
            uint32_t ids = ((uint32_t) rtp[18] << 24) |
                           ((uint32_t) rtp[19] << 16) |
                           ((uint32_t) rtp[20] << 8) | rtp[21];

            hnk.pos = beg;
            int32_t ver = LG_NOVER;

            // Is there an ID string?
            if(h_hunk_walk(&hnk, &rel_p, &rel_s, off + 18, &tgt) &&
               tgt >= fst && tgt <= lst)
            {
                // Find the hunk of the ID string.
                hnk.pos = top;

                for(uint32_t ndx = fst, non; ndx <= tgt; ndx++)
                {
                    if(!h_hunk_walk(&hnk, &rel_p, &rel_s, UINT32_MAX, &non))
                    {
                        return LG_NOVER;
                    }
                }

                // The ID string must be inside the hunk.
                ver = ids < rel_s ? h_getversion_ids((const char *) dat +
                      rel_p + ids, rel_s - ids) : LG_NOVER;
            }

            // Without an ID string or a version in it, the CBM installer
            // makes the library base of an autoinit RomTag and reads it.
            return ver != LG_NOVER ? ver : h_getversion_auto(dat, len, top,
                   fst, lst, cur, off);
        }

        // On to the next hunk.
        dst += typ == mem ? (all + 7) & ~(uint64_t) 7 : 0;
        hnk.pos = nxt;

        if(cur == lst)
        {
            break;
        }
    }

    // No RomTag.
    return LG_NOVER;
}

// ELF file reader, used by h_getversion_elf.
struct elf_t
{
    const unsigned char *dat;   // File contents.
    size_t len;                 // File size.
    bool big;                   // Big endian.
    bool wide;                  // 64 bit.
    bool rel;                   // Relocatable object (ET_REL).
    uint64_t shoff;             // Section header table.
    uint64_t shentsize;         // Section header size.
    uint64_t shnum;             // Number of sections.
    bool err;                   // Read past the end or invalid file.
};

// Section header fields used by h_getversion_elf.
enum { ELF_TYPE, ELF_FLAGS, ELF_ADDR, ELF_OFFSET, ELF_SIZE, ELF_LINK, ELF_INFO };

//------------------------------------------------------------------------------
// Name:        h_elf_get
// Description: Helper for h_getversion_elf. Read a number in the byte order of
//              the file.
// Input:       struct elf_t *elf:  ELF file reader.
//              uint64_t pos:       File position.
//              size_t siz:         Size, 1 - 8.
// Return:      uint64_t:           Value or 0 on read past the end.
//------------------------------------------------------------------------------
static uint64_t h_elf_get(struct elf_t *elf, uint64_t pos, size_t siz)
{
    uint64_t val = 0;

    // Fail on read past the end.
    if(elf->err || pos > elf->len || siz > elf->len - pos)
    {
        elf->err = true;
        return 0;
    }

    // Big or little endian.
    for(size_t ndx = 0; ndx < siz; ndx++)
    {
        val = (val << 8) | elf->dat[pos + (elf->big ? ndx : siz - 1 - ndx)];
    }

    return val;
}

//------------------------------------------------------------------------------
// Name:        h_elf_shdr
// Description: Helper for h_getversion_elf. Read a section header field.
// Input:       struct elf_t *elf:  ELF file reader.
//              uint64_t sec:       Section index.
//              int fld:            ELF_TYPE, ELF_FLAGS, ... ELF_INFO.
// Return:      uint64_t:           Value or 0 on error.
//------------------------------------------------------------------------------
static uint64_t h_elf_shdr(struct elf_t *elf, uint64_t sec, int fld)
{
    // Field offsets and sizes in 32 and 64 bit files.
    static const unsigned char off[2][7] = {{ 4, 8, 12, 16, 20, 24, 28 },
                                            { 4, 8, 16, 24, 32, 40, 44 }},
                               siz[2][7] = {{ 4, 4, 4, 4, 4, 4, 4 },
                                            { 4, 8, 8, 8, 8, 4, 4 }};

    // Fail on invalid section index.
    if(sec >= elf->shnum)
    {
        elf->err = true;
        return 0;
    }

    return h_elf_get(elf, elf->shoff + sec * elf->shentsize +
                     off[elf->wide][fld], siz[elf->wide][fld]);
}

//------------------------------------------------------------------------------
// Name:        h_elf_ptr
// Description: Helper for h_getversion_elf. Find out where a pointer in a
//              section points to. In executables the pointer is an address, in
//              relocatable objects it is given by its relocation.
// Input:       struct elf_t *elf:  ELF file reader.
//              uint64_t sec:       Section of the pointer.
//              uint64_t off:       Offset of the pointer in the section.
//              uint64_t *tsc:      Section it points to.
//              uint64_t *tof:      Offset in that section.
// Return:      bool:               'true' if found, 'false' otherwise.
//------------------------------------------------------------------------------
static bool h_elf_ptr(struct elf_t *elf, uint64_t sec, uint64_t off,
                      uint64_t *tsc, uint64_t *tof)
{
    size_t psz = elf->wide ? 8 : 4;
    uint64_t siz = h_elf_shdr(elf, sec, ELF_SIZE);

    // The pointer must be inside the section.
    if(siz < psz || off > siz - psz)
    {
        return false;
    }

    // An address in executables, the addend of SHT_REL relocations.
    uint64_t val = h_elf_get(elf, h_elf_shdr(elf, sec, ELF_OFFSET) + off, psz);

    if(!elf->rel)
    {
        // Find the loaded section (SHF_ALLOC, not SHT_NOBITS) it is in.
        for(uint64_t ndx = 1; ndx < elf->shnum && !elf->err; ndx++)
        {
            uint64_t adr = h_elf_shdr(elf, ndx, ELF_ADDR);

            if((h_elf_shdr(elf, ndx, ELF_FLAGS) & 2) &&
               h_elf_shdr(elf, ndx, ELF_TYPE) != 8 && val >= adr &&
               val - adr < h_elf_shdr(elf, ndx, ELF_SIZE))
            {
                *tsc = ndx;
                *tof = val - adr;
                return !elf->err;
            }
        }

        return false;
    }

    // Find the relocation of the pointer in SHT_RELA or SHT_REL sections.
    for(uint64_t rsc = 1; rsc < elf->shnum && !elf->err; rsc++)
    {
        uint64_t typ = h_elf_shdr(elf, rsc, ELF_TYPE),
                 rof = h_elf_shdr(elf, rsc, ELF_OFFSET),
                 rsz = h_elf_shdr(elf, rsc, ELF_SIZE);
        size_t esz = 2 * psz + (typ == 4 ? psz : 0);

        // Relocations of this section, inside the file.
        if((typ != 4 && typ != 9) || h_elf_shdr(elf, rsc, ELF_INFO) != sec ||
           rof > elf->len || rsz > elf->len - rof)
        {
            continue;
        }

        for(uint64_t pos = rof; rof + rsz - pos >= esz && !elf->err;
            pos += esz)
        {
            // Look for r_offset.
            if(h_elf_get(elf, pos, psz) != off)
            {
                continue;
            }

            // Symbol from r_info, addend from r_addend or the section.
            uint64_t inf = h_elf_get(elf, pos + psz, psz),
                     add = typ == 4 ? h_elf_get(elf, pos + 2 * psz, psz) : val,
                     idx = elf->wide ? inf >> 32 : inf >> 8,
                     lnk = h_elf_shdr(elf, rsc, ELF_LINK);
            size_t ssz = elf->wide ? 24 : 16;

            // The symbol must be in the symbol table.
            if(idx >= h_elf_shdr(elf, lnk, ELF_SIZE) / ssz)
            {
                return false;
            }

            // st_shndx and st_value.
            uint64_t sym = h_elf_shdr(elf, lnk, ELF_OFFSET) + idx * ssz,
                     shn = h_elf_get(elf, sym + (elf->wide ? 6 : 14), 2),
                     sva = h_elf_get(elf, sym + (elf->wide ? 8 : 4), psz);

            // Defined in a section, not undefined, absolute or common.
            if(elf->err || !shn || shn >= 0xff00 || shn >= elf->shnum)
            {
                return false;
            }

            *tsc = shn;
            *tof = elf->wide ? sva + add : (sva + add) & 0xffffffff;
            return true;
        }
    }

    // No relocation.
    return false;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_elf
// Description: Helper for h_getversion_seg. Get the version of an ELF file
//              (AmigaOS 4, AROS, MorphOS) from the ID string of the first
//              RomTag in its loaded sections, as for hunk files. The CBM
//              installer, AmigaOS 3 only, knows hunk files only.
// Input:       const unsigned char *dat:   File contents.
//              size_t len:                 File size.
// Return:      int32_t:                    Version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_elf(const unsigned char *dat, size_t len)
{
    struct elf_t elf = { dat, len, false, false, false, 0, 0, 0, false };

    // ELF, 32 or 64 bit, little or big endian.
    if(len < 64 || memcmp(dat, "\177ELF", 4) || (dat[4] != 1 && dat[4] != 2) ||
       (dat[5] != 1 && dat[5] != 2))
    {
        return LG_NOVER;
    }

    elf.wide = dat[4] == 2;
    elf.big = dat[5] == 2;

    // Relocatable object (ET_REL) or executable.
    elf.rel = h_elf_get(&elf, 16, 2) == 1;

    // Section header table, which must be inside the file.
    elf.shoff = h_elf_get(&elf, elf.wide ? 40 : 32, elf.wide ? 8 : 4);
    elf.shentsize = h_elf_get(&elf, elf.wide ? 58 : 46, 2);
    elf.shnum = h_elf_get(&elf, elf.wide ? 60 : 48, 2);

    if(elf.err || elf.shentsize < (elf.wide ? 64U : 40U) || elf.shoff > len ||
       elf.shnum * elf.shentsize > len - elf.shoff)
    {
        return LG_NOVER;
    }

    size_t psz = elf.wide ? 8 : 4;

    // Look in loaded sections with contents (SHF_ALLOC, SHT_PROGBITS).
    for(uint64_t sec = 1; sec < elf.shnum && !elf.err; sec++)
    {
        uint64_t pos = h_elf_shdr(&elf, sec, ELF_OFFSET),
                 siz = h_elf_shdr(&elf, sec, ELF_SIZE);

        if(!(h_elf_shdr(&elf, sec, ELF_FLAGS) & 2) ||
           h_elf_shdr(&elf, sec, ELF_TYPE) != 1 || pos > len ||
           siz > len - pos)
        {
            continue;
        }

        for(uint64_t off = 0; off + 2 <= siz && !elf.err; off += 2)
        {
            // rt_MatchWord.
            if(h_elf_get(&elf, pos + off, 2) != 0x4afc)
            {
                continue;
            }

            // A struct Resident is packed on AmigaOS 4 and MorphOS, as on
            // AmigaOS 3, and aligned to the pointer size on AROS.
            for(size_t lay = 0; lay < 2; lay++)
            {
                // Offsets of rt_MatchTag, rt_Name and rt_IdString.
                size_t aln = lay ? psz : 2, mtg = aln,
                       nam = mtg + 2 * psz + 4 + (aln - (mtg + 2 * psz + 4) %
                             aln) % aln, ids = nam + psz;
                uint64_t tsc = 0, tof = 0;

                // rt_MatchTag points to the struct itself.
                if(!h_elf_ptr(&elf, sec, off + mtg, &tsc, &tof) ||
                   tsc != sec || tof != off)
                {
                    continue;
                }

                // Where rt_IdString points to, not in SHT_NOBITS.
                if(!h_elf_ptr(&elf, sec, off + ids, &tsc, &tof) ||
                   h_elf_shdr(&elf, tsc, ELF_TYPE) == 8)
                {
                    return LG_NOVER;
                }

                uint64_t spo = h_elf_shdr(&elf, tsc, ELF_OFFSET),
                         ssz = h_elf_shdr(&elf, tsc, ELF_SIZE);

                // The ID string must be inside the section and the file.
                return !elf.err && spo <= len && ssz <= len - spo &&
                       tof < ssz ? h_getversion_ids((const char *) dat + spo +
                       tof, (size_t) (ssz - tof)) : LG_NOVER;
            }
        }
    }

    // No RomTag.
    return LG_NOVER;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_seg
// Description: Helper for h_getversion_file. Read file and get the version
//              from its RomTag.
// Input:       FILE *file: Open file.
// Return:      int32_t:    File version or LG_NOVER.
//------------------------------------------------------------------------------
static int32_t h_getversion_seg(FILE *file)
{
    // Get file size.
    long len = fseek(file, 0L, SEEK_END) ? -1L : ftell(file);

    // Skip files too small to have a RomTag and very large ones.
    if(len < 64L || len > 0x1000000L || fseek(file, 0L, SEEK_SET))
    {
        return LG_NOVER;
    }

    unsigned char *dat = DBG_ALLOC(malloc((size_t) len));
    int32_t ver = LG_NOVER;

    // Unknown version on OOM.
    if(dat)
    {
        if(fread(dat, 1, (size_t) len, file) == (size_t) len)
        {
            // Hunk file (AmigaOS 3) or ELF (AmigaOS 4, AROS, MorphOS).
            ver = h_getversion_hunk(dat, (size_t) len);
            ver = ver == LG_NOVER ? h_getversion_elf(dat, (size_t) len) : ver;
        }

        free(dat);
    }

    return ver;
}

//------------------------------------------------------------------------------
// Name:        h_getversion_file
// Description: Get file version from its version string, '$VER: ...', or, if
//              it has none, from the ID string of its RomTag, the way the CBM
//              installer does it. Libraries are not opened.
// Input:       char *name: Filename.
// Return:      int32_t:    File version or LG_NOVER.
//------------------------------------------------------------------------------
int32_t h_getversion_file(const char *name)
{
#if defined(AMIGA) && !defined(LG_TEST)
    struct Process *pro = (struct Process *) FindTask(NULL);
    // Save the current window ptr.
    APTR win = pro->pr_WindowPtr;

    // Disable auto request.
    pro->pr_WindowPtr = (APTR) -1L;
#endif

    // Attempt to open file.
    FILE *file = DBG_FOPEN(h_fopen(end(), name, "r", false));

#if defined(AMIGA) && !defined(LG_TEST)
    // Restore auto request.
    pro->pr_WindowPtr = win;
#endif

    if(!file)
    {
        // Failure.
        return LG_NOVER;
    }

    // Version string first, then RomTag.
    int32_t ver = h_getversion_key(file);
    ver = ver == LG_NOVER ? h_getversion_seg(file) : ver;

    // We're done.
    h_fclose(&file);
    return ver;
}

//------------------------------------------------------------------------------
// (getversion <file> (resident))
//     return version/revision of file, library, etc. as 32 bit num
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//------------------------------------------------------------------------------
entry_p n_getversion(entry_p contxt)
{
    // Arguments are optional.
    C_SANE(0, NULL);

    // A file given? The values come before the options, so without one the
    // first child is an option, as in (getversion (resident)), which gives
    // what (getversion) gives.
    if(contxt->children && exists(contxt->children[0]) &&
       contxt->children[0]->type != OPTION)
    {
        // If so, they must be valid and >= 1.
        C_SANE(1, contxt);

        // Name of file / lib / etc.
        const char *name = str(C_ARG(1)),
#if defined(AMIGA) && !defined(LG_TEST)
        *file = FilePart(name);
#else
        *file = name;
#endif
        // Invalid version.
        int32_t ver = LG_NOVER;

        // Get resident module version.
        if(opt(contxt, OPT_RESIDENT))
        {
            ver = h_getversion_res(file);

            // Failure (0) or version / revision.
            R_NUM((ver == LG_NOVER) ? 0 : ver);
        }

        // Like the CBM installer, get the version from the file only, without
        // (resident) no library or device is opened. (getversion
        // "version.library") is the version of a file of that name in the
        // current directory, 0 if there is none.
        ver = h_getversion_file(name);
#ifdef __MORPHOS__
        if(ver == LG_NOVER && !strcasecmp("morphos", name))
        {
            const struct Resident *res = FindResident("MorphOS");

            if(res)
            {
                R_NUM(res->rt_Version << 16 | res->rt_Revision);
            }
        }
#endif
        // Failure (0) or version / revision.
        R_NUM((ver == LG_NOVER) ? 0 : ver);
    }

#if defined(AMIGA) && !defined(LG_TEST)
    // No arguments, return the version and revision of exec.library, as in
    // Installer 44.10 (0x8e72: SysBase lib_Version << 16 | lib_Revision).
    // This was the Kickstart's revision, SoftVer: 40.68 on Kickstart 3.1,
    // where 44.10 gives 40.10 (#150).
    struct ExecBase *base = (struct ExecBase *) SysBase;
    R_NUM((base->LibNode.lib_Version << 16) | base->LibNode.lib_Revision);
#else
    R_NUM(LG_FALSE);
#endif
}

//------------------------------------------------------------------------------
// (iconinfo <parameters>)
//     return information about an icon (V42.12)
//
// Refer to Installer.guide 1.19 (29.4.96) 1995-96 by ESCOM AG
//
// Despite what the Installer.guide says, 'help', 'prompt', 'confirm' and 'safe'
// are dead options in OS 3.9. We choose to ignore the guide and mimic the
// behaviour of the implementation in 3.9. Also, the 3.9 implementation deletes
// tooltypes when (gettooltype) is used. This is assumed to be a bug and
// therefore not mimicked.
//------------------------------------------------------------------------------
entry_p n_iconinfo(entry_p contxt)
{
    // One or more arguments.
    C_SANE(1, contxt);

    entry_p dst     =   opt(contxt, OPT_DEST);
    entry_p types[] = { opt(contxt, OPT_GETTOOLTYPE),
                        opt(contxt, OPT_GETDEFAULTTOOL),
                        opt(contxt, OPT_GETSTACK),
                        opt(contxt, OPT_GETPOSITION), end() };

    // We need an icon.
    if(!dst)
    {
        ERR(ERR_MISSING_OPTION, "dest");
        R_NUM(LG_FALSE);
    }

    // Suffix isn't needed.
    const char *file = str(dst);

    // Like the CBM installer, stop if working out an option failed, such as
    // too many values, (dest "a" "b"), or (dest (tackon "a")).
    if(DID_ERR)
    {
        R_NUM(LG_FALSE);
    }

#if defined(AMIGA) && !defined(LG_TEST)
    // Get icon information.
    struct DiskObject *obj = (struct DiskObject *) GetDiskObject((STRPTR) file);
#else
    const char *obj = file;
#endif

    // Exit if we can't read from icon.
    if(!obj)
    {
        // Don't fail in sloppy mode.
        if(get_num(contxt, "@strict"))
        {
            ERR(ERR_READ_FILE, file);
        }

        R_NUM(LG_FALSE);
    }

    // Iterate over all options.
    for(size_t i = 0; types[i] != end() && NOT_ERR; i++)
    {
        // Is the current option not set?
        if(!types[i])
        {
            // Next option.
            continue;
        }

        // Iterate over all its children.
        for(size_t j = 0; exists(types[i]->children[j]); j++)
        {
            // Get variable name.
            char *name = str(types[i]->children[j]);

            // Skip empty variable names.
            if(!(*name))
            {
                continue;
            }

            // Get option type.
            int32_t type = types[i]->id;
            const char *svl = NULL;

#if defined(AMIGA) && !defined(LG_TEST)
            // Is this a numerical value?
            if(type == OPT_GETSTACK || type == OPT_GETPOSITION)
            {
                LONG v = (type == OPT_GETSTACK ? obj->do_StackSize : j == 0 ?
                          obj->do_CurrentX : obj->do_CurrentY);

                // An icon without a position, as (noposition) leaves it,
                // reads -1, as in the CBM installer 44.10 (#194): the value
                // (setposition) takes for no position.
                if(type == OPT_GETPOSITION && v == (LONG) NO_ICON_POSITION)
                {
                    v = -1;
                }

                snprintf(buf_get(B_KEY), buf_len(), "%ld", (long) v);
                svl = buf_put(B_KEY);
            }
            else if(type == OPT_GETDEFAULTTOOL && obj->do_DefaultTool)
            {
                svl = obj->do_DefaultTool;
            }
            else if(type == OPT_GETTOOLTYPE && obj->do_ToolTypes)
            {
                svl = (char *) FindToolType(obj->do_ToolTypes, name);
                name = str(types[i]->children[++j]);
            }

            // Always a valid value.
            svl = svl ? svl : "";
#else
            // Testing purposes only.
            snprintf(buf_get(B_KEY), buf_len(), "%d:%zu", type, j);
            svl = buf_put(B_KEY);
#endif

            // Always a valid (string).
            entry_p val = new_string(DBG_ALLOC(strdup(svl)));

            // Unless we're out of memory.
            if(!val)
            {
                PANIC(contxt);
                break;
            }

            // If a symbol with the same name as that of the option, replace
            // the value of the old one with the new value.
            if(contxt->symbols)
            {
                for(size_t k = 1; exists(C_SYM(k)); k++)
                {
                    if(!strcasecmp(C_SYM(k)->name, name))
                    {
                        del(C_SYM(k)->resolved);
                        C_SYM(k)->resolved = val;
                        push(global(contxt), C_SYM(k));
                        val->parent = C_SYM(k);

                        // We no longer own 'val'.
                        val = NULL;
                        break;
                    }
                }
            }

            // Continue with the next symbol if this one exists.
            if(!val)
            {
                continue;
            }

            // This is a new symbol. Create, append to this function and push to
            // the global context.
            entry_p sym = new_esymbol(DBG_ALLOC(strdup(name)));

            if(!sym)
            {
                // Do not leak 'val'.
                del(val);
                continue;
            }

            // Adopt the value found above.
            val->parent = sym;
            sym->resolved = val;

            // PANIC set by append on out of memory.
            if(append(&contxt->symbols, sym))
            {
                push(global(contxt), sym);
                sym->parent = contxt;
            }
        }
    }

#if defined(AMIGA) && !defined(LG_TEST)
    // Like the CBM installer 44.10, the value is the icon's type (#194):
    // 1 disk, 2 drawer, 3 tool, 4 project, 5 trashcan (WBDISK ..
    // WBGARBAGE); 0 without an icon, above.
    int32_t typ = (int32_t) obj->do_Type;
    FreeDiskObject(obj);
    R_NUM(typ);
#else
    // Success.
    R_NUM(LG_TRUE);
#endif
}

//------------------------------------------------------------------------------
// (querydisplay <object> <option>)
//
//      Returns information about the current display environment for
//      Installer.  This can be used to open different media (pictures or
//      animations) for different number of colors or screen sizes.
//
// Refer to Installer.guide 1.20 (25.10.1999) 1995-99 by Amiga Inc.
//------------------------------------------------------------------------------
entry_p n_querydisplay(entry_p contxt)
{
    // We need 2 arguments.
    C_SANE(2, NULL);

    char *obj = str(C_ARG(1)), *option = str(C_ARG(2));
    int32_t width = 0, height = 0, depth = 0, colors = 0, upper = 0, lower = 0,
            left = 0, right = 0;
    bool scr = strcasecmp(obj, "screen") == 0,
         win = !scr && strcasecmp(obj, "window") == 0;

    // Object 'screen'
    if(scr)
    {
        ui_query_screen(&width, &height, &depth, &colors);
    }
    // Object 'window'
    else if(win)
    {
        ui_query_window(&width, &height, &upper, &lower, &left, &right);
    }

    // Options of both objects, of the screen only and of the window only.
    bool both = strcasecmp(option, "width") == 0 ||
                strcasecmp(option, "height") == 0,
         sopt = strcasecmp(option, "depth") == 0 ||
                strcasecmp(option, "colors") == 0,
         wopt = strcasecmp(option, "upper") == 0 ||
                strcasecmp(option, "lower") == 0 ||
                strcasecmp(option, "left") == 0 ||
                strcasecmp(option, "right") == 0;

    // An unknown object, or an option the object doesn't have, stops the CBM
    // installer ("Unknown display object / position"). Only fail if we're in
    // 'strict' mode. Otherwise, the result is 0.
    if(!(((scr || win) && both) || (scr && sopt) || (win && wopt)))
    {
        if(get_num(contxt, "@strict"))
        {
            ERR(ERR_VAL_INVALID, scr || win ? option : obj);
        }

        R_NUM(LG_FALSE);
    }

    // Return translated option.
    R_NUM(strcasecmp(option, "width") == 0 ? width :
          strcasecmp(option, "height") == 0 ? height :
          strcasecmp(option, "depth") == 0 ? depth :
          strcasecmp(option, "colors") == 0 ? colors :
          strcasecmp(option, "upper") == 0 ? upper :
          strcasecmp(option, "lower") == 0 ? lower :
          strcasecmp(option, "left") == 0 ? left :
          strcasecmp(option, "right") == 0 ? right : 0);
}
