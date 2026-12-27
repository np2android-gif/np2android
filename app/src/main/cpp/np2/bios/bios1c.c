#include	"compiler.h"
#include	"parts.h"
#include	"timemng.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"calendar.h"
#include	"bios.h"
#include	"biosmem.h"


/* ANDROID-W98TIMER: V86 のとき、タイマー (I/O 71h・77h) が TSS の I/O 許可ビットマップで
 * 保護されていれば TRUE (判定は NP21/W の BIOS I/O エミュレーションと同じ)。
 * この BIOS は x86 のコードではないので、実機なら V86 のモニタ (Windows の VTD) に捕まる OUT が、
 * そのままタイマーに届く。Windows 98 では、VTD が設定した周期 (3002h) が 6000h に戻され、
 * QueryPerformanceCounter が進まなくなって「ようこそ」が 0 で除算で終了した。
 * 保護されているときは、C からはタイマーにも IRQ0 のマスク (IMR) にも触らない (下の ANDROID-V86TIMER)。
 * ワークエリア (001Ch・001Eh・058Ah) は今までどおり書く。 */
static BOOL bios1c_timer_trapped(void) {

#if defined(CPUCORE_IA32)
	return (cpu_io_is_trapped_vm86(0x71, 1) || cpu_io_is_trapped_vm86(0x77, 1));
#else
	return FALSE;
#endif
}

#if defined(__ANDROID__)
/* ANDROID-V86TIMER: タイマーが保護されているときは、同じ I/O を ROM に置いた x86 の命令で出す。
 * 実機の BIOS と同じく V86 のモニタに捕まるので、VTD が VM ごとのタイマーとして扱い、
 * 決めた時間がたつと INT 07h が呼ばれる。I/O を出さないと、INT 1Ch AH=02h の後に INT 07h を待つ
 * DOS のプログラム (Windows 98 の FDISK の警告音など) が、DOS 窓の中で待ち続けて止まる。
 * INT 18h・1Bh の biosioemu は使わない。INT 1Ch AH=03h は IRQ0 の処理から呼ばれるので、
 * INT 1Bh の I/O の途中に入ると、1 つしかない控えを壊す。 */
static const UINT8 timer_v86[] = {
			0x50,				// 00: push	ax			AH=02h
			0xb0, 0x36,			// 01: mov	al, 36h
			0xe6, 0x77,			// 03: out	77h, al
			0xeb, 0x01,			// 05: jmp	08h
			0x50,				// 07: push	ax			AH=03h
			0xb0, 0x00,			// 08: mov	al, 00h
			0xe6, 0x71,			// 0a: out	71h, al
			0xb0, 0x60,			// 0c: mov	al, 60h		(8MHz 系は 4Eh)
			0xe6, 0x71,			// 0e: out	71h, al
			0xe4, 0x02,			// 10: in	al, 02h
			0x24, 0xfe,			// 12: and	al, 0feh
			0xe6, 0x02,			// 14: out	02h, al
			0x58,				// 16: pop	ax
			0xcf};				// 17: iret

enum {
	TIMER_V86_CONTINUE	= 0x07,
	TIMER_V86_COUNT		= 0x0d
};

void bios0x1c_initialize(void) {

	UINT8	*ptr;

	ptr = mem + BIOS_BASE + BIOSOFST_1c_V86;
	CopyMemory(ptr, timer_v86, sizeof(timer_v86));
	if (pccore.cpumode & CPUMODE_8MHZ) {
		ptr[TIMER_V86_COUNT] = 0x4e;
	}
}

/* INT 1Ch の入口 (NOP) から x86 の命令へ移る。前の版のレジュームやステートの ROM には命令が無いので、
 * そのときは前の版と同じく何もしない (リセットで反映される) */
static void bios1c_timer_v86(UINT entry) {

	const UINT8	*ptr;

	ptr = mem + BIOS_BASE + BIOSOFST_1c_V86;
	if ((memcmp(ptr, timer_v86, TIMER_V86_COUNT) == 0) &&
		(memcmp(ptr + TIMER_V86_COUNT + 1, timer_v86 + TIMER_V86_COUNT + 1,
							sizeof(timer_v86) - TIMER_V86_COUNT - 1) == 0)) {
		CPU_EIP += (BIOSOFST_1c_V86 + entry) - (BIOSOFST_1c + 1);
	}
}
#endif

void bios0x1c(void) {

	UINT8	buf[6];

	switch(CPU_AH) {
		case 0x00:					// get system timer
			calendar_get(buf);
			MEMR_WRITES(CPU_ES, CPU_BX, buf, 6);
			break;

		case 0x01:					// put system timer
			MEMR_READS(CPU_ES, CPU_BX, buf, 6);
			mem[MEMB_MSW8] = buf[0];
			calendar_set(buf);
			break;

		case 0x02:					// set interval timer (single)
			SETBIOSMEM16(0x0001c, CPU_BX);
			SETBIOSMEM16(0x0001e, CPU_ES);
			SETBIOSMEM16(0x0058a, CPU_CX);
			if (bios1c_timer_trapped()) {		// ANDROID-W98TIMER
#if defined(__ANDROID__)	/* ANDROID-V86TIMER */
				bios1c_timer_v86(0);
#endif
				break;
			}
			iocore_out8(0x77, 0x36);
			/*FALLTHROUGH*/

		case 0x03:					// continue interval timer
			if (bios1c_timer_trapped()) {		// ANDROID-W98TIMER
#if defined(__ANDROID__)	/* ANDROID-V86TIMER */
				bios1c_timer_v86(TIMER_V86_CONTINUE);
#endif
				break;
			}
			iocore_out8(0x71, 0x00);
			if (pccore.cpumode & CPUMODE_8MHZ) {
				iocore_out8(0x71, 0x4e);				// 4MHz
			}
			else {
				iocore_out8(0x71, 0x60);				// 5MHz
			}
			pic.pi[0].imr &= ~(PIC_SYSTEMTIMER);
			break;

		/* ANDROID-HRTIMER: 高分解能タイマーの時刻 (NP21/W rev107 の bios1c.c から)
		 * AL は 0000:04F3 の上 2 ビットをそのまま返す (NP21/W は 1 を引く)。
		 * 1 を引くと、Windows 98 の日付が初めの値によって 1〜2 日ずれた。
		 * AH=81h で書いた値とも合う。 */
		case 0x80:					// hrtimer read
			CPU_AL = (mem[0x04f3] >> 6) & 0x3;			// 経過日数
			CPU_CX = (UINT16)(mem[0x04f3] & 0x3f);
			CPU_DX = LOADINTELWORD(mem + 0x04f1);
			break;

		case 0x81:					// hrtimer write
			mem[0x04f3] = (UINT8)((CPU_CX & 0x3f) | ((CPU_AL & 0x3) << 6));
			STOREINTELWORD(mem + 0x04f1, CPU_DX);
			break;
	}
}

