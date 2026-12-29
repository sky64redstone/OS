[bits 32]

global _start
extern kmain

; Multiboot 1 header
MBALIGN    equ 1 << 0
MEMINFO    equ 1 << 1
MBFLAGS    equ MBALIGN | MEMINFO
MBMAGIC    equ 0x1BADB002
MBCHECKSUM equ -(MBMAGIC + MBFLAGS)

; Kernel stack
STACK_SIZE equ 16 * 1024

; GDT selectors
CODE_SEG equ 0x08
DATA_SEG equ 0x10

; ------------------------------------------------------------
; Multiboot header
; Must be 4-byte aligned and located within the first 8192
; bytes of the kernel image.
; ------------------------------------------------------------

section .multiboot

align 4

  dd MBMAGIC
  dd MBFLAGS
  dd MBCHECKSUM

; ------------------------------------------------------------
; Kernel stack
; Page alignment makes future guard-page implementation easier.
; ------------------------------------------------------------

section .bss

alignb 4096

stack_bottom:
  resb STACK_SIZE

alignb 4096

stack_top:

; ------------------------------------------------------------
; Kernel entry point
; ------------------------------------------------------------

section .text

_start:
  ; Start with interrupts disabled.
  cli

  ; C code expects the direction flag to be clear.
  cld

  ; Preserve the Multiboot arguments before modifying registers.
  ;
  ; EAX = Multiboot bootloader magic
  ; EBX = Physical address of multiboot_info
  mov esi, eax
  mov edi, ebx

  ; --------------------------------------------------------
  ; Install our own GDT.
  ; --------------------------------------------------------

  lgdt [gdt_descriptor]

  ; Reload CS to use our GDT.
  jmp CODE_SEG:.reload_segments

.reload_segments:

  ; --------------------------------------------------------
  ; Initialize kernel data segments.
  ; --------------------------------------------------------

  mov ax, DATA_SEG

  mov ds, ax
  mov es, ax
  mov fs, ax
  mov gs, ax

  ; Load SS immediately before initializing ESP.
  mov ss, ax
  mov esp, stack_top

  ; Enforce the expected stack alignment.
  and esp, -16

  ; --------------------------------------------------------
  ; Prepare the C calling convention.
  ;
  ; kmain(uint32_t magic, multiboot_info_t* info)
  ;
  ; cdecl argument order:
  ;   [esp + 4] = magic
  ;   [esp + 8] = info
  ;
  ; GCC's default preferred i386 stack boundary is 16 bytes.
  ; Reserve 8 bytes before pushing the two arguments so ESP
  ; is 16-byte aligned immediately before CALL.
  ; --------------------------------------------------------

  sub esp, 8

  push edi
  push esi

  ; The arguments are now safely stored on the stack.
  ; Remove inherited bootloader register state.
  xor eax, eax
  xor ebx, ebx
  xor ecx, ecx
  xor edx, edx
  xor esi, esi
  xor edi, edi
  xor ebp, ebp

  ; --------------------------------------------------------
  ; Enter the C kernel.
  ; --------------------------------------------------------

  call kmain

  ; Clean up arguments and alignment padding if kmain returns.
  add esp, 16

.halt:
  ; The kernel should never return.
  cli

.halt_loop:
  hlt
  jmp .halt_loop

; ------------------------------------------------------------
; Global Descriptor Table
;
; Kernel code: selector 0x08
; Kernel data: selector 0x10
;
; Accessed bits are set proactively. This avoids requiring
; the processor to modify these descriptors after the GDT
; becomes read-only through future paging permissions.
; ------------------------------------------------------------

section .rodata

align 8

gdt_start:
  ; Null descriptor
  dq 0x0000000000000000

  ; Ring 0, 32-bit, flat code segment
  dq 0x00CF9B000000FFFF

  ; Ring 0, 32-bit, flat data segment
  dq 0x00CF93000000FFFF

gdt_end:

gdt_descriptor:
  dw gdt_end - gdt_start - 1
  dd gdt_start

; ------------------------------------------------------------
; ELF metadata
; Indicate that this object does not require an executable
; process stack.
; ------------------------------------------------------------

section .note.GNU-stack noalloc noexec nowrite progbits
