#include "wake_probe.h"

.set noreorder
.set noat
.section .rodata, "a"
.balign 32
.global wake_probe_begin, wake_probe_end, wake_probe_data
.global wake_probe_group, wake_probe_queue, wake_probe_frame, wake_probe_registry
.global wake_probe_preview, wake_probe_bind

/* Keep the original arguments and return registers around diagnostic calls.
   The original CXMB bind thunk receives its target in v0. */
.macro WRAP name, target, marker, sample=0
wake_probe_\name:
    addiu   $sp, $sp, -112
    sw      $ra, 96($sp)
    sw      $s0, 92($sp)
    sw      $a0, 32($sp)
    sw      $a1, 36($sp)
    sw      $a2, 40($sp)
    sw      $a3, 44($sp)
    sw      $t0, 48($sp)
    sw      $t1, 52($sp)
    sw      $t2, 56($sp)
    sw      $t3, 60($sp)
    sw      $v0, 64($sp)
    sw      $v1, 68($sp)
    bal     1f
     nop
1:  addiu   $s0, $ra, wake_probe_data - 1b
    bal     mark
     li     $a0, \marker
    lw      $a0, 32($sp)
    lw      $a1, 36($sp)
    lw      $a2, 40($sp)
    lw      $a3, 44($sp)
    lw      $t0, 48($sp)
    lw      $t1, 52($sp)
    lw      $t2, 56($sp)
    lw      $t3, 60($sp)
    lw      $v0, 64($sp)
    lw      $v1, 68($sp)
    lw      $t9, \target($s0)
    jalr    $t9
     nop
    sw      $v0, 64($sp)
    sw      $v1, 68($sp)
    bal     mark
     li     $a0, (\marker + 1)
    .if \sample
    bal     sample_focus
     nop
    .endif
    lw      $v0, 64($sp)
    lw      $v1, 68($sp)
    lw      $s0, 92($sp)
    lw      $ra, 96($sp)
    jr      $ra
     addiu  $sp, $sp, 112
.endm

wake_probe_begin:
WRAP group, PROBE_GROUP, MARK_GROUP_IN
WRAP queue, PROBE_QUEUE, MARK_QUEUE_IN
WRAP frame, PROBE_FRAME, MARK_FRAME_IN, 1
WRAP registry, PROBE_REGISTRY, MARK_REGISTRY_IN
WRAP preview, PROBE_PREVIEW, MARK_PREVIEW_IN
WRAP bind, PROBE_BIND, MARK_BIND_IN

/* Write the first timestamp for this stage, only during a wake recording. */
mark:
    lw      $t0, PROBE_ACTIVE($s0)
    beqz    $t0, 1f
     sll    $a0, $a0, 2
    addu    $t1, $s0, $a0
    lw      $t0, PROBE_MARK_BASE($t1)
    bnez    $t0, 1f
     lw     $t9, PROBE_CLOCK($s0)
    addiu   $sp, $sp, -32
    sw      $ra, 24($sp)
    sw      $t1, 20($sp)
    jalr    $t9
     nop
    lw      $t1, 20($sp)
    sw      $v0, PROBE_MARK_BASE($t1)
    lw      $ra, 24($sp)
    addiu   $sp, $sp, 32
1:  jr      $ra
     nop

/* Only follow aligned pointers to XMB user memory. Leave room for fields. */
.macro CHECKPTR reg
    lui     $t8, 0x0880
    subu    $t8, \reg, $t8
    lui     $t7, 0x017f
    sltu    $t8, $t8, $t7
    beqz    $t8, focus_publish
     andi   $t8, \reg, 3
    bnez    $t8, focus_publish
     nop
.endm

/* Match vshmain:0x2164c/0x21694 and PAF:0x106d3c. Read only the current
   XMB category, row, and the selected item's type. No UI function calls. */
sample_focus:
    li      $t6, -1
    lw      $t0, PROBE_MENU_ROOT($s0)
    lw      $t0, 0($t0)
    CHECKPTR $t0
    lw      $t1, 0xa6c($t0)
    CHECKPTR $t1
    lw      $t2, 0x338($t1)
    sltiu   $t8, $t2, 32
    beqz    $t8, focus_publish
     lw     $t3, 0x334($t1)
    sltu    $t8, $t2, $t3
    beqz    $t8, focus_publish
     nop
    lw      $t3, 0x360($t1)
    CHECKPTR $t3
    sll     $t4, $t2, 2
    addu    $t1, $t3, $t4
    lw      $t1, 0($t1)
    CHECKPTR $t1
    lw      $t5, 0x330($t1)
    lw      $t3, 0x33c($t1)
    sltu    $t8, $t3, $t5
    beqz    $t8, focus_publish
     sltiu  $t8, $t3, 128
    beqz    $t8, focus_publish
     nop
    sll     $t6, $t2, 24
    sll     $t8, $t3, 16
    or      $t6, $t6, $t8
    ori     $t6, $t6, 0xffff
    sll     $t8, $t4, 1
    addu    $t4, $t4, $t8
    addu    $t0, $t0, $t4
    lw      $t1, 0xe8c($t0)
    sltu    $t8, $t3, $t1
    beqz    $t8, focus_publish
     lw     $t0, 0xe88($t0)
    CHECKPTR $t0
    lw      $t1, 4($t0)
focus_find_item:
    beq     $t1, $t0, focus_publish
     nop
    CHECKPTR $t1
    beqz    $t3, focus_item
     addiu  $t3, $t3, -1
    b       focus_find_item
     lw     $t1, 4($t1)
focus_item:
    lw      $t1, 8($t1)
    CHECKPTR $t1
    lw      $t2, 0($t1)
    lui     $t8, 0xffff
    and     $t6, $t6, $t8
    andi    $t2, $t2, 0xffff
    or      $t6, $t6, $t2
focus_publish:
    lw      $t0, PROBE_FOCUS($s0)
    beq     $t0, $t6, focus_return
     lw     $t0, PROBE_ACTIVE($s0)
    sw      $t6, PROBE_FOCUS($s0)
    beqz    $t0, focus_return
     lw     $t1, PROBE_FOCUS_COUNT($s0)
    sltiu   $t8, $t1, PROBE_FOCUS_MAX
    beqz    $t8, focus_return
     sll    $t2, $t1, 3
    addiu   $sp, $sp, -48
    sw      $ra, 40($sp)
    sw      $t6, 36($sp)
    sw      $t1, 32($sp)
    sw      $t2, 28($sp)
    lw      $t9, PROBE_CLOCK($s0)
    jalr    $t9
     nop
    lw      $t2, 28($sp)
    lw      $t1, 32($sp)
    lw      $t6, 36($sp)
    addu    $t2, $t2, $s0
    sw      $v0, PROBE_FOCUS_LOG($t2)
    sw      $t6, PROBE_FOCUS_LOG + 4($t2)
    addiu   $t1, $t1, 1
    sw      $t1, PROBE_FOCUS_COUNT($s0)
    lw      $ra, 40($sp)
    addiu   $sp, $sp, 48
focus_return:
    jr      $ra
     nop

.balign 4
wake_probe_data:
    .space PROBE_DATA_SIZE
wake_probe_end:
