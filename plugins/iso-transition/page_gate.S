/*
 * The copied blob executes in the opening plugin's user thread. It contains
 * no absolute code references. Only the original page-name argument changes.
 */
    .text
    .set noreorder
    .balign 4
    .globl page_gate_start, page_gate_parameters, page_gate_end
page_gate_start:
    addiu   $sp, $sp, -48
    sw      $ra, 44($sp)
    sw      $s0, 40($sp)
    sw      $a0, 16($sp)
    sw      $a1, 20($sp)
    sw      $a2, 24($sp)
    sw      $a3, 28($sp)
    bal     1f
    nop
1:
    addiu   $s0, $ra, page_gate_parameters - 1b
    lw      $t0, 0($s0)                 /* Opening warning count. */
    lw      $t1, 0($t0)
    li      $t2, 1
    bne     $t1, $t2, original
    lw      $t1, 8($t0)                 /* First warning texture. */
    bnez    $t1, original
    lw      $t1, -12($t0)               /* Native launch callback. */
    lw      $t2, 16($s0)
    bne     $t1, $t2, original
    lw      $t0, 4($s0)                 /* Native LoadExec path. */
    addiu   $t1, $s0, iso_prefix - page_gate_parameters
prefix:
    lbu     $t2, 0($t1)
    beqz    $t2, hex_start
    addiu   $t1, $t1, 1
    lbu     $t3, 0($t0)
    bne     $t2, $t3, original
    addiu   $t0, $t0, 1
    b       prefix
    nop
hex_start:
    li      $t1, 8
hex_digit:
    lbu     $t2, 0($t0)
    addiu   $t3, $t2, -48
    sltiu   $t3, $t3, 10
    bnez    $t3, next_digit
    ori     $t2, $t2, 32
    addiu   $t3, $t2, -97
    sltiu   $t3, $t3, 6
    beqz    $t3, original
    nop
next_digit:
    addiu   $t1, $t1, -1
    bnez    $t1, hex_digit
    addiu   $t0, $t0, 1
    addiu   $t1, $s0, iso_suffix - page_gate_parameters
suffix:
    lbu     $t2, 0($t1)
    lbu     $t3, 0($t0)
    bne     $t2, $t3, original
    addiu   $t0, $t0, 1
    bnez    $t2, suffix
    addiu   $t1, $t1, 1
    beqz    $a0, original
    nop
    lw      $a0, 0x58($a0)             /* PAF resource used by CreatePage. */
    beqz    $a0, original
    addiu   $a1, $s0, iso_page - page_gate_parameters
    lw      $t9, 12($s0)               /* Same lookup as native CreatePage. */
    sw      $zero, 32($sp)
    jalr    $t9
    addiu   $a2, $sp, 32
    bnez    $v0, original
    lw      $t0, 32($sp)
    beqz    $t0, original
    addiu   $a1, $s0, iso_page - page_gate_parameters
    sw      $a1, 20($sp)
original:
    lw      $t9, 8($s0)                /* Original scePaf import. */
    lw      $a0, 16($sp)
    lw      $a1, 20($sp)
    lw      $a2, 24($sp)
    lw      $a3, 28($sp)
    lw      $s0, 40($sp)
    lw      $ra, 44($sp)
    jr      $t9
    addiu   $sp, $sp, 48

page_gate_parameters:
    .space  20
iso_prefix:
    .asciz  "ms0:/PSP/GAME/@ISOGAME@"
iso_suffix:
    .asciz  "/EBOOT.PBP"
iso_page:
    .asciz  "page_isogame"
    .balign 4
page_gate_end:
