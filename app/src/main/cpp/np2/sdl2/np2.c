#include "compiler.h"
#include	"strres.h"
#include	"np2.h"
#include	"dosio.h"
#include	"commng.h"
#include	"fontmng.h"
#include	"inputmng.h"
#include	"scrnmng.h"
#include	"soundmng.h"
#include	"sysmng.h"
#include	"taskmng.h"
#include	"sdlkbd.h"
#include	"ini.h"
#include	"pccore.h"
#include	"statsave.h"
#include	"iocore.h"
#include	"scrndraw.h"
#include	"s98.h"
#include	"fdd/diskdrv.h"
#include	"timing.h"
#include	"keystat.h"
#include	"vramhdl.h"
#include	"menubase.h"
#include	"sysmenu.h"
#include	"safesave.h"
#if defined(__ANDROID__)	/* ANDROID-SAF */
#include	"np2bridge.h"
#endif


		NP2OSCFG	np2oscfg = {0, 0, 0, 0, 0};
static	UINT		framecnt;
static	UINT		waitcnt;
static	UINT		framemax = 1;

static void usage(const char *progname) {

	printf("Usage: %s [options]\n", progname);
	printf("\t--help   [-h]       : print this message\n");
}


// ---- resume

static void getstatfilename(char *path, const char *ext, int size)
{
	char filename[32];
	sprintf(filename, "np2sdl2.%s", ext);

	file_cpyname(path, file_getcd(filename), size);
}

#if defined(__ANDROID__)
/*
 * ANDROID-STALE: レジューム (np2sdl2.sav) を書いた後に、ゲストが HDD に書いたら、np2sdl2.sav.stale を置く。
 * 前にあるままアプリが止められると、レジュームは最後に裏に回ったときのまま、HDD はその後も書かれている。
 * これを読むとゲストのファイルシステムが壊れる (Windows 2000 で、次の起動に CHKDSK や STOP 0x7B) ので、
 * 起動時の確認 (port/np2bridge.c の np2bridge_resume) で「それでもレジューム」を出さない。
 * ディスクの更新日時ではなくこの印で見分けるのは、PC で写しただけで日時が変わったイメージは、
 * 今までどおり確認の上でレジュームできるようにするため。印は HDD への最初の書き込みで 1 回だけ書く。
 */
static BOOL s_resumearmed;		/* np2sdl2.sav があり、まだ印を置いていない */

static void resumestale(BOOL stale)
{
	char path[MAX_PATH];
	FILEH fh;

	getstatfilename(path, str_sav, sizeof(path));
	file_catname(path, ".stale", sizeof(path));
	if (!stale) {
		file_delete(path);
		return;
	}
	fh = file_create(path);
	if (fh != FILEH_INVALID) {
		file_close(fh);
	}
}

/* fdd/sxsi.c の sxsi_write・sxsi_format から (エミュレータのスレッド) */
void np2_hddwritten(void)
{
	if (s_resumearmed) {
		s_resumearmed = FALSE;
		resumestale(TRUE);
	}
}

/*
 * ANDROID-TMP: 書いている途中で止められたときに残る一時ファイル (port/safesave.c の .tmp) を起動時に消す。
 * 元のファイル (np2sdl2.sav・np2sdl2.s00〜・np2.cfg) は、置き換える前のものが残っているので触らない
 */
static void cleantmp(void)
{
	char path[MAX_PATH];
	char ext[8];
	int i;

	for (i = -1; i < 10; i++) {
		if (i < 0) {
			file_cpyname(ext, str_sav, sizeof(ext));
		}
		else {
			sprintf(ext, "s%02d", i);
		}
		getstatfilename(path, ext, sizeof(path));
		file_catname(path, ".tmp", sizeof(path));
		file_delete(path);
	}
	file_cpyname(path, file_getcd("np2.cfg"), sizeof(path));
	file_catname(path, ".tmp", sizeof(path));
	file_delete(path);
}

/*
 * 起動時のレジュームの確認の後。np2sdl2.sav があって印がまだ無ければ、見張り始める。
 * レジュームを使わない設定でも見張る。そのときは確認を出さないので印は何もしないが、後でレジュームを
 * 使う設定に戻したときに、ディスクより古い np2sdl2.sav を読ませない。終了するときに sav と一緒に消える
 */
static void resumearm(void)
{
	char path[MAX_PATH];

	getstatfilename(path, str_sav, sizeof(path));
	if (file_attr(path) == -1) {
		s_resumearmed = FALSE;
		return;
	}
	file_catname(path, ".stale", sizeof(path));
	s_resumearmed = (file_attr(path) == -1) ? TRUE : FALSE;
}
#endif

static int flagsave(const char *ext) {

	int		ret;
	char	path[MAX_PATH];

	getstatfilename(path, ext, sizeof(path));
	/* Android: 一時ファイルに書いてから置き換える (途中で止められても前のレジュームが残る) */
	ret = safesave_statsave(path);
#if defined(__ANDROID__)	/* ANDROID-STALE: 新しいレジュームを書けたら、古いという印を消して見張り直す */
	if ((ext == str_sav) && (!(ret & STATFLAG_FAILURE))) {
		resumestale(FALSE);
		s_resumearmed = TRUE;
	}
#endif
	return(ret);
}

/*
 * Android: バックグラウンドへ移るとき (port/taskmng.c から) 呼ぶ。
 * Android はバックグラウンドのアプリを予告なく止めることがあり、終了時の保存は当てにできない。
 */
static void flagdelete(const char *ext);

void np2_saveresume(void) {

	if (np2oscfg.resume) {
#if defined(__ANDROID__)	/* ANDROID-HALT: ゲストが止まっている間はレジュームを書かずに消す */
		if (np2bridge_halted()) {
			flagdelete(str_sav);
			return;
		}
#endif
		flagsave(str_sav);
	}
}

static void flagdelete(const char *ext) {

	char	path[MAX_PATH];

	getstatfilename(path, ext, sizeof(path));
	file_delete(path);
#if defined(__ANDROID__)	/* ANDROID-STALE: レジュームが無くなれば印も要らない */
	if (ext == str_sav) {
		s_resumearmed = FALSE;
		resumestale(FALSE);
	}
#endif
}

#if defined(__ANDROID__)
/*
 * ANDROID-HALT: ゲストが止まった (port/np2bridge.c)。止まる前に書いたレジュームはディスクの中身より古く、
 * 読むと食い違うので消す (次は電源を入れたところから始まる)。スロット (np2sdl2.s00〜) には触らない
 */
void np2_deleteresume(void) {

	flagdelete(str_sav);
}
#endif

static int flagload(const char *ext, const char *title, BOOL force) {

	int		ret;
	int		id;
	char	path[MAX_PATH];
	char	buf[1024];
	char	buf2[1024 + 256];

	getstatfilename(path, ext, sizeof(path));
#if defined(__ANDROID__)	/* ANDROID-SAF: 確認は Android のダイアログで行い、ロードしたら np2.cfg の HDD を
							   実際に開いたものに合わせる (port/np2bridge.c)。Cancel は「終了」 */
	(void)ret; (void)id; (void)buf; (void)buf2; (void)title; (void)force;
	return(np2bridge_resume(path) ? DID_CANCEL : DID_YES);
#endif
	/* Android: 初回起動など、ファイルが無いだけならエラー表示せずにそのまま起動する */
	if (file_attr(path) == -1) {
		return(DID_NO);
	}
	id = DID_YES;
	ret = statsave_check(path, buf, sizeof(buf));
	if (ret & (~STATFLAG_DISKCHG)) {
		menumbox("Couldn't restart", title, MBOX_OK | MBOX_ICONSTOP);
		id = DID_NO;
	}
	else if ((!force) && (ret & STATFLAG_DISKCHG)) {
		SPRINTF(buf2, "Conflict!\n\n%s\nContinue?", buf);
		id = menumbox(buf2, title, MBOX_YESNOCAN | MBOX_ICONQUESTION);
	}
	if (id == DID_YES) {
		statsave_load(path);
	}
	return(id);
}


// ---- proc

#define	framereset(cnt)		framecnt = 0

#if defined(__ANDROID__)
/* ANDROID-WAIT: 1 回の待ちの上限 (ms)。この間隔で、少なくとも 1 回は入力・再描画・タップの判定を見る */
#define	PROCESSWAIT_MAXMS	20
#endif

static void processwait(UINT cnt) {

	if (timing_getcount() >= cnt) {
		timing_setcount(0);
		framereset(cnt);
	}
	else {
#if defined(__ANDROID__)	/* ANDROID-WAIT: 1ms ずつではなく、次のこまの時刻まで 1 回で眠る。入力が来たら起きる */
		UINT ms = timing_getremain(cnt);
		if (ms > PROCESSWAIT_MAXMS) {
			ms = PROCESSWAIT_MAXMS;
		}
		taskmng_wait((ms != 0) ? ms : 1);
#else
		taskmng_sleep(1);
#endif
	}
}

int np2_main(int argc, char *argv[]) {

	int		pos;
	char	*p;
	int		id;

	pos = 1;
	while(pos < argc) {
		p = argv[pos++];
		if ((!milstr_cmp(p, "-h")) || (!milstr_cmp(p, "--help"))) {
			usage(argv[0]);
			goto np2main_err1;
		}
		else {
			printf("error command: %s\n", p);
			goto np2main_err1;
		}
	}

#if defined(__ANDROID__)	/* ANDROID-TMP: np2.cfg を読む前に */
	cleantmp();
#endif
	initload();
#if defined(__ANDROID__)	/* ANDROID-HOSTDRV: ホストドライブの設定は np2.cfg ではなく Kotlin から受け取る */
	np2bridge_hostdrv();
	np2bridge_sysiomsk();	/* ANDROID-IO: I/O ポートの見分け方も Kotlin から (最初の pccore_reset より前) */
#endif

	TRACEINIT();

	if (fontmng_init() != SUCCESS) {
		goto np2main_err2;
	}
	sdlkbd_initialize();
	inputmng_init();
	keystat_initialize();

	if (sysmenu_create() != SUCCESS) {
		goto np2main_err3;
	}

	scrnmng_initialize();
	if (scrnmng_create(FULLSCREEN_WIDTH, FULLSCREEN_HEIGHT) != SUCCESS) {
		goto np2main_err4;
	}

	soundmng_initialize();
	commng_initialize();
	sysmng_initialize();
	taskmng_initialize();
	pccore_init();
	S98_init();

	scrndraw_redraw();
	pccore_reset();
#if defined(__ANDROID__)	/* ANDROID-SAF: 前回の CD-ROM を入れ直す (レジュームがあればそちらが優先) */
	np2bridge_startupcd();
#endif

	if (np2oscfg.resume) {
		id = flagload(str_sav, str_resume, FALSE);
		if (id == DID_CANCEL) {
			goto np2main_err5;
		}
	}
#if defined(__ANDROID__)	/* ANDROID-STALE: ここからの HDD への書き込みを見張る */
	resumearm();
#endif
#if defined(__ANDROID__)	/* ANDROID-KBD: ソフトキーの CAPS・カナの表示を合わせてもらう */
	np2bridge_startupdone();
#endif

	while(taskmng_isavail()) {
		taskmng_rol();
#if defined(__ANDROID__)	/* ANDROID-BGSTOP: レジュームを保存した後は、表に戻るまでゲストを動かさない (port/taskmng.c) */
		if (taskmng_isbackground()) {
			SDL_Delay(1);
			continue;
		}
#endif
#if defined(__ANDROID__)	/* ANDROID-HALT: ゲストが止まったかを確認する */
		np2bridge_haltcheck();
		np2bridge_keycheck();	/* ANDROID-KBD: SHIFT・CTRL・GRPH の状態が変わったら知らせる */
#endif
		if (np2oscfg.NOWAIT) {
			pccore_exec(framecnt == 0);
			if (np2oscfg.DRAW_SKIP) {			// nowait frame skip
				framecnt++;
				if (framecnt >= np2oscfg.DRAW_SKIP) {
					processwait(0);
				}
			}
			else {							// nowait auto skip
				framecnt = 1;
				if (timing_getcount()) {
					processwait(0);
				}
			}
		}
		else if (np2oscfg.DRAW_SKIP) {		// frame skip
			if (framecnt < np2oscfg.DRAW_SKIP) {
				pccore_exec(framecnt == 0);
				framecnt++;
			}
			else {
				processwait(np2oscfg.DRAW_SKIP);
			}
		}
		else {								// auto skip
			if (!waitcnt) {
				UINT cnt;
				pccore_exec(framecnt == 0);
				framecnt++;
				cnt = timing_getcount();
				if (framecnt > cnt) {
					waitcnt = framecnt;
					if (framemax > 1) {
						framemax--;
					}
				}
				else if (framecnt >= framemax) {
					if (framemax < 12) {
						framemax++;
					}
					if (cnt >= 12) {
						timing_reset();
					}
					else {
						timing_setcount(cnt - framecnt);
					}
					framereset(0);
				}
			}
			else {
				processwait(waitcnt);
				waitcnt = framecnt;
			}
		}
	}

	pccore_cfgupdate();
#if defined(__ANDROID__)	/* ANDROID-HALT: ゲストが止まっているときは、レジュームを書かずに消す */
	if ((np2oscfg.resume) && (!np2bridge_halted())) {
#else
	if (np2oscfg.resume) {
#endif
		flagsave(str_sav);
	}
	else {
		flagdelete(str_sav);
	}
	pccore_term();
	S98_trash();
	soundmng_deinitialize();

	sysmng_deinitialize();

	scrnmng_destroy();
	sysmenu_destroy();
	TRACETERM();
	SDL_Quit();
	return(SUCCESS);

np2main_err5:
	pccore_term();
	S98_trash();
	soundmng_deinitialize();

np2main_err4:
	scrnmng_destroy();

np2main_err3:
	sysmenu_destroy();

np2main_err2:
	TRACETERM();
	SDL_Quit();

np2main_err1:
	return(FAILURE);
}

