/**
 * @file	cs4231c.c
 * @brief	Implementation of the CS4231
 */

/* ANDROID-WSS: NP21/W rev107 (sound/cs4231c.c) から取り込んだ。修正 BSD ライセンス (NP2 developer team)。
 * この版で変えた所:
 *  - マルチスレッドの部分を外した。
 *  - NP21/W の DMA にある startaddr・startcount の代わりに、この版の adrsorg・lengorg から求める
 *    (dmastartaddr・dmastartcount)。DMA のステートの形式は変えない */

#include "compiler.h"
#include "cs4231.h"
#include "iocore.h"
#include "fmboard.h"
#include "dmac.h"
#include "cpucore.h"

#define CS4231_BUFREADSMP	128
#define CS4231_DMA_PREROLL_FRAMES	(CS4231_BUFREADSMP * 2)
#define CS4231_DMA_EMERGENCY_LOW_FRAMES	(CS4231_BUFREADSMP / 2)
#define CS4231_DMA_EMERGENCY_RECOVER_FRAMES	(CS4231_BUFREADSMP * 2)

	CS4231CFG	cs4231cfg;

	int cs4231_bufdelaycounter = 0;
	int cs4231_dma_preroll = 0;
	static int cs4231_dma_emergency = 0;

	static UINT cs4231_dma_eventframes = CS4231_BUFREADSMP;
	static UINT32 cs4231_dma_clockfraction = 0;

// 1 サンプルあたりのバイト数 (モノラル, ステレオの順)
static const SINT32 cs4231_playcountshift[16] = {
			1  ,		// 0: 8bit PCM
			1*2,
			1  ,		// 1: u-Law
			1  ,
			1*2,		// 2: 16bit PCM (little endian)
			1*4,
			1  ,		// 3: A-Law
			1  ,
			1  ,		// 4:
			1  ,
			1  ,		// 5: ADPCM
			1  ,
			1*2,		// 6: 16bit PCM (big endian)
			1*4,
			1  ,		// 7: ADPCM
			1  };

// Indirect Mapped Registers
enum {
	CS4231REG_LINPUT	= 0x00,
	CS4231REG_RINPUT	= 0x01,
	CS4231REG_AUX1L		= 0x02,
	CS4231REG_AUX1R		= 0x03,
	CS4231REG_AUX2L		= 0x04,
	CS4231REG_AUX2R		= 0x05,
	CS4231REG_LOUTPUT	= 0x06,
	CS4231REG_ROUTPUT	= 0x07,
	CS4231REG_PLAYFMT	= 0x08,		// Fs and Playback Data Format (I8)
	CS4231REG_INTERFACE	= 0x09,		// Interface Configuration (I9)
	CS4231REG_PINCTRL	= 0x0a,		// Pin Control (I10)
	CS4231REG_TESTINIT	= 0x0b,		// Error Status and Initialization (I11, Read Only)
	CS4231REG_MISCINFO	= 0x0c,		// MODE and ID (I12)
	CS4231REG_LOOPBACK	= 0x0d,
	CS4231REG_PLAYCNTM	= 0x0e,		// Playback Upper Base (I14)
	CS4231REG_PLAYCNTL	= 0x0f,		// Playback Lower Base (I15)

	CS4231REG_FEATURE1	= 0x10,
	CS4231REG_FEATURE2	= 0x11,
	CS4231REG_LLINEIN	= 0x12,
	CS4231REG_RLINEIN	= 0x13,
	CS4231REG_TIMERL	= 0x14,
	CS4231REG_TIMERH	= 0x15,
	CS4231REG_RESERVED1 = 0x16,
	CS4231REG_RESERVED2 = 0x17,
	CS4231REG_IRQSTAT	= 0x18,		// Alternate Feature Status (I24)
	CS4231REG_VERSION	= 0x19,		// Version / ID (I25)
	CS4231REG_MONOCTRL	= 0x1a,
	CS4231REG_RESERVED3	= 0x1b,
	CS4231REG_RECFMT	= 0x1c,
	CS4231REG_PLAYFREQ	= 0x1d,
	CS4231REG_RECCNTM	= 0x1e,
	CS4231REG_RECCNTL	= 0x1f
};


static UINT dmac_getdata_(DMACH dmach, UINT8 *buf, UINT offset, UINT size);
static UINT dmac_putcapture_(DMACH dmach, UINT size);
static const UINT32 cs4231xtal64[2] = {24576000/64, 16934400/64};

static const UINT8 cs4231cnt64[8] = {
				3072/64,	//  8000/ 5510
				1536/64,	// 16000/11025
				 896/64,	// 27420/18900
				 768/64,	// 32000/22050
				 448/64,	// 54840/37800
				 384/64,	// 64000/44100
				 512/64,	// 48000/33075
				2560/64};	//  9600/ 6620

/* ANDROID-WSS: DMA の初めの番地 (NP21/W の startaddr)。下位 16 ビットは書き込まれた番地 (adrsorg)、
 * 上位はいまの番地から取る。8 ビットの DMA のバッファは 64KB の境を越えないので、いまの番地が
 * 境の向こうへ出たとき (最後の 1 バイトの次) だけ 1 つ戻す */
static UINT32 dmastartaddr(DMACH dmach) {

	UINT32	addr;
	UINT	base;

	addr = dmach->adrs.d;
	base = dmach->adrsorg.w;
	if (!(dmach->mode & 0x20)) {
		if ((addr & 0xffff) < base) {
			addr -= 0x10000;
		}
	}
	else {
		if ((addr & 0xffff) > base) {
			addr += 0x10000;
		}
	}
	return((addr & 0xffff0000) | base);
}

/* ANDROID-WSS: DMA の書き込まれた数 (NP21/W の startcount) */
#define dmastartcount(dmach)	((dmach)->lengorg.w)

static void cs4231_updatestep(void) {
	UINT32 r;

	if (!cs4231cfg.rate) {
		cs4231.step12 = 0;
		return;
	}
	r = cs4231xtal64[cs4231.reg.datafmt & 1] /
		cs4231cnt64[(cs4231.reg.datafmt >> 1) & 7];
	cs4231.step12 = (r << 12) / cs4231cfg.rate;
}

static UINT cs4231_dma_nextframes(void) {
	UINT framebytes;
	UINT32 playbytes;
	UINT32 remain;

	framebytes = (UINT)cs4231_playcountshift[cs4231.reg.datafmt >> 4];
	playbytes = ((((UINT32)cs4231.reg.playcount[0] << 8) |
					(UINT32)cs4231.reg.playcount[1]) + 1) * framebytes;
	remain = (cs4231.totalsample >= 0 && (UINT32)cs4231.totalsample < playbytes) ?
			playbytes - (UINT32)cs4231.totalsample : playbytes;
	return min((UINT)CS4231_BUFREADSMP,
				(UINT)((remain + framebytes - 1) / framebytes));
}

static SINT32 cs4231_dma_frameclock(UINT frames) {
	UINT32 xtal;
	UINT32 divisor;
	UINT64 clocks;
	SINT32 interval;

	xtal = cs4231xtal64[cs4231.reg.datafmt & 1];
	divisor = cs4231cnt64[(cs4231.reg.datafmt >> 1) & 7];
	clocks = (UINT64)pccore.realclock * frames * divisor + cs4231_dma_clockfraction;
	interval = (SINT32)(clocks / xtal);
	cs4231_dma_clockfraction = (UINT32)(clocks % xtal);
	return max(interval, 1);
}

void cs4231_initialize(UINT rate) {

	cs4231cfg.rate = rate;
	cs4231_update();
}

void cs4231_reset(void) {

	ZeroMemory(&cs4231, sizeof(cs4231));
	cs4231_dma_preroll = 0;
	cs4231_dma_emergency = 0;
	cs4231_bufdelaycounter = 0;
	cs4231.bufsize = CS4231_BUFFERS;
	cs4231.dmach = 0xff;
	cs4231.dmairq = 0xff;
	cs4231.totalsample = 0;
	FillMemory(cs4231.port, sizeof(cs4231.port), 0xff);
}

void cs4231_update(void) {

	cs4231_updatestep();
}

void cs4231_setvol(UINT vol) {

	(void)vol;
}

// CS4231 の DMA の処理 (NEVENT)
void cs4231_dma(NEVENTITEM item) {

	DMACH	dmach;
	UINT	rem;
	UINT	pos;
	UINT	size;
	UINT	r = 0;
	UINT	intervalframes;
	BOOL	playback_dma;
	BOOL	capture_dma;

	if (item->flag & NEVENT_SETEVENT) {
		if (cs4231.dmach != 0xff) {
			dmach = dmac.dmach + cs4231.dmach;
			playback_dma = ((cs4231.reg.iface & (PEN | PPIO)) == PEN);
			capture_dma = ((cs4231.reg.iface & (CEN | CPIO)) == CEN);

			if (playback_dma) {
				sound_sync();

				// バッファが尽きそうなときだけ、DMA と割り込みを早める
				if (!cs4231_dma_preroll && dmach->ready &&
					!(dmac.mask & (1 << cs4231.dmach)) &&
					cs4231.bufdatas < CS4231_DMA_EMERGENCY_LOW_FRAMES *
					(UINT)cs4231_playcountshift[cs4231.reg.datafmt >> 4]) {
					cs4231_dma_emergency = 1;
				}
				if (cs4231.bufsize * cs4231_playcountshift[cs4231.reg.datafmt >> 4] / 4 - 4 > cs4231.bufdatas) {
					rem = min(cs4231.bufsize - 4 - cs4231.bufdatas, CS4231_MAXDMAREADBYTES);
					pos = cs4231.bufwpos & CS4231_BUFMASK;
					size = min(rem, (UINT)dmastartcount(dmach) + 1);
					size = min(size, cs4231_dma_eventframes *
						(UINT)cs4231_playcountshift[cs4231.reg.datafmt >> 4]);
					r = dmac_getdata_(dmach, cs4231.buffer, pos, size);
					cs4231.bufwpos = (cs4231.bufwpos + r) & CS4231_BUFMASK;
					cs4231.bufdatas += r;
				}
				if (cs4231_dma_preroll &&
					(cs4231.bufdatas >= CS4231_DMA_PREROLL_FRAMES *
						(UINT)cs4231_playcountshift[cs4231.reg.datafmt >> 4] ||
						(dmac.mask & (1 << cs4231.dmach)) || !dmach->ready)) {
					cs4231_dma_preroll = 0;
				}
				if (cs4231_dma_emergency &&
					(cs4231.bufdatas >= CS4231_DMA_EMERGENCY_RECOVER_FRAMES *
						(UINT)cs4231_playcountshift[cs4231.reg.datafmt >> 4] ||
						(dmac.mask & (1 << cs4231.dmach)) || !dmach->ready)) {
					cs4231_dma_emergency = 0;
				}
			}
			else if (capture_dma) {
				size = min((UINT)dmastartcount(dmach) + 1,
					CS4231_BUFREADSMP * cs4231_playcountshift[cs4231.reg.cap_datafmt >> 4]);
				r = dmac_putcapture_(dmach, size);
			}

			// 次の NEVENT。TC や停止の後 (dmac.mask・ready) は登録しない
			if (cs4231cfg.rate &&
				!(dmac.mask & (1 << cs4231.dmach)) && dmach->ready &&
				(playback_dma || capture_dma)) {
				if (playback_dma) {
					cs4231_dma_eventframes = cs4231_dma_nextframes();
					intervalframes = cs4231_dma_eventframes;
					if (cs4231_dma_emergency && intervalframes > 1) {
						intervalframes = (intervalframes + 1) / 2;
					}
					nevent_set(NEVENT_CS4231, cs4231_dma_frameclock(intervalframes),
						cs4231_dma, NEVENT_RELATIVE);
				}
				else {
					nevent_set(NEVENT_CS4231, cs4231_dma_frameclock(CS4231_BUFREADSMP),
						cs4231_dma, NEVENT_RELATIVE);
				}
			}
		}
	}
	(void)r;
}

// PIO の再生
void cs4231_datasend(REG8 dat) {
	UINT	pos;
	if (cs4231.reg.iface & PPIO) {
		if (cs4231.bufdatas > 0)
		{
			sound_sync();
		}
		if (cs4231.bufsize > cs4231.bufdatas) {
			pos = (cs4231.bufwpos) & CS4231_BUFMASK;
			cs4231.buffer[pos] = dat;
			cs4231.bufdatas++;
			cs4231.bufwpos = (cs4231.bufwpos + 1) & CS4231_BUFMASK;
		}
		if (cs4231.bufdatas > CS4231_PIOBUFFERS)
		{
			cs4231.intflag &= ~PRDY;
		}
		else
		{
			cs4231.intflag |= PRDY;
		}

		if (cs4231.reg.iface & PEN) {
			UINT32 bytespercount;
			UINT32 playbytes;
			UINT32 basecount;
			REG8 format;

			format = cs4231.reg.datafmt;
			if ((format & 0xe0) == 0xa0) {
				bytespercount = 4;	/* ADPCM: count is based on 4-byte words */
			}
			else {
				bytespercount = 1;
				if ((format & 0xe0) == 0x40 || (format & 0xe0) == 0xc0) {
					bytespercount <<= 1;	/* 16-bit sample */
				}
				if (format & 0x10) {
					bytespercount <<= 1;	/* stereo sample frame */
				}
			}

			basecount = ((UINT32)cs4231.reg.playcount[0] << 8) |
						(UINT32)cs4231.reg.playcount[1];
			playbytes = (basecount + 1) * bytespercount;
			cs4231.totalsample++;

			if ((UINT32)cs4231.totalsample >= playbytes) {
				cs4231.totalsample = 0;	/* reload current count */
				cs4231.reg.featurestatus |= PI;
				cs4231.intflag |= INt;
				if ((cs4231.reg.pinctrl & IEN) && (cs4231.dmairq != 0xff)) {
					pic_setirq(cs4231.dmairq);
				}
			}
		}
	}
}

// DMA の開始・終わり・中断で呼ばれる
REG8 DMACCALL cs4231dmafunc(REG8 func) {
	SINT32	cnt;
	switch(func) {
		case DMAEXT_START:
			if (cs4231cfg.rate) {
				cs4231.totalsample = 0;
				cs4231_bufdelaycounter = 0;

				// 再生の位置を戻す
				cs4231.bufpos = cs4231.bufwpos;
				cs4231.bufdatas = 0;
				cs4231.pos12 = 0;

				cs4231_dma_clockfraction = 0;
				cs4231_dma_eventframes = ((cs4231.reg.iface & (PEN | PPIO)) == PEN) ?
					cs4231_dma_nextframes() : CS4231_BUFREADSMP;
				cnt = cs4231_dma_frameclock(cs4231_dma_eventframes);
				nevent_set(NEVENT_CS4231, cnt, cs4231_dma, NEVENT_ABSOLUTE);
			}
			break;

		case DMAEXT_END:
			// 割り込みは再生のカウンタ (PI) で上げるので、ここでは上げない
			break;

		case DMAEXT_BREAK:
			nevent_reset(NEVENT_CS4231);
			break;

	}
	return(0);
}

// バッファの位置を 4 バイト単位に揃える
static void setdataalign(void) {

	UINT	step;

	step = (0 - cs4231.bufpos) & 3;
	if (step) {
		cs4231.bufpos += step;
		cs4231.bufdatas -= min(step, cs4231.bufdatas);
	}
	cs4231.bufdatas &= ~3;
	step = (0 - cs4231.bufwpos) & 3;
	if (step) {
		cs4231.bufwpos += step;
	}
}

// Indexed Data Register への書き込み
void cs4231_control(UINT idx, REG8 dat) {
	UINT8	modify;
	DMACH	dmach;
	switch(idx){
	case 0xc:
		// MODE and ID (I12): ID のビットは書いても変わらない
		dat &= 0x40;
		dat |= 0x8a;
		break;
	case 0xb:	// Error Status and Initialization (I11): 読み出し専用
	case 0x19:	// Version / ID (I25): 読み出し専用
		return;
	case CS4231REG_IRQSTAT:
		// Alternate Feature Status (I24): 0 を書いたビットだけを消す
		modify = ((UINT8 *)&cs4231.reg)[idx] & (~(dat|0x0f));
		((UINT8 *)&cs4231.reg)[idx] &= dat|0x0f;
		if (modify & (PI|TI|CI)) {
			if(((((UINT8 *)&cs4231.reg)[idx]) & (PI|TI|CI)) == 0){
				if (cs4231.dmairq != 0xff) {
					pic_resetirq(cs4231.dmairq);
				}
				cs4231.intflag &= ~INt;
			}
		}
		return;
	default:
		break;
	}
	modify = ((UINT8 *)&cs4231.reg)[idx] ^ dat;
	((UINT8 *)&cs4231.reg)[idx] = dat;
	switch(idx) {
	case CS4231REG_PLAYFMT:
		if (modify & 0xf0) {
			cs4231.bufpos = cs4231.bufwpos;
			cs4231.bufdatas = 0;
			setdataalign();
		}
		cs4231_updatestep();
		// DMA の読み出し位置を戻す
		if (cs4231.dmach != 0xff) {
			dmach = dmac.dmach + cs4231.dmach;
			dmach->adrs.d = dmastartaddr(dmach);
		}
		break;
	case CS4231REG_INTERFACE:
		if ((modify & (PEN | CEN)) && (dat & (PEN | CEN))) {
			// 再生・録音を始めると、チップの数えを読み直す
			cs4231.totalsample = 0;
		}
		if (modify & (PEN | CEN | PPIO | CPIO)) {
			if (cs4231.dmach != 0xff) {
				BOOL playback_dma;
				BOOL capture_dma;

				dmach = dmac.dmach + cs4231.dmach;
				playback_dma = ((dat & (PEN | PPIO)) == PEN);
				capture_dma = ((dat & (CEN | CPIO)) == CEN);

				dmach->ready = (playback_dma || capture_dma) ? 1 : 0;
				dmac_check();
			}
			if (!(dat & PEN)) {		// playback stop
				cs4231.pos12 = 0;
			}
		}
		break;
	}
}

// DMA からバッファへ読む。再生のカウンタ (I14・I15) ぶん読んだら PI 割り込みを上げる
static UINT dmac_getdata_(DMACH dmach, UINT8 *buf, UINT offset, UINT size) {
	UINT	leng;
	UINT	lengsum;
	UINT	remain;
	UINT	channel;
	REG8	channelbit;
	UINT32	addr;
	UINT	i;
	BOOL	autoinit;

	lengsum = 0;
	channel = (UINT)(dmach - dmac.dmach);
	channelbit = (channel < 4) ? (REG8)(1 << channel) : 0;
	autoinit = (dmach->mode & 0x10) ? TRUE : FALSE;

	while(size > 0) {
		// Current Count は残りの数 - 1
		if (!autoinit && channelbit &&
			(dmac.stat & channelbit) && dmach->leng.w == 0xffff) {
			break;
		}

		remain = (UINT)dmach->leng.w + 1;
		leng = min(remain, size);
		if (leng) {
			int playcount = ((cs4231.reg.playcount[1]|(cs4231.reg.playcount[0] << 8)) + 1) * cs4231_playcountshift[cs4231.reg.datafmt >> 4];
			if(cs4231.totalsample + (SINT32)leng > playcount){
				// PI 割り込みの数を越えないように読む
				leng = playcount - cs4231.totalsample;
			}
			if (!leng) {
				break;
			}

			addr = dmach->adrs.d;
			if (!(dmach->mode & 0x20)) {			// dir +
				for (i=0; i<leng ; i++) {
					buf[offset] = MEMP_READ8(addr);
					addr++;
					offset = (offset+1) & CS4231_BUFMASK;
				}
			}
			else {									// dir -
				for (i=0; i<leng; i++) {
					buf[offset] = MEMP_READ8(addr);
					addr--;
					offset = (offset+1) & CS4231_BUFMASK;
				}
			}
			dmach->adrs.d = addr;

			if (leng >= remain) {
				dmach->leng.w = 0xffff;
				if (channelbit) {
					dmac.stat |= channelbit;		// Terminal Count
				}
				dmach->proc.extproc(DMAEXT_END);

				if (autoinit) {
					// Auto-initialize: 初めの番地と数を読み直して続ける
					dmach->adrs.d = dmastartaddr(dmach);
					dmach->leng.w = dmastartcount(dmach);
				}
				else if (channelbit) {
					// Auto-initialize でなければ TC でマスクして止める
					dmac.mask |= channelbit;
					dmac_check();
				}
			}
			else {
				dmach->leng.w -= (UINT16)leng;
			}

			lengsum += leng;
			size -= leng;

			cs4231.totalsample += leng;

			// 再生のカウンタの数になったら PI 割り込み
			if(cs4231.totalsample >= playcount){
				cs4231.totalsample -= playcount;
				if ((cs4231.reg.pinctrl & IEN) && (cs4231.dmairq != 0xff)) {
					cs4231.intflag |= INt;
					cs4231.reg.featurestatus |= PI;
					pic_setirq(cs4231.dmairq);
				}
				break;
			}

			// Auto-initialize でない TC なら終わり
			if (!autoinit && dmach->leng.w == 0xffff && channelbit && (dmac.stat & channelbit)) {
				if ((cs4231.reg.pinctrl & IEN) && (cs4231.dmairq != 0xff)) {
					cs4231.intflag |= INt;
					cs4231.reg.featurestatus |= PI;
					pic_setirq(cs4231.dmairq);
				}
				break;
			}
		}
		else{
			break;
		}
	}

	return(lengsum);
}


// 録音: 無音を書く
static UINT dmac_putcapture_(DMACH dmach, UINT size) {
	UINT	leng;
	UINT	remain;
	UINT	channel;
	REG8	channelbit;
	UINT32	addr;
	UINT	i;
	REG8	silence;
	BOOL	autoinit;

	channel = (UINT)(dmach - dmac.dmach);
	channelbit = (channel < 4) ? (REG8)(1 << channel) : 0;
	autoinit = (dmach->mode & 0x10) ? TRUE : FALSE;

	if (!autoinit && channelbit &&
		(dmac.stat & channelbit) && dmach->leng.w == 0xffff) {
		return 0;
	}

	remain = (UINT)dmach->leng.w + 1;
	leng = min(remain, size);
	if (!leng) {
		return 0;
	}

	/* 8-bit linear PCM is unsigned.  Other formats are harmlessly zeroed. */
	silence = ((cs4231.reg.cap_datafmt & 0xe0) == 0x00) ? 0x80 : 0x00;
	addr = dmach->adrs.d;
	if (!(dmach->mode & 0x20)) {
		for (i = 0; i < leng; i++) {
			MEMP_WRITE8(addr, silence);
			addr++;
		}
	}
	else {
		for (i = 0; i < leng; i++) {
			MEMP_WRITE8(addr, silence);
			addr--;
		}
	}
	dmach->adrs.d = addr;

	if (leng >= remain) {
		dmach->leng.w = 0xffff;
		if (channelbit) {
			dmac.stat |= channelbit;
		}
		dmach->proc.extproc(DMAEXT_END);

		if (autoinit) {
			dmach->adrs.d = dmastartaddr(dmach);
			dmach->leng.w = dmastartcount(dmach);
		}
		else if (channelbit) {
			dmac.mask |= channelbit;
			dmac_check();
		}
	}
	else {
		dmach->leng.w -= (UINT16)leng;
	}

	return leng;
}
