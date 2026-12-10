  .syntax unified
  .arm
  .text
  .global _start

#define FD_BASE     0x80008000
#define SCRATCH     0x90000000
#define FV_OFFSET   0x1000
#define BOOT_ARGS   0x800

#define PL310_BASE      0x48242000
#define PL310_CONTROL   0x100
#define PL310_SYNC      0x730
#define PL310_INV_WAY   0x77C

_start:
  .rept 8
  mov   r0, r0
  .endr
  b     entry
  .word 0x016F2818              /* 0x24: zImage magic */
  .word 0                       /* 0x28: start */
image_size:
  .word 0                       /* 0x2C: end = image size */
  .word 0x04030201              /* 0x30: endianness marker */

entry:
  mrs   r4, cpsr
  mrc   p15, 0, r5, c1, c0, 0   /* SCTLR */
  cpsid aif, #0x13
  bic   r3, r5, #(1 << 1)       /* SCTLR.A: allow unaligned accesses */
  mcr   p15, 0, r3, c1, c0, 0
  isb
  adr   r6, _start              /* where SBoot puts us */

  mov   r3, #0
  mcr   p15, 2, r3, c0, c0, 0   /* CSSELR: level 1 data cache */
  isb
  mrc   p15, 1, r7, c0, c0, 0   /* CCSIDR */
  and   r8, r7, #7
  add   r8, r8, #4              /* log2 (line size in bytes) */
  ubfx  r9, r7, #3, #10         /* ways - 1 */
  ubfx  r10, r7, #13, #15       /* sets - 1 */
  clz   r11, r9                 /* bit position of the way field */
1:
  mov   r12, r9
2:
  mov   r3, r12, lsl r11
  orr   r3, r3, r10, lsl r8
  mcr   p15, 0, r3, c7, c6, 2   /* DCISW */
  subs  r12, r12, #1
  bge   2b
  subs  r10, r10, #1
  bge   1b
  dsb

  /* Same for the PL310 L2, if SBoot left it on (by-way ops work non-secure) */
  ldr   r7, =PL310_BASE
  ldr   r8, [r7, #PL310_CONTROL]
  tst   r8, #1
  beq   3f
  movw  r8, #0xFFFF             /* all ways, 8- or 16-way */
  str   r8, [r7, #PL310_INV_WAY]
4:
  ldr   r8, [r7, #PL310_INV_WAY]
  cmp   r8, #0
  bne   4b
  mov   r8, #0
  str   r8, [r7, #PL310_SYNC]
3:
  mov   r3, #0
  mcr   p15, 0, r3, c8, c7, 0   /* TLBIALL */
  mcr   p15, 0, r3, c7, c5, 6   /* BPIALL */
  dsb
  isb
  ldr   r7, =FD_BASE
  cmp   r6, r7
  beq   in_place

  ldr   r8, image_size
  ldr   r9, =SCRATCH
  mov   r10, r6
  mov   r11, r9
  mov   r12, r8
1:
  ldr   r3, [r10], #4
  str   r3, [r11], #4
  subs  r12, r12, #4
  bne   1b
  bl    sync_icache
  add   r3, r9, #(stage2 - _start)
  bx    r3

stage2:                         /* running from SCRATCH */
  mov   r10, r9
  mov   r11, r7
  mov   r12, r8
1:
  ldr   r3, [r10], #4
  str   r3, [r11], #4
  subs  r12, r12, #4
  bne   1b
  bl    sync_icache

in_place:
  add   r3, r7, #BOOT_ARGS
  stmia r3, {r0-r2, r4-r6}
  add   r3, r7, #FV_OFFSET
  bx    r3

sync_icache:
  mov   r3, #0
  dsb
  mcr   p15, 0, r3, c7, c5, 0   /* ICIALLU */
  mcr   p15, 0, r3, c7, c5, 6   /* BPIALL */
  dsb
  isb
  bx    lr

  .ltorg

  .org  BOOT_ARGS
boot_args:
  .space 24                     /* r0, r1, r2, CPSR, SCTLR, load address */
