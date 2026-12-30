#include	"compiler.h"

// winでidentifyまでは取得に行くんだけどな…ってAnex86も同じか

#if defined(SUPPORT_IDEIO)

#include	"dosio.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"ideio.h"
#include	"atapicmd.h"
#include	"fdd/sxsi.h"
#include	"sound.h"
#include	"idebios.res"


	IDEIO	ideio;


static IDEDEV getidedev(void) {

	UINT	bank;

	bank = ideio.bank[1] & 0x7f;
	if (bank < 2) {
		return(ideio.dev + bank);
	}
	else {
		return(NULL);
	}
}

static IDEDRV getidedrv(void) {

	IDEDEV	dev;
	IDEDRV	drv;

	dev = getidedev();
	if (dev) {
		drv = dev->drv + dev->drivesel;
		if (drv->device != IDETYPE_NONE) {
			return(drv);
		}
	}
	return(NULL);
}

static const char serial[] = "824919341192        ";
static const char firm[] = "A5U.1200";
static const char model[] = "QUANTUM FIREBALL CR                     ";

static const char cdrom_serial[] = "1.0                 ";
static const char cdrom_firm[]   = "        ";
/* ANDROID-IDE: 型名を NP21/W rev107・np2kai と同じ "NEC CD-ROM DRIVE:98" に合わせた。
 * Windows 2000 のコード 10 を直したのはこちらではなく、atapicmd.c の INQUIRY */
static const char cdrom_model[]  = "NEC CD-ROM DRIVE:98                     ";

static BRESULT setidentify(IDEDRV drv) {

	SXSIDEV sxsi;
	UINT16	tmp[256];
	UINT8	*p;
	UINT	i;
	UINT32	size;

	sxsi = sxsi_getptr(drv->sxsidrv);
	/* ANDROID-IDE: CD-ROM は CD が入っていなくても IDENTIFY に答える (np2kai の setidentify から)。
	   答えないと、CD を入れずに起動した Windows 2000 が CD-ROM ドライブを見つけない */
	if ((sxsi == NULL) ||
		(!(sxsi->flag & SXSIFLAG_READY) && (drv->device != IDETYPE_CDROM))) {
		return(FAILURE);
	}

	ZeroMemory(tmp, sizeof(tmp));
	// とりあえず使ってる部分だけ
	if (drv->device == IDETYPE_HDD) {
		tmp[0] = 0x0040;		// non removable device
		tmp[1] = sxsi->cylinders;
		tmp[3] = sxsi->surfaces;
		tmp[4] = sxsi->sectors * 512;
		tmp[6] = sxsi->sectors;
		for (i=0; i<10; i++) {
			tmp[10+i] = (serial[i*2] << 8) + serial[i*2+1];
		}
		/* ANDROID-IDE: シリアル番号をドライブごとに変える (np2kai の setidentify から)。
		   同じだと Windows 2000 が 2 台目の HDD を使わない */
		tmp[12] = (tmp[12] & 0xff00) | ('0' + drv->sxsidrv);
		tmp[22] = 4;
		for (i=0; i<4; i++) {
			tmp[23+i] = (firm[i*2] << 8) + firm[i*2+1];
		}
		for (i=0; i<20; i++) {
			tmp[27+i] = (model[i*2] << 8) + model[i*2+1];
		}
#if IDEIO_MULTIPLE_MAX > 0
		tmp[47] = 0x8000 | IDEIO_MULTIPLE_MAX;	// multiple
#endif
		tmp[49] = 0x0200;		// support LBA
		tmp[51] = 0x0200;
		tmp[53] = 0x0001;
		tmp[54] = sxsi->cylinders;
		tmp[55] = sxsi->surfaces;
		tmp[56] = sxsi->sectors;
		size = sxsi->cylinders * sxsi->surfaces * sxsi->sectors;
		tmp[57] = (UINT16)size;
		tmp[58] = (UINT16)(size >> 16);
#if IDEIO_MULTIPLE_MAX > 0
		tmp[59] = 0x0100 | drv->mulmode;	// current multiple mode
#endif
		tmp[60] = (UINT16)size;
		tmp[61] = (UINT16)(size >> 16);
		tmp[63] = 0x0000;		// no support multiword DMA

		tmp[80] = 0x0006;		// only support ATA-1/2
		tmp[81] = 0;
		tmp[82] = 0x0200;		// support DEVICE RESET
	}
	else if (drv->device == IDETYPE_CDROM) {
		tmp[0] = 0x8580;		// ATAPI,CD-ROM,removable,12bytes PACKET
		for (i=0; i<10; i++) {
			tmp[10+i] = (cdrom_serial[i*2] << 8) + cdrom_serial[i*2+1];
		}
		for (i=0; i<4; i++) {
			tmp[23+i] = (cdrom_firm[i*2] << 8) + cdrom_firm[i*2+1];
		}
		for (i=0; i<20; i++) {
			tmp[27+i] = (cdrom_model[i*2] << 8) + cdrom_model[i*2+1];
		}
		tmp[49] = 0x0200;		// support LBA
		tmp[53] = 0x0001;
		tmp[63] = 0x0000;		// no support multiword DMA
		tmp[80] = 0x000e;		// only support ATA-1/2
		tmp[82] = 0x0210;		// support PACKET/DEVICE RESET
		tmp[126] = 0x0000;		// ATAPI byte count
	}

	p = drv->buf;
	for (i=0; i<256; i++) {
		p[0] = (UINT8)tmp[i];
		p[1] = (UINT8)(tmp[i] >> 8);
		p += 2;
	}
	drv->bufdir = IDEDIR_IN;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = 512;
	return(SUCCESS);
}

static void setintr(IDEDRV drv) {

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		TRACEOUT(("ideio: setintr()"));
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

/* ANDROID-IDE: FLUSH CACHE (E7h) は BSY を立て、IDE_FLUSHCLOCK クロック後に完了の割り込みを上げる
   (NP21/W rev107 の setdintr2・ideioint2 と同じ遅れ)。すぐに完了させると、Windows 2000 の GUI セットアップで
   ESENT のログ (\WINNT\security\edb*.log) が増え続けてディスクが埋まる。
   BSY を立てるのはこのコマンドだけなので、イベントが来たら 4 台のうち BSY のドライブを解く
   (待ちの間に 432h でチャネルを切り替えても、FLUSH を出したドライブが解ける)。
   nIEN (割り込み禁止) のときも BSY は解き、割り込みだけ上げない。
   イベントはステートセーブに入る (statsave.tbl の evtproc)。ideio の構造体は変えていない。 */
#define	IDE_FLUSHCLOCK	20000

void ideioint(NEVENTITEM item) {

	UINT	i;
	IDEDRV	drv;
	BOOL	irq;

	irq = FALSE;
	for (i=0; i<4; i++) {
		drv = ideio.dev[i >> 1].drv + (i & 1);
		if ((drv->device != IDETYPE_NONE) && (drv->status & IDESTAT_BSY)) {
			drv->status &= ~IDESTAT_BSY;
			if (!(drv->ctrl & IDECTRL_NIEN)) {
				ideio.bank[0] = (UINT8)((i >> 1) | 0x80);
				irq = TRUE;
			}
		}
	}
	if (irq) {
		pic_setirq(IDE_IRQ);
	}
	(void)item;
}

static void cmdabort(IDEDRV drv) {

	TRACEOUT(("ideio: cmdabort()"));
	drv->status = IDESTAT_DRDY | IDESTAT_ERR;
	drv->error = IDEERR_ABRT;
	setintr(drv);
}

static void drvreset(IDEDRV drv) {

	if (drv->device == IDETYPE_CDROM) {
		drv->hd = 0x10;
		drv->sc = 0x01;
		drv->sn = 0x01;
		drv->cy = 0xeb14;
		drv->status = 0;
	}
	else {
		drv->hd = 0x00;
		drv->sc = 0x01;
		drv->sn = 0x01;
		drv->cy = 0x0000;
		drv->status = IDESTAT_DRDY;
	}
}

#if !defined(__ANDROID__)	/* ANDROID-SAF: 未知のコマンドでも panic しないので使わない */
static void panic(const char *str, ...) {

	char	buf[2048];
	va_list	ap;

	va_start(ap, str);
	vsnprintf(buf, sizeof(buf), str, ap);
	va_end(ap);

	msgbox("ide_panic", buf);
	exit(1);
}
#endif


// ----

static void incsec(IDEDRV drv) {

	if (!(drv->dr & IDEDEV_LBA)) {
		drv->sn++;
		if (drv->sn <= drv->sectors) {
			return;
		}
		drv->sn = 1;
		drv->hd++;
		if (drv->hd < drv->surfaces) {
			return;
		}
		drv->hd = 0;
		drv->cy++;
	}
	else {
		drv->sn++;
		if (drv->sn) {
			return;
		}
		drv->cy++;
		if (drv->cy) {
			return;
		}
		drv->hd++;
	}
}

static long getcursec(const IDEDRV drv) {

	long	ret;

	if (!(drv->dr & IDEDEV_LBA)) {
		ret = drv->cy;
		ret *= drv->surfaces;
		ret += drv->hd;
		ret *= drv->sectors;
		ret += (drv->sn - 1);
	}
	else {
		ret = drv->sn;
		ret |= (drv->cy << 8);
		ret |= (drv->hd << 24);
	}
	return(ret);
}

static void readsec(IDEDRV drv) {

	long	sec;

	if (drv->device != IDETYPE_HDD) {
		goto read_err;
	}
	sec = getcursec(drv);
	TRACEOUT(("readsec->drv %d sec %x cnt %d thr %d",
								drv->sxsidrv, sec, drv->mulcnt, drv->multhr));
	if (sxsi_read(drv->sxsidrv, sec, drv->buf, 512)) {
		TRACEOUT(("read error!"));
		goto read_err;
	}
	drv->bufdir = IDEDIR_IN;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = 512;

	if ((drv->mulcnt & (drv->multhr - 1)) == 0) {
		drv->status = IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
		drv->error = 0;
		setintr(drv);
	}
	drv->mulcnt++;
	return;

read_err:
	cmdabort(drv);
}

/* ANDROID-IDE: PIO の書き込み (30h/31h) の受付。ATA の決まりどおり、ここでは割り込まずに DRQ を立てて
   最初のセクタのデータを待つ (NP21/W rev107 の writeinit と同じ)。割り込みはセクタを書き終えるごとに
   ideio_w16 で上げる。受付で割り込み、最後のセクタのあとに割り込まないと、Windows 2000 の atapi.sys は
   書き込みの完了を待ってタイムアウトし、セットアップの区画の作成で止まる */
static void writeinit(IDEDRV drv) {

	drv->bufdir = IDEDIR_OUT;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = 512;
	drv->status = IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
	drv->error = 0;
}

static void writesec(IDEDRV drv) {

	if (drv->device == IDETYPE_NONE) {
		goto write_err;
	}

	drv->bufdir = IDEDIR_OUT;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = 512;

	if ((drv->mulcnt & (drv->multhr - 1)) == 0) {
		drv->status = IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
		drv->error = 0;
		setintr(drv);
	}
	return;

write_err:
	cmdabort(drv);
}


// ----

static void IOOUTCALL ideio_o430(UINT port, REG8 dat) {

	TRACEOUT(("ideio setbank%d %.2x [%.4x:%.8x]",
									(port >> 1) & 1, dat, CPU_CS, CPU_EIP));
	if (!(dat & 0x80)) {
		ideio.bank[(port >> 1) & 1] = dat;
	}
}

/* ANDROID-IDE: Windows 9x の VxD (リング 0) が実行中か。VMM のコードのセレクタは 28h に決まっている。
   Windows NT・2000 のカーネルは 08h で、28h は TSS なので重ならない。DOS と仮想 86 モードは含まない */
static BOOL iswin9xvxd(void) {

#if defined(CPUCORE_IA32)
	return((CPU_STAT_PM) && (!CPU_STAT_VM86) && (CPU_CS == 0x0028));
#else
	return(FALSE);
#endif
}

static REG8 IOINPCALL ideio_i430(UINT port) {

	UINT	bank;
	REG8	ret;

	bank = (port >> 1) & 1;
	ret = ideio.bank[bank];
	ideio.bank[bank] = ret & (~0x80);
	TRACEOUT(("ideio getbank%d %.2x [%.4x:%.8x]",
									(port >> 1) & 1, ret, CPU_CS, CPU_EIP));
	/* ANDROID-IDE: 430h では、選んでいるバンクにスレーブがあれば bit6 を立てる (np2kai の ideio_i430 から)。
	   Windows 2000 は bit6 が 1 のときだけスレーブを探す。下位ビットと bank への書き戻しは xnp2 のまま。
	   Windows 9x の IDE ドライバ (ESDI_506.PDR) には立てない (iswin9xvxd)。起動のときに 1 度だけここを読み、
	   bit6 が 1 だと別の種類のコントローラーとして扱い、初期化をやめて 2 台とも互換モードになる */
	if ((!((port >> 1) & 1)) && (!iswin9xvxd())) {
		IDEDEV	dev = getidedev();
		if ((dev != NULL) && (dev->drv[1].device != IDETYPE_NONE)) {
			return((ret & 0x81) | 0x40);
		}
	}
	return(ret & 0x81);
}


// ----

static void IOOUTCALL ideio_o642(UINT port, REG8 dat) {

	IDEDRV	drv;

	drv = getidedrv();
	if (drv) {
		drv->wp = dat;
		TRACEOUT(("ideio set WP %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	}
	(void)port;
}

static void IOOUTCALL ideio_o644(UINT port, REG8 dat) {

	IDEDRV	drv;

	(void)port;
	drv = getidedrv();
	if (drv) {
		drv->sc = dat;
		TRACEOUT(("ideio set SC %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	}
	(void)port;
}

static void IOOUTCALL ideio_o646(UINT port, REG8 dat) {

	IDEDRV	drv;

	drv = getidedrv();
	if (drv) {
		drv->sn = dat;
		TRACEOUT(("ideio set SN %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	}
	(void)port;
}

static void IOOUTCALL ideio_o648(UINT port, REG8 dat) {

	IDEDRV	drv;

	drv = getidedrv();
	if (drv) {
		drv->cy &= 0xff00;
		drv->cy |= dat;
		TRACEOUT(("ideio set CYL %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	}
	(void)port;
}

static void IOOUTCALL ideio_o64a(UINT port, REG8 dat) {

	IDEDRV	drv;

	drv = getidedrv();
	if (drv) {
		drv->cy &= 0x00ff;
		drv->cy |= dat << 8;
		TRACEOUT(("ideio set CYH %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	}
	(void)port;
}

static void IOOUTCALL ideio_o64c(UINT port, REG8 dat) {

	IDEDEV	dev;
	UINT	drvnum;

	dev = getidedev();
	if (dev == NULL) {
		return;
	}
#if defined(TRACE)
	if ((dat & 0xf0) != 0xa0) {
		TRACEOUT(("ideio set SDH illegal param? (%.2x)", dat));
	}
#endif
	drvnum = (dat >> 4) & 1;
	dev->drivesel = drvnum;
	dev->drv[drvnum].dr = dat & 0xf0;
	dev->drv[drvnum].hd = dat & 0x0f;
	TRACEOUT(("ideio set DRHD %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	(void)port;
}

static void IOOUTCALL ideio_o64e(UINT port, REG8 dat) {

	IDEDRV	drv, d;
	IDEDEV	dev;
	int		i;

	// execute device diagnostic
	if (dat == 0x90) {
		TRACEOUT(("ideio set cmd %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
		TRACEOUT(("ideio: execute device diagnostic"));
		dev = getidedev();
		if (dev) {
			for (i = 0; i < 2; i++) {
				d = dev->drv + i;
				drvreset(d);
				d->error = 0x01;
				if (dev->drv[i].device == IDETYPE_NONE) {
					d->error = 0x00;
				}
				if (i == 0) {
					if (dev->drv[1].device == IDETYPE_NONE) {
						d->error |= 0x80;
					}
				}
			}
		}
		return;
	}

	drv = getidedrv();
	if (drv == NULL) {
		return;
	}
	drv->cmd = dat;
	TRACEOUT(("ideio set cmd %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	switch(dat) {
		case 0x08:		// device reset
			TRACEOUT(("ideio: device reset"));
			drvreset(drv);
			drv->error = 0x01;
			dev = getidedev();
			if (dev) {
				if (dev->drv[dev->drivesel].device == IDETYPE_NONE) {
					drv->error = 0x00;
				}
				if (dev->drivesel == 0) {
					if (dev->drv[1].device == IDETYPE_NONE) {
						drv->error |= 0x80;
					}
				}
			}
			setintr(drv);
			break;

		case 0x10: case 0x11: case 0x12: case 0x13:	// recalibrate
		case 0x14: case 0x15: case 0x16: case 0x17:
		case 0x18: case 0x19: case 0x1a: case 0x1b:
		case 0x1c: case 0x1d: case 0x1e: case 0x1f:
			TRACEOUT(("ideio: recalibrate"));
			if (drv->device == IDETYPE_HDD) {
				drv->hd = 0x00;
				drv->sc = 0x00;
				drv->cy = 0x0000;
				if (!(drv->dr & IDEDEV_LBA)) {
					drv->sn = 0x01;
				}
				else {
					drv->sn = 0x00;
				}
				drv->status = IDESTAT_DRDY | IDESTAT_DSC;
				drv->error = 0;
				setintr(drv);
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0x20:		// read (with retry)
		case 0x21:		// read
			TRACEOUT(("ideio: read sector"));
			if (drv->device == IDETYPE_HDD) {
				drv->mulcnt = 0;
				drv->multhr = 1;
				readsec(drv);
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0x30:		// write (with retry)
		case 0x31:		// write
			TRACEOUT(("ideio: write sector"));
			if (drv->device == IDETYPE_HDD) {
				drv->mulcnt = 0;
				drv->multhr = 1;
				writeinit(drv);		/* ANDROID-IDE */
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0x40:		// read verify (with retry)
		case 0x41:		// read verify
			/* ANDROID-IDE: データは転送せず、受け付けてすぐ完了の割り込みを上げる (NP21/W rev107 と同じ)。
			   無いとアボートになり、Windows 2000 のセットアップの NTFS のフォーマットが失敗する。
			   NP21/W と違い、ディスクより後ろのセクタを含むときは 20h と同じくアボートを返す */
			TRACEOUT(("ideio: read verify"));
			if (drv->device == IDETYPE_HDD) {
				SXSIDEV	sxsi;
				long	sec;
				long	cnt;

				sxsi = sxsi_getptr(drv->sxsidrv);
				sec = getcursec(drv);
				cnt = (drv->sc) ? drv->sc : 256;
				if ((sxsi != NULL) && (sec >= 0) && (sec + cnt <= sxsi->totals)) {
					drv->status = IDESTAT_DRDY | IDESTAT_DSC;
					drv->error = 0;
					setintr(drv);
					break;
				}
			}
			cmdabort(drv);
			break;

		case 0x91:		// set parameters
			TRACEOUT(("ideio: set parameters dh=%x sec=%x",
											drv->dr | drv->hd, drv->sc));
			if (drv->device == IDETYPE_HDD) {
				drv->surfaces = drv->hd + 1;
				drv->sectors = drv->sc;
				drv->status &= ~(IDESTAT_BSY | IDESTAT_DRQ | IDESTAT_ERR);
				drv->status |= IDESTAT_DRDY;
				setintr(drv);
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0xa0:		// send packet
			TRACEOUT(("ideio: packet"));
			if (drv->device == IDETYPE_CDROM) {
				drv->sc &= ~(IDEINTR_REL | IDEINTR_IO);
				drv->sc |= IDEINTR_CD;
				drv->status &= ~(IDESTAT_BSY | IDESTAT_DMRD | IDESTAT_SERV | IDESTAT_CHK);
				drv->status |= IDESTAT_DRQ;
				drv->error = 0;
				drv->bufpos = 0;
				drv->bufsize = 12;
				drv->bufdir = IDEDIR_OUT;
				drv->buftc = IDETC_TRANSFEREND;
				break;
			}
			cmdabort(drv);
			break;

		case 0xa1:		// identify packet device
			TRACEOUT(("ideio: identify packet device"));
			if (drv->device == IDETYPE_CDROM && setidentify(drv) == SUCCESS) {
				drv->status = IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
				drv->error = 0;
				setintr(drv);
			}
			else {
				cmdabort(drv);
			}
			break;
			break;

		case 0xc4:		// read multiple
			TRACEOUT(("ideio: read multiple"));
#if IDEIO_MULTIPLE_MAX > 0
			if (drv->device == IDETYPE_HDD) {
				drv->mulcnt = 0;
				drv->multhr = drv->mulmode;
				readsec(drv);
				break;
			}
#else
			/* ANDROID-IDE: C6h で 1 セクタと決めた後だけ、20h と同じに扱う (FreeBSD が使う) */
			if ((drv->device == IDETYPE_HDD) && (drv->mulmode == 1)) {
				drv->mulcnt = 0;
				drv->multhr = 1;
				readsec(drv);
				break;
			}
#endif
			cmdabort(drv);
			break;

		case 0xc5:		// write multiple
			TRACEOUT(("ideio: write multiple"));
#if IDEIO_MULTIPLE_MAX > 0
			if (drv->device == IDETYPE_HDD) {
				drv->mulcnt = 0;
				drv->multhr = drv->mulmode;
				writesec(drv);
				break;
			}
#else
			/* ANDROID-IDE: C6h で 1 セクタと決めた後だけ、30h と同じに扱う (FreeBSD が使う) */
			if ((drv->device == IDETYPE_HDD) && (drv->mulmode == 1)) {
				drv->mulcnt = 0;
				drv->multhr = 1;
				writeinit(drv);
				break;
			}
#endif
			cmdabort(drv);
			break;

		case 0xc6:		// set multiple mode
			TRACEOUT(("ideio: set multiple mode"));
			if (drv->device == IDETYPE_HDD) {
				switch(drv->sc) {
				case 1:		/* ANDROID-IDE: 1 セクタずつは、READ/WRITE MULTIPLE が無くても受け付ける。
							   FreeBSD は IDENTIFY の語 47 が 0 でも 1 を送り、断るとディスクを登録しない */
					drv->mulmode = 1;
					drv->status = IDESTAT_DRDY | IDESTAT_DSC;
					drv->error = 0;
					setintr(drv);
					break;
#if IDEIO_MULTIPLE_MAX > 0
				case 2: case 4: case 8: case 16: case 32: case 64: case 128:
					if (drv->sc <= IDEIO_MULTIPLE_MAX) {
						drv->mulmode = drv->sc;
						setintr(drv);
						break;
					}
					/*FALLTHROUGH*/
#endif
				default:
					cmdabort(drv);
					break;
				}
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0xe5:		// check power mode
			/* ANDROID-IDE: NP21/W rev107 と同じく、いつも「動いている」(セクタ数 FFh) を返して完了の割り込みを上げる。
			   中止 (ABRT) で返すと、Windows NT 4.0 SP6a の atapi.sys が警告を記録して起動が約 2 分遅れ、
			   ログオンで「NetLogon サービスが開始されていないため、ログオンできません」となる */
			drv->sc = 0xff;
			drv->status = drv->status & ~IDESTAT_BSY;
			setintr(drv);
			break;

		case 0xe7:		// flush cache
			TRACEOUT(("ideio: flush cache"));
			if (!(drv->status & IDESTAT_BSY)) {		/* ANDROID-IDE: 完了は ideioint() で */
				drv->status = IDESTAT_DRDY | IDESTAT_BSY;
				nevent_set(NEVENT_SASIIO, IDE_FLUSHCLOCK, ideioint, NEVENT_ABSOLUTE);
			}
			drv->error = 0;
			break;

		case 0xec:		// identify device
			TRACEOUT(("ideio: identify device"));
			if (drv->device == IDETYPE_HDD && setidentify(drv) == SUCCESS) {
				drv->status = IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
				drv->error = 0;
				setintr(drv);
			}
			else if (drv->device == IDETYPE_CDROM) {	/* ANDROID-IDE: CD-ROM は ATA の決まりどおり、アボートの前に ATAPI のしるし (cy=EB14h) を置く
												   (NP21/W rev107・np2kai と同じ)。Windows 98 の IDE ドライバがこれを見て CD を保護モードで使う */
				drvreset(drv);
				cmdabort(drv);
			}
			else {
				cmdabort(drv);
			}
			break;

		case 0xef:		// set features
			TRACEOUT(("ideio: set features reg = %.2x", drv->wp));
			cmdabort(drv);
			break;

		default:
#if defined(__ANDROID__)	/* ANDROID-SAF: 未知のコマンド (PATACD.SYS が送る NOP 00h など) は、
							   アプリを終了させず ATA の仕様どおりアボートで返す */
			TRACEOUT(("ideio: unknown command %.2x", dat));
			cmdabort(drv);
#else
			panic("ideio: unknown command %.2x", dat);
#endif
			break;
	}
	(void)port;
}

static void IOOUTCALL ideio_o74c(UINT port, REG8 dat) {

	IDEDEV	dev;
	REG8	modify;

	dev = getidedev();
	if (dev == NULL) {
		return;
	}
	modify = dev->drv[0].ctrl ^ dat;
	dev->drv[0].ctrl = dat;
	dev->drv[1].ctrl = dat;
	if (modify & IDECTRL_SRST) {
		if (dat & IDECTRL_SRST) {
			nevent_reset(NEVENT_SASIIO);		/* ANDROID-IDE: 待ち中の FLUSH の完了を取り消す */
			dev->drv[0].status = 0;
			dev->drv[0].error = 0;
			dev->drv[1].status = 0;
			dev->drv[1].error = 0;
		}
		else {
			drvreset(&dev->drv[0]);
			if (dev->drv[0].device == IDETYPE_HDD) {
				dev->drv[0].status = IDESTAT_DRDY | IDESTAT_DSC;
				dev->drv[0].error = IDEERR_AMNF;
			}
			drvreset(&dev->drv[1]);
			if (dev->drv[1].device == IDETYPE_HDD) {
				dev->drv[1].status = IDESTAT_DRDY | IDESTAT_DSC;
				dev->drv[1].error = IDEERR_AMNF;
			}
			/* ANDROID-CDPOS: スレーブの CD も、リセットの後は「正常」(01h) を返す。FreeBSD は 01h のときだけ装置があると見る。
			 * 元からあるセカンダリ・マスターの CD は、今までどおり 0 のまま */
			else if (dev->drv[1].device == IDETYPE_CDROM) {
				dev->drv[1].error = IDEERR_AMNF;
			}
		}
	}
	TRACEOUT(("ideio interrupt %sable", (dat & IDECTRL_NIEN) ? "dis" : "en"));
	TRACEOUT(("ideio devctrl %.2x [%.4x:%.8x]", dat, CPU_CS, CPU_EIP));
	(void)port;
}

static void IOOUTCALL ideio_o74e(UINT port, REG8 dat) {

	TRACEOUT(("ideio %.4x,%.2x [%.4x:%.8x]", port, dat, CPU_CS, CPU_EIP));
	(void)port;
	(void)dat;
}


// ----

static REG8 IOINPCALL ideio_i642(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		drv->status &= ~IDESTAT_ERR;
		TRACEOUT(("ideio get error %.2x [%.4x:%.8x]",
												drv->error, CPU_CS, CPU_EIP));
		return(drv->error);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i644(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio get SC %.2x [%.4x:%.8x]", drv->sc, CPU_CS, CPU_EIP));
		return(drv->sc);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i646(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio get SN %.2x [%.4x:%.8x]", drv->sn, CPU_CS, CPU_EIP));
		return(drv->sn);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i648(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio get CYL %.4x [%.4x:%.8x]", drv->cy, CPU_CS, CPU_EIP));
		return((UINT8)drv->cy);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i64a(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio get CYH %.4x [%.4x:%.8x]", drv->cy, CPU_CS, CPU_EIP));
		return((REG8)(drv->cy >> 8));
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i64c(UINT port) {

	IDEDRV	drv;
	REG8	ret;

	(void)port;

	drv = getidedrv();
	if (drv) {
		ret = drv->dr | drv->hd;
		TRACEOUT(("ideio get DRHD %.2x [%.4x:%.8x]", ret, CPU_CS, CPU_EIP));
		return(ret);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i64e(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio status %.2x [%.4x:%.8x]",
											drv->status, CPU_CS, CPU_EIP));
		if (!(drv->ctrl & IDECTRL_NIEN)) {
			TRACEOUT(("ideio: resetirq"));
			pic_resetirq(IDE_IRQ);
		}
		return(drv->status);
	}
	else {
		return(0xff);
	}
}

static REG8 IOINPCALL ideio_i74c(UINT port) {

	IDEDRV	drv;

	(void)port;

	drv = getidedrv();
	if (drv) {
		TRACEOUT(("ideio alt status %.2x [%.4x:%.8x]",
											drv->status, CPU_CS, CPU_EIP));
		return(drv->status);
	}
	else {
		return(0xff);
	}
}


// ---- data

void IOOUTCALL ideio_w16(UINT port, REG16 value) {

	IDEDRV	drv;
	UINT8	*p;
	long	sec;

	drv = getidedrv();
	if ((drv != NULL) &&
		(drv->status & IDESTAT_DRQ) && (drv->bufdir == IDEDIR_OUT)) {
		p = drv->buf + drv->bufpos;
		p[0] = (UINT8)value;
		p[1] = (UINT8)(value >> 8);
		TRACEOUT(("ide-data send %.4x (%.4x) [%.4x:%.8x]",
										value, drv->bufpos, CPU_CS, CPU_EIP));
		drv->bufpos += 2;
		if (drv->bufpos >= drv->bufsize) {
			drv->status &= ~IDESTAT_DRQ;
			switch(drv->cmd) {
				case 0x30:
				case 0x31:
				case 0xc5:
					sec = getcursec(drv);
					TRACEOUT(("writesec->drv %d sec %x cnt %d thr %d",
								drv->sxsidrv, sec, drv->mulcnt, drv->multhr));
					if (sxsi_write(drv->sxsidrv, sec, drv->buf, drv->bufsize)) {
						TRACEOUT(("write error!"));
						cmdabort(drv);
						break;
					}
					drv->mulcnt++;
					incsec(drv);
					drv->sc--;
					if (drv->sc) {
						writesec(drv);
					}
					else {
						/* ANDROID-IDE: 最後のセクタを書き終えたら割り込む (NP21/W rev107 と同じ) */
						drv->status = IDESTAT_DRDY | IDESTAT_DSC;
						drv->error = 0;
						setintr(drv);
					}
					break;

				case 0xa0:
					if (drv->buftc == IDETC_ATAPISELECT) {	/* ANDROID-CDDA: パケットではなく 55h のデータ */
						atapi_dataselect(drv);
						break;
					}
					TRACEOUT(("ideio: execute atapi packet command"));
					atapicmd_a0(drv);
					break;
			}
		}
	}
	(void)port;
}

REG16 IOINPCALL ideio_r16(UINT port) {

	IDEDRV	drv;
	REG16	ret;
	UINT8	*p;

	(void)port;

	drv = getidedrv();
	if (drv == NULL) {
		return(0xff);
	}
	ret = 0;
	if ((drv->status & IDESTAT_DRQ) && (drv->bufdir == IDEDIR_IN)) {
		p = drv->buf + drv->bufpos;
		ret = p[0] + (p[1] << 8);
		TRACEOUT(("ide-data recv %.4x (%.4x) [%.4x:%.8x]",
										ret, drv->bufpos, CPU_CS, CPU_EIP));
		drv->bufpos += 2;
		if (drv->bufpos >= drv->bufsize) {
			drv->status &= ~IDESTAT_DRQ;
			switch(drv->cmd) {
				case 0x20:
				case 0x21:
				case 0xc4:
					incsec(drv);
					drv->sc--;
					if (drv->sc) {
						readsec(drv);
					}
					break;

				case 0xa0:
					if (drv->buftc == IDETC_ATAPIREAD) {
						atapi_dataread(drv);
						break;
					}
					if (drv->buftc == IDETC_ATAPIREADCD) {	/* ANDROID-IDE */
						atapi_dataread_cd(drv);
						break;
					}
					drv->sc = IDEINTR_IO | IDEINTR_CD;
					drv->status &= ~(IDESTAT_BSY | IDESTAT_SERV | IDESTAT_CHK);
					drv->status |= IDESTAT_DRDY;
					drv->error = 0;
					setintr(drv);
					break;
			}
		}
	}
	return(ret);
}


// ----

#if 1
/* 次のセクタを dabuf に読む */
static BRESULT danextsector(IDEDRV drv, SXSIDEV sxsi) {

	if (drv->dalength == 0) {
		drv->daflag = 0x13;
		return(FAILURE);
	}
	if (sxsicd_readraw(sxsi, drv->dacurpos, drv->dabuf) != SUCCESS) {
		drv->daflag = 0x14;
		return(FAILURE);
	}
	/* ANDROID-CDDA: 音楽からデータに入ったら、音に足さずに止める (atapicmd.c の atapi_isdatasector) */
	if (atapi_isdatasector(drv, drv->dacurpos, drv->dabuf)) {
		drv->daflag = 0x14;
		return(FAILURE);
	}
	drv->dalength--;
	drv->dacurpos++;
	drv->dabufrem = sizeof(drv->dabuf) / 4;
	return(SUCCESS);
}

/*
 * ANDROID-CDRATE: 「サンプリング周波数」が 44100 以外のときの変換。CD の音は 44100Hz なので、そのまま足すと
 * 高さと速さが変わる。位置は整数で進めるので、長い曲でもずれず、呼び出しの区切り方で値が変わることもない。
 * 途中の値はステートに入れない (_IDEDRV の形を変えないため)。初めに戻しても、ずれるのは 1 サンプルまで。
 */
typedef struct {
	UINT	rate;			/* この値を使っているときの soundcfg.rate */
	UINT	phase;
	SINT32	last[2];		/* 1 つ前のサンプル (左・右) */
	SINT32	smp[2];			/* 今のサンプル */
} DACONV;

static DACONV daconv;

/* 再生の開始・停止、CD の入れ替え、リセット、ステートのロードで呼ぶ。一時停止と再開では呼ばない */
void ideio_daconvreset(void) {

	ZeroMemory(&daconv, sizeof(daconv));
}

/* CD のサンプルを 1 つ進める */
static BRESULT danextsample(IDEDRV drv, SXSIDEV sxsi) {

const UINT8	*ptr;

	if ((drv->dabufrem == 0) && (danextsector(drv, sxsi) != SUCCESS)) {
		return(FAILURE);
	}
	ptr = drv->dabuf + 2352 - (drv->dabufrem * 4);
	drv->dabufrem--;
	daconv.last[0] = daconv.smp[0];
	daconv.last[1] = daconv.smp[1];
	daconv.smp[0] = ((SINT8)ptr[1] << 8) + ptr[0];
	daconv.smp[1] = ((SINT8)ptr[3] << 8) + ptr[2];
	return(SUCCESS);
}

static BRESULT playdevconv(IDEDRV drv, SXSIDEV sxsi, SINT32 *pcm, UINT count, SINT voll, SINT volr) {

	UINT	rate;
	UINT	need;
	UINT	r;
	SINT32	sampl;
	SINT32	sampr;

	rate = soundcfg.rate;
	if (daconv.rate != rate) {
		ideio_daconvreset();
		daconv.rate = rate;
	}
	if (rate > 44100) {				/* 上げる: 前後の 2 サンプルの直線補間。phase は今の位置 (0～rate-1) */
		while(count--) {
			daconv.phase += 44100;
			if (daconv.phase >= rate) {
				daconv.phase -= rate;
				if (danextsample(drv, sxsi) != SUCCESS) {
					return(FAILURE);
				}
			}
			sampl = (SINT32)((((SINT64)daconv.last[0] * (rate - daconv.phase)) +
								((SINT64)daconv.smp[0] * daconv.phase)) / (SINT32)rate);
			sampr = (SINT32)((((SINT64)daconv.last[1] * (rate - daconv.phase)) +
								((SINT64)daconv.smp[1] * daconv.phase)) / (SINT32)rate);
			pcm[0] += (sampl * voll) / 255;
			pcm[1] += (sampr * volr) / 255;
			pcm += 2;
		}
	}
	else {							/* 下げる: 間のサンプルを時間の重みで平均する。phase は今のサンプルの残り (0～rate) */
		while(count--) {
			sampl = 0;
			sampr = 0;
			need = 44100;
			do {
				if (daconv.phase == 0) {
					if (danextsample(drv, sxsi) != SUCCESS) {
						return(FAILURE);
					}
					daconv.phase = rate;
				}
				r = min(need, daconv.phase);
				sampl += daconv.smp[0] * (SINT32)r;		/* 重みの合計は 44100 なので、32bit に収まる */
				sampr += daconv.smp[1] * (SINT32)r;
				daconv.phase -= r;
				need -= r;
			} while(need);
			pcm[0] += ((sampl / 44100) * voll) / 255;
			pcm[1] += ((sampr / 44100) * volr) / 255;
			pcm += 2;
		}
	}
	return(SUCCESS);
}

static BRESULT SOUNDCALL playdevaudio(IDEDRV drv, SINT32 *pcm, UINT count) {

	SXSIDEV	sxsi;
	UINT	r;
const UINT8	*ptr;
	SINT	sampl;
	SINT	sampr;
	SINT	voll;
	SINT	volr;

	voll = 255 - drv->surfaces;			/* ANDROID-CDDA: MODE SELECT (55h) の音量。255 で 1 倍 */
	volr = 255 - drv->sectors;
	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((sxsi == NULL) || (sxsi->devtype != SXSIDEV_CDROM) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		drv->daflag = 0x14;
		return(FAILURE);
	}
	if (soundcfg.rate != 44100) {		/* ANDROID-CDRATE */
		return(playdevconv(drv, sxsi, pcm, count, voll, volr));
	}
	while(count) {
		r = min(count, drv->dabufrem);
		if (r) {
			count -= r;
			ptr = drv->dabuf + 2352 - (drv->dabufrem * 4);
			drv->dabufrem -= r;
			do {
				sampl = ((SINT8)ptr[1] << 8) + ptr[0];
				sampr = ((SINT8)ptr[3] << 8) + ptr[2];
				pcm[0] += (sampl * voll) / 255;
				pcm[1] += (sampr * volr) / 255;
				ptr += 4;
				pcm += 2;
			} while(--r);
		}
		if (count == 0) {
			break;
		}
		if (danextsector(drv, sxsi) != SUCCESS) {
			return(FAILURE);
		}
	}
	return(SUCCESS);
}

static void SOUNDCALL playaudio(void *hdl, SINT32 *pcm, UINT count) {

	UINT	bit;
	IDEDRV	drv;

	bit = ideio.daplaying;
	if (!bit) {
		return;
	}
	if (bit & 4) {
		drv = (ideio_iscdpslave()) ? (ideio.dev[0].drv + 1) : (ideio.dev[1].drv + 0);	/* ANDROID-CDPOS */
		if (playdevaudio(drv, pcm, count) != SUCCESS) {
			bit = bit & (~4);
		}
	}
	ideio.daplaying = bit;
}
#endif

// ----

static void devinit(IDEDRV drv, REG8 sxsidrv) {

	SXSIDEV	sxsi;

	ZeroMemory(drv, sizeof(_IDEDRV));
	drv->sxsidrv = sxsidrv;
	sxsi = sxsi_getptr(sxsidrv);
	if ((sxsi != NULL) &&
		(sxsi->devtype == SXSIDEV_HDD) && (sxsi->flag & SXSIFLAG_READY)) {
		drv->status = IDESTAT_DRDY | IDESTAT_DSC;
		drv->error = IDEERR_AMNF;
		drv->device = IDETYPE_HDD;
		drv->surfaces = sxsi->surfaces;
		drv->sectors = sxsi->sectors;
		drv->mulmode = IDEIO_MULTIPLE_MAX;
	}
	else if ((sxsi != NULL) && (sxsi->devtype == SXSIDEV_CDROM)) {
		drv->device = IDETYPE_CDROM;
		drvreset(drv);
		drv->error = 0;
		drv->media = IDEIO_MEDIA_EJECTABLE;
		if (sxsi->flag & SXSIFLAG_READY) {
			drv->media |= (IDEIO_MEDIA_CHANGED|IDEIO_MEDIA_LOADED);
			/* ANDROID-CDDA: 入っている CD の種類も、入れたとき (ideio_notify) と同じに付ける */
			if (sxsi->mediatype & SXSIMEDIA_DATA) {
				drv->media |= IDEIO_MEDIA_DATA;
			}
			if (sxsi->mediatype & SXSIMEDIA_AUDIO) {
				drv->media |= IDEIO_MEDIA_AUDIO;
			}
		}
		drv->daflag = 0x15;
	}
	else {
		drv->status = IDESTAT_ERR;
		drv->error = IDEERR_TR0;
		drv->device = IDETYPE_NONE;
	}
}

void ideio_reset(const NP2CFG *pConfig) {

	REG8	i;
	REG8	sxsidrv;
	BOOL	cdpslave;
	SXSIDEV	sxsi;
	IDEDRV	drv;

	ZeroMemory(&ideio, sizeof(ideio));
	ideio_daconvreset();				/* ANDROID-CDRATE: ステートのロードでも、読む前にここを通る */
	nevent_reset(NEVENT_SASIIO);		/* ANDROID-IDE: 待ち中の FLUSH の完了を取り消す */
	/* ANDROID-CDPOS: FreeBSD(98) 15.1 は IDE の 2 つ目のチャネルを使わない。設定がオンで HDD2 が空なら、CD-ROM (sxsi の 2) と
	 * 空の HDD2 (1) の場所を入れ替えて、CD-ROM をプライマリ・スレーブに置く。sxsi の番号は変えない */
	sxsi = sxsi_getptr(0x01);
	cdpslave = ((pConfig->cdpslave) && (sxsi_getdevtype(0x02) == SXSIDEV_CDROM) &&
				((sxsi == NULL) || (!(sxsi->flag & SXSIFLAG_READY))));
	for (i=0; i<4; i++) {
		drv = ideio.dev[i >> 1].drv + (i & 1);
		sxsidrv = i;
		if ((cdpslave) && ((i == 1) || (i == 2))) {
			sxsidrv = (REG8)(3 - i);
		}
		devinit(drv, sxsidrv);
	}

	CopyMemory(mem + 0xd0000, idebios, sizeof(idebios));
	TRACEOUT(("use simulate ide.rom"));

}

/* ANDROID-CDPOS: 今、CD-ROM がプライマリ・スレーブにあるか */
BOOL ideio_iscdpslave(void) {

	return(ideio.dev[0].drv[1].device == IDETYPE_CDROM);
}

void ideio_bind(void) {

	if (pccore.hddif & PCHDD_IDE) {
#if 1
		sound_streamregist(NULL, (SOUNDCB)playaudio);
#endif
		iocore_attachout(0x0430, ideio_o430);
		iocore_attachout(0x0432, ideio_o430);
		iocore_attachinp(0x0430, ideio_i430);
		iocore_attachinp(0x0432, ideio_i430);

		iocore_attachout(0x0642, ideio_o642);
		iocore_attachout(0x0644, ideio_o644);
		iocore_attachout(0x0646, ideio_o646);
		iocore_attachout(0x0648, ideio_o648);
		iocore_attachout(0x064a, ideio_o64a);
		iocore_attachout(0x064c, ideio_o64c);
		iocore_attachout(0x064e, ideio_o64e);
		iocore_attachinp(0x0642, ideio_i642);
		iocore_attachinp(0x0644, ideio_i644);
		iocore_attachinp(0x0646, ideio_i646);
		iocore_attachinp(0x0648, ideio_i648);
		iocore_attachinp(0x064a, ideio_i64a);
		iocore_attachinp(0x064c, ideio_i64c);
		iocore_attachinp(0x064e, ideio_i64e);

		iocore_attachout(0x074c, ideio_o74c);
		iocore_attachout(0x074e, ideio_o74e);
		iocore_attachinp(0x074c, ideio_i74c);
	}
}

void ideio_notify(REG8 sxsidrv, UINT action) {

	SXSIDEV sxsi;
	IDEDRV	drv;
	REG8 i;

	sxsi = sxsi_getptr(sxsidrv);
	if ((sxsi == NULL)
	 || (!(sxsi->flag & SXSIFLAG_READY))
	 || (sxsi->devtype != SXSIDEV_CDROM)) {
		return;
	}

	for (i=0; i<4; i++) {
		drv = ideio.dev[i >> 1].drv + (i & 1);
		if ((drv != NULL) && (drv->sxsidrv == sxsidrv)) {
			goto do_notify;
		}
	}
	return;

do_notify:
	switch(action) {
		case 1:
			drv->media |= (IDEIO_MEDIA_CHANGED|IDEIO_MEDIA_LOADED);
			if (sxsi->mediatype & SXSIMEDIA_DATA)
				drv->media |= IDEIO_MEDIA_DATA;
			if (sxsi->mediatype & SXSIMEDIA_AUDIO)
				drv->media |= IDEIO_MEDIA_AUDIO;
			break;

		case 0:
			if (drv->media & IDEIO_MEDIA_LOADED) {	/* ANDROID-IDE: 入っていた CD を閉じた (atapicmd.c の TEST UNIT READY) */
				drv->swapwait = ATAPI_SWAPWAIT;
			}
			/* ANDROID-CDDA: 再生を止め、前の CD の音を捨てる (NP21/W rev107 と同じ)。止めないと、すぐに次の CD を
			   入れたとき、同じ位置から次の CD が鳴る。sxsi.c が音のロックの中で呼ぶ */
			if ((drv->daflag == 0x11) || (drv->daflag == 0x12)) {
				ideio.daplaying &= ~(1 << (drv->sxsidrv & 3));
				drv->daflag = 0x13;
				drv->dalength = 0;
				drv->dabufrem = 0;
				ideio_daconvreset();		/* ANDROID-CDRATE */
			}
			drv->media &= ~(IDEIO_MEDIA_LOADED|IDEIO_MEDIA_COMBINE);
			break;
	}
}

/*
 * ANDROID-IDE: REP INSW・INSD・OUTSW・OUTSD でデータポートをまとめて写すための関数 (string_inst.c から呼ぶ)。
 * HDD の READ SECTOR(S)・READ MULTIPLE・WRITE SECTOR(S)・WRITE MULTIPLE で DRQ が立っている間だけ、
 * セクタの残りのワード数を返す。ATAPI (CD) などのほかのコマンドでは 0 を返し、今の 1 ワードずつの処理を通る。
 * まとめて写すのは残りの最後の 1 ワードの手前までなので、最後の 1 ワードは ideio_r16・ideio_w16 を通り、
 * セクタの終わりの処理 (次のセクタ、書き込み、割り込み) は今と同じになる。
 */
UINT ideio_fastwords(BOOL out) {

	IDEDRV	drv;

	drv = getidedrv();
	if ((drv == NULL) || (drv->device != IDETYPE_HDD) ||
		(!(drv->status & IDESTAT_DRQ)) || (drv->bufpos >= drv->bufsize)) {
		return(0);
	}
	if (out) {
		if ((drv->bufdir != IDEDIR_OUT) ||
			((drv->cmd != 0x30) && (drv->cmd != 0x31) && (drv->cmd != 0xc5))) {
			return(0);
		}
	}
	else {
		if ((drv->bufdir != IDEDIR_IN) ||
			((drv->cmd != 0x20) && (drv->cmd != 0x21) && (drv->cmd != 0xc4))) {
			return(0);
		}
	}
	return((drv->bufsize - drv->bufpos) >> 1);
}

/* ideio_fastwords が 2 以上を返した後にだけ呼ぶ。セクタの終わりの処理はしない */
REG16 ideio_fastr16(void) {

	IDEDRV	drv;
	UINT8	*p;

	drv = getidedrv();
	p = drv->buf + drv->bufpos;
	drv->bufpos += 2;
	return((REG16)(p[0] + (p[1] << 8)));
}

void ideio_fastw16(REG16 value) {

	IDEDRV	drv;
	UINT8	*p;

	drv = getidedrv();
	p = drv->buf + drv->bufpos;
	p[0] = (UINT8)value;
	p[1] = (UINT8)(value >> 8);
	drv->bufpos += 2;
}

#endif	/* SUPPORT_IDEIO */

