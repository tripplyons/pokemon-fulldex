// rpm_hwmem.s -- the DS palette memories laid out as libntr's headers assume, for the Mac (ld64).
//
// libntr's X86 mmap_global.h defines HW_PLTT_END as HW_OBJ_PLTT_END and HW_PLTT as HW_BG_PLTT, so
// HW_PLTT_SIZE = s_HW_OBJ_PLTT + 0x200 - s_HW_BG_PLTT: right only when s_HW_OBJ_PLTT follows s_HW_BG_PLTT (GNU ld
// lays sim_vars.c's common arrays out in order; ld64 does not). On the Mac InitVRAM's
// MI_CpuClearFast(HW_PLTT, HW_PLTT_SIZE) cleared about 14 MB, the heap table in s_HW_MAIN_MEM among it, and the game
// crashed in its first Heap_Alloc. The same for HW_DB_PLTT. HW_DB_BG_VRAM_SIZE is HW_BG_VRAM's size (0x80000) while
// s_HW_DB_BG_VRAM is 0x20000 bytes: the game clears it by that size (evolution, egg hatch, credits ...), so it is
// 0x80000 bytes here. HW_DB_OBJ_VRAM_END is s_HW_DB_OBJ_VRAM + 0x40000 for a 0x20000-byte array: 0x40000 here.
//
// These are definitions, so they take the place of sim_vars.c's common symbols. No .subsections_via_symbols: the
// section is one block, and ld64 keeps the arrays in this order.
        .section __DATA,__rpm_hwmem
        .p2align 12
        .globl _s_HW_BG_PLTT
        .globl _s_HW_OBJ_PLTT
        .globl _s_HW_DB_BG_PLTT
        .globl _s_HW_DB_OBJ_PLTT
        .globl _s_HW_DB_BG_VRAM
        .globl _s_HW_DB_OBJ_VRAM
_s_HW_BG_PLTT:
        .space 0x200
_s_HW_OBJ_PLTT:
        .space 0x200
_s_HW_DB_BG_PLTT:
        .space 0x200
_s_HW_DB_OBJ_PLTT:
        .space 0x200
        .p2align 12
_s_HW_DB_BG_VRAM:
        .space 0x80000
        .p2align 12
_s_HW_DB_OBJ_VRAM:
        .space 0x40000

// KEYINPUT with no key held. libsim's s_reg_PAD_KEYINPUT is a common symbol, so it starts at 0, and DS keys are
// active low: every key reads as held until libsim's input loop first writes the register. Platinum then sees
// Start+Select+L+R at its first frame and soft-resets (OS_ResetSystem, then execl of the program, in a loop).
    .section __DATA,__rpm_keys
    .globl _s_reg_PAD_KEYINPUT
    .p2align 1
_s_reg_PAD_KEYINPUT:
    .short 0x03FF

// The sound channel registers. libsim has each as one small common (1 to 4 bytes), but libsim7's snd_channel.c
// indexes them by channel: SND_SetChannelVolume7 stores at &s_reg_SND_SOUND0CNT_VOL_16 + channel*32 and the
// SOUND0CNT stores go up to channel*64. ld64 lays the commons out by name, so channels 1 to 15 wrote over s_tpData,
// drawQueuePtr, pxi7to9QueuePtr and pxiQueuePtr; the next PXI message (TP_RequestSamplingAsync) then crashed in
// SIM_queue_write at about frame 600. Each register gets its own 0x400 bytes (16 channels at the largest stride);
// as with the commons, the registers do not overlap each other.
    .section __DATA,__rpm_snd
    .globl _s_reg_SND_SOUND0CNT
    .p2align 4
_s_reg_SND_SOUND0CNT:
    .space 0x400
    .globl _s_reg_SND_SOUND0CNT_8
    .p2align 4
_s_reg_SND_SOUND0CNT_8:
    .space 0x400
    .globl _s_reg_SND_SOUND0CNT_PAN
    .p2align 4
_s_reg_SND_SOUND0CNT_PAN:
    .space 0x400
    .globl _s_reg_SND_SOUND0CNT_VOL
    .p2align 4
_s_reg_SND_SOUND0CNT_VOL:
    .space 0x400
    .globl _s_reg_SND_SOUND0CNT_VOL_16
    .p2align 4
_s_reg_SND_SOUND0CNT_VOL_16:
    .space 0x400
    .globl _s_reg_SND_SOUND0RPT_LEN
    .p2align 4
_s_reg_SND_SOUND0RPT_LEN:
    .space 0x400
    .globl _s_reg_SND_SOUND0RPT_PT
    .p2align 4
_s_reg_SND_SOUND0RPT_PT:
    .space 0x400
    .globl _s_reg_SND_SOUND0SAD
    .p2align 4
_s_reg_SND_SOUND0SAD:
    .space 0x400
    .globl _s_reg_SND_SOUND0TMR
    .p2align 4
_s_reg_SND_SOUND0TMR:
    .space 0x400

// Other registers that are arrays on the DS but one small common in libsim. The 3D results are written whole: the
// clip matrix (16 words) into s_reg_G3X_CLIPMTX_RESULT_0 covered GXFIFO and GXSTAT, GXSTAT then kept bit 27
// (geometry busy) set, and G3X_Reset waited for it forever (the title screen stopped at about frame 1800). The
// _1.._15 commons are not linked into the program, so nothing reads them apart from the _0 base. DMA and timers get
// the DS layout (SAD, DAD, CNT for 4 channels; CNT_L, CNT_H for 4 timers).
    .section __DATA,__rpm_regs
    .p2align 4
    .globl _s_reg_G3X_CLIPMTX_RESULT_0
_s_reg_G3X_CLIPMTX_RESULT_0:
    .space 0x40
    .globl _s_reg_G3X_VECMTX_RESULT_0
_s_reg_G3X_VECMTX_RESULT_0:
    .space 0x40
    .globl _s_reg_G3X_FOG_TABLE_0
_s_reg_G3X_FOG_TABLE_0:
    .space 0x20
    .globl _s_reg_G3X_EDGE_COLOR_0_L
_s_reg_G3X_EDGE_COLOR_0_L:
    .space 0x10
    .globl _s_reg_MI_DMA0SAD
    .globl _s_reg_MI_DMA0DAD
    .globl _s_reg_MI_DMA0CNT
_s_reg_MI_DMA0SAD:
    .space 4
_s_reg_MI_DMA0DAD:
    .space 4
_s_reg_MI_DMA0CNT:
    .space 0x28
    .globl _s_reg_OS_TM0CNT_L
    .globl _s_reg_OS_TM0CNT_H
_s_reg_OS_TM0CNT_L:
    .space 2
_s_reg_OS_TM0CNT_H:
    .space 0x0e

// GX_Init clears the 2D registers as the DS lays them out: 0x60 bytes from s_reg_G2_BG0CNT and 0x70 bytes from
// s_reg_GXS_DB_DISPCNT (MI_DmaFill32). Both are small commons, so the second fill zeroed the commons after it,
// pxiQueuePtr among them, and the first PXI message (PM_GetBackLight) crashed in SIM_queue_write. Each gets a
// block the size of its fill.
    .section __DATA,__rpm_regs
    .p2align 4
    .globl _s_reg_G2_BG0CNT
_s_reg_G2_BG0CNT:
    .space 0x60
    .globl _s_reg_GXS_DB_DISPCNT
_s_reg_GXS_DB_DISPCNT:
    .space 0x70
