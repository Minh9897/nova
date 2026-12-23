    .syntax unified
    .thumb
    .text
    .global key_tramp
    .thumb_func
key_tramp:                          @ replaces "bl 0x164f82" at 0x1651da: r0 = firmware key struct
    push {r4, lr}
    mov r4, r0
    ldr r12, key_back
    blx r12                         @ the real key scan
    mov r0, r4
    bl key_after
    pop {r4, pc}
    .align 2
key_back: .word 0x164f83

    @ flip_tramp (the present hook at 0x966d08) moved to hud.c (hud_tramp): the HUD compositor owns that site now

    .global ip_tramp
    .thumb_func
ip_tramp:                           @ replaces "bl 0xf7024" at 0xe6842: r0 = type, r1 = index -> r0 = register image
    push {r4, r5, r6, lr}
    mov r4, r0
    ldr r12, ip_fn
    blx r12                         @ the firmware's own lookup
    mov r5, r0
    mov r1, r4
    bl ip_edit                      @ ip_edit(image, type): must be short and re-entrant (IP tasks 34/35)
    mov r0, r5
    pop {r4, r5, r6, pc}
    .align 2
ip_fn: .word 0xf7025

#ifdef NOVA_FHDPLAY
    @ Only the audio classifier and PANA tag writer see a consumer FHD key.
    @ No call or scratch register: preserve the writer's buffer and length pointers.
    .macro fhd_key
    cmp r0, #0x97
    beq 1f
    cmp r0, #0x99
    beq 1f
    cmp r0, #0x9a
    beq 1f
    cmp r0, #0x9b
    beq 2f
    cmp r0, #0x9d
    beq 2f
    cmp r0, #0x9e
    beq 2f
    cmp r0, #0xa3
    beq 3f
    cmp r0, #0xa5
    bne 4f
3:  movs r0, #0x6f                  @ 23.976
    b 4f
2:  movs r0, #0x6d                  @ 29.97 / 25
    b 4f
1:  movs r0, #0x77                  @ 59.94 / 50
4:
    .endm

    .section .text.fhdplay, "ax"
    .global fhd_audio_tramp
    .thumb_func
fhd_audio_tramp:
    fhd_key
    cmp r0, #0x9b                   @ replay cmp; beq cannot fire (0x9b mapped above)
    ldr pc, fhd_audio_back          @ preserve flags for the stock bgt
    .align 2
fhd_audio_back: .word 0x002d7345

    .global fhd_tag_tramp
    .thumb_func
fhd_tag_tramp:
    fhd_key
    push {r4, r5}
    movs r4, #3
    ldr pc, fhd_tag_back
    .align 2
fhd_tag_back: .word 0x00d361d5
    .text
#endif

    .global nv_store32
    .thumb_func
nv_store32:                         @ void nv_store32(u32 addr, u32 value): one 32-bit store, also to an unaligned address
    str r1, [r0]
    bx lr
    .global nv_icache_all
    .thumb_func
nv_icache_all:                      @ invalidate the instruction cache and branch predictor on ALL cores (inner shareable)
    movs r0, #0
    mcr p15, 0, r0, c7, c1, 0       @ ICIALLUIS
    mcr p15, 0, r0, c7, c1, 6       @ BPIALLIS
    dsb
    isb
    bx lr

    .global touch_tramp
    .thumb_func
touch_tramp:                        @ replaces "bl 0x3700f6" at 0x182408 (task 14): r0 = touch record, r1 = 0 -> r0 = "new event"
    push {r4, lr}
    ldr r12, touch_fn
    blx r12
    bl touch_after                  @ int touch_after(int new_event): what the firmware should see
    pop {r4, pc}
    .align 2
touch_fn: .word 0x3700f7
