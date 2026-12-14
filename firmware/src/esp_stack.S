/* Roda fn(void) numa pilha nova (a2 = fn, a3 = topo da pilha). ABI call0 do ESP8266. */
    .section .irom0.text
    .align 4
    .global esp_switch_stack
    .type esp_switch_stack,@function
esp_switch_stack:
    addi  a3, a3, -16
    s32i  a1, a3, 0
    s32i  a0, a3, 4
    mov   a1, a3
    callx0 a2
    l32i  a0, a1, 4
    l32i  a1, a1, 0
    ret
