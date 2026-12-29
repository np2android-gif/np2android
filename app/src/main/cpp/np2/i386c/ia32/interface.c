/*
 * Copyright (c) 2002-2003 NONAKA Kimihiro
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "compiler.h"
#include "cpu.h"
#include "ia32.mcr"
#include "fastloop.h"
#if defined(USE_FPU)
#include "instructions/fpu/fp.h"
#endif

#include "pccore.h"
#include "iocore.h"
#include "dmax86.h"
#include "bios/bios.h"
#if defined(__ANDROID__)	/* ANDROID-CPU */
#include "np2bridge.h"

/*
 * ANDROID-CPU: ia32() / ia32_step() の sigsetjmp の内側を実行しているか。
 * ia32_panic はこの内側からだけ siglongjmp(exec_1step_jmpbuf) で戻ってよい。
 * pccore_exec の pic_irq() からの割り込みは外側なので、そこでの panic は今までどおり終了する。
 */
static int ia32_in_exec;
#endif


void
ia32_initreg(void)
{
	int i;

	CPU_STATSAVE.cpu_inst_default.seg_base = (UINT32)-1;

	CPU_EDX = CPU_VERSION;		/* ANDROID-CPU586 */
	CPU_EFLAG = 2;
	CPU_CR0 = CPU_CR0_CD | CPU_CR0_NW;
#if defined(USE_FPU)
	CPU_CR0 &= ~CPU_CR0_EM;
	CPU_CR0 |= CPU_CR0_ET;
#else
	CPU_CR0 |= CPU_CR0_EM | CPU_CR0_NE;
	CPU_CR0 &= ~(CPU_CR0_MP | CPU_CR0_ET);
#endif
	CPU_MXCSR = 0x1f80;

	CPU_GDTR_BASE = 0x0;
	CPU_GDTR_LIMIT = 0xffff;
	CPU_IDTR_BASE = 0x0;
	CPU_IDTR_LIMIT = 0xffff;
	CPU_LDTR_BASE = 0x0;
	CPU_LDTR_LIMIT = 0xffff;
	CPU_TR_BASE = 0x0;
	CPU_TR_LIMIT = 0xffff;

	CPU_STATSAVE.cpu_regs.dr[6] = 0xffff1ff0;

	for (i = 0; i < CPU_SEGREG_NUM; ++i) {
		segdesc_init(i, 0, &CPU_STAT_SREG(i));
	}
	LOAD_SEGREG(CPU_CS_INDEX, 0xf000);
	CPU_STAT_CS_BASE = 0xffff0000;
	CPU_EIP = 0xfff0;
	CPU_ADRSMASK = 0x000fffff;

	tlb_init();
#if defined(USE_FPU) && defined(SUPPORT_FPU_SOFTFLOAT3)
	fpu_initialize(1);	/* ANDROID-FPU: NP2kai と同じ。命令表を SoftFloat 版にし、FNINIT 相当 */
#elif defined(USE_FPU)
	fpu_init();
#endif
}

void
ia32reset(void)
{

	memset(&i386core.s, 0, sizeof(i386core.s));
	ia32_initreg();
}

void
ia32shut(void)
{

	memset(&i386core.s, 0, offsetof(I386STAT, cpu_type));
	ia32_initreg();
}

void
ia32a20enable(BOOL enable)
{

	CPU_ADRSMASK = (enable)?0xffffffff:0x00ffffff;
#if defined(IA32_TLB_HOSTPTR)
	tlb_drop_hostptr();	/* ANDROID-TLB */
#endif
}

void
ia32(void)
{
	int rv;

	/*
	 * Android: savemask = 0。1 だと呼ぶたびに rt_sigprocmask のシステムコールが走り、
	 * ia32() は 1 秒に数千回呼ばれるため CPU 時間の 6% 以上を使っていた (simpleperf で確認)。
	 * np2 はシグナルを使わないのでマスクの保存・復元は不要。
	 */
	rv = sigsetjmp(exec_1step_jmpbuf, 0);
	switch (rv) {
	case 0:
		break;

	case 1:
		VERBOSE(("ia32: return from exception"));
		break;

	case 2:
		VERBOSE(("ia32: return from panic"));
#if defined(__ANDROID__)	/* ANDROID-CPU */
		ia32_in_exec = 0;
#endif
		return;

	default:
		VERBOSE(("ia32: return from unknown cause"));
		break;
	}
#if defined(__ANDROID__)	/* ANDROID-CPU */
	ia32_in_exec = 1;
#endif

	if (CPU_TRAP) {
		do {
			exec_1step();
			if (CPU_TRAP) {
				CPU_DR6 |= CPU_DR6_BS;
				INTERRUPT(1, INTR_TYPE_EXCEPTION);
			}
			dmax86();
		} while (CPU_REMCLOCK > 0);
	} else if (dmac.working) {
		do {
			exec_1step();
			dmax86();
		} while (CPU_REMCLOCK > 0);
	} else {
#if defined(IA32_FASTLOOP)
		ia32_fastloop();	/* ANDROID-FAST */
#else
		do {
			exec_1step();
		} while (CPU_REMCLOCK > 0);
#endif
	}
#if defined(__ANDROID__)	/* ANDROID-CPU */
	ia32_in_exec = 0;
#endif
}

void
ia32_step(void)
{
	int rv;

	rv = sigsetjmp(exec_1step_jmpbuf, 0);	/* Android: savemask = 0 (ia32() と同じ理由) */
	switch (rv) {
	case 0:
		break;

	case 1:
		VERBOSE(("ia32_step: return from exception"));
		break;

	case 2:
		VERBOSE(("ia32_step: return from panic"));
#if defined(__ANDROID__)	/* ANDROID-CPU */
		ia32_in_exec = 0;
#endif
		return;

	default:
		VERBOSE(("ia32_step: return from unknown cause"));
		break;
	}
#if defined(__ANDROID__)	/* ANDROID-CPU */
	ia32_in_exec = 1;
#endif

	do {
		exec_1step();
		if (CPU_TRAP) {
			CPU_DR6 |= CPU_DR6_BS;
			INTERRUPT(1, INTR_TYPE_EXCEPTION);
		}
		if (dmac.working) {
			dmax86();
		}
	} while (CPU_REMCLOCK > 0);
#if defined(__ANDROID__)	/* ANDROID-CPU */
	ia32_in_exec = 0;
#endif
}

void CPUCALL
ia32_interrupt(int vect, int soft)
{

//	TRACEOUT(("int (%x, %x) PE=%d VM=%d",  vect, soft, CPU_STAT_PM, CPU_STAT_VM86));
	if (!soft) {
#if defined(__ANDROID__)	/* ANDROID-CPU */
		if (!ia32_in_exec) {
			/*
			 * pic_irq() calls here between ia32() runs, where no jmpbuf is
			 * set. A fault while the interrupt is delivered (a page fault on
			 * the handler stack, say) is taken here, at the instruction that
			 * would run next, and its handler is entered from this point.
			 * When the CPU waits in HLT, that is the instruction after HLT
			 * (Intel SDM HLT), so leave HLT first.
			 */
			if (CPU_STAT_HLT) {
				CPU_EIP++;
				CPU_STAT_HLT = 0;
			}
			CPU_PREV_EIP = CPU_EIP;
			CPU_CLEAR_PREV_ESP();
			if (sigsetjmp(exec_1step_jmpbuf, 0) == 0) {
				ia32_in_exec = 1;
				INTERRUPT(vect, INTR_TYPE_EXTINTR);
			}
			ia32_in_exec = 0;
			return;
		}
#endif
		INTERRUPT(vect, INTR_TYPE_EXTINTR);
	} else {
		if (CPU_STAT_PM && CPU_STAT_VM86 && CPU_STAT_IOPL < CPU_IOPL3) {
			VERBOSE(("ia32_interrupt: VM86 && IOPL < 3 && INTn"));
			EXCEPTION(GP_EXCEPTION, 0);
		}
		INTERRUPT(vect, INTR_TYPE_SOFTINTR);
	}
}


/*
 * error function
 */
void
ia32_panic(const char *str, ...)
{
	extern char *cpu_reg2str(void);
	char buf[2048];
	va_list ap;

	va_start(ap, str);
	vsnprintf(buf, sizeof(buf), str, ap);
	va_end(ap);
	strcat(buf, "\n");
	strcat(buf, cpu_reg2str());
	VERBOSE(("%s", buf));

	msgbox("ia32_panic", buf);

#if defined(IA32_REBOOT_ON_PANIC) && defined(__ANDROID__)	/* ANDROID-CPU */
	/*
	 * 実機ではトリプルフォルトで CPU がリセットされる。アプリを終了せずにリセットする。
	 * ここで pccore_reset() を直接呼ぶと nevent_allreset() でフレームのイベント (NEVENT_FLAMES) も
	 * 消え、pccore_exec のループが終わらなくなる。既存の 2 つの要求を立てて戻る:
	 *   CPU_RESETREQ          : pccore_exec の次の周で CPU_SHUT() (CPU だけをリセット)
	 *   pcstat.hardwarereset  : フレームの終わりで pccore_reset() (メニューのリセットと同じ)
	 * CPU 実行の外 (pic_irq からの割り込みなど) では戻り先の jmpbuf が無いので、今までどおり終了する。
	 */
	if (ia32_in_exec) {
		VERBOSE(("ia32_panic: reboot"));
		ia32_in_exec = 0;
		CPU_RESETREQ = 1;
		pcstat.hardwarereset = TRUE;
		np2bridge_cpureset();
		siglongjmp(exec_1step_jmpbuf, 2);
	}
	__ASSERT(0);
	exit(1);
#elif defined(IA32_REBOOT_ON_PANIC)
	VERBOSE(("ia32_panic: reboot"));
	pccore_reset();
	siglongjmp(exec_1step_jmpbuf, 2);
#else
	__ASSERT(0);
	exit(1);
#endif
}

void
ia32_warning(const char *str, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, str);
	vsnprintf(buf, sizeof(buf), str, ap);
	va_end(ap);
	strcat(buf, "\n");

	msgbox("ia32_warning", buf);
}

void
ia32_printf(const char *str, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, str);
	vsnprintf(buf, sizeof(buf), str, ap);
	va_end(ap);
	strcat(buf, "\n");

	msgbox("ia32_printf", buf);
}


/*
 * bios call interface
 */
void
ia32_bioscall(void)
{
	UINT32 adrs;

	if (!CPU_STAT_PM || CPU_STAT_VM86) {
#if 1
		adrs = CPU_PREV_EIP + (CPU_CS << 4);
#else
		adrs = CPU_PREV_EIP + CPU_STAT_CS_BASE;
#endif
		if ((adrs >= 0xf8000) && (adrs < 0x100000)) {
			if (biosfunc(adrs)) {
				/* Nothing to do */
			}
			LOAD_SEGREG(CPU_ES_INDEX, CPU_ES);
			LOAD_SEGREG(CPU_CS_INDEX, CPU_CS);
			LOAD_SEGREG(CPU_SS_INDEX, CPU_SS);
			LOAD_SEGREG(CPU_DS_INDEX, CPU_DS);
		}
	}
}
