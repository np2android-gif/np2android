#include	"compiler.h"
#include	"strres.h"
#include	"profile.h"
#include	"np2.h"
#include	"dosio.h"
#include	"ini.h"
#include	"pccore.h"
#include	"safesave.h"
#include	"cpucore.h"
#include	"iocore.h"
#if defined(SUPPORT_CL_GD5430)
#include	"wab/cirrus_vga_extern.h"
#endif
#if defined(__ANDROID__)
#include	<android/log.h>
#endif


typedef struct {
const char		*title;
const INITBL	*tbl;
const INITBL	*tblterm;
	UINT		count;
} _INIARG, *INIARG;

static void inirdarg8(UINT8 *dst, int dsize, const char *src) {

	int		i;
	UINT8	val;
	BOOL	set;
	char	c;

	for (i=0; i<dsize; i++) {
		val = 0;
		set = FALSE;
		while(*src == ' ') {
			src++;
		}
		while(1) {
			c = *src;
			if ((c == '\0') || (c == ' ')) {
				break;
			}
			else if ((c >= '0') && (c <= '9')) {
				val <<= 4;
				val += c - '0';
				set = TRUE;
			}
			else {
				c |= 0x20;
				if ((c >= 'a') && (c <= 'f')) {
					val <<= 4;
					val += c - 'a' + 10;
					set = TRUE;
				}
			}
			src++;
		}
		if (set == FALSE) {
			break;
		}
		dst[i] = val;
	}
}

#if defined(SUPPORT_LGY98)
/* ANDROID-LAN: LGY98_IO を読む。このアプリは 16 進 (10d0)、NP21/W は 10 進 (4304) で書く。
 * 選べるのは 00D0h～70D0h の 8 つだけで、10 進で書いた値を 16 進として読んでも下 2 桁が D0 にならないので、
 * 値から書き方を区別できる。どちらでもなければ 0 (既定の 10D0h) にする */
static BOOL islgy98io(UINT32 io) {

	return(((io & ~0x7000U) == 0x00d0)?TRUE:FALSE);
}

static UINT16 inird_lgy98io(const char *src) {

	UINT32	io;

	while(*src == ' ') {
		src++;
	}
	io = (UINT32)milstr_solveHEX(src);
	if (islgy98io(io)) {
		return((UINT16)io);
	}
	io = (UINT32)milstr_solveINT(src);
	if (islgy98io(io)) {
		return((UINT16)io);
	}
	if (src[strspn(src, "0 ")] != '\0') {
#if defined(__ANDROID__)
		__android_log_print(ANDROID_LOG_WARN, "np2-lan", "LGY98_IO=%s is not 00D0h-70D0h: using 10D0h", src);
#endif
	}
	return(0);
}
#endif

static BRESULT inireadcb(void *arg, const char *para,
										const char *key, const char *data) {

const INITBL	*p;

	if (arg == NULL) {
		return(FAILURE);
	}
	if (milstr_cmp(para, ((INIARG)arg)->title)) {
		return(SUCCESS);
	}
	p = ((INIARG)arg)->tbl;
	while(p < ((INIARG)arg)->tblterm) {
		if (!milstr_cmp(key, p->item)) {
			switch(p->itemtype) {
				case INITYPE_STR:
					milstr_ncpy((char *)p->value, data, p->size);
					break;

				case INITYPE_BOOL:
					*((UINT8 *)p->value) = (!milstr_cmp(data, str_true))?1:0;
					break;

				case INITYPE_BYTEARG:
					inirdarg8((UINT8 *)p->value, p->size, data);
					break;

				case INITYPE_SINT8:
				case INITYPE_UINT8:
					*((UINT8 *)p->value) = (UINT8)milstr_solveINT(data);
					break;

				case INITYPE_SINT16:
				case INITYPE_UINT16:
					*((UINT16 *)p->value) = (UINT16)milstr_solveINT(data);
					break;

				case INITYPE_SINT32:
				case INITYPE_UINT32:
					*((UINT32 *)p->value) = (UINT32)milstr_solveINT(data);
					break;

				case INITYPE_HEX8:
					*((UINT8 *)p->value) = (UINT8)milstr_solveHEX(data);
					break;

				case INITYPE_HEX16:
					*((UINT16 *)p->value) = (UINT16)milstr_solveHEX(data);
					break;

				case INITYPE_HEX32:
					*((UINT32 *)p->value) = (UINT32)milstr_solveHEX(data);
					break;

#if defined(SUPPORT_LGY98)
				case INITYPE_LGY98IO:
					*((UINT16 *)p->value) = inird_lgy98io(data);
					break;
#endif
			}
		}
		p++;
	}
	return(SUCCESS);
}

void ini_read(const char *path, const char *title,
											const INITBL *tbl, UINT count) {

	_INIARG	iniarg;

	if (path == NULL) {
		return;
	}
	iniarg.title = title;
	iniarg.tbl = tbl;
	iniarg.tblterm = tbl + count;
	profile_enum(path, &iniarg, inireadcb);
}


// ----

static void iniwrsetstr(char *work, int size, const char *ptr) {

	UINT	i;
	char	c;

	if (ptr[0] == ' ') {
		goto iwss_extend;
		
	}
	i = (UINT)strlen(ptr);
	if ((i) && (ptr[i-1] == ' ')) {
		goto iwss_extend;
	}
	while(i > 0) {
		i--;
		if (ptr[i] == '\"') {
			goto iwss_extend;
		}
	}
	milstr_ncpy(work, ptr, size);
	return;

iwss_extend:
	if (size > 3) {
		size -= 3;
		*work++ = '\"';
		while(size > 0) {
			size--;
			c = *ptr++;
			if (c == '\"') {
				if (size > 0) {
					size--;
					work[0] = c;
					work[1] = c;
					work += 2;
				}
			}
			else {
				*work++ = c;
			}
		}
		work[0] = '\"';
		work[1] = '\0';
	}
}

static void iniwrsetarg8(char *work, int size, const UINT8 *ptr, int arg) {

	int		i;
	char	tmp[8];

	if (arg > 0) {
		SPRINTF(tmp, "%.2x", ptr[0]);
		milstr_ncpy(work, tmp, size);
	}
	for (i=1; i<arg; i++) {
		SPRINTF(tmp, " %.2x", ptr[i]);
		milstr_ncat(work, tmp, size);
	}
}

/* Android: 書き込みの成否を返す (initsave で壊れたファイルに置き換えないため) */
static void iniwr(FILEH fh, const char *str, UINT leng, BOOL *ok) {

	if (file_write(fh, str, leng) != leng) {
		*ok = FALSE;
	}
}

BRESULT ini_write(const char *path, const char *title,
											const INITBL *tbl, UINT count) {

	FILEH		fh;
const INITBL	*p;
const INITBL	*pterm;
	BRESULT		set;
	char		work[512];
	BOOL		ok;

	fh = file_create(path);
	if (fh == FILEH_INVALID) {
		return(FAILURE);
	}
	ok = TRUE;
	milstr_ncpy(work, "[", sizeof(work));
	milstr_ncat(work, title, sizeof(work));
	milstr_ncat(work, "]\r\n", sizeof(work));
	iniwr(fh, work, (UINT)strlen(work), &ok);

	p = tbl;
	pterm = tbl + count;
	while(p < pterm) {
		work[0] = '\0';
		set = SUCCESS;
		switch(p->itemtype) {
			case INITYPE_STR:
				iniwrsetstr(work, sizeof(work), (char *)p->value);
				break;

			case INITYPE_BOOL:
				milstr_ncpy(work, (*((UINT8 *)p->value))?str_true:str_false,
																sizeof(work));
				break;

			case INITYPE_BYTEARG:
				iniwrsetarg8(work, sizeof(work), (UINT8 *)p->value, p->size);
				break;

			case INITYPE_SINT8:
				SPRINTF(work, str_d, *((SINT8 *)p->value));
				break;

			case INITYPE_SINT16:
				SPRINTF(work, str_d, *((SINT16 *)p->value));
				break;

			case INITYPE_SINT32:
				SPRINTF(work, str_d, *((SINT32 *)p->value));
				break;

			case INITYPE_UINT8:
				SPRINTF(work, str_u, *((UINT8 *)p->value));
				break;

			case INITYPE_UINT16:
				SPRINTF(work, str_u, *((UINT16 *)p->value));
				break;

			case INITYPE_UINT32:
				SPRINTF(work, str_u, *((UINT32 *)p->value));
				break;

			case INITYPE_HEX8:
				SPRINTF(work, str_x, *((UINT8 *)p->value));
				break;

			case INITYPE_HEX16:
			case INITYPE_LGY98IO:	/* ANDROID-LAN: 前の版でも読めるように 16 進 */
				SPRINTF(work, str_x, *((UINT16 *)p->value));
				break;

			case INITYPE_HEX32:
				SPRINTF(work, str_x, *((UINT32 *)p->value));
				break;

			default:
				set = FAILURE;
				break;
		}
		if (set == SUCCESS) {
			iniwr(fh, p->item, (UINT)strlen(p->item), &ok);
			iniwr(fh, "=", 1, &ok);
			iniwr(fh, work, (UINT)strlen(work), &ok);
			iniwr(fh, "\r\n", 2, &ok);
		}
		p++;
	}
	if (file_close(fh) != 0) {
		ok = FALSE;
	}
	return((ok) ? SUCCESS : FAILURE);
}


// ----

static const char ini_title[] = "NekoProjectII";
static const char inifile[] = "np2.cfg";

static const INITBL iniitem[] = {
	{"pc_model", INITYPE_STR,		np2cfg.model,
													sizeof(np2cfg.model)},
	{"clk_base", INITYPE_SINT32,	&np2cfg.baseclock,		0},
	{"clk_mult", INITYPE_SINT32,	&np2cfg.multiple,		0},

	{"DIPswtch", INITYPE_BYTEARG,	np2cfg.dipsw,			3},
	{"MEMswtch", INITYPE_BYTEARG,	np2cfg.memsw,			8},
	{"ExMemory", INITYPE_UINT8,		&np2cfg.EXTMEM,			0},
	{"ITF_WORK", INITYPE_BOOL,		&np2cfg.ITF_WORK,		0},

	{"HDD1FILE", INITYPE_STR,		np2cfg.sasihdd[0],		MAX_PATH},
	{"HDD2FILE", INITYPE_STR,		np2cfg.sasihdd[1],		MAX_PATH},
#if defined(SUPPORT_SCSI)
	{"SCSIHDD0", INITYPE_STR,		np2cfg.scsihdd[0],		MAX_PATH},
	{"SCSIHDD1", INITYPE_STR,		np2cfg.scsihdd[1],		MAX_PATH},
	{"SCSIHDD2", INITYPE_STR,		np2cfg.scsihdd[2],		MAX_PATH},
	{"SCSIHDD3", INITYPE_STR,		np2cfg.scsihdd[3],		MAX_PATH},
#endif
	{"fontfile", INITYPE_STR,		np2cfg.fontfile,		MAX_PATH},
	{"biospath", INITYPE_STR,		np2cfg.biospath,		MAX_PATH},

	{"SampleHz", INITYPE_UINT32,	&np2cfg.samplingrate,	0},
	{"Latencys", INITYPE_UINT16,	&np2cfg.delayms,		0},
	{"SNDboard", INITYPE_HEX8,		&np2cfg.SOUND_SW,		0},
	{"BEEP_vol", INITYPE_UINT8,		&np2cfg.BEEP_VOL,		0},
	{"xspeaker", INITYPE_BOOL,		&np2cfg.snd_x,			0},

	{"SND14vol", INITYPE_BYTEARG,	np2cfg.vol14,			6},
//	{"opt14BRD", INITYPE_BYTEARG,	np2cfg.snd14opt,		3},
	{"opt26BRD", INITYPE_HEX8,		&np2cfg.snd26opt,		0},
	{"opt86BRD", INITYPE_HEX8,		&np2cfg.snd86opt,		0},
	{"optSPBRD", INITYPE_HEX8,		&np2cfg.spbopt,			0},
	{"optSPBVR", INITYPE_HEX8,		&np2cfg.spb_vrc,		0},
	{"optSPBVL", INITYPE_UINT8,		&np2cfg.spb_vrl,		0},
	{"optSPB_X", INITYPE_BOOL,		&np2cfg.spb_x,			0},
	{"optMPU98", INITYPE_HEX8,		&np2cfg.mpuopt,			0},
	{"optwssid", INITYPE_HEX8,		&np2cfg.sndwssid,		0},		/* ANDROID-WSS */
	{"optwssdm", INITYPE_UINT8,		&np2cfg.sndwssdma,		0},
	{"optwssip", INITYPE_UINT8,		&np2cfg.sndwssirq,		0},
#if defined(SUPPORT_CL_GD5430)
	/* ANDROID-WAB: ウィンドウアクセラレータを使うか。NP21/W と同じ名前 (項目が無い古い np2.cfg はオフのまま)。
	 * ANDROID-PCI: 機種 (GD5430TYPE、10 進) は PC-9821Xe10 内蔵 (91) と PCI の CL-GD5446 (160) だけを扱う (initload) */
	{"USEGD5430", INITYPE_BOOL,		&np2cfg.usegd5430,		0},
	{"GD5430TYPE", INITYPE_UINT16,	&np2cfg.gd5430type,		0},
#endif
#if defined(SUPPORT_LGY98)
	/* ANDROID-LAN: LAN ボード (LGY-98)。NP21/W と同じ名前。LGY98_IO・LGY98IRQ が 0 (項目が無い) なら 10D0h・IRQ 6。
	 * LGY98_IO は 16 進 (このアプリ) でも 10 進 (NP21/W) でも読む。IRQ の値は lgy98_reset で確認する。
	 * LGY98MAC は初めてオンにしたときに作る (np2bridge.c) */
	{"USELGY98", INITYPE_BOOL,		&np2cfg.uselgy98,		0},
	{"LGY98_IO", INITYPE_LGY98IO,	&np2cfg.lgy98io,		0},
	{"LGY98IRQ", INITYPE_UINT8,	&np2cfg.lgy98irq,		0},
	{"LGY98MAC", INITYPE_BYTEARG,	np2cfg.lgy98mac,		6},
#endif
	{"USE_I586", INITYPE_BOOL,		&np2cfg.cpu586,			0},		/* ANDROID-CPU586 */
	{"CD_PSLAVE", INITYPE_BOOL,		&np2cfg.cdpslave,		0},		/* ANDROID-CDPOS */
	{"USE98PCI", INITYPE_BOOL,		&np2cfg.usepci,			0},		/* ANDROID-PCI: NP2kai と同じ名前 */

	{"volume_F", INITYPE_UINT8,		&np2cfg.vol_fm,			0},
	{"volume_S", INITYPE_UINT8,		&np2cfg.vol_ssg,		0},
	{"volume_A", INITYPE_UINT8,		&np2cfg.vol_adpcm,		0},
	{"volume_P", INITYPE_UINT8,		&np2cfg.vol_pcm,		0},
	{"volume_R", INITYPE_UINT8,		&np2cfg.vol_rhythm,		0},

	{"Seek_Snd", INITYPE_BOOL,		&np2cfg.MOTOR,			0},
	{"Seek_Vol", INITYPE_UINT8,		&np2cfg.MOTORVOL,		0},

	{"btnRAPID", INITYPE_BOOL,		&np2cfg.BTN_RAPID,		0},
	{"btn_MODE", INITYPE_BOOL,		&np2cfg.BTN_MODE,		0},
	{"MS_RAPID", INITYPE_BOOL,		&np2cfg.MOUSERAPID,		0},

	{"VRAMwait", INITYPE_BYTEARG,	np2cfg.wait,			6},
	{"DispSync", INITYPE_BOOL,		&np2cfg.DISPSYNC,		0},
	{"Real_Pal", INITYPE_BOOL,		&np2cfg.RASTER,			0},
	{"RPal_tim", INITYPE_UINT8,		&np2cfg.realpal,		0},
	{"uPD72020", INITYPE_BOOL,		&np2cfg.uPD72020,		0},
	{"GRCG_EGC", INITYPE_UINT8,		&np2cfg.grcg,			0},
	{"color16b", INITYPE_BOOL,		&np2cfg.color16,		0},
	{"skipline", INITYPE_BOOL,		&np2cfg.skipline,		0},
	{"skplight", INITYPE_SINT16,	&np2cfg.skiplight,		0},
	{"LCD_MODE", INITYPE_UINT8,		&np2cfg.LCD_MODE,		0},
	{"BG_COLOR", INITYPE_HEX32,		&np2cfg.BG_COLOR,		0},
	{"FG_COLOR", INITYPE_HEX32,		&np2cfg.FG_COLOR,		0},
	{"pc9861_e", INITYPE_BOOL,		&np2cfg.pc9861enable,	0},
	{"pc9861_s", INITYPE_BYTEARG,	np2cfg.pc9861sw,		3},
	{"pc9861_j", INITYPE_BYTEARG,	np2cfg.pc9861jmp,		6},
	{"calendar", INITYPE_BOOL,		&np2cfg.calendar,		0},
	{"USE144FD", INITYPE_BOOL,		&np2cfg.usefd144,		0},
	/* ANDROID-KBD: メカニカル SHIFT・CTRL・GRPH (bit0・1・2) も保存する。項目が無い古い np2.cfg は 0 (無効) のまま */
	{"XSHIFT",   INITYPE_HEX8,		&np2cfg.XSHIFT,			0},

	// OS依存～
	{"s_NOWAIT", INITYPE_BOOL,		&np2oscfg.NOWAIT,		0},
	{"SkpFrame", INITYPE_UINT8,		&np2oscfg.DRAW_SKIP,	0},
	{"F12_bind", INITYPE_UINT8,		&np2oscfg.F12KEY,		0},
	{"e_resume", INITYPE_BOOL,		&np2oscfg.resume,		0},
	{"jast_snd", INITYPE_BOOL,		&np2oscfg.jastsnd,		0},		// ver0.73
};

#define	INIITEMS	(sizeof(iniitem) / sizeof(INITBL))


void initload(void) {

	char	path[MAX_PATH];

	milstr_ncpy(path, file_getcd(inifile), sizeof(path));
	ini_read(path, ini_title, iniitem, INIITEMS);
#if defined(SUPPORT_CL_GD5430)
	if (np2cfg.gd5430type != CIRRUS_98ID_PCI) {		/* ANDROID-PCI: ほかの機種の値は、今までどおり Xe10 内蔵にする */
		np2cfg.gd5430type = CIRRUS_98ID_Xe10;
	}
#endif
	/* ANDROID-PCI: USE98PCI の無い np2.cfg (0.86-a90 まで) は、CL-GD5446 を選んでいたときだけオンから始める */
	if (np2cfg.usepci == 0xff) {
#if defined(SUPPORT_PCI)
		np2cfg.usepci = (UINT8)pcidev_cfgenable(&np2cfg);
#else
		np2cfg.usepci = 0;
#endif
	}
}

void initsave(void) {

	char	path[MAX_PATH];
	char	tmp[MAX_PATH + 8];
	BRESULT	r;

	milstr_ncpy(path, file_getcd(inifile), sizeof(path));
	/* Android: 一時ファイルに書いてから置き換える (書き込み中に止められても np2.cfg が壊れない) */
	safesave_tmpname(tmp, sizeof(tmp), path);
	r = ini_write(tmp, ini_title, iniitem, INIITEMS);
	safesave_commit(tmp, path, (r == SUCCESS));
}

