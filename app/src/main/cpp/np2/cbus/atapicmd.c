#include	"compiler.h"

#ifdef	TRACEOUT
#undef	TRACEOUT
#endif
#define	TRACEOUT(s)	trace_fmt s

// これ、scsicmdとどう統合するのよ？

#if defined(SUPPORT_IDEIO)

#include	"dosio.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"ideio.h"
#include	"atapicmd.h"
#include	"fdd/sxsi.h"
#include	"sound.h"

#define	YUIDEBUG


// INQUIRY
static const UINT8 cdrom_inquiry[] = {
#ifdef YUIDEBUG
	// うちのドライブの奴 NECCDは Product Level 3.00以上で modesense10のコードがちげー
	0x05,	// CD-ROM
	0x80,	// bit7: Removable Medium Bit, other: Reserved
	0x00,	// version [7-6: ISO, ECMA: 5-3, 2-0: ANSI(00)]
	0x21,	// 7-4: ATAPI version, 3-0: Response Data Format
	0x1f,	// Additional length
	0x00,0x00,0x00,	// Reserved
	'N', 'E', 'C', ' ', ' ', ' ', ' ', ' ',	// Vendor ID
	'C', 'D', '-', 'R', 'O', 'M', ' ', 'D',	// Product ID
	/* ANDROID-IDE: 製品名を "CD-ROM DRIVE:98 "、版を "1.0 " にした (NP21/W rev107・np2kai と同じ)。
	 * ":251" (版 4.09) だと Windows 2000 が NEC の CD チェンジャーと見なし、開始に失敗する
	 * (コード 10、ドライブ文字が付かない) */
	'R', 'I', 'V', 'E', ':', '9', '8', ' ',	// Product ID
	'1', '.', '0', ' '	// Product Revision Level
#else
	0x05,	// CD-ROM
	0x80,	// bit7: Removable Medium Bit, other: Reserved
	0x00,	// version [7-6: ISO, ECMA: 5-3, 2-0: ANSI(00)]
	0x21,	// 7-4: ATAPI version, 3-0: Response Data Format
	0x1f,	// Additional length
	0x00,0x00,0x00,	// Reserved
	'N', 'E', 'C', ' ', ' ', ' ', ' ', ' ',	// Vendor ID
	'C', 'D', '-', 'R', 'O', 'M', ' ', 'D',	// Product ID
	'R', 'I', 'V', 'E', ' ', ' ', ' ', ' ',	// Product ID
	'1', '.', '0', ' '	// Product Revision Level
#endif
};

static void senddata(IDEDRV drv, UINT size, UINT limit) {

	size = min(size, limit);
	drv->sc = IDEINTR_IO;
	drv->cy = size;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRQ;
	drv->error = 0;
	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;
	drv->bufdir = IDEDIR_IN;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = size;

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		TRACEOUT(("atapicmd: senddata()"));
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

static void cmddone(IDEDRV drv) {

	drv->sc = IDEINTR_IO|IDEINTR_CD;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DRQ|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRDY;
	drv->error = 0;
	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		TRACEOUT(("atapicmd: cmddone()"));
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

/* ANDROID-CDPOS: プライマリ・スレーブに置いた CD か。エラーの返し方を ATAPI の決まりに合わせるのは、このときだけにして、
 * 元からあるセカンダリ・マスターの CD (Windows・MS-DOS) の動きは変えない */
static BOOL iscdpslave(IDEDRV drv) {

	return(drv == (ideio.dev[0].drv + 1));
}

static void senderror(IDEDRV drv) {

	/* ANDROID-CDPOS: コマンドの終わりは、エラーでも IO と CD の両方を立てる。IO だけだと、FreeBSD は「unknown transfer phase」と
	 * 出して、エラーの理由 (媒体が無いなど) を読まない */
	drv->sc = (iscdpslave(drv)) ? (IDEINTR_IO|IDEINTR_CD) : IDEINTR_IO;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV);
	drv->status |= IDESTAT_CHK;

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		TRACEOUT(("atapicmd: senderror()"));
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

static void sendabort(IDEDRV drv) {

	drv->sk = ATAPI_SK_ABORTED_COMMAND;
	drv->error = IDEERR_ABRT;
	senderror(drv);
}


// ----- ATAPI packet command

static void atapi_cmd_start_stop_unit(IDEDRV drv);
static void atapi_cmd_prevent_allow_medium_removal(IDEDRV drv);
static void atapi_cmd_read_capacity(IDEDRV drv);
static void atapi_cmd_read(IDEDRV drv, UINT32 lba, UINT32 leng);
static void atapi_cmd_read_cd(IDEDRV drv, UINT32 lba, UINT32 leng);	/* ANDROID-IDE */
static void atapi_cmd_mode_select(IDEDRV drv);
static void atapi_cmd_mode_sense(IDEDRV drv);
static void atapi_cmd_readsubch(IDEDRV drv);
static void atapi_cmd_readtoc(IDEDRV drv);
static void atapi_cmd_playaudiomsf(IDEDRV drv);
static void atapi_cmd_playaudiolba(IDEDRV drv);			/* ANDROID-CDPOS */
static void atapi_cmd_pauseresume(IDEDRV drv);
static void atapi_cmd_seek(IDEDRV drv, UINT32 lba);		/* ANDROID-CDDA */
static void atapi_stopaudio(IDEDRV drv);				/* ANDROID-CDDA */

void atapicmd_a0(IDEDRV drv) {

	UINT32	lba, leng;
	UINT8	cmd;

	cmd = drv->buf[0];
	switch (cmd) {
	case 0x00:		// test unit ready
		TRACEOUT(("atapicmd: test unit ready"));
		if (!(drv->media & IDEIO_MEDIA_LOADED)) {
			/* medium not present */
			drv->swapwait = 0;	/* ANDROID-IDE: 本当に空を見せたので、入れたときは 28h だけでよい */
			ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
			drv->asc = ATAPI_ASC_MEDIUM_NOT_PRESENT;
			senderror(drv);
			break;
		}
		/* ANDROID-IDE: CD をその場で入れ替えたとき、保護モード (VM86 でない) のドライバ (Windows 2000 など) には
		   ATAPI_SWAPWAIT 回「媒体が無い (3Ah)」と答えてから、今までどおり 28h を返す。Windows 2000 は
		   約 4 秒ごとに TEST UNIT READY で CD を確認し、空だと 0.2 秒ほどの間にもう 2 回確認する。
		   その 3 回とも空のときだけ入れ替えに気づき、そうでないと前の CD の中身を見せ続ける。
		   DOS のドライバ (NECCDD・PATACD。リアルモードか VM86) は 28h だけで気づくので、今までどおり。
		   残りの回数は IDEDRV の swapwait (ステートに入る) に持つ。
		   NP2kai (atapicmd.c の MEDIA_CHANGE_WAIT、fdd/sxsi.c の cdchange_*) が CD を一度取り出して待つのと
		   同じ目的を、待ちを作らずに果たすよう書き直した */
		if ((drv->swapwait != 0) && (drv->media & IDEIO_MEDIA_CHANGED)) {
			if (CPU_STAT_PM && !CPU_STAT_VM86) {
				drv->swapwait--;
				ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
				drv->asc = ATAPI_ASC_MEDIUM_NOT_PRESENT;
				senderror(drv);
				break;
			}
			drv->swapwait = 0;
		}
		if (drv->media & IDEIO_MEDIA_CHANGED) {
			drv->media &= ~IDEIO_MEDIA_CHANGED;
			drv->swapwait = 0;	/* ANDROID-IDE */
			ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
			drv->asc = ATAPI_ASC_NOT_READY_TO_READY_TRANSITION;
			senderror(drv);
			break;
		}

		cmddone(drv);
		break;

	case 0x03:		// request sense
		TRACEOUT(("atapicmd: request sense"));
		leng = drv->buf[4];
		ZeroMemory(drv->buf, 18);
		drv->buf[0] = 0x70;
		drv->buf[2] = drv->sk;
		drv->buf[7] = 11;	// length
		drv->buf[12] = (UINT8)(drv->asc & 0xff);
		senddata(drv, 18, leng);
		break;

	case 0x12:		// inquiry
		TRACEOUT(("atapicmd: inquiry"));
		leng = drv->buf[4];
		CopyMemory(drv->buf, cdrom_inquiry, sizeof(cdrom_inquiry));
		senddata(drv, sizeof(cdrom_inquiry), leng);
		break;

	case 0x1b:		// start stop unit
		TRACEOUT(("atapicmd: start stop unit"));
		atapi_cmd_start_stop_unit(drv);
		break;

	case 0x1e:		// prevent allow medium removal
		TRACEOUT(("atapicmd: prevent allow medium removal"));
		atapi_cmd_prevent_allow_medium_removal(drv);
		break;

	case 0x25:		// read capacity
		TRACEOUT(("atapicmd: read capacity"));
		atapi_cmd_read_capacity(drv);
		break;

	case 0x28:		// read(10)
		TRACEOUT(("atapicmd: read(10)"));
		lba = (drv->buf[2] << 24) + (drv->buf[3] << 16) + (drv->buf[4] << 8) + drv->buf[5];
		leng = (drv->buf[7] << 8) + drv->buf[8];
		atapi_cmd_read(drv, lba, leng);
		break;

	case 0xbe:		// read CD (ANDROID-IDE)
		TRACEOUT(("atapicmd: read CD"));
		lba = (drv->buf[2] << 24) + (drv->buf[3] << 16) + (drv->buf[4] << 8) + drv->buf[5];
		leng = (drv->buf[6] << 16) + (drv->buf[7] << 8) + drv->buf[8];
		atapi_cmd_read_cd(drv, lba, leng);
		break;

	case 0x2b:		// seek (ANDROID-CDDA)
		TRACEOUT(("atapicmd: seek"));
		lba = (drv->buf[2] << 24) + (drv->buf[3] << 16) + (drv->buf[4] << 8) + drv->buf[5];
		atapi_cmd_seek(drv, lba);
		break;

	case 0x55:		// mode select
		TRACEOUT(("atapicmd: mode select"));
		atapi_cmd_mode_select(drv);
		break;

	case 0x5a:		// mode sense(10)
		TRACEOUT(("atapicmd: mode sense(10)"));
		atapi_cmd_mode_sense(drv);
		break;

	case 0x42:
		TRACEOUT(("atapicmd: read sub channel"));
		atapi_cmd_readsubch(drv);
		break;

	case 0x43:		// read TOC
		TRACEOUT(("atapicmd: read TOC"));
		atapi_cmd_readtoc(drv);
		break;

	case 0x47:		// Play Audio MSF
		TRACEOUT(("atapicmd: Play Audio MSF"));
		atapi_cmd_playaudiomsf(drv);
		break;

	case 0x4b:
		TRACEOUT(("atapicmd: pause resume"));
		atapi_cmd_pauseresume(drv);
		break;

	default:
		TRACEOUT(("atapicmd: unknown command = %.2x", cmd));
		/* ANDROID-CDPOS: 45h (Play Audio (10)) と A5h (Play Audio (12)) は、FreeBSD の cdcontrol play (全曲) が使う。
		 * 65535 セクタ (約 14 分 30 秒) までは 45h、それより長いと A5h */
		if ((iscdpslave(drv)) && ((cmd == 0x45) || (cmd == 0xa5))) {
			atapi_cmd_playaudiolba(drv);
			break;
		}
		/* ANDROID-CDPOS: 知らないコマンドは「無いコマンド」(05h/20h) と答える。FreeBSD は MODE SENSE(6) (1Ah) でこの答えを見て、
		 * 10 バイトの形 (5Ah) に切り替える */
		if (iscdpslave(drv)) {
			ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
			drv->asc = 0x20;
			drv->error |= IDEERR_ABRT;
			senderror(drv);
			break;
		}
		sendabort(drv);
		break;
	}
}


//-- command

// 0x1b: START/STOP UNIT
static void atapi_cmd_start_stop_unit(IDEDRV drv) {

	UINT	power;

	power = (drv->buf[4] >> 4);
	if (power != 0) {
		/* power control is not supported */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		goto send_error;
	}
	if (drv->buf[4] & 2) {
		/* lock/eject op. is not supported */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		goto send_error;
	}
	if (!(drv->media & IDEIO_MEDIA_LOADED)) {
		/* medium not present */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
		drv->asc = ATAPI_ASC_MEDIUM_NOT_PRESENT;
		goto send_error;
	}

	/* XXX play/read TOC */
	if (!(drv->buf[4] & 1)) {
		atapi_stopaudio(drv);		/* ANDROID-CDDA */
	}

	cmddone(drv);
	drv->status |= IDESTAT_DSC;		/* 動き終わった印。Windows NT 4.0 は、これが立つまで次のコマンドを出さずに待つ */
	return;

send_error:
	senderror(drv);
}

// 0x1e: PREVENT/ALLOW MEDIUM REMOVAL
static void atapi_cmd_prevent_allow_medium_removal(IDEDRV drv) {

	/* XXX */
	cmddone(drv);
}

/* ANDROID-IDE: CD をその場で入れ替えた後、保護モードのドライバの TEST UNIT READY に「空」と答えている間なら TRUE。
   読み取り (28h・BEh) と容量 (25h) も同じに答える。回数も印も変えない (TEST UNIT READY だけで消費する)。
   IDEIO_MEDIA_CHANGED は起動・リセットの直後にも立つので、それだけでは決めない */
static BOOL isswapwait(IDEDRV drv) {

	return((drv->swapwait != 0) && (drv->media & IDEIO_MEDIA_CHANGED) &&
			(CPU_STAT_PM) && (!CPU_STAT_VM86));
}

static void readcd_error(IDEDRV drv, UINT8 sk, UINT16 asc);
static void storelba(UINT8 *ptr, UINT32 pos);

// 0x25: READ CAPACITY
/* ANDROID-CDCMD: 最後のセクタの番地と、セクタの大きさを返す。前は、データを返さずに成功だけを返していた */
static void atapi_cmd_read_capacity(IDEDRV drv) {

	SXSIDEV	sxsi;

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((!(drv->media & IDEIO_MEDIA_LOADED)) || (isswapwait(drv)) || (sxsi == NULL) ||
		(!(sxsi->flag & SXSIFLAG_READY)) || (sxsi->totals <= 0)) {
		readcd_error(drv, ATAPI_SK_NOT_READY, ATAPI_ASC_MEDIUM_NOT_PRESENT);
		return;
	}
	storelba(drv->buf + 0, (UINT32)(sxsi->totals - 1));
	storelba(drv->buf + 4, 2048);
	senddata(drv, 8, 8);
}

// 0x28: READ(10)
void atapi_dataread(IDEDRV drv) {

	/* ANDROID-IDE: CD が無いときと、入れ替えを知らせ終わるまでは、「空」と答える。28h の続きのセクタでもここを通るので、
	   1 つの 28h の途中で入れ替わったときも止まる。答えないと、新しい CD の中身が前の CD の続きとして読まれる */
	if ((!(drv->media & IDEIO_MEDIA_LOADED)) || (isswapwait(drv))) {
		drv->error = 0;
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
		drv->asc = ATAPI_ASC_MEDIUM_NOT_PRESENT;
		senderror(drv);
		return;
	}
	// エラー処理目茶苦茶～
	if (drv->nsectors == 0) {
		sendabort(drv);
		return;
	}
	if (sxsi_read(drv->sxsidrv, drv->sector, drv->buf, 2048) != 0) {
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = 0x21;
		senderror(drv);
		return;
	}
	drv->sector++;
	drv->nsectors--;

	drv->sc = IDEINTR_IO;
	drv->cy = 2048;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRQ;
	drv->error = 0;
	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;
	drv->bufdir = IDEDIR_IN;
	drv->buftc = (drv->nsectors)?IDETC_ATAPIREAD:IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = 2048;

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		TRACEOUT(("atapicmd: senddata()"));
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

static void atapi_cmd_read(IDEDRV drv, UINT32 lba, UINT32 nsec) {

	drv->sector = lba;
	drv->nsectors = nsec;
	atapi_dataread(drv);
}

/* ANDROID-IDE: 0xbe: READ CD。NP21/W rev107 の atapi_dataread_cd を元に、このアプリの形に合わせたもの。違い:
   ・CD の入れ替えの印 (IDEIO_MEDIA_CHANGED・swapwait) には触れない。TEST UNIT READY だけで消費する
   ・選択条件は、HDD しか使わない mulcnt・multhr に入れる (ステートの形を変えないため)
   ・トラックは pos・type だけで判定する
   ・2048 バイト/セクタのイメージ (.iso など) では、ユーザーデータだけなら返す
   ・EDC・ECC は確認しない */
enum {
	READCD_AUDIO	= 1,
	READCD_MODE1	= 2,
	READCD_MODE2	= 3,
	READCD_XAFORM1	= 4,
	READCD_XAFORM2	= 5
};

// セクタの種類 (Expected Sector Type の値)。0 なら不明
static UINT8 readcd_type(const UINT8 *raw, BOOL audio) {

	if (audio) {
		return(READCD_AUDIO);
	}
	if (raw[15] == 1) {
		return(READCD_MODE1);
	}
	if (raw[15] == 2) {
		if (memcmp(raw + 16, raw + 20, 4)) {
			return(READCD_MODE2);
		}
		return((raw[18] & 0x20)?READCD_XAFORM2:READCD_XAFORM1);
	}
	return(0);
}

// 求められた部分だけを取り出す
static UINT readcd_pack(UINT8 *buf, const UINT8 *raw, UINT8 type, UINT8 flags) {

	UINT	size;
	UINT	pos;
	UINT	data;
	UINT	edc;

	if (type == READCD_AUDIO) {
		CopyMemory(buf, raw, 2352);
		return(2352);
	}
	size = 0;
	pos = (type >= READCD_XAFORM1)?24:16;
	data = (type == READCD_MODE2)?2336:((type == READCD_XAFORM2)?2328:2048);
	edc = (type == READCD_MODE1)?288:((type == READCD_XAFORM1)?280:0);
	if ((flags & 0xa0) == 0xa0) {					// sync
		CopyMemory(buf, raw, 12);
		size += 12;
	}
	if (flags & 0x20) {								// header
		CopyMemory(buf + size, raw + 12, 4);
		size += 4;
	}
	if (flags & 0x40) {								// sub header
		if (type >= READCD_XAFORM1) {
			CopyMemory(buf + size, raw + 16, 8);
			size += 8;
		}
		else if (!(flags & 0x10)) {
			ZeroMemory(buf + size, 8);
			size += 8;
		}
	}
	if (flags & 0x10) {								// user data
		CopyMemory(buf + size, raw + pos, data);
		size += data;
	}
	if ((flags & 0x08) && (edc)) {					// EDC・ECC
		CopyMemory(buf + size, raw + pos + data, edc);
		size += edc;
	}
	return(size);
}

static void readcd_error(IDEDRV drv, UINT8 sk, UINT16 asc) {

	drv->error = 0;
	ATAPI_SET_SENSE_KEY(drv, sk);
	drv->asc = asc;
	senderror(drv);
}

void atapi_dataread_cd(IDEDRV drv) {

static const UINT8 sync[12] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff,
							0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
	SXSIDEV	sxsi;
	CDTRK	trk;
	UINT	trks;
	UINT	i;
	UINT	size;
	UINT8	expected;
	UINT8	flags;
	UINT8	type;
	BOOL	audio;
	UINT8	raw[2352];

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((!(drv->media & IDEIO_MEDIA_LOADED)) || (sxsi == NULL) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		readcd_error(drv, ATAPI_SK_NOT_READY, ATAPI_ASC_MEDIUM_NOT_PRESENT);
		return;
	}
	/* CD をその場で入れ替えた後、TEST UNIT READY に「空」と答えている間は、READ CD にも同じに答える (回数は減らさない)。
	   範囲外 (21h) などと答えると、デジタル再生中の Windows 2000 が入れ替えに気づかず、前の CD の一覧を見せ続ける */
	if (isswapwait(drv)) {
		readcd_error(drv, ATAPI_SK_NOT_READY, ATAPI_ASC_MEDIUM_NOT_PRESENT);
		return;
	}
	if (drv->nsectors == 0) {
		cmddone(drv);
		return;
	}
	flags = drv->mulcnt & 0xf8;
	expected = drv->multhr;
	if (expected > READCD_XAFORM2) {
		readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, ATAPI_ASC_INVALID_FIELD_IN_CDB);
		return;
	}
	if (flags == 0) {
		cmddone(drv);
		return;
	}

	trk = sxsicd_gettrk(sxsi, &trks);
	if ((trks == 0) || (drv->sector >= trk[trks].pos)) {		// trk[trks] はリードアウト
		readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, 0x21);
		return;
	}
	for (i=trks-1; i>0; i--) {
		if (trk[i].pos <= drv->sector) {
			break;
		}
	}
	audio = (trk[i].type & 0x04)?FALSE:TRUE;		/* ANDROID-CDIMG: .mds の音楽は 12h のことがある */

	if (sxsicd_readraw(sxsi, (long)drv->sector, raw) == SUCCESS) {
		if ((!audio) && (i + 1 < trks) && (!(trk[i + 1].type & 0x04)) &&
			(memcmp(raw, sync, sizeof(sync)))) {
			audio = TRUE;				// データの後の音楽トラックの INDEX 00 (pos より前)
		}
		type = readcd_type(raw, audio);
		if ((type == 0) && (expected == 0) && (flags == 0xf8)) {
			CopyMemory(drv->buf, raw, 2352);			// 種類が不明でも、全部ならそのまま返せる
			size = 2352;
		}
		else if ((type == 0) || ((expected != 0) && (expected != type))) {
			readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, 0x64);
			return;
		}
		else {
			size = readcd_pack(drv->buf, raw, type, flags);
		}
	}
	else if ((!audio) && (sxsi_read(drv->sxsidrv, drv->sector, drv->buf, 2048) == 0)) {
		/* 2048 バイト/セクタのイメージ。ほかの部分はイメージに無い */
		if ((flags != 0x10) || ((expected != 0) && (expected != READCD_MODE1))) {
			readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, 0x64);
			return;
		}
		size = 2048;
	}
	else {
		readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, 0x21);
		return;
	}
	if (size == 0) {
		cmddone(drv);
		return;
	}
	drv->sector++;
	drv->nsectors--;
	senddata(drv, size, size);
	if (drv->nsectors) {
		drv->buftc = IDETC_ATAPIREADCD;
	}
}

static void atapi_cmd_read_cd(IDEDRV drv, UINT32 lba, UINT32 nsec) {

	/* パケットは転送するデータで上書きされるので、選択条件を残す */
	drv->mulcnt = drv->buf[9];
	drv->multhr = (drv->buf[1] >> 2) & 7;
	drv->sector = lba;
	drv->nsectors = nsec;
	atapi_dataread_cd(drv);
}

// -- MODE SELECT/SENSE
#define	PC_01_SIZE	8
#define	PC_0D_SIZE	8
#define	PC_0E_SIZE	16
#define	PC_0F_SIZE	16
#define	PC_2A_SIZE	20

// page code changeable value
static const UINT8 chgval_pagecode_01[PC_01_SIZE] = {
	0x00, 0x00, 0x37, 0xff, 0x00, 0x00, 0x00, 0x00,
};
static const UINT8 chgval_pagecode_0d[PC_0D_SIZE] = {
	0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xff, 0xff,
};
static const UINT8 chgval_pagecode_0e[PC_0E_SIZE] = {
	0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0xff, 0xff,
	0x0f, 0xff, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00,
};
static const UINT8 chgval_pagecode_2a[PC_2A_SIZE] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x02, 0xc2, 0x00, 0x02, 0x00, 0x00, 0x02, 0xc2,
	0x00, 0x00, 0x00, 0x00,
};

// page code default value
static const UINT8 defval_pagecode_01[PC_01_SIZE] = {
	0x01, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const UINT8 defval_pagecode_0d[PC_0D_SIZE] = {
	0x0d, 0x06, 0x00, 0x00, 0x00, 0x3c, 0x00, 0x4b,
};
static const UINT8 defval_pagecode_0e[PC_0E_SIZE] = {
	0x0e, 0x0e, 0x04, 0x00, 0x00, 0x00, 0x00, 0x4b,
	0x01, 0xff, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00,
};

static const UINT8 defval_pagecode_2a[PC_2A_SIZE] = {
#ifdef YUIDEBUG
	0x2a, 0x12, 0x00, 0x00, 0x71, 0x65, 0x89, 0x07,
	0x02, 0xc2, 0x00, 0xff, 0x00, 0x80, 0x02, 0xc2,
	0x00, 0x00, 0x00, 0x00,
#else
	0x2a, 0x12, 0x00, 0x00, 0x00, 0x00, 0x20, 0x03,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
#endif
};

// 0x55: MODE SELECT
static void atapi_cmd_mode_select(IDEDRV drv) {

	UINT	leng;

	if (drv->buf[1] & 1) {
		/* Saved Page is not supported */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	/* ANDROID-CDDA: パラメータのデータを受け取る。中止を返すと、Windows 98 の CD プレーヤーは再生 (47h) を出さない。
	   NP21/W rev107 はデータを受け取らずに成功だけを返す */
	leng = (drv->buf[7] << 8) + drv->buf[8];
	if (leng == 0) {
		cmddone(drv);
		return;
	}
	if (leng > IDEIO_BUFSIZE_MAX) {
		drv->error = 0;
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_PARAMETER_LIST_LENGTH_ERROR;
		senderror(drv);
		return;
	}
	drv->sc = 0;								/* データ、ホスト → 装置 */
	drv->cy = (UINT16)leng;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRQ;
	drv->error = 0;
	drv->bufdir = IDEDIR_OUT;
	drv->buftc = IDETC_ATAPISELECT;
	drv->bufpos = 0;
	drv->bufsize = (leng + 1) & ~1;				/* データポートは 2 バイトずつ */

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		ideio.bank[0] = ideio.bank[1] | 0x80;
		pic_setirq(IDE_IRQ);
	}
}

/* ANDROID-CDDA: 55h のデータがそろったときに ideio_w16 が呼ぶ。使うのはページ 0Eh の左右の音量だけ。
   Windows 2000・NT 4.0 は長さ 20 で送り、ページが途中で切れるので、届いた所まで使う */
void atapi_dataselect(IDEDRV drv) {

	UINT	leng;
	UINT	pos;
	UINT8	*page;

	leng = min((UINT)drv->cy, drv->bufsize);
	pos = 8;
	if (leng >= 8) {
		pos += (drv->buf[6] << 8) + drv->buf[7];		/* ブロック記述子 */
	}
	sound_sync();
	sound_enter();
	while(pos + 2 <= leng) {
		page = drv->buf + pos;
		if ((page[0] & 0x3f) == 0x0e) {
			/* 8・10 バイト目 = 出力 0・1 につなぐチャネル (0 なら消音)、9・11 バイト目 = 音量 */
			if (pos + 9 < leng) {
				drv->surfaces = (page[8] & 0x0f)?(UINT8)(255 - page[9]):255;
			}
			if (pos + 11 < leng) {
				drv->sectors = (page[10] & 0x0f)?(UINT8)(255 - page[11]):255;
			}
		}
		pos += 2 + page[1];
	}
	sound_leave();
	cmddone(drv);
}

// 0x5a: MODE SENSE
static void atapi_cmd_mode_sense(IDEDRV drv) {

	const UINT8	*ptr;
	UINT		leng;
	UINT		cnt;
	UINT8		pctrl, pcode;
	UINT8		page0e[PC_0E_SIZE];

	leng = (drv->buf[7] << 8) + drv->buf[8];
	pctrl = (drv->buf[2] >> 6) & 3;	// 0: current, 1: changeable, 2: default
	pcode = drv->buf[2] & 0x3f;

	if (pctrl == 3) {
		/* Saved Page is not supported */
		TRACEOUT(("Saved Page is not supported"));
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_SAVING_PARAMETERS_NOT_SUPPORTED;
		senderror(drv);
		return;
	}

	/* Mode Parameter Header */
	ZeroMemory(drv->buf, 8);
	if (!(drv->media & IDEIO_MEDIA_LOADED)) {
		drv->buf[2] = 0x70;	// Door closed, no disc present
	}
	else if ((drv->media & (IDEIO_MEDIA_COMBINE)) == IDEIO_MEDIA_AUDIO) {
		drv->buf[2] = 0x02;	// 120mm CD-ROM audio only
	}
	else if ((drv->media & (IDEIO_MEDIA_COMBINE)) == IDEIO_MEDIA_COMBINE) {
		drv->buf[2] = 0x03;	// 120mm CD-ROM data & audio combined
	}
	else {
		drv->buf[2] = 0x01;	// 120mm CD-ROM data only
	}
	cnt = 8;
	if (cnt > leng) {
		goto length_exceeded;
	}

	/* Mode Page */
	TRACEOUT(("pcode = %.2x", pcode));
	switch (pcode) {
	case 0x3f:
		/*FALLTHROUGH*/

	case 0x01:	/* Read Error Recovery Parameters Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_01;
		}
		else {
			ptr = defval_pagecode_01;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_01_SIZE));
		cnt += PC_01_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x01) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x0d:	/* CD-ROM Device Parameters Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_0d;
		}
		else {
			ptr = defval_pagecode_0d;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_0D_SIZE));
		cnt += PC_0D_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x0d) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x0e:	/* CD-ROM Audio Control Paramater Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_0e;
		}
		else {
			ptr = defval_pagecode_0e;
			if (pctrl == 0) {				/* ANDROID-CDDA: 今の値は 55h で書かれた音量 */
				CopyMemory(page0e, defval_pagecode_0e, PC_0E_SIZE);
				page0e[9] = (UINT8)(255 - drv->surfaces);
				page0e[11] = (UINT8)(255 - drv->sectors);
				ptr = page0e;
			}
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_0E_SIZE));
		cnt += PC_0E_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x0e) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x2a:	/* CD-ROM Capabilities & Mechanical Status Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_2a;
		}
		else {
			ptr = defval_pagecode_2a;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_2A_SIZE));
		cnt += PC_2A_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
#if 0
		/*FALLTHROUGH*/

	case 0x00:
#endif
		break;

	case 0x0f:	/* ANDROID-CDDA: NECCDD.SYS だけが求めるページ。答えは NP21/W rev107 と同じ (isbcdmsf) */
		ideio.neccdd = 1;
		ptr = (pctrl == 1)?chgval_pagecode_2a:defval_pagecode_2a;
		ZeroMemory(drv->buf + cnt, PC_0F_SIZE);
		drv->buf[cnt + 0] = 0x0f;
		drv->buf[cnt + 1] = PC_0F_SIZE;
		drv->buf[cnt + 4] = (UINT8)((ptr[4] & 0x01) | ((ptr[6] & 0x02) << 6) | ((ptr[5] & 0x04) << 2));
		drv->buf[cnt + 5] = (UINT8)((ptr[7] & 0x03) << 3);
		cnt += PC_0F_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		break;

	default:
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	drv->buf[0] = (UINT8)((cnt - 2) >> 8);
	drv->buf[1] = (UINT8)(cnt - 2);
	senddata(drv, cnt, leng);
	return;

length_exceeded:
	if (cnt >= 65536) {
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	drv->buf[0] = (UINT8)((leng - 2) >> 8);
	drv->buf[1] = (UINT8)(leng - 2);
	senddata(drv, cnt, leng);
}


// ---- Audio

/* ANDROID-CDDA: NEC の DOS 用ドライバ (NECCDD.SYS) は、時刻 (MSF) を BCD でやり取りする (54 秒は 54h)。
   NP21/W rev107 と同じく、このドライバだけが出す MODE SENSE のページ 0Fh を印にして、42h・43h の答えと
   47h の時刻を BCD にする。NP21/W は起動してから印を戻さないが、ここではリアルモードか VM86 から受けた
   コマンドだけを BCD にする。NECCDD.SYS を読み込んで起動した Windows 98 でも、保護モードのドライバは
   2 進数でやり取りするため。印はリセットで消える */
static BOOL isbcdmsf(void) {

	return((ideio.neccdd) && ((!CPU_STAT_PM) || (CPU_STAT_VM86)));
}

static UINT8 msfbyte(UINT val) {

	if (isbcdmsf()) {
		val = ((val / 10) << 4) + (val % 10);
	}
	return((UINT8)val);
}

static UINT32 msf2pos(const UINT8 *msf) {

	UINT	val[3];
	UINT	i;

	for (i=0; i<3; i++) {
		val[i] = msf[i];
		if (isbcdmsf()) {
			val[i] = ((val[i] >> 4) * 10) + (val[i] & 0x0f);
		}
	}
	return((((val[0] * 60) + val[1]) * 75) + val[2]);
}

static void storemsf(UINT8 *ptr, UINT32 pos) {

	UINT	f;
	UINT	m;

	f = pos % 75;
	pos = pos / 75;
	m = pos % 60;
	pos = pos / 60;
	ptr[0] = 0;
	ptr[1] = msfbyte(pos);
	ptr[2] = msfbyte(m);
	ptr[3] = msfbyte(f);
}

static void storelba(UINT8 *ptr, UINT32 pos) {

	ptr[0] = (UINT8)(pos >> 24);
	ptr[1] = (UINT8)(pos >> 16);
	ptr[2] = (UINT8)(pos >> 8);
	ptr[3] = (UINT8)pos;
}


// 0x42: READ SUB CHANNEL
static void atapi_cmd_readsubch(IDEDRV drv) {

	SXSIDEV	sxsi;
	UINT	subq;
	UINT	cmd;
	UINT	leng;
	CDTRK	trk;
	UINT	tracks;
	UINT	r;
	UINT32	pos;
	BOOL	msf;

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((sxsi == NULL) || (sxsi->devtype != SXSIDEV_CDROM) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		senderror(drv);
		return;
	}
	trk = sxsicd_gettrk(sxsi, &tracks);
	leng = (drv->buf[7] << 8) + drv->buf[8];
	msf = (drv->buf[1] & 0x02)?TRUE:FALSE;		/* ANDROID-CDCMD: 0 なら番地 (LBA) で返す */
	subq = drv->buf[2] & 0x40;
	cmd = drv->buf[3];

	drv->buf[0] = 0;
	drv->buf[1] = (UINT8)drv->daflag;
	drv->buf[2] = 0;
	drv->buf[3] = 0;
	if (!subq) {
		senddata(drv, 4, leng);
		return;
	}
	switch(cmd) {
		case 0x01:			// CD-ROM current pos
			ZeroMemory(drv->buf + 4, 12);
			drv->buf[3] = 0x12;
			drv->buf[4] = 0x01;
			if (drv->daflag != 0x15) {
				pos = drv->dacurpos;
				if ((drv->daflag == 0x12) || (drv->daflag == 0x13)) {
					pos += (rand() & 7);
				}
				r = tracks;
				while(r) {
					r--;
					if (trk[r].pos <= pos) {
						break;
					}
				}
				drv->buf[5] = trk[r].type;
				drv->buf[6] = trk[r].track;
				drv->buf[7] = 1;
				if (msf) {
					storemsf(drv->buf + 8, pos + 150);
					storemsf(drv->buf + 12, pos - trk[r].pos);
				}
				else {
					storelba(drv->buf + 8, pos);
					storelba(drv->buf + 12, pos - trk[r].pos);
				}
			}
			senddata(drv, 16, leng);
			break;

		default:
			senderror(drv);
			break;
	}
}

// 0x43: READ TOC
static void atapi_cmd_readtoc(IDEDRV drv) {

	SXSIDEV	sxsi;
	UINT	leng;
	UINT	format;
	CDTRK	trk;
	UINT	tracks;
	UINT	datasize;
	UINT8	*ptr;
	UINT	i;
	BOOL	msf;
	UINT8	strack;

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((sxsi == NULL) || (sxsi->devtype != SXSIDEV_CDROM) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		senderror(drv);
		return;
	}
	trk = sxsicd_gettrk(sxsi, &tracks);

	leng = (drv->buf[7] << 8) + drv->buf[8];
	/* ANDROID-CDCMD: 番地の形 (0 なら LBA)、形式 (2 バイト目が 0 なら 9 バイト目)、開始トラックの指定を見る */
	msf = (drv->buf[1] & 0x02)?TRUE:FALSE;
	format = drv->buf[2] & 0x0f;
	if (format == 0) {
		format = (drv->buf[9] >> 6);
	}
	strack = drv->buf[6];
	TRACEOUT(("atapi_cmd_readtoc fmt=%d leng=%d", format, leng));

	switch (format) {
	case 0: // track info
		for (i=0; i<tracks; i++) {				/* 0xaa はリードアウトだけになる */
			if (trk[i].track >= strack) {
				break;
			}
		}
		if ((i >= tracks) && (strack != 0xaa)) {
			readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, ATAPI_ASC_INVALID_FIELD_IN_CDB);
			break;
		}
		datasize = ((tracks - i + 1) * 8) + 2;
		drv->buf[0] = (UINT8)(datasize >> 8);
		drv->buf[1] = (UINT8)(datasize >> 0);
		drv->buf[2] = trk[0].track;
		drv->buf[3] = trk[tracks - 1].track;
		ptr = drv->buf + 4;
		for (; i<=tracks; i++) {
			ptr[0] = 0;
			ptr[1] = trk[i].type;
			ptr[2] = trk[i].track;
			ptr[3] = 0;
			if (msf) {
				storemsf(ptr + 4, trk[i].pos + 150);
			}
			else {
				storelba(ptr + 4, trk[i].pos);
			}
			ptr += 8;
		}
		senddata(drv, datasize + 2, leng);
		break;

	case 1:	// multi session
		ZeroMemory(drv->buf, 12);
		drv->buf[1] = 0x0a;
		drv->buf[2] = 0x01;
		drv->buf[3] = 0x01;
		drv->buf[5] = 0x14;
		drv->buf[6] = 0x01;
		if (msf) {
			storemsf(drv->buf + 8, 150);
		}
		else {
			storelba(drv->buf + 8, 0);
		}
		senddata(drv, 12, leng);
		break;

	default:
		readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, ATAPI_ASC_INVALID_FIELD_IN_CDB);
		break;
	}
}

/* ANDROID-CDDA: pos のセクタが、音として鳴らせないデータなら TRUE。raw は読んだ 2352 バイト (読めなければ NULL)。
   データを音として鳴らすと、最大音量の雑音になる。
   ・同期の並び (00 FFx10 00) があればデータ。.ccd の「MODE=2」のトラックは種類が正しく入らないので、先に見る
   ・種類はビット 2 で見る。.mds の音楽トラックは、コピー可の印が付くと 10h ではなく 12h になる
   ・データの後の音楽トラックの INDEX 00 は、位置はデータトラックの中だが、同期の並びが無いので音楽とする
   呼ぶ側は、音のロックの中で呼ぶ */
BOOL atapi_isdatasector(IDEDRV drv, UINT32 pos, const UINT8 *raw) {

static const UINT8 sync[12] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff,
							0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
	SXSIDEV	sxsi;
	CDTRK	trk;
	UINT	trks;
	UINT	i;

	if ((raw != NULL) && (!memcmp(raw, sync, sizeof(sync)))) {
		return(TRUE);
	}
	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((sxsi == NULL) || (sxsi->devtype != SXSIDEV_CDROM) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		return(FALSE);
	}
	trk = sxsicd_gettrk(sxsi, &trks);
	if ((trks == 0) || (pos >= trk[trks].pos)) {			// trk[trks] はリードアウト
		return(FALSE);
	}
	for (i=trks-1; i>0; i--) {
		if (trk[i].pos <= pos) {
			break;
		}
	}
	if (!(trk[i].type & 0x04)) {
		return(FALSE);
	}
	if ((raw != NULL) && (i + 1 < trks) && (!(trk[i + 1].type & 0x04))) {
		return(FALSE);
	}
	return(TRUE);
}

// 0x47: Play Audio MSF
static void atapi_playaudio(IDEDRV drv, UINT32 pos, UINT32 leng);

static void atapi_cmd_playaudiomsf(IDEDRV drv) {

	UINT32	pos;
	UINT32	leng;

	pos = msf2pos(drv->buf + 3);
	leng = msf2pos(drv->buf + 6);
	if (leng > pos) {
		leng -= pos;
	}
	else {
		leng = 0;
	}
	if (pos >= 150) {
		pos -= 150;
	}
	else {
		pos = 0;
	}
	atapi_playaudio(drv, pos, leng);
}

// 0x45: Play Audio (10)、0xA5: Play Audio (12) (ANDROID-CDPOS)
static void atapi_cmd_playaudiolba(IDEDRV drv) {

	UINT32	lba;
	UINT32	leng;

	lba = ((UINT32)drv->buf[2] << 24) + (drv->buf[3] << 16) + (drv->buf[4] << 8) + drv->buf[5];
	if (drv->buf[0] == 0xa5) {
		leng = ((UINT32)drv->buf[6] << 24) + (drv->buf[7] << 16) + (drv->buf[8] << 8) + drv->buf[9];
	}
	else {
		leng = (drv->buf[7] << 8) + drv->buf[8];
	}
	atapi_playaudio(drv, lba, leng);
}

/* pos (0 = 00:02:00) から leng セクタを鳴らす。47h と 45h で共通 */
static void atapi_playaudio(IDEDRV drv, UINT32 pos, UINT32 leng) {

	SXSIDEV	sxsi;
	BOOL	isdata;
	UINT8	raw[2352];

	/* ANDROID-CDDA: 再生の状態は音のスレッドも書き換えるので、ここまでの音を作ってから、音のロックの中で変える */
	sound_sync();
	sound_enter();
	/* 始まりの位置がデータなら、鳴らさずにエラー (このトラックでは使えないモード) を返す。鳴っていた音は止める。
	   途中からデータになる範囲は受け付け、ideio.c の playdevaudio がデータの手前で止める */
	isdata = FALSE;
	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((leng != 0) && (sxsi != NULL) && (sxsi->devtype == SXSIDEV_CDROM) &&
		(sxsi->flag & SXSIFLAG_READY)) {
		isdata = atapi_isdatasector(drv, pos,
					(sxsicd_readraw(sxsi, (long)pos, raw) == SUCCESS)?raw:NULL);
	}
	if (isdata) {
		sound_leave();
		atapi_stopaudio(drv);
		readcd_error(drv, ATAPI_SK_ILLEGAL_REQUEST, 0x64);
		return;
	}
	ideio.daplaying |= 1 << (drv->sxsidrv & 3);
	drv->daflag = 0x11;
	drv->dacurpos = pos;
	drv->dalength = leng;
	drv->dabufrem = 0;
	ideio_daconvreset();		/* ANDROID-CDRATE */
	sound_leave();
	cmddone(drv);
}

// 0x4B: PAUSE RESUME
static void atapi_cmd_pauseresume(IDEDRV drv) {

	sound_sync();		/* ANDROID-CDDA */
	sound_enter();
	if (drv->buf[8] & 1) {
		// resume
		if (drv->daflag == 0x12) {
			ideio.daplaying |= 1 << (drv->sxsidrv & 3);
			drv->daflag = 0x11;
		}
	}
	else {
		// pause
		if (drv->daflag == 0x11) {
			ideio.daplaying &= ~(1 << (drv->sxsidrv & 3));
			drv->daflag = 0x12;
		}
	}
	sound_leave();
	cmddone(drv);
}

/* ANDROID-CDDA: 再生を止める (1Bh の「止める」と 2Bh)。止まっているときは何も変えない */
static void atapi_stopaudio(IDEDRV drv) {

	sound_sync();
	sound_enter();
	if ((drv->daflag == 0x11) || (drv->daflag == 0x12)) {
		ideio.daplaying &= ~(1 << (drv->sxsidrv & 3));
		drv->daflag = 0x13;
		drv->dalength = 0;
		drv->dabufrem = 0;
		ideio_daconvreset();	/* ANDROID-CDRATE */
	}
	sound_leave();
}

// 0x2B: SEEK (ANDROID-CDDA)
static void atapi_cmd_seek(IDEDRV drv, UINT32 lba) {

	SXSIDEV	sxsi;

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((!(drv->media & IDEIO_MEDIA_LOADED)) || (sxsi == NULL) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		readcd_error(drv, ATAPI_SK_NOT_READY, ATAPI_ASC_MEDIUM_NOT_PRESENT);
		return;
	}
	atapi_stopaudio(drv);
	if (lba < (UINT32)sxsi->totals) {
		drv->dacurpos = lba;
	}
	cmddone(drv);
	drv->status |= IDESTAT_DSC;		/* 頭が動き終わった印。Windows 2000 は、これが立つまで次のコマンドを出さずに待つ */
}

#endif	/* SUPPORT_IDEIO */

