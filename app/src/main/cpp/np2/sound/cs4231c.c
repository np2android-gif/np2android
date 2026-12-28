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

/* ANDROID-WSSAHEAD: エミュレーションが実際の時間に追いつかない間だけ、PCM を先に多く読んでおく。
 * 音のスレッドが足りない音をその場で作ると (sound_isondemand)、環状バッファ (16 ビット・ステレオで 512 サンプル) では
 * 足りずに途切れるため。ふだんは使わず、動きは今までと同じ。
 *  - s_ahead は環状バッファに入りきらない分の置き場 (FIFO)。ステートには入れない (保存すると、この分は捨てる)。
 *  - 音のスレッドは印 (cs4231_late) を付けるのと、s_ahead から環状バッファへ移すのだけ。DMA・nevent・PIC には触れない。
 *  - 読む速さは、急ぐときと同じ 2 倍まで。ゲストがまだ書いていない所を読まないよう、一度に多くは読まない */
#define CS4231_AHEAD_FRAMES	1536		/* ためる目標 (環状バッファの分を含む) */
#define CS4231_AHEAD_SECONDS	3		/* 最後に印が付いてから続ける時間 */
#define CS4231_AHEAD_BYTES	(1 << 13)
#define CS4231_AHEAD_MASK	(CS4231_AHEAD_BYTES - 1)

	int cs4231_late = 0;
	static UINT8 s_ahead[CS4231_AHEAD_BYTES];
	static UINT s_aheadpos = 0;
	static UINT s_aheaddatas = 0;
	static UINT s_aheadhold = 0;	/* 続ける残り (サンプル) */
	static BOOL s_aheadon = FALSE;	/* 使っている (元の量に戻るまで) */

/* ANDROID-WSSCOMP: 1 サンプルあたりの 4 ビットの数 (モノラル, ステレオの順)。4 ビットの ADPCM は
 * モノラルで 1 バイトに 2 サンプル入る。u-Law・A-Law のステレオは 2 バイト (前は 1 としていた) */
static const UINT8 cs4231_framenibbles[16] = {
			2,			// 0: 8bit PCM
			4,
			2,			// 1: u-Law
			4,
			4,			// 2: 16bit PCM (little endian)
			8,
			2,			// 3: A-Law
			4,
			2,			// 4: (予約)
			2,
			1,			// 5: ADPCM
			2,
			4,			// 6: 16bit PCM (big endian)
			8,
			2,			// 7: (予約)
			2};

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

/* ANDROID-WSSAHEAD: 置き場を空にする */
static void aheadclear(void) {

	s_aheadpos = 0;
	s_aheaddatas = 0;
}

/* ANDROID-WSSAHEAD: 置き場から環状バッファへ、入るだけ移す。両方のスレッドから、音のロックの中で呼ぶ。
 * 移した後の環状バッファのバイト数を返す */
UINT cs4231_aheadfill(void) {

	UINT	size;

	/* 補間が次のサンプルを見るので、環状バッファは 4 バイト空けておく */
	if (cs4231.bufdatas < CS4231_BUFFERS - 4) {
		size = min(s_aheaddatas, CS4231_BUFFERS - 4 - cs4231.bufdatas);
		s_aheaddatas -= size;
		cs4231.bufdatas += size;
		while(size) {
			cs4231.buffer[cs4231.bufwpos & CS4231_BUFMASK] = s_ahead[s_aheadpos];
			cs4231.bufwpos = (cs4231.bufwpos + 1) & CS4231_BUFMASK;
			s_aheadpos = (s_aheadpos + 1) & CS4231_AHEAD_MASK;
			size--;
		}
	}
	return(cs4231.bufdatas);
}

BOOL cs4231_isahead(void) {

	return((s_aheaddatas != 0) ? TRUE : FALSE);
}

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

/* ANDROID-WSSCOMP: サンプル数をバイト数にする */
static UINT framestobytes(REG8 datafmt, UINT frames) {

	return((frames * cs4231_framenibbles[datafmt >> 4]) >> 1);
}

/* ANDROID-WSSCAP: 録音の形式。I28 は MODE2 だけにあり、MODE1 では録音も I8 の形式になる */
static REG8 capturefmt(void) {

	return((cs4231.reg.mode_id & MODE2) ? cs4231.reg.cap_datafmt : cs4231.reg.datafmt);
}

/* ANDROID-WSSCAP: 録音の無音の 1 バイト。16 ビット PCM と ADPCM は 0 */
REG8 cs4231_capsilence(void) {

	switch(capturefmt() & 0xe0) {
		case 0x00:			// 8bit PCM
			return(0x80);
		case 0x20:			// u-Law
			return(0xff);
		case 0x60:			// A-Law
			return(0xd5);
	}
	return(0x00);
}

/* ANDROID-WSSCOMP: 再生のカウンタ (I14・I15) が 1 回りするバイト数。ADPCM は 4 バイトで 1 数える */
static UINT32 playcountbytes(void) {

	UINT32	count;

	count = (((UINT32)cs4231.reg.playcount[0] << 8) |
					(UINT32)cs4231.reg.playcount[1]) + 1;
	if ((cs4231.reg.datafmt & 0xe0) == 0xa0) {
		return(count * 4);
	}
	return(framestobytes(cs4231.reg.datafmt, count));
}

/* ANDROID-WSSCAPINT: 録音のカウンタが 1 回りするバイト数。録音だけのカウンタ (I30・I31) を使うのは、MODE2 で
 * DMA が 2 本 (SDC が 0) のとき。ほかは再生と同じ I14・I15 を使う */
static UINT32 capcountbytes(void) {

	const UINT8	*base;
	UINT32		count;
	REG8		fmt;

	base = cs4231.reg.playcount;
	if ((cs4231.reg.mode_id & MODE2) && !(cs4231.reg.iface & SDC)) {
		base = cs4231.reg.cap_basecount;
	}
	count = (((UINT32)base[0] << 8) | (UINT32)base[1]) + 1;
	fmt = capturefmt();
	if ((fmt & 0xe0) == 0xa0) {
		return(count * 4);
	}
	return(framestobytes(fmt, count));
}

/* ANDROID-WSSCAPINT: 録音のカウンタの割り込み。SDC が 1 のとき、CI は使われず PI が立つ。
 * R2 の INT は IEN によらず立ち、IEN は割り込みの線だけを止める */
static void captureint(void) {

	cs4231.reg.featurestatus |= (cs4231.reg.iface & SDC) ? PI : CI;
	cs4231.intflag |= INt;
	if ((cs4231.reg.pinctrl & IEN) && (cs4231.dmairq != 0xff)) {
		pic_setirq(cs4231.dmairq);
	}
}

/* ANDROID-WSSCAPINT: 次に録音するサンプル数。カウンタが 1 回りする所を越えない */
static UINT capnextframes(void) {

	UINT	nibbles;
	UINT32	capbytes;
	UINT32	remain;

	nibbles = cs4231_framenibbles[capturefmt() >> 4];
	capbytes = capcountbytes();
	remain = (cs4231.totalsample >= 0 && (UINT32)cs4231.totalsample < capbytes) ?
			capbytes - (UINT32)cs4231.totalsample : capbytes;
	return min((UINT)CS4231_BUFREADSMP,
				(UINT)((remain * 2 + nibbles - 1) / nibbles));
}

static UINT cs4231_dma_nextframes(void) {
	UINT nibbles;
	UINT32 playbytes;
	UINT32 remain;

	nibbles = cs4231_framenibbles[cs4231.reg.datafmt >> 4];
	playbytes = playcountbytes();
	remain = (cs4231.totalsample >= 0 && (UINT32)cs4231.totalsample < playbytes) ?
			playbytes - (UINT32)cs4231.totalsample : playbytes;
	return min((UINT)CS4231_BUFREADSMP,
				(UINT)((remain * 2 + nibbles - 1) / nibbles));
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
	cs4231_late = 0;	/* ANDROID-WSSAHEAD */
	s_aheadhold = 0;
	s_aheadon = FALSE;
	aheadclear();
	cs4231_adpcmreset(TRUE);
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
	REG8	datafmt;
	UINT	aheadstat = 0;	/* ANDROID-WSSAHEAD: 1 = ためている、2 = 減らしている */
	UINT	i;
	UINT8	work[CS4231_MAXDMAREADBYTES];

	if (item->flag & NEVENT_SETEVENT) {
		if (cs4231.dmach != 0xff) {
			dmach = dmac.dmach + cs4231.dmach;
			playback_dma = ((cs4231.reg.iface & (PEN | PPIO)) == PEN);
			capture_dma = ((cs4231.reg.iface & (CEN | CPIO)) == CEN);

			if (playback_dma) {
				sound_sync();

				/* ANDROID-WSSAHEAD: バッファは音のスレッドも読むので、書く間は音のロックで囲む */
				sound_enter();
				datafmt = cs4231.reg.datafmt;
				if (cs4231_late) {
					cs4231_late = 0;
					s_aheadhold = cs4231cfg.rate * CS4231_AHEAD_SECONDS;
					s_aheadon = TRUE;
				}
				else {
					s_aheadhold -= min(s_aheadhold, cs4231_dma_eventframes);
				}

				// バッファが尽きそうなときだけ、DMA と割り込みを早める
				if (!cs4231_dma_preroll && dmach->ready &&
					!(dmac.mask & (1 << cs4231.dmach)) &&
					cs4231.bufdatas < framestobytes(datafmt, CS4231_DMA_EMERGENCY_LOW_FRAMES)) {
					cs4231_dma_emergency = 1;
				}
				if (s_aheadon) {
					rem = framestobytes(datafmt, CS4231_AHEAD_FRAMES);
					if (cs4231.bufdatas + s_aheaddatas < rem) {
						size = min((UINT)CS4231_MAXDMAREADBYTES, (UINT)dmastartcount(dmach) + 1);
						size = min(size, framestobytes(datafmt, cs4231_dma_eventframes));
						r = dmac_getdata_(dmach, work, 0, size);
						for (i = 0; i < r; i++) {
							s_ahead[(s_aheadpos + s_aheaddatas) & CS4231_AHEAD_MASK] = work[i];
							s_aheaddatas++;
						}
						aheadstat = 1;
					}
					cs4231_aheadfill();
					if (!s_aheadhold) {
						aheadstat = 2;
						if (cs4231.bufdatas + s_aheaddatas <= framestobytes(datafmt, CS4231_DMA_EMERGENCY_RECOVER_FRAMES)) {
							s_aheadon = FALSE;
						}
					}
				}
				else if (framestobytes(datafmt, cs4231.bufsize / 4) - 4 > cs4231.bufdatas) {
					rem = min(cs4231.bufsize - 4 - cs4231.bufdatas, CS4231_MAXDMAREADBYTES);
					pos = cs4231.bufwpos & CS4231_BUFMASK;
					size = min(rem, (UINT)dmastartcount(dmach) + 1);
					size = min(size, framestobytes(datafmt, cs4231_dma_eventframes));
					r = dmac_getdata_(dmach, cs4231.buffer, pos, size);
					cs4231.bufwpos = (cs4231.bufwpos + r) & CS4231_BUFMASK;
					cs4231.bufdatas += r;
				}
				if (cs4231_dma_preroll &&
					(cs4231.bufdatas >= framestobytes(datafmt, CS4231_DMA_PREROLL_FRAMES) ||
						(dmac.mask & (1 << cs4231.dmach)) || !dmach->ready)) {
					cs4231_dma_preroll = 0;
				}
				if (cs4231_dma_emergency &&
					(cs4231.bufdatas >= framestobytes(datafmt, CS4231_DMA_EMERGENCY_RECOVER_FRAMES) ||
						(dmac.mask & (1 << cs4231.dmach)) || !dmach->ready)) {
					cs4231_dma_emergency = 0;
				}
				sound_leave();	/* ANDROID-WSSAHEAD */
			}
			else if (capture_dma) {
				size = min((UINT)dmastartcount(dmach) + 1,
					framestobytes(capturefmt(), cs4231_dma_eventframes));
				/* ANDROID-WSSCAPINT: DMA のバッファの終わりで分かれたら、続きも同じ回に書く (録音が遅れないように) */
				while (size) {
					r = dmac_putcapture_(dmach, size);
					if (!r) {
						break;
					}
					size -= min(size, r);
				}
			}

			// 次の NEVENT。TC や停止の後 (dmac.mask・ready) は登録しない
			if (cs4231cfg.rate &&
				!(dmac.mask & (1 << cs4231.dmach)) && dmach->ready &&
				(playback_dma || capture_dma)) {
				if (playback_dma) {
					cs4231_dma_eventframes = cs4231_dma_nextframes();
					intervalframes = cs4231_dma_eventframes;
					if ((cs4231_dma_emergency || (aheadstat == 1)) && intervalframes > 1) {
						intervalframes = (intervalframes + 1) / 2;
					}
					else if (aheadstat == 2) {	/* ANDROID-WSSAHEAD: 4 分の 3 の速さで読み、元の量まで減らす */
						intervalframes += (intervalframes + 2) / 3;
					}
					nevent_set(NEVENT_CS4231, cs4231_dma_frameclock(intervalframes),
						cs4231_dma, NEVENT_RELATIVE);
				}
				else {
					cs4231_dma_eventframes = capnextframes();
					nevent_set(NEVENT_CS4231, cs4231_dma_frameclock(cs4231_dma_eventframes),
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
		sound_enter();	/* ANDROID-SNDREG */
		if (cs4231.bufsize > cs4231.bufdatas) {
			pos = (cs4231.bufwpos) & CS4231_BUFMASK;
			cs4231.buffer[pos] = dat;
			cs4231.bufdatas++;
			cs4231.bufwpos = (cs4231.bufwpos + 1) & CS4231_BUFMASK;
		}
		sound_leave();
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
				sound_enter();	/* ANDROID-WSSAHEAD */
				aheadclear();
				cs4231_adpcmreset(FALSE);
				cs4231.bufpos = cs4231.bufwpos;
				cs4231.bufdatas = 0;
				cs4231.pos12 = 0;
				sound_leave();

				cs4231_dma_clockfraction = 0;
				cs4231_dma_eventframes = ((cs4231.reg.iface & (PEN | PPIO)) == PEN) ?
					cs4231_dma_nextframes() : capnextframes();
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
			sound_enter();	/* ANDROID-WSSAHEAD */
			aheadclear();
			cs4231_adpcmreset(TRUE);
			cs4231.bufpos = cs4231.bufwpos;
			cs4231.bufdatas = 0;
			setdataalign();
			sound_leave();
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
		if (modify & dat & PEN) {
			sound_enter();
			cs4231_adpcmreset(TRUE);
			sound_leave();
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
			int playcount = (int)playcountbytes();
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
	UINT32	capbytes;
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
	/* ANDROID-WSSCAPINT: カウンタが 1 回りする所まで */
	capbytes = capcountbytes();
	if ((UINT32)cs4231.totalsample >= capbytes) {
		cs4231.totalsample = 0;
	}
	leng = min(leng, capbytes - (UINT32)cs4231.totalsample);
	if (!leng) {
		return 0;
	}

	silence = cs4231_capsilence();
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

	/* ANDROID-WSSCAPINT: 録音のカウンタが 1 回りしたら割り込む。前は割り込みが無く、録音が終わらなかった */
	cs4231.totalsample += leng;
	if ((UINT32)cs4231.totalsample >= capbytes) {
		cs4231.totalsample = 0;
		captureint();
	}

	return leng;
}
