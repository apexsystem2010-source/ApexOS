; Multiboot2 32-bit entry. GRUB supplies paging-off protected mode and a valid
; Multiboot info pointer in EBX; this stub builds a temporary 1 GiB identity map.
BITS 32
DEFAULT ABS                    ; явный режим адресации (иначе NASM ругается на неявный)
GLOBAL _start
GLOBAL boot_magic
GLOBAL boot_info
EXTERN __bss_start
EXTERN __bss_end
EXTERN kernel_main

SECTION .multiboot
ALIGN 8
mb2_header_start:
    dd 0xe85250d6                 ; Multiboot2 header magic
    dd 0                          ; i386 architecture
    dd mb2_header_end - mb2_header_start
    dd -(0xe85250d6 + (mb2_header_end - mb2_header_start))
    ; End tag
    dw 0
    dw 0
    dd 8
mb2_header_end:

SECTION .text
_start:
    cli
    cld
    mov esi, eax                   ; preserve GRUB magic across BSS clearing
    mov ebp, ebx                   ; preserve Multiboot info pointer
    mov esp, boot_stack_top
    ; ELF BSS is not guaranteed to be zero by the loader.
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb
    mov [boot_magic], esi
    mov [boot_info], ebp
    mov esp, boot_stack_top

    ; Four-level paging, first 4 GiB mapped using 2048 x 2 MiB pages.
    ; Mapping all addresses representable by Multiboot's 32-bit info pointer
    ; lets C safely inspect the boot tags even on machines with >1 GiB RAM.
    mov eax, boot_pdpt
    or eax, 0x3
    mov [boot_pml4], eax
    mov edi, boot_pdpt
    mov eax, boot_pd
    mov ecx, 4
.fill_pdpt:
    mov edx, eax
    or edx, 0x3
    mov [edi], edx
    mov dword [edi + 4], 0
    add eax, 4096
    add edi, 8
    loop .fill_pdpt
    mov edi, boot_pd
    mov eax, 0x83                  ; present | writable | 2 MiB page
    mov ecx, 2048
.fill_pd:
    mov [edi], eax
    mov dword [edi + 4], 0
    add eax, 0x200000
    add edi, 8
    loop .fill_pd

    mov eax, boot_pml4
    mov cr3, eax
    mov eax, cr4
    or eax, 1 << 5                 ; CR4.PAE
    mov cr4, eax
    mov ecx, 0xc0000080            ; EFER MSR
    rdmsr
    or eax, 1 << 8                 ; EFER.LME
    wrmsr
    mov eax, cr0
    or eax, 0x80000001             ; paging + protected mode
    mov cr0, eax
    lgdt [gdt_pointer]
    jmp 0x08:long_mode_start

BITS 64
long_mode_start:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax
    mov rsp, boot_stack_top
    and rsp, -16
    mov edi, [boot_magic]
    mov esi, [boot_info]
    call kernel_main
.hang:
    cli
    hlt
    jmp .hang

ALIGN 8
gdt_start:
    dq 0
    dq 0x00af9a000000ffff         ; 64-bit ring-0 code
    dq 0x00cf92000000ffff         ; ring-0 data
gdt_end:
gdt_pointer:
    dw gdt_end - gdt_start - 1
    dd gdt_start

SECTION .bss
ALIGNB 8
boot_magic: resd 1
boot_info:  resd 1
ALIGNB 4096
boot_pml4:  resq 512
ALIGNB 4096
boot_pdpt:  resq 512
ALIGNB 4096
boot_pd:    resq 2048
ALIGNB 16
boot_stack_bottom: resb 16384
boot_stack_top:
