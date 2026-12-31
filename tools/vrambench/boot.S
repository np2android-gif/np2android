.code16
.intel_syntax noprefix
.globl _start
_start: cli; xor ax,ax; mov ds,ax; mov al,[0x584]; push cs; pop ds; mov ss,ax; mov ax,cs; mov ss,ax; mov sp,0xfff0
 xor ax,ax; mov es,ax; mov al,es:[0x584]; push ax
 mov ax,0x1000; mov es,ax; xor bp,bp; pop ax; mov ah,0x56; mov bx,7*1024; mov cx,0x0300; mov dx,0x0002; int 0x1b; jc err
 xor al,al; out 0xf2,al
 xor eax,eax; mov ax,cs; shl eax,4; add eax,offset gdt; mov [gp+2],eax
 lgdt [gp]; mov eax,cr0; or al,1; mov cr0,eax; jmp 1f
1: mov ax,0x10; mov ds,ax; mov es,ax; mov ss,ax
 mov esp,0x2e0000; cld; mov esi,0x10000; mov edi,0x200000; mov ecx,7*256; .byte 0x67,0x66,0xf3,0xa5
 .byte 0x66,0xea; .long 0x200000; .word 8
err: mov ax,0xa000; mov es,ax; mov byte ptr es:[0],'E'; 9: hlt; jmp 9b
.balign 8
gdt: .quad 0; .quad 0x00cf9b000000ffff; .quad 0x00cf93000000ffff
gp: .word 23; .long 0
