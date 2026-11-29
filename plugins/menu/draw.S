#include "draw.h"

    .set noreorder
    .set nomacro
    .text
    .balign 4
    .globl row_draw_begin, row_draw_end, row_draw_gate
row_draw_begin:
    # Return to the native multiply, with either its original alpha or zero.
    # The original delay slot already loaded the other factor into f0.
    move    $t8, $ra
    bal     1f
     nop
1:  addiu   $t0, $ra, row_draw_gate - 1b
    lw      $t1, DRAW_GATE_PENDING($t0)
    beqz    $t1, native_opacity
     lw     $t2, DRAW_GATE_ITEM($t0)
    bne     $a2, $t2, native_opacity
     lw     $t1, DRAW_GATE_BOUND($t0)
    lw      $t2, DRAW_GATE_PREVIOUS($t0)
    lw      $t1, 0($t1)
    bne     $t1, $t2, native_opacity
     nop

    addiu   $sp, $sp, -48
    sw      $t8, 16($sp)
    sw      $a0, 20($sp)
    sw      $a1, 24($sp)
    sw      $a2, 28($sp)
    sw      $a3, 32($sp)
    sw      $t0, 36($sp)
    swc1    $f0, 40($sp)
    lw      $t9, DRAW_GATE_CLOCK($t0)
    jalr    $t9
     nop
    lw      $t8, 16($sp)
    lw      $a0, 20($sp)
    lw      $a1, 24($sp)
    lw      $a2, 28($sp)
    lw      $a3, 32($sp)
    lw      $t0, 36($sp)
    lwc1    $f0, 40($sp)
    addiu   $sp, $sp, 48

    lw      $t1, DRAW_GATE_PENDING($t0)
    beqz    $t1, native_opacity
     lw     $t2, DRAW_GATE_ITEM($t0)
    bne     $a2, $t2, native_opacity
     lw     $t1, DRAW_GATE_BOUND($t0)
    lw      $t2, DRAW_GATE_PREVIOUS($t0)
    lw      $t1, 0($t1)
    bne     $t1, $t2, native_opacity
     nop
    lw      $t1, DRAW_GATE_STARTED($t0)
    lui     $t2, (DRAW_FALLBACK_US >> 16)
    ori     $t2, $t2, (DRAW_FALLBACK_US & 0xffff)
    subu    $t1, $v0, $t1
    sltu    $t1, $t1, $t2
    beqz    $t1, native_opacity
     nop
    jr      $t8
     mtc1   $zero, $f1

native_opacity:
    jr      $t8
     lwc1   $f1, 0x208($a2)

row_draw_gate:
    .space  DRAW_GATE_SIZE
row_draw_end:
