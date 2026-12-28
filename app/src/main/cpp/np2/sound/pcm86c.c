/**
 * @file	pcm86c.c
 * @brief	Implementation of the 86-PCM
 */

#include "compiler.h"
#include "pcm86.h"
#include "pccore.h"
#include "cpucore.h"
#include "iocore.h"
#include "fmboard.h"

/* ƒTƒ“ƒvƒŠƒ“ƒOƒŒ[ƒg‚É8Š|‚¯‚½•¨ */
const UINT pcm86rate8[] = {352800, 264600, 176400, 132300,
							88200,  66150,  44100,  33075};	/* ANDROID-PCM86RATE: 44010 was a typo of 44100 (5.5125 kHz) */

/* 32,24,16,12, 8, 6, 4, 3 - Å­Œö”{”: 96 */
/*  3, 4, 6, 8,12,16,24,32 */

static const UINT clk25_128[] = {
					0x00001bde, 0x00002527, 0x000037bb, 0x00004a4e,
					0x00006f75, 0x0000949c, 0x0000dee9, 0x00012938};
static const UINT clk20_128[] = {
					0x000016a4, 0x00001e30, 0x00002d48, 0x00003c60,
					0x00005a8f, 0x000078bf, 0x0000b51e, 0x0000f17d};


	PCM86CFG	pcm86cfg;


void pcm86gen_initialize(UINT rate)
{
	pcm86cfg.rate = rate;
}

void pcm86gen_setvol(UINT vol)
{
	pcm86cfg.vol = vol;
	pcm86gen_update();
}

void pcm86_reset(void)
{
	PCM86 pcm86 = &g_pcm86;

	memset(pcm86, 0, sizeof(*pcm86));
	pcm86->fifosize = 0x80;
	pcm86->dactrl = 0x32;
	pcm86->stepmask = (1 << 2) - 1;
	pcm86->stepbit = 2;
	pcm86->stepclock = (pccore.baseclock << 6);
	pcm86->stepclock /= 44100;
	pcm86->stepclock *= pccore.multiple;
	pcm86->rescue = (PCM86_RESCUE * 32) << 2;
	pcm86->irq = 0xff;
	/* ANDROID-PCM86: memset clears div, and pcm86_oa468 recalculates it only when the rate bits change.
	   A program that played at 44.1 kHz (rate bits 0, the reset value) without touching the rate was silent. */
	pcm86_setpcmrate(pcm86->fifo);
}

void pcm86gen_update(void)
{
	PCM86 pcm86 = &g_pcm86;

	pcm86->volume = pcm86cfg.vol * pcm86->vol5;
	pcm86_setpcmrate(pcm86->fifo);
}

void pcm86_setpcmrate(REG8 val)
{
	PCM86 pcm86 = &g_pcm86;
	SINT32	rate;

	rate = pcm86rate8[val & 7];
	/* ANDROID-PCM86RATE: multiply before the division. The remainder was lost (445.8 -> 445), so the FIFO went out
	   0.19% faster than the sound was made. The data piled up, and after some seconds samples were skipped
	   all the time: the pitch rose by 0.19%. */
	pcm86->stepclock = (UINT32)((((UINT64)pccore.baseclock << 6) * (pccore.multiple << 3)) / rate);
	if (pcm86cfg.rate)
	{
		/* ANDROID-PCM86RATE: div is rounded up and div2 down. If the sound is made a little faster than the FIFO
		   goes out, checkbuf follows it. If it is slower, samples are skipped. */
		pcm86->div = (SINT32)((((UINT64)rate << (PCM86_DIVBIT - 3)) + pcm86cfg.rate - 1) / pcm86cfg.rate);
		pcm86->div2 = (SINT32)(((UINT64)pcm86cfg.rate << (PCM86_DIVBIT + 3)) / rate);
	}
}

/* ANDROID-PCM86REC: recording (A468h bit 6). Nothing did it: the FIFO never filled, A46Ch was always 0, and the
   interrupt never came, so the recording of Windows NT 4.0 (Snd98) got no data.
   In recording virbuf is the number of bytes that wait for the CPU. It grows with the sampling rate, and the
   interrupt comes when it reaches fifosize. No input is connected, so the data is silence.
   reqirq = the interrupt for this level has not come yet. */

static void pcm86_recirq(PCM86 pcm86)
{
	if ((pcm86->reqirq) && (pcm86->fifo & 0x20) && (pcm86->virbuf >= pcm86->fifosize))
	{
		pcm86->reqirq = 0;
		pcm86->irqflag = 1;
		if (pcm86->irq != 0xff)
		{
			pic_setirq(pcm86->irq);
		}
	}
}

/* cnt samples came from the A/D */
void pcm86_recadvance(PCM86 pcm86, UINT32 cnt)
{
	UINT32	room;
	BOOL	below;

	below = (pcm86->virbuf < pcm86->fifosize);
	room = (UINT32)(PCM86_LOGICALBUF - pcm86->virbuf) >> pcm86->stepbit;
	if (cnt > room)
	{
		cnt = room;
		pcm86->recover = 1;
	}
	pcm86->virbuf += (SINT32)(cnt << pcm86->stepbit);
	if (below)
	{
		pcm86->reqirq = 1;
		pcm86_recirq(pcm86);
	}
}

/* A46Ch is read */
REG8 pcm86_recread(void)
{
	PCM86 pcm86 = &g_pcm86;

	if (pcm86->virbuf > 0)
	{
		pcm86->virbuf--;
		if (pcm86->virbuf >= pcm86->fifosize)
		{
			/* the CPU is late and more than fifosize is left: again, a little after the last read */
			pcm86->reqirq = 1;
			pcm86_setnextintr();
		}
	}
	return 0;
}

static void pcm86_recclock(PCM86 pcm86)
{
	UINT32	past;

	past = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
	past <<= 6;
	past -= pcm86->lastclock;
	if (past >= pcm86->stepclock)
	{
		past = past / pcm86->stepclock;
		pcm86->lastclock += (past * pcm86->stepclock);
		pcm86_recadvance(pcm86, past);
	}
}

void pcm86_cb(NEVENTITEM item)
{
	PCM86 pcm86 = &g_pcm86;

	if (PCM86_ISREC(pcm86))
	{
		if (pcm86->fifo & 0x80)
		{
			pcm86_recclock(pcm86);
			pcm86_recirq(pcm86);
			pcm86_setnextintr();
		}
		return;
	}
	if (pcm86->reqirq)
	{
		sound_sync();
		/* ANDROID-PCM86: sound_sync does not call checkbuf when there is no sample to make */
		pcm86gen_dopending();
//		RECALC_NOWCLKP;
		if (pcm86->virbuf <= pcm86->fifosize)
		{
			pcm86->reqirq = 0;
			pcm86->irqflag = 1;
			if (pcm86->irq != 0xff)
			{
				pic_setirq(pcm86->irq);
			}
		}
		else
		{
			pcm86_setnextintr();
		}
	}
	(void)item;
}

void pcm86_setnextintr(void) {

	PCM86 pcm86 = &g_pcm86;
	SINT32	cnt;
	SINT64	clk;	/* ANDROID-CLOCK: SINT32 ‚Å‚Í 111 ”{‚©‚ç‚ ‚Ó‚ê‚é‚Ì‚Å 64 ƒrƒbƒg‚ÅŒvŽZ‚·‚é */

	if (pcm86->fifo & 0x80)
	{
		cnt = pcm86->virbuf - pcm86->fifosize;
		if (PCM86_ISREC(pcm86))
		{
			cnt = 0 - cnt;
			if ((cnt <= 0) && (pcm86->reqirq) && (pcm86->fifo & 0x20))
			{
				cnt = 0x80;
			}
		}
		if (cnt > 0)
		{
			cnt += pcm86->stepmask;
			cnt >>= pcm86->stepbit;
//			cnt += 4;								/* ‚¿‚å‚Á‚Æ‰„‘Ø‚³‚¹‚é */
			/* ‚±‚±‚Å clk = pccore.realclock * cnt / 86pcm_rate */
			/* clk = ((pccore.baseclock / 86pcm_rate) * cnt) * pccore.multiple */
			if (pccore.cpumode & CPUMODE_8MHZ) {
				clk = clk20_128[pcm86->fifo & 7];
			}
			else {
				clk = clk25_128[pcm86->fifo & 7];
			}
			/* cnt‚ÍÅ‘å 8000h ‚Å 32bit‚ÅŽû‚Ü‚é‚æ‚¤‚Éc */
			clk *= cnt;
			clk >>= 7;
//			clk++;						/* roundup */
			clk *= pccore.multiple;
			/* ANDROID-CLOCK: nevent ‚ÌŽžŠÔ‚Í SINT32 ‚ÅAnevent_set ‚Í¡‚ÌŒo‰ß•ª‚ð‘«‚·‚Ì‚Å—]—T‚ðŽc‚µ‚ÄŽ~‚ß‚éB
			   128 ”{‚Å FIFO ‚ª–ž”t‚Ì 4.1kHz (–ñ 8 •bæ) ‚Ì‚Æ‚«‚¾‚¯‰z‚¦‚éBŽ~‚ß‚é‚Ææ‚É pcm86_cb ‚ª—ˆ‚ÄA
			   ‚»‚±‚ÅŽc‚è‚ðŒvŽZ‚µ’¼‚·‚Ì‚ÅAÅŒã‚ÌŠ„‚èž‚Ý‚ÌŽž‚Í•Ï‚í‚ç‚È‚¢ */
			if (clk > 0x40000000) {
				clk = 0x40000000;
			}
			/* ANDROID-PCM86REC: lastclock is 26 bits of the clock, so look at it in time also when no sound is made */
			if ((PCM86_ISREC(pcm86)) && (clk > 0x2000000)) {
				clk = 0x2000000;
			}
			nevent_set(NEVENT_86PCM, (SINT32)clk, pcm86_cb, NEVENT_ABSOLUTE);
		}
	}
}

void SOUNDCALL pcm86gen_checkbuf(PCM86 pcm86)
{
	long	bufs;
	UINT32	past;

	if (PCM86_ISREC(pcm86))
	{
		pcm86_recclock(pcm86);
		if (pcm86->virbuf < pcm86->fifosize)
		{
			pcm86_setnextintr();
		}
		return;
	}

	past = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
	past <<= 6;
	past -= pcm86->lastclock;
	if (past >= pcm86->stepclock)
	{
		past = past / pcm86->stepclock;
		pcm86->lastclock += (past * pcm86->stepclock);
		RECALC_NOWCLKWAIT(past);
	}

	bufs = pcm86->realbuf - pcm86->virbuf;
	if (bufs < 0)									/* ˆ——Ž‚¿‚Ä‚éc */
	{
		bufs &= ~3;
		pcm86->virbuf += bufs;
		if (pcm86->virbuf <= pcm86->fifosize)
		{
			pcm86->reqirq = 0;
			pcm86->irqflag = 1;
			if (pcm86->irq != 0xff)
			{
				pic_setirq(pcm86->irq);
			}
		}
		else
		{
			pcm86_setnextintr();
		}
	}
	else
	{
		bufs -= PCM86_EXTBUF;
		if (bufs > 0)
		{
			bufs &= ~3;
			pcm86->realbuf -= bufs;
			pcm86->readpos += bufs;
		}
	}
}

/* ANDROID-PCM86: the audio thread made samples and wants checkbuf (IRQ, next event) on the emulation thread */
	volatile UINT8	pcm86gen_pending;

void pcm86gen_dopending(void)
{
	PCM86 pcm86 = &g_pcm86;

	pcm86gen_pending = 0;
	if (pcm86->fifo & 0x80)
	{
		sound_enter();
		pcm86gen_checkbuf(pcm86);
		sound_leave();
	}
}

BOOL pcm86gen_intrq(void)
{
	PCM86 pcm86 = &g_pcm86;

	if (pcm86->irqflag)
	{
		return TRUE;
	}
	if (PCM86_ISREC(pcm86))
	{
		return FALSE;
	}
	if (pcm86->fifo & 0x20)
	{
		sound_sync();
		if ((pcm86->reqirq) && (pcm86->virbuf <= pcm86->fifosize))
		{
			pcm86->reqirq = 0;
			pcm86->irqflag = 1;
			return TRUE;
		}
	}
	return FALSE;
}
