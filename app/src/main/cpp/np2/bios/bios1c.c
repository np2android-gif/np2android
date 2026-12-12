#include	"compiler.h"
#include	"parts.h"
#include	"timemng.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"calendar.h"
#include	"bios.h"
#include	"biosmem.h"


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
			iocore_out8(0x77, 0x36);
			/*FALLTHROUGH*/

		case 0x03:					// continue interval timer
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

