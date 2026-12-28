/**
 * @file	cs4231g.c
 * @brief	Implementation of the CS4231
 */

/* ANDROID-WSS: NP21/W rev107 (sound/cs4231g.c) から取り込んだ。修正 BSD ライセンス (NP2 developer team)。
 * この版で変えた所: マルチスレッドの部分を外した。音量は DAC の減衰 (I6・I7) と「設定」の PCM の音量を
 * 1 つの係数 (s_gainl・s_gainr、2048 で 1 倍) にまとめて掛ける。PCM の音量 64 で a31 までと同じ大きさ */

#include "compiler.h"
#include "cs4231.h"
#include "pccore.h"
#include "iocore.h"
#include "sound/fmboard.h"
#include <math.h>

extern	CS4231CFG	cs4231cfg;

extern int cs4231_bufdelaycounter;
extern int cs4231_dma_preroll;
extern int cs4231_late;		/* ANDROID-WSSAHEAD */

static SINT32 cs4231_DACvolume_L = 1024;
static SINT32 cs4231_DACvolume_R = 1024;
static UINT16 cs4231_DACvolumereg_L = 0xff;
static UINT16 cs4231_DACvolumereg_R = 0xff;
static SINT32 s_gainl = 2048;
static SINT32 s_gainr = 2048;

// 8bit モノラル
static void SOUNDCALL pcm8m(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;

	leng = cs->bufdatas >> 0;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 0) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 0) + 1) & CS4231_BUFMASK);
		samp1 = (ptr1[0] - 0x80) << 8;
		samp2 = (ptr2[0] - 0x80) << 8;
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);

	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 0);
	cs->bufpos = (cs->bufpos + (leng << 0)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

// 8bit ステレオ
static void SOUNDCALL pcm8s(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;

	leng = cs->bufdatas >> 1;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 2) & CS4231_BUFMASK);
		samp1 = (ptr1[0] - 0x80) << 8;
		samp2 = (ptr2[0] - 0x80) << 8;
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		samp1 = (ptr1[1] - 0x80) << 8;
		samp2 = (ptr2[1] - 0x80) << 8;
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);

	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 1);
	cs->bufpos = (cs->bufpos + (leng << 1)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

// 16bit モノラル
static void SOUNDCALL pcm16m(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;

	leng = cs->bufdatas >> 1;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 2) & CS4231_BUFMASK);
		samp1 = (((SINT8)ptr1[0]) << 8) + ptr1[1];
		samp2 = (((SINT8)ptr2[0]) << 8) + ptr2[1];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);

	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 1);
	cs->bufpos = (cs->bufpos + (leng << 1)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

// 16bit ステレオ
static void SOUNDCALL pcm16s(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;
	
	leng = cs->bufdatas >> 2;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 2) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 2) + 4) & CS4231_BUFMASK);
		samp1 = (((SINT8)ptr1[0]) << 8) + ptr1[1];
		samp2 = (((SINT8)ptr2[0]) << 8) + ptr2[1];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		samp1 = (((SINT8)ptr1[2]) << 8) + ptr1[3];
		samp2 = (((SINT8)ptr2[2]) << 8) + ptr2[3];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);
	
	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 2);
	cs->bufpos = (cs->bufpos + (leng << 2)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

// 16bit モノラル(little endian)
static void SOUNDCALL pcm16m_ex(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;
	
	leng = cs->bufdatas >> 1;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 1) + 2) & CS4231_BUFMASK);
		samp1 = (((SINT8)ptr1[1]) << 8) + ptr1[0];
		samp2 = (((SINT8)ptr2[1]) << 8) + ptr2[0];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);
	
	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 1);
	cs->bufpos = (cs->bufpos + (leng << 1)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

// 16bit ステレオ(little endian)
static void SOUNDCALL pcm16s_ex(CS4231 cs, SINT32 *pcm, UINT count) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
const UINT8	*ptr1;
const UINT8	*ptr2;
	SINT32	samp1;
	SINT32	samp2;

	leng = cs->bufdatas >> 2;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		ptr1 = cs->buffer +
						((cs->bufpos + (samppos << 2) + 0) & CS4231_BUFMASK);
		ptr2 = cs->buffer +
						((cs->bufpos + (samppos << 2) + 4) & CS4231_BUFMASK);
		samp1 = (((SINT8)ptr1[1]) << 8) + ptr1[0];
		samp2 = (((SINT8)ptr2[1]) << 8) + ptr2[0];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		samp1 = (((SINT8)ptr1[3]) << 8) + ptr1[2];
		samp2 = (((SINT8)ptr2[3]) << 8) + ptr2[2];
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);
	
	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << 2);
	cs->bufpos = (cs->bufpos + (leng << 2)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

/* ANDROID-WSSCOMP: 圧縮した形式 (u-Law・A-Law・4 ビットの ADPCM)。前は音を作らず、データも減らさなかったので、
 * 再生が終わらなかった */

typedef SINT32 (*EXPAND8)(UINT8 data);

// G.711 の u-Law
static SINT32 expandulaw(UINT8 data) {

	SINT32	samp;

	data = (UINT8)~data;
	samp = ((((data & 0x0f) << 3) + 0x84) << ((data >> 4) & 7)) - 0x84;
	return((data & 0x80) ? (0 - samp) : samp);
}

// G.711 の A-Law
static SINT32 expandalaw(UINT8 data) {

	SINT32	samp;
	UINT	seg;

	data ^= 0x55;
	samp = ((data & 0x0f) << 4) + 8;
	seg = (data >> 4) & 7;
	if (seg) {
		samp = (samp + 0x100) << (seg - 1);
	}
	return((data & 0x80) ? samp : (0 - samp));
}

static void expand8(CS4231 cs, SINT32 *pcm, UINT count, UINT stereo, EXPAND8 fn) {

	UINT32	leng;
	UINT32	pos12;
	SINT32	fract;
	UINT32	samppos;
	UINT	pos1;
	UINT	pos2;
	SINT32	samp1;
	SINT32	samp2;

	leng = cs->bufdatas >> stereo;
	if (!leng) {
		return;
	}
	pos12 = cs->pos12;
	do {
		samppos = pos12 >> 12;
		if (leng <= samppos) {
			break;
		}
		fract = pos12 & ((1 << 12) - 1);
		pos1 = cs->bufpos + (samppos << stereo);
		pos2 = pos1 + (1 << stereo);
		samp1 = (*fn)(cs->buffer[pos1 & CS4231_BUFMASK]);
		samp2 = (*fn)(cs->buffer[pos2 & CS4231_BUFMASK]);
		samp1 += ((samp2 - samp1) * fract) >> 12;
		pcm[0] += (samp1 * s_gainl) >> 11;
		if (stereo) {
			samp1 = (*fn)(cs->buffer[(pos1 + 1) & CS4231_BUFMASK]);
			samp2 = (*fn)(cs->buffer[(pos2 + 1) & CS4231_BUFMASK]);
			samp1 += ((samp2 - samp1) * fract) >> 12;
		}
		pcm[1] += (samp1 * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);

	leng = min(leng, (pos12 >> 12));
	cs->bufdatas -= (leng << stereo);
	cs->bufpos = (cs->bufpos + (leng << stereo)) & CS4231_BUFMASK;
	cs->pos12 = pos12 & ((1 << 12) - 1);
}

static void SOUNDCALL ulawm(CS4231 cs, SINT32 *pcm, UINT count) {

	expand8(cs, pcm, count, 0, expandulaw);
}

static void SOUNDCALL ulaws(CS4231 cs, SINT32 *pcm, UINT count) {

	expand8(cs, pcm, count, 1, expandulaw);
}

static void SOUNDCALL alawm(CS4231 cs, SINT32 *pcm, UINT count) {

	expand8(cs, pcm, count, 0, expandalaw);
}

static void SOUNDCALL alaws(CS4231 cs, SINT32 *pcm, UINT count) {

	expand8(cs, pcm, count, 1, expandalaw);
}

/* 4 ビットの IMA ADPCM。モノラルは下の 4 ビットが先、ステレオは下が左・上が右 (CS4231A のデータシートの図)。
 * 値と刻みは前のデータで決まり、途中から 0 で始めると音が小さいままになるので、ステートに入る所 (adpcmsamp・adpcmstat)
 * に置く。音のロックの中で使う */
typedef struct {
	SINT32	samp;			// 今の値
	SINT32	last;			// 1 つ前の値 (間を補うのに使う)
	UINT	index;
} ADPCMCH;

#define	ADPCMSTAT_HIGH	0x4000	/* モノラルで、次に読むのが上の 4 ビット */

static SINT32 s_adpcmlast[2];	/* 1 つ前の値。間を補うだけなので、ステートには入れない */

static const UINT16 imastep[89] = {
		    7,     8,     9,    10,    11,    12,    13,    14,
		   16,    17,    19,    21,    23,    25,    28,    31,
		   34,    37,    41,    45,    50,    55,    60,    66,
		   73,    80,    88,    97,   107,   118,   130,   143,
		  157,   173,   190,   209,   230,   253,   279,   307,
		  337,   371,   408,   449,   494,   544,   598,   658,
		  724,   796,   876,   963,  1060,  1166,  1282,  1411,
		 1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,
		 3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
		 7132,  7845,  8630,  9493, 10442, 11487, 12635, 13899,
		15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
		32767};

static const SINT8 imaindex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/* state が TRUE なら値と刻みも戻す (PEN が 0 の間、実物は両方を 0 にする) */
void cs4231_adpcmreset(BOOL state) {

	cs4231.adpcmstat &= ~ADPCMSTAT_HIGH;
	if (state) {
		cs4231.adpcmstat = 0;
		cs4231.adpcmsamp = 0;
		ZeroMemory(s_adpcmlast, sizeof(s_adpcmlast));
	}
}

static void adpcmdecode(ADPCMCH *ch, UINT data) {

	SINT32	step;
	SINT32	diff;
	SINT32	index;

	step = imastep[ch->index];
	diff = step >> 3;
	if (data & 1) {
		diff += step >> 2;
	}
	if (data & 2) {
		diff += step >> 1;
	}
	if (data & 4) {
		diff += step;
	}
	if (data & 8) {
		diff = 0 - diff;
	}
	ch->last = ch->samp;
	diff += ch->samp;
	ch->samp = max(-32768, min(diff, 32767));
	index = (SINT32)ch->index + imaindex[data & 7];
	ch->index = (UINT)max(0, min(index, 88));
}

static void adpcm4(CS4231 cs, SINT32 *pcm, UINT count, UINT stereo) {

	UINT32	pos12;
	SINT32	fract;
	UINT8	data;
	SINT32	samp;
	UINT	high;
	ADPCMCH	ch[2];

	ch[0].samp = (SINT16)cs->adpcmsamp;
	ch[1].samp = (SINT16)(cs->adpcmsamp >> 16);
	ch[0].last = s_adpcmlast[0];
	ch[1].last = s_adpcmlast[1];
	ch[0].index = min(cs->adpcmstat & 0x7f, 88);
	ch[1].index = min((cs->adpcmstat >> 7) & 0x7f, 88);
	high = cs->adpcmstat & ADPCMSTAT_HIGH;
	pos12 = cs->pos12;
	do {
		while(pos12 >= (1 << 12)) {
			if (!cs->bufdatas) {
				goto adpcm4_end;
			}
			data = cs->buffer[cs->bufpos & CS4231_BUFMASK];
			if (stereo) {
				adpcmdecode(ch + 0, data & 0x0f);
				adpcmdecode(ch + 1, data >> 4);
			}
			else {
				adpcmdecode(ch + 0, (high) ? (data >> 4) : (data & 0x0f));
				high ^= ADPCMSTAT_HIGH;
			}
			if (!high) {
				cs->bufpos = (cs->bufpos + 1) & CS4231_BUFMASK;
				cs->bufdatas--;
			}
			pos12 -= (1 << 12);
		}
		fract = pos12;
		samp = ch[0].last + (((ch[0].samp - ch[0].last) * fract) >> 12);
		pcm[0] += (samp * s_gainl) >> 11;
		if (stereo) {
			samp = ch[1].last + (((ch[1].samp - ch[1].last) * fract) >> 12);
		}
		pcm[1] += (samp * s_gainr) >> 11;
		pcm += 2;
		pos12 += cs->step12;
	} while(--count);

adpcm4_end:
	cs->pos12 = pos12;
	cs->adpcmsamp = (SINT32)(((UINT32)(ch[1].samp & 0xffff) << 16) | (UINT32)(ch[0].samp & 0xffff));
	cs->adpcmstat = (UINT16)(ch[0].index | (ch[1].index << 7) | high);
	s_adpcmlast[0] = ch[0].last;
	s_adpcmlast[1] = ch[1].last;
}

static void SOUNDCALL adpcmm(CS4231 cs, SINT32 *pcm, UINT count) {

	adpcm4(cs, pcm, count, 0);
}

static void SOUNDCALL adpcms(CS4231 cs, SINT32 *pcm, UINT count) {

	adpcm4(cs, pcm, count, 1);
}

static void SOUNDCALL nomake(CS4231 cs, SINT32 *pcm, UINT count) {

	(void)cs;
	(void)pcm;
	(void)count;
}


typedef void (SOUNDCALL * CS4231FN)(CS4231 cs, SINT32 *pcm, UINT count);

static const CS4231FN cs4231fn[16] = {
			pcm8m,		// 0: 8bit PCM
			pcm8s,
			ulawm,		// 1: u-Law
			ulaws,
			pcm16m_ex,	// 2: 16bit PCM(little endian)?
			pcm16s_ex,
			alawm,		// 3: A-Law
			alaws,
			nomake,		// 4:
			nomake,
			adpcmm,		// 5: ADPCM
			adpcms,
			pcm16m,		// 6: 16bit PCM
			pcm16s,
			nomake,		// 7: ADPCM
			nomake};


// ----

void SOUNDCALL cs4231_getpcm(CS4231 cs, SINT32 *pcm, UINT count) {
	static int lastPlaybackEnable = 0;

	if (((cs->reg.iface & 1) || cs4231_bufdelaycounter > 0) && (count)) {
		// CS4231内蔵ボリューム 
		if(cs4231_DACvolumereg_L != cs->reg.dac_l){
			cs4231_DACvolumereg_L = cs->reg.dac_l;
			if(cs->reg.dac_l & 0x80){ // DAC L Mute
				cs4231_DACvolume_L = 0;
			}else{
				cs4231_DACvolume_L = (int)(pow(10, -1.5 * ((cs4231_DACvolumereg_L) & 0x3f) / 20.0) * 1024); // DAC L Volume (1bit毎に-1.5dB)
			}
		}
		if(cs4231_DACvolumereg_R != cs->reg.dac_r){
			cs4231_DACvolumereg_R = cs->reg.dac_r;
			if(cs->reg.dac_r & 0x80){ // DAC R Mute
				cs4231_DACvolume_R = 0;
			}else{
				cs4231_DACvolume_R = (int)(pow(10, -1.5 * ((cs4231_DACvolumereg_R) & 0x3f) / 20.0) * 1024); // DAC R Volume (1bit毎に-1.5dB)
			}
		}
		/* ANDROID-WSS: DAC (1024 で 0dB) × PCM の音量 (64 で 1 倍) → 2048 で 1 倍 */
		s_gainl = (cs4231_DACvolume_L * (SINT32)np2cfg.vol_pcm) >> 5;
		s_gainr = (cs4231_DACvolume_R * (SINT32)np2cfg.vol_pcm) >> 5;

		// 再生用バッファに送る
		if (!cs4231_dma_preroll) {
			/* ANDROID-WSSAHEAD: 追いつかずに音のスレッドで作るときは、本体のスレッドに知らせる。
			   先に読んだ分があれば、環状バッファへ移しながら少しずつ作る (cs4231c.c) */
			if ((sound_isondemand()) && ((cs->reg.iface & (PEN | PPIO)) == PEN)) {
				cs4231_late = 1;
			}
			if (cs4231_isahead()) {
				SINT32 *p = pcm;
				UINT remain = count;
				UINT n;
				while((remain) && (cs4231_aheadfill())) {
					n = min(remain, 64);
					(*cs4231fn[cs->reg.datafmt >> 4])(cs, p, n);
					p += n * 2;
					remain -= n;
				}
			}
			else {
				(*cs4231fn[cs->reg.datafmt >> 4])(cs, pcm, count);
			}
		}

		// PIO play enable
		if (cs4231.reg.iface & PPIO)
		{
			if (cs4231.bufsize / 2 < cs4231.bufdatas)
			{
				cs4231.intflag &= ~PRDY;
			}
			else
			{
				cs4231.intflag |= PRDY;
			}
		}

		// Playback Enableがローになってもバッファのディレイ分は再生する
		if (cs->reg.iface & 1)
		{
			cs4231_bufdelaycounter = 0;
			lastPlaybackEnable = 1;
		}
		else
		{
			if (lastPlaybackEnable)
			{
				cs4231_bufdelaycounter = cs->bufdatas;
			}
			else if (cs->bufdatas == 0)
			{
				cs4231_bufdelaycounter = 0;
			}
			else
			{
				cs4231_bufdelaycounter--;
			}
			lastPlaybackEnable = 0;
		}
	}
}

