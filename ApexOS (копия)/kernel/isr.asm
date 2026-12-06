BITS 64
SECTION .text
EXTERN interrupt_dispatch
GLOBAL isr_common
GLOBAL isr_stub_table

%macro ISR_NOERR 1
GLOBAL isr%1
isr%1:
    push qword 0
    push qword %1
    jmp isr_common
%endmacro
%macro ISR_ERR 1
GLOBAL isr%1
isr%1:
    push qword %1
    jmp isr_common
%endmacro

%assign i 0
%rep 256
    %if i = 8 || i = 10 || i = 11 || i = 12 || i = 13 || i = 14 || i = 17 || i = 21 || i = 29 || i = 30
        ISR_ERR i
    %else
        ISR_NOERR i
    %endif
    %assign i i+1
%endrep

isr_common:
    cld
    push rax
    push rcx
    push rdx
    push rbx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, [rsp + 120]          ; vector follows 15 saved registers + error code
    mov rbx, rsp
    and rsp, -16
    call interrupt_dispatch
    mov rsp, rbx
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    pop rdx
    pop rcx
    pop rax
    add rsp, 16                   ; discard vector and normalized error code
    iretq

SECTION .rodata
ALIGN 8
isr_stub_table:
%assign i 0
%rep 256
    dq isr%+i
    %assign i i+1
%endrep
