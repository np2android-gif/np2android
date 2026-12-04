; BENCH.COM  -- small benchmark for PC-98 MS-DOS (np2android, written from scratch). See README.md.
; nasm -f bin -o BENCH.COM bench.asm
; Guest time = VSYNC interrupts (IRQ2 / INT 0Ah) counted by our own handler; DOS time (INT 21h 2Ch) is shown beside it.
; Each test also writes a marker to I/O port 0F9Eh (start = id*2, end = id*2+1). The emulator ignores it; a test build
; can log the real time between the markers.
; HDD: writes a 4 MB x scale file 24 times, then reads it 40 times. Skipped when the drive has less free space than the file.
; Usage: BENCH [scale]   scale = 1..9 multiplies every loop count (default 1)
		cpu	386
		org	100h

MARK		equ	0F9Eh

start:
		mov	sp, stack_top
		; ---- scale from the command line
		mov	si, 81h
.skip:		lodsb
		cmp	al, ' '
		je	.skip
		cmp	al, '1'
		jb	.noscale
		cmp	al, '9'
		ja	.noscale
		sub	al, '0'
		mov	[scale], al
.noscale:
		mov	dx, msg_title
		call	puts
		mov	al, [scale]
		xor	ah, ah
		call	putu16
		call	crlf

		; ---- hook INT 0Ah (VSYNC), unmask IRQ2, arm the CRTV interrupt
		mov	ax, 350Ah
		int	21h
		mov	[old0a], bx
		mov	[old0a+2], es
		mov	dx, vsync_isr
		mov	ax, 250Ah
		int	21h
		cli
		in	al, 02h
		mov	[oldimr], al
		and	al, 0FBh
		out	02h, al
		out	64h, al
		sti

		; ---- check that time advances: about 2 s of VSYNC, DOS time before/after
		mov	dx, msg_clock
		call	puts
		call	dostime
		mov	[dt0], eax
		mov	eax, [ticks]
		add	eax, 113
.wclk:		cmp	[ticks], eax
		jb	.wclk
		call	dostime
		mov	[dt1], eax
		mov	eax, [dt0]
		call	puttime
		mov	dx, msg_arrow
		call	puts
		mov	eax, [dt1]
		call	puttime
		mov	dx, msg_dosdiff
		call	puts
		call	dosdiff_cs
		call	putcs
		call	crlf

		; ---- 1: integer
		mov	dx, msg_t1
		mov	bl, 1
		call	begin
		movzx	ecx, byte [scale]
		imul	ecx, ecx, 4000
.i_outer:	push	ecx
		mov	cx, 1000
		mov	ebx, 12345
		mov	edi, 7
.i_loop:	lea	eax, [ebx+ecx]
		imul	eax, eax, 1103515245
		add	eax, 12345
		xor	edx, edx
		div	edi
		test	dl, 1
		jz	.i_even
		add	ebx, edx
		jmp	.i_next
.i_even:	sub	ebx, eax
.i_next:	loop	.i_loop
		pop	ecx
		dec	ecx
		jnz	.i_outer
		mov	[sink], ebx
		call	finish

		; ---- 2: FPU
		mov	dx, msg_t2
		call	puts
		fninit
		mov	word [fsw], 5A5Ah
		fnstsw	[fsw]
		cmp	word [fsw], 0
		jne	.nofpu
		mov	dx, msg_empty
		mov	bl, 2
		call	begin
		movzx	ecx, byte [scale]
		imul	ecx, ecx, 1500
.f_outer:	push	ecx
		mov	cx, 1000
		fld1
		fld	dword [f_k]
.f_loop:	fld	st0
		fmul	st0, st0
		fadd	st0, st2
		fsqrt
		fdiv	st0, st1
		fstp	dword [f_out]
		loop	.f_loop
		fstp	st0
		fstp	st0
		pop	ecx
		dec	ecx
		jnz	.f_outer
		call	finish
		jmp	.memtest
.nofpu:		mov	dx, msg_nofpu
		call	puts

		; ---- 3: memory (REP MOVSW 16 KB inside our segment)
.memtest:	mov	dx, msg_t3
		mov	bl, 3
		call	begin
		push	ds
		pop	es
		movzx	ecx, byte [scale]
		imul	ecx, ecx, 6000
.m_outer:	push	ecx
		mov	si, buf_a
		mov	di, buf_b
		mov	cx, 8192
		cld
		rep	movsw
		pop	ecx
		dec	ecx
		jnz	.m_outer
		call	finish

		; ---- 4: graphics VRAM (4 planes x 32000 bytes, REP STOSW), cleared at the end
		mov	dx, msg_t4
		mov	bl, 4
		call	begin
		movzx	ecx, byte [scale]
		imul	ecx, ecx, 600
.v_outer:	push	ecx
		mov	ax, cx
		mov	bx, vplanes
.v_plane:	mov	es, [bx]
		xor	di, di
		mov	cx, 16000
		rep	stosw
		add	bx, 2
		cmp	bx, vplanes_end
		jb	.v_plane
		pop	ecx
		dec	ecx
		jnz	.v_outer
		call	finish
		xor	ax, ax
		mov	bx, vplanes
.v_clr:		mov	es, [bx]
		xor	di, di
		mov	cx, 16000
		rep	stosw
		add	bx, 2
		cmp	bx, vplanes_end
		jb	.v_clr
		push	ds
		pop	es

		; ---- 5: HDD (write then read 4 MB x scale in 32 KB chunks, file BENCH.TMP in the current directory)
		; First check the free space of the current drive (INT 21h AH=36h). If it is less than the file,
		; DOS would fill the disk and then return 0 bytes for every further write, which takes very long.
		mov	ah, 36h
		xor	dl, dl
		int	21h
		cmp	ax, 0FFFFh
		je	.hdd_err
		movzx	eax, ax
		movzx	ecx, cx
		imul	eax, ecx		; bytes per cluster
		movzx	ebx, bx
		mul	ebx			; EDX:EAX = free bytes
		or	edx, edx
		jnz	.space_ok
		shr	eax, 10
		mov	[freekb], eax
		movzx	eax, byte [scale]
		shl	eax, 12			; need = 4096 KB x scale
		cmp	[freekb], eax
		jae	.space_ok
		push	eax
		mov	dx, msg_need
		call	puts
		pop	eax
		call	putu32
		mov	dx, msg_free
		call	puts
		mov	eax, [freekb]
		call	putu32
		mov	dx, msg_skip
		call	puts
		jmp	.done
.space_ok:
		mov	dx, msg_t5w
		call	puts
		call	putmb
		mov	dx, msg_t5w2
		mov	bl, 5
		call	begin
		mov	byte [rep_n], 24
.w_file:	mov	ah, 3Ch
		xor	cx, cx
		mov	dx, fname
		int	21h
		jc	.hdd_err
		mov	[fh], ax
		movzx	cx, byte [scale]
		shl	cx, 7
.w_loop:	push	cx
		mov	ah, 40h
		mov	bx, [fh]
		mov	cx, 32768
		mov	dx, buf_a
		int	21h
		pop	cx
		jc	.hdd_err
		cmp	ax, 32768		; fewer bytes written = the disk is full
		jb	.w_full
		loop	.w_loop
		mov	ah, 3Eh
		mov	bx, [fh]
		int	21h
		dec	byte [rep_n]
		jnz	.w_file
		call	finish

		mov	dx, msg_t5r
		call	puts
		call	putmb
		mov	dx, msg_t5r2
		mov	bl, 6
		call	begin
		mov	byte [rep_n], 40
.r_file:	mov	ax, 3D00h
		mov	dx, fname
		int	21h
		jc	.hdd_err
		mov	[fh], ax
.r_loop:	mov	ah, 3Fh
		mov	bx, [fh]
		mov	cx, 32768
		mov	dx, buf_a
		int	21h
		jc	.hdd_err
		or	ax, ax
		jnz	.r_loop
		mov	ah, 3Eh
		mov	bx, [fh]
		int	21h
		dec	byte [rep_n]
		jnz	.r_file
		call	finish
		mov	ah, 41h
		mov	dx, fname
		int	21h
		jmp	.done
.w_full:	mov	ah, 3Eh			; disk full: close and delete BENCH.TMP, skip the rest of the HDD tests
		mov	bx, [fh]
		int	21h
		mov	dx, msg_full
		call	puts
		mov	ah, 41h
		mov	dx, fname
		int	21h
		jmp	.done
.hdd_err:	mov	dx, msg_hdderr
		call	puts
		mov	ah, 41h
		mov	dx, fname
		int	21h

.done:		; ---- restore IRQ2 mask and INT 0Ah
		cli
		mov	al, [oldimr]
		out	02h, al
		sti
		push	ds
		lds	dx, [old0a]
		mov	ax, 250Ah
		int	21h
		pop	ds
		mov	dx, msg_end
		call	puts
		mov	ax, 4C00h
		int	21h

; ---------------------------------------------------------------- helpers
vsync_isr:	push	ax
		inc	dword [cs:ticks]
		out	64h, al			; re-arm the CRTV interrupt
		mov	al, 20h
		out	00h, al			; EOI to the master PIC
		pop	ax
		iret

; begin: DX = title, BL = test id. Prints the title, waits for a VSYNC edge, takes start times, writes the marker.
begin:		call	puts
		mov	[tid], bl
		mov	eax, [ticks]
.w:		cmp	[ticks], eax
		je	.w
		call	dostime
		mov	[dt0], eax
		mov	eax, [ticks]
		mov	[t0], eax
		mov	al, [tid]
		shl	al, 1
		mov	dx, MARK
		out	dx, al
		ret

; finish: end marker, end times, prints "ticks  guest s  DOS s"
finish:		mov	al, [tid]
		shl	al, 1
		inc	al
		mov	dx, MARK
		out	dx, al
		mov	eax, [ticks]
		sub	eax, [t0]
		mov	[dtk], eax
		call	dostime
		mov	[dt1], eax
		mov	eax, [dtk]
		call	putu32
		mov	dx, msg_ticks
		call	puts
		; guest seconds*100 = ticks * 10000 / 5642
		mov	eax, [dtk]
		mov	ebx, 10000
		mul	ebx
		mov	ebx, 5642
		div	ebx
		call	putcs
		mov	dx, msg_dos
		call	puts
		call	dosdiff_cs
		call	putcs
		call	crlf
		ret

; dostime -> EAX = hh:mm:ss.cc packed as bytes (ch, cl, dh, dl)
dostime:	mov	ah, 2Ch
		int	21h
		mov	ah, ch
		mov	al, cl
		shl	eax, 16
		mov	ah, dh
		mov	al, dl
		ret

; dosdiff_cs -> EAX = (dt1 - dt0) in 1/100 s (handles one midnight wrap)
dosdiff_cs:	mov	eax, [dt1]
		call	tocs
		push	eax
		mov	eax, [dt0]
		call	tocs
		mov	ebx, eax
		pop	eax
		sub	eax, ebx
		jns	.ok
		add	eax, 8640000
.ok:		ret

tocs:		; EAX packed (hh<<24|mm<<16|ss<<8|cc) -> EAX centiseconds since midnight
		push	ebx
		push	edx
		mov	ebx, eax
		mov	edx, ebx
		shr	edx, 24			; hh
		imul	eax, edx, 60
		mov	edx, ebx
		shr	edx, 16
		and	edx, 0FFh		; mm
		add	eax, edx
		imul	eax, eax, 60
		movzx	edx, bh			; ss
		add	eax, edx
		imul	eax, eax, 100
		movzx	edx, bl			; cc
		add	eax, edx
		pop	edx
		pop	ebx
		ret

; puttime: EAX packed -> "hh:mm:ss.cc"
puttime:	push	eax
		shr	eax, 24
		call	put2
		mov	dl, ':'
		call	putc
		mov	eax, [esp]
		shr	eax, 16
		and	ax, 0FFh
		call	put2
		mov	dl, ':'
		call	putc
		mov	eax, [esp]
		shr	ax, 8
		and	ax, 0FFh
		call	put2
		mov	dl, '.'
		call	putc
		pop	eax
		and	ax, 0FFh
		call	put2
		ret

put2:		; AL = 0..99 -> two digits
		xor	ah, ah
		mov	bl, 10
		div	bl
		push	ax
		mov	dl, al
		add	dl, '0'
		call	putc
		pop	ax
		mov	dl, ah
		add	dl, '0'
		call	putc
		ret

putcs:		; EAX = centiseconds -> "s.cc s"
		xor	edx, edx
		mov	ebx, 100
		div	ebx
		push	edx
		call	putu32
		mov	dl, '.'
		call	putc
		pop	eax
		call	put2
		mov	dx, msg_s
		call	puts
		ret

putu16:		movzx	eax, ax
putu32:		; EAX unsigned -> decimal
		mov	ebx, 10
		xor	cx, cx
.d:		xor	edx, edx
		div	ebx
		push	dx
		inc	cx
		or	eax, eax
		jnz	.d
.p:		pop	dx
		add	dl, '0'
		call	putc
		loop	.p
		ret

putmb:		; prints 4 x scale (the size of BENCH.TMP in MB)
		movzx	eax, byte [scale]
		shl	eax, 2
		jmp	putu32

putc:		push	ax
		mov	ah, 02h
		int	21h
		pop	ax
		ret

puts:		mov	ah, 09h
		int	21h
		ret

crlf:		mov	dx, msg_crlf
		jmp	puts

; ---------------------------------------------------------------- data
scale		db	1
rep_n		db	0
tid		db	0
oldimr		db	0
		align	4
ticks		dd	0
t0		dd	0
dtk		dd	0
dt0		dd	0
dt1		dd	0
old0a		dd	0
sink		dd	0
f_k		dd	1.0001
f_out		dd	0
fsw		dw	0
fh		dw	0
		align	4
freekb		dd	0
vplanes		dw	0A800h, 0B000h, 0B800h, 0E000h
vplanes_end:
fname		db	'BENCH.TMP', 0
msg_title	db	'BENCH (np2 test) scale=$'
msg_clock	db	'clock check (2 s of VSYNC): DOS $'
msg_arrow	db	' -> $'
msg_dosdiff	db	'  DOS diff $'
msg_t1		db	'1 INT   : $'
msg_t2		db	'2 FPU   : $'
msg_empty	db	'$'
msg_nofpu	db	'none (skipped)', 13, 10, '$'
msg_t3		db	'3 MEM   : $'
msg_t4		db	'4 VRAM  : $'
msg_t5w		db	'5 HDD W ($'
msg_t5w2	db	'MBx24): $'
msg_t5r		db	'6 HDD R ($'
msg_t5r2	db	'MBx40): $'
msg_need	db	'HDD: need $'
msg_free	db	' KB free space, only $'
msg_skip	db	' KB free (HDD tests skipped)', 13, 10, '$'
msg_full	db	'disk full (HDD tests stopped)', 13, 10, '$'
msg_ticks	db	' ticks  guest $'
msg_dos		db	'  DOS $'
msg_s		db	' s$'
msg_hdderr	db	'HDD error', 13, 10, '$'
msg_end		db	'done', 13, 10, '$'
msg_crlf	db	13, 10, '$'
		align	16
buf_a		times	32768 db 0
buf_b		equ	buf_a + 16384
		times	512 db 0
stack_top:
