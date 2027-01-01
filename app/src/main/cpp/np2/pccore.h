/**
 * @file	pccore.h
 * @brief	Interface of the core
 */

#pragma once

#include "nevent.h"

enum {
	PCBASECLOCK25		= 2457600,
	PCBASECLOCK20		= 1996800
};

/* ANDROID-CLOCK: CPU 倍率の上限。pccore_set・内蔵メニュー (dlgcfg.c)・アプリの「設定」 (np2bridge.c) が使う */
#define	PCCORE_MULTIPLE_MAX	256

/* ANDROID-CLOCK: 拡張メモリの上限 (MB)。NP2CFG・PCCORE の大きさ (ステートの形式) を変えないように、UINT8 に入る値にする。
 * Windows 98 のドライバーは、ウィンドウアクセラレーターのリニアの窓を 0F000000h (240MB の位置) に置く。
 * 1MB の本体と合わせて 240MB までなら、RAM と窓が重ならない */
#if defined(CPUCORE_IA32)
#define	PCCORE_EXTMEM_MAX	239
#else
#define	PCCORE_EXTMEM_MAX	13
#endif

enum {
	CPUMODE_8MHZ		= 0x20,

	PCMODEL_VF			= 0,
	PCMODEL_VM			= 1,
	PCMODEL_VX			= 2,
	PCMODELMASK			= 0x3f,
	PCMODEL_PC9821		= 0x40,
	PCMODEL_EPSON		= 0x80,

	PCHDD_SASI			= 0x01,
	PCHDD_SCSI			= 0x02,
	PCHDD_IDE			= 0x04,

	PCROM_BIOS			= 0x01,
	PCROM_SOUND			= 0x02,
	PCROM_SASI			= 0x04,
	PCROM_SCSI			= 0x08,
	PCROM_BIOS9821		= 0x10,

	PCCBUS_PC9861K		= 0x0001,
	PCCBUS_MPU98		= 0x0002
};

/**
 * Sound ID
 */
enum tagSoundId
{
	SOUNDID_NONE				= 0,		/*!< No boards */
	SOUNDID_PC_9801_14			= 0x01,		/*!< PC-9801-14 */ 
	SOUNDID_PC_9801_26K			= 0x02,		/*!< PC-9801-26K */ 
	SOUNDID_PC_9801_86			= 0x04,		/*!< PC-9801-86 */ 
	SOUNDID_PC_9801_86_26K		= 0x06,		/*!< PC-9801-86 + 26K */ 
	SOUNDID_PC_9801_118			= 0x08,		/*!< PC-9801-118 */
	SOUNDID_PC_9801_86_ADPCM	= 0x14,		/*!< PC-9801-86 with ADPCM */
	SOUNDID_SPEAKBOARD			= 0x20,		/*!< Speak board */
	SOUNDID_SPARKBOARD			= 0x40,		/*!< Spark board */
	SOUNDID_AMD98				= 0x80,		/*!< AMD-98 */
	SOUNDID_SOUNDORCHESTRA		= 0x32,		/*!< SOUND ORCHESTRA */
	SOUNDID_SOUNDORCHESTRAV		= 0x82,		/*!< SOUND ORCHESTRA-V */
	SOUNDID_MATE_X_PCM			= 0x60,		/*!< Mate-X PCM (ANDROID-WSS: NP21/W と同じ値) */
	SOUNDID_PC_9801_86_WSS		= 0x64,		/*!< PC-9801-86 + Mate-X PCM (ANDROID-WSS) */

#if defined(SUPPORT_PX)
	SOUNDID_PX1					= 0x30,
	SOUNDID_PX2					= 0x50,
#endif	/* defined(SUPPORT_PX) */
};
typedef enum tagSoundId		SOUNDID;

/**
 * @brief config
 */
struct tagNP2Config
{
	// エミュレート中によく参照される奴
	UINT8	uPD72020;
	UINT8	DISPSYNC;
	UINT8	RASTER;
	UINT8	realpal;
	UINT8	LCD_MODE;
	UINT8	skipline;
	UINT16	skiplight;

	UINT8	KEY_MODE;
	UINT8	XSHIFT;
	UINT8	BTN_RAPID;
	UINT8	BTN_MODE;

	UINT8	dipsw[3];
	UINT8	MOUSERAPID;

	UINT8	calendar;
	UINT8	usefd144;
	UINT8	wait[6];

	// リセット時とかあんまり参照されない奴
	OEMCHAR	model[8];
	UINT	baseclock;
	UINT	multiple;

	UINT8	memsw[8];

	UINT8	ITF_WORK;
	UINT8	EXTMEM;
	UINT8	grcg;
	UINT8	color16;
	UINT32	BG_COLOR;
	UINT32	FG_COLOR;

	UINT32	samplingrate;
	UINT16	delayms;
	UINT8	SOUND_SW;
	UINT8	snd_x;

	UINT8	snd14opt[3];
	UINT8	snd26opt;
	UINT8	snd86opt;
	UINT8	spbopt;
	UINT8	spb_vrc;												// ver0.30
	UINT8	spb_vrl;												// ver0.30
	UINT8	spb_x;													// ver0.30

	UINT8	BEEP_VOL;
	UINT8	vol14[6];
	UINT8	vol_fm;
	UINT8	vol_ssg;
	UINT8	vol_adpcm;
	UINT8	vol_pcm;
	UINT8	vol_rhythm;

	UINT8	mpuenable;
	UINT8	mpuopt;

	UINT8	pc9861enable;
	UINT8	pc9861sw[3];
	UINT8	pc9861jmp[6];

	UINT8	fddequip;
	UINT8	MOTOR;
	UINT8	MOTORVOL;
	UINT8	PROTECTMEM;
	UINT8	hdrvacc;

	OEMCHAR	sasihdd[2][MAX_PATH];									// ver0.74
#if defined(SUPPORT_SCSI)
	OEMCHAR	scsihdd[4][MAX_PATH];									// ver0.74
#endif
	OEMCHAR	fontfile[MAX_PATH];
	OEMCHAR	biospath[MAX_PATH];
	OEMCHAR	hdrvroot[MAX_PATH];

	UINT16	sysiomsk;		/* ANDROID-IO: 0xff00 = system devices only at upper byte 0 (PC-9821, NP21/W SYSIOMSK), 0x0000 = ignore bits other than 0x0c00 (old PC-98) */

	/* ANDROID-HOSTDRV: NP21/W と同じ名前。hdrvenable はホストドライブ全体 (NT 版は呼び出しのたびに見る)、
	 * hdrvntenable は NT 版のポートを付けるか (リセットで反映される)。設定の正は Kotlin で、np2bridge_hostdrv() が入れる。
	 * 初期値は 0 (pccore.c) */
	UINT8	hdrvenable;
	UINT8	hdrvntenable;

	/* ANDROID-WSS: Mate-X PCM の ID (A460h・B460h の上位)、DMA、IRQ。NP21/W と同じ名前 (optwssid・optwssdm・optwssip)。
	 * 「設定」には出さない。Windows のドライバが F40h に書いた IRQ・DMA が優先される */
	UINT8	sndwssid;
	UINT8	sndwssdma;
	UINT8	sndwssirq;

#if defined(SUPPORT_CL_GD5430)
	/* ANDROID-WAB: ウィンドウアクセラレータ。NP21/W と同じ名前 (USEGD5430・GD5430TYPE ほか)。
	 * usegd5430 は使うか (リセットで反映される、既定は 0)、gd5430type は機種 (0x5B = PC-9821Xe10 内蔵、
	 * ANDROID-PCI: 0xA0 = PCI の CL-GD5446。このときは usepci に関係なく PCI バスもオンになる) */
	UINT8	usegd5430;
	UINT16	gd5430type;
	UINT8	gd5430fakecur;
	UINT8	gd5430melofs;
	UINT8	ga98nb_bigscrn_ex;
#endif

#if defined(SUPPORT_LGY98)
	/* ANDROID-LAN: LAN ボード (MELCO LGY-98)。NP21/W と同じ名前 (USELGY98・LGY98_IO・LGY98IRQ・LGY98MAC)。
	 * uselgy98 は使うか (リセットで反映される、既定は 0)。lgy98io・lgy98irq が 0 なら 10D0h・IRQ 6 (lgy98_reset)。
	 * lgy98mac が全部 0 なら、初めてオンにしたときに作る (np2bridge.c) */
	UINT8	uselgy98;
	UINT16	lgy98io;
	UINT8	lgy98irq;
	UINT8	lgy98mac[6];
#endif

	UINT8	cpu586;			/* ANDROID-CPU586: 586 (Pentium) と名乗る (np2.cfg の USE_I586。リセットで反映される、既定は 0) */
	UINT8	cdpslave;		/* ANDROID-CDPOS: CD-ROM を IDE のプライマリ・スレーブに置く (np2.cfg の CD_PSLAVE。HDD2 が空のときだけ。リセットで反映される、既定は 0) */
	UINT8	usepci;			/* ANDROID-PCI: PCI バスを使う (np2.cfg の USE98PCI。リセットで反映される、既定は 0)。0xff は項目がまだ無い (initload) */
};
typedef struct tagNP2Config  NP2CFG;		/*!< The define of config */

typedef struct {
	UINT32	baseclock;
	UINT	multiple;

	UINT8	cpumode;
	UINT8	model;
	UINT8	hddif;
	UINT8	extmem;
	UINT8	dipsw[3];		// リセット時のDIPSW
	UINT8	rom;

	SOUNDID sound;
	UINT32	device;

	UINT32	realclock;
} PCCORE;

enum {
	COREEVENT_SHUT		= 0,
	COREEVENT_RESET		= 1,
	COREEVENT_EXIT		= 2
};

typedef struct
{
	UINT8	screenupdate;
	UINT8	screendispflag;
	UINT8	drawframe;
	UINT8	hardwarereset;
} PCSTAT;


#ifdef __cplusplus
extern "C" {
#endif

extern const OEMCHAR np2version[];

extern	NP2CFG	np2cfg;
extern	PCCORE	pccore;
extern	PCSTAT	pcstat;
extern	UINT8	soundrenewal;
extern	UINT	drawcount;

void getbiospath(OEMCHAR *path, const OEMCHAR *fname, int maxlen);
void screendisp(NEVENTITEM item);
void screenvsync(NEVENTITEM item);


void pccore_cfgupdate(void);

void pccore_init(void);
void pccore_term(void);
void pccore_reset(void);
void pccore_exec(BOOL draw);

void pccore_postevent(UINT32 event);

#ifdef __cplusplus
}
#endif

