/**
 * @file	taskmng.c
 * @brief	Android 用イベント処理 (np2/sdl2/taskmng.c を置き換える)
 *
 * タッチ操作 (np2 メニューが閉じているとき) はタッチパッド方式:
 *   - 1 本指ドラッグ        : マウス移動 (相対)
 *   - 1 本指タップ          : 左クリック (DOUBLETAP_GAP だけ待ってから送る)
 *   - タップ直後に押して保持 : 左ボタンを押したままドラッグ (ダブルタップ＝ダブルクリック)
 *   - 設定で「ダブルタップ＆ドラッグ」をオフにすると (np2bridge_tapdrag = 0)、タップのクリックを
 *     待たずに送る。タップ直後に押して保持すると、タップのクリックを待つようにする前と同じく左ボタンを押す (ゲストにはダブルクリック)
 *   - 2 本指タップ          : 右クリック
 *   - ソフトキーの L・R を押している間は、指はカーソルを動かすだけ (タップ・2 本指タップ・
 *     タップして押し直すドラッグは出さない)
 * np2 メニューが開いているときは、SDL がタッチから合成するマウスイベント
 * (論理座標 640x400、ゲストが 640x480 のときは 640x480) でメニューを操作する。
 */

#include "compiler.h"
#include "inputmng.h"
#include "taskmng.h"
#include "sdlkbd.h"
#include "vramhdl.h"
#include "menubase.h"
#include "sysmenu.h"
#include "keystat.h"
#include "mousemng.h"
#include "np2bridge.h"
#include "scrndraw.h"
#include "scrnmng.h"
#include "np2.h"
#include "fdd/fddfile.h"
#include "diskimage/fd/fdd_d88.h"
#include "fdd/sxsi.h"
#include "android_safio.h"
#include "np2pgo.h"
#include <fcntl.h>
#include <unistd.h>

	BOOL	task_avail;

/*
 * ANDROID-BGSTOP: 裏に回ってレジュームを保存してから、表に戻るまでの印。
 * SDL がスレッドを止めるのは SDL_APP_DIDENTERBACKGROUND を渡した後の SDL_PollEvent なので、保存してから
 * 止まるまでにゲストが 1〜2 こま動く。そこでディスクに書くと、保存したレジュームとディスクが食い違う。
 * 印が立っている間は、np2_main (sdl2/np2.c) がゲストを動かさない。
 */
static	BOOL	s_background;

BOOL taskmng_isbackground(void) {

	return(s_background);
}

#if !defined(NDEBUG)
#include <android/log.h>
#define	TOUCHLOG(...)	__android_log_print(ANDROID_LOG_DEBUG, "np2touch", __VA_ARGS__)
#else
#define	TOUCHLOG(...)
#endif

/* ---- タッチパッド設定 ---- */
#define	TAP_MAXTIME			250		/* ms: これより長い押下はタップ扱いしない */
#define	TAP_MAXMOVE			6.0f	/* PC-98 画素: これより動いたらタップではない */
#define	DOUBLETAP_GAP		300		/* ms: 前回タップからこの時間内に押すとドラッグ */
#define	MAX_FINGERS			5

typedef struct {
	int				count;					/* 現在触れている指の数 */
	SDL_FingerID	ids[MAX_FINGERS];
	SDL_FingerID	primary;				/* カーソルを動かす指 */
	BOOL			hasprimary;
	UINT32			downtime;				/* 最初の指が触れた時刻 */
	float			moved;					/* 最初の指の累積移動量 (PC-98 画素) */
	int				maxcount;				/* このジェスチャ中の最大指数 */
	BOOL			dragging;				/* 左ボタン保持中 */
	UINT32			lasttap;				/* 直近のタップ時刻 (0 = 送っていないクリックは無い) */
	BOOL			secondtap;				/* このドラッグはタップの直後に押し直したもの */
	BOOL			bykey;					/* このジェスチャ中にソフトキーの L・R が押されていた */
	UINT32			lastclick;				/* ANDROID-MOUSE: 待たずに送ったタップのクリックの時刻 (0 = 無し) */
} TOUCHPAD;

static	TOUCHPAD	s_touch;

/*
 * 画面の回転・復帰で描画面が作り直された後の再描画。
 * サイズ変更イベントは新しい描画面の準備より先に届くことがあり (Pixel 9a で確認)、
 * その時点で 1 回描いても表示に反映されない。しばらくの間、定期的に全体を描き直す。
 */
#define	REDRAW_PERIOD		1500	/* ms */
#define	REDRAW_INTERVAL		250		/* ms */
static	UINT32		s_redrawuntil;
static	UINT32		s_lastredraw;

static void redraw_all(void) {

	if (menuvram != NULL) {
		menubase_setrect(menuvram, NULL);
		menubase_draw(NULL, NULL);
	}
	else {
		scrndraw_redraw();
	}
}

static void redraw_request(void) {

	s_redrawuntil = SDL_GetTicks() + REDRAW_PERIOD;
	s_lastredraw = 0;
}

void taskmng_requestredraw(void) {

	redraw_request();
}

static void redraw_update(void) {

	UINT32 now;

	if (s_redrawuntil == 0) {
		return;
	}
	now = SDL_GetTicks();
	if ((SINT32)(now - s_redrawuntil) >= 0) {
		s_redrawuntil = 0;
		return;
	}
	if ((s_lastredraw == 0) || ((now - s_lastredraw) >= REDRAW_INTERVAL)) {
		s_lastredraw = now;
		redraw_all();
	}
}


void sighandler(int signo) {

	(void)signo;
	task_avail = FALSE;
}

static SDL_sem	*s_wakesem;		/* ANDROID-WAIT (taskmng_wait) */

static int SDLCALL wake_watch(void *userdata, SDL_Event *e);

void taskmng_initialize(void) {

	task_avail = TRUE;
	taskmng_userexit = FALSE;
	s_background = FALSE;
	ZeroMemory(&s_touch, sizeof(s_touch));
	mousemng_initialize();
	if (s_wakesem != NULL) {
		/* 同じプロセスで起動し直したとき (Activity が作り直された)。前の SDL_Quit で見張りが外れているので付け直す */
		SDL_DelEventWatch(wake_watch, NULL);
		SDL_AddEventWatch(wake_watch, NULL);
	}
}

/** ユーザー操作 (メニューの終了) で止めたか。SDL_QUIT (Activity 破棄) と区別する */
	BOOL	taskmng_userexit;

void taskmng_exit(void) {

	task_avail = FALSE;
	taskmng_userexit = TRUE;
}

/* ---- touch ---- */

/** ウィンドウ上の正規化移動量 → PC-98 画素 (表示倍率に合わせ、指の移動と画面上のカーソル移動が一致する) */
static void touch_topc98(const SDL_TouchFingerEvent *f, float *dx, float *dy) {

	SDL_Window	*win;
	int			w = 0;
	int			h = 0;
	float		scale;
	float		dispw;
	float		disph;

	win = SDL_GetWindowFromID(f->windowID);
	if (win == NULL) {
		win = SDL_GetMouseFocus();
	}
	if (win != NULL) {
		SDL_GetWindowSize(win, &w, &h);
	}
	/* ANDROID-SCRN: 画面に出している高さは 400 か 480 (sdl2/scrnmng.c)。
	   ANDROID-WAB: ウィンドウアクセラレータの画面を出している間は、その解像度の幅と高さ */
	dispw = (float)scrnmng_getdispwidth();
	disph = (float)scrnmng_getdispheight();
	if ((w <= 0) || (h <= 0)) {
		*dx = f->dx * dispw;
		*dy = f->dy * disph;
		return;
	}
	/* 640x400 (または 640x480・アクセラレータの解像度) をアスペクト維持で表示したときの 1 画素あたりの画面画素 */
	scale = min((float)w / dispw, (float)h / disph);
	*dx = f->dx * (float)w / scale;
	*dy = f->dy * (float)h / scale;
}

static int finger_index(SDL_FingerID id) {

	int i;

	for (i = 0; i < s_touch.count; i++) {
		if (s_touch.ids[i] == id) {
			return i;
		}
	}
	return -1;
}

/** ソフトキー・物理キーの L・R を押しているか */
static BOOL key_held(void) {

	return(mousemng_isheld(MOUSEMNG_LEFT, MOUSEMNG_BYKEY) ||
			mousemng_isheld(MOUSEMNG_RIGHT, MOUSEMNG_BYKEY));
}

static void touch_reset(void) {

	if (s_touch.dragging) {
		mousemng_hold(MOUSEMNG_LEFT, MOUSEMNG_BYTOUCH, FALSE);
	}
	ZeroMemory(&s_touch, sizeof(s_touch));
}

/*
 * ANDROID-MOUSE: 1 本指のタップは、クリックをすぐには送らず DOUBLETAP_GAP 待つ。前は離したときに
 * すぐクリックを送ったので、押し直してドラッグしようとすると、ゲストには「押す・離す・押す」と見え、
 * ダブルクリックと判定された。待つ間に押し直されなければ、ここでクリックを送る。
 * 待つ間にソフトキー・外部マウスのボタンが押されたら、待っていたクリックは捨てる。
 */
static void touch_update(void) {

	if (s_touch.lasttap == 0) {
		return;
	}
	if (key_held() || mousemng_isheld(MOUSEMNG_LEFT, MOUSEMNG_BYMOUSE) ||
		mousemng_isheld(MOUSEMNG_RIGHT, MOUSEMNG_BYMOUSE)) {
		s_touch.lasttap = 0;
		TOUCHLOG("tap click dropped (button pressed)");
		return;
	}
	if ((SDL_GetTicks() - s_touch.lasttap) >= DOUBLETAP_GAP) {
		s_touch.lasttap = 0;
		mousemng_click(MOUSEMNG_LEFT);
		TOUCHLOG("tap -> left click");
	}
}

static void touch_down(const SDL_TouchFingerEvent *f) {

	UINT32 now = SDL_GetTicks();

	if ((finger_index(f->fingerId) >= 0) || (s_touch.count >= MAX_FINGERS)) {
		return;
	}
	s_touch.ids[s_touch.count++] = f->fingerId;
	if (s_touch.count > s_touch.maxcount) {
		s_touch.maxcount = s_touch.count;
	}

	if (s_touch.count == 1) {
		s_touch.primary = f->fingerId;
		s_touch.hasprimary = TRUE;
		s_touch.downtime = now;
		s_touch.moved = 0.0f;
		s_touch.maxcount = 1;
		s_touch.secondtap = FALSE;
		s_touch.bykey = key_held();
		if ((!s_touch.bykey) && (s_touch.lasttap != 0) && ((now - s_touch.lasttap) < DOUBLETAP_GAP)) {
			/* タップ直後にもう一度押した → 待っていたクリックは送らず、ボタンを押したままドラッグ */
			s_touch.dragging = TRUE;
			s_touch.secondtap = TRUE;
			mousemng_hold(MOUSEMNG_LEFT, MOUSEMNG_BYTOUCH, TRUE);
			TOUCHLOG("drag start (left down)");
		}
		else if ((!s_touch.bykey) && (s_touch.lastclick != 0) && ((now - s_touch.lastclick) < DOUBLETAP_GAP)) {
			/* ANDROID-MOUSE: タップのクリックを待たずに送ったすぐ後に押した (タップのクリックを待つようにする前と同じ動き)。
			   ボタンを押すので、ゲストにはダブルクリックの 2 回目に見える。離すときにクリックは足さない */
			s_touch.dragging = TRUE;
			mousemng_hold(MOUSEMNG_LEFT, MOUSEMNG_BYTOUCH, TRUE);
			TOUCHLOG("re-press after click (left down)");
		}
		s_touch.lasttap = 0;
		s_touch.lastclick = 0;
	}
	if (key_held()) {
		s_touch.bykey = TRUE;
	}
}

static void touch_motion(const SDL_TouchFingerEvent *f) {

	float dx;
	float dy;

	if ((!s_touch.hasprimary) || (f->fingerId != s_touch.primary)) {
		return;
	}
	/* 2 本指で触れている間はカーソルを動かさない (右クリック操作中) */
	if ((s_touch.count > 1) && (!s_touch.dragging)) {
		return;
	}
	touch_topc98(f, &dx, &dy);
	s_touch.moved += SDL_fabsf(dx) + SDL_fabsf(dy);
	mousemng_move(dx * np2bridge_mousespeed, dy * np2bridge_mousespeed);
}

static void touch_up(const SDL_TouchFingerEvent *f) {

	UINT32	now = SDL_GetTicks();
	int		idx;
	BOOL	quick;

	idx = finger_index(f->fingerId);
	if (idx < 0) {
		return;
	}
	s_touch.ids[idx] = s_touch.ids[--s_touch.count];
	quick = ((now - s_touch.downtime) < TAP_MAXTIME) && (s_touch.moved < TAP_MAXMOVE);
	if (key_held()) {
		s_touch.bykey = TRUE;
	}

	if (f->fingerId == s_touch.primary) {
		s_touch.hasprimary = FALSE;
		if (s_touch.dragging) {
			s_touch.dragging = FALSE;
			mousemng_hold(MOUSEMNG_LEFT, MOUSEMNG_BYTOUCH, FALSE);
			TOUCHLOG("drag end (left up), moved=%.1f", s_touch.moved);
			if (s_touch.secondtap && quick && (s_touch.maxcount == 1)) {
				/* 押し直した指を動かさずにすぐ離した = 2 回タップ。もう 1 回クリックを足してダブルクリックにする */
				mousemng_click(MOUSEMNG_LEFT);
				TOUCHLOG("double tap -> second click");
			}
			s_touch.maxcount = 0;		/* このジェスチャではほかにクリックを出さない */
		}
	}
	if (s_touch.count > 0) {
		return;
	}

	/* 全部の指が離れた: ジェスチャ判定。ソフトキーの L・R を押していた間はクリックにしない */
	if (s_touch.bykey) {
		if (s_touch.maxcount > 0) {
			TOUCHLOG("move with key held: fingers=%d moved=%.1f", s_touch.maxcount, s_touch.moved);
		}
	}
	else if (quick && (s_touch.maxcount == 1) && (!np2bridge_tapdrag)) {
		/* ANDROID-MOUSE: 「ダブルタップ＆ドラッグ」がオフ。クリックを待たずに送る */
		mousemng_click(MOUSEMNG_LEFT);
		s_touch.lastclick = (now != 0) ? now : 1;
		TOUCHLOG("tap -> left click (no wait)");
	}
	else if (quick && (s_touch.maxcount == 1)) {
		s_touch.lasttap = now;		/* クリックは touch_update で DOUBLETAP_GAP の後に送る */
		if (s_touch.lasttap == 0) {
			s_touch.lasttap = 1;
		}
		TOUCHLOG("tap (click pending)");
	}
	else if (quick && (s_touch.maxcount == 2)) {
		mousemng_click(MOUSEMNG_RIGHT);
		TOUCHLOG("2-finger tap -> right click");
	}
	else if (s_touch.maxcount > 0) {
		TOUCHLOG("move: fingers=%d moved=%.1f time=%u", s_touch.maxcount, s_touch.moved, now - s_touch.downtime);
	}
	s_touch.maxcount = 0;
}

/* ---- main ---- */

/*
 * 1 回の呼び出しで溜まっているイベントをまとめて処理する。
 * 上流は 1 回に 1 個だけで、エミュレーションが重くて実時間に追いつかないとき
 * (taskmng_rol が 1 フレームに 1 回しか呼ばれないとき) 指の移動イベント (120Hz 前後) が
 * 溜まり、操作が遅れて見えていた。イベントが途切れず届き続けても抜けられるよう上限を設ける。
 */
#define	MAX_EVENTS_PER_ROL	256

/*
 * ANDROID-FLUSH: 作業フォルダなどに置いたディスクイメージ (SAF の仮想パスでないもの) を fsync する。
 * バックグラウンドへ移るときに 1 回だけ。アプリが止められるだけならファイルへの書き出し (file_flush) で
 * 足りるが、端末の電池切れや再起動にも備える。SAF で開いたイメージは safio_syncall が fsync している。
 * HDD は sxsi_allflash で閉じた後なので、名前で開き直して fsync する (同じファイルの書き出しが待っていれば、
 * どの fd から fsync しても端末に書かれる)。
 */
static void syncpath(const char *path) {

	int fd;

	if ((path == NULL) || (path[0] == '\0') || (safio_isvirtual(path))) {
		return;
	}
	fd = open(path, O_RDONLY);
	if (fd >= 0) {
		fsync(fd);
		close(fd);
	}
}

static void syncimages(void) {

	static const UINT8 hdd[] = {0x00, 0x01, 0x20, 0x21, 0x22, 0x23};
	UINT i;

	for (i = 0; i < NELEMENTS(hdd); i++) {
		if (sxsi_getdevtype(hdd[i]) == SXSIDEV_HDD) {
			syncpath(sxsi_getfilename(hdd[i]));
		}
	}
	for (i = 0; i < MAX_FDDFILE; i++) {
		syncpath(fdd_diskname((REG8)i));
	}
}

void taskmng_rol(void) {

	SDL_Event	e;
	int			n;

	touch_update();
	mousemng_update();
	redraw_update();

	for (n = 0; n < MAX_EVENTS_PER_ROL; n++) {
		if ((!task_avail) || (!SDL_PollEvent(&e))) {
			return;
		}
		switch(e.type) {
			case SDL_USEREVENT:
				np2bridge_handle(&e);
				break;

			case SDL_FINGERDOWN:
			case SDL_FINGERMOTION:
			case SDL_FINGERUP:
				/* 外部マウスから合成されたタッチは無視 (マウスイベント側で処理) */
				if ((e.tfinger.touchId == SDL_MOUSE_TOUCHID) || (menuvram != NULL)) {
					break;
				}
				if (e.type == SDL_FINGERDOWN) {
					touch_down(&e.tfinger);
				}
				else if (e.type == SDL_FINGERMOTION) {
					touch_motion(&e.tfinger);
				}
				else {
					touch_up(&e.tfinger);
				}
				break;

			case SDL_MOUSEMOTION:
				if (menuvram != NULL) {
					menubase_moving(e.motion.x, e.motion.y, 0);
				}
				else if (e.motion.which != SDL_TOUCH_MOUSEID) {
					/* 外部マウス */
					mousemng_move((float)e.motion.xrel, (float)e.motion.yrel);
				}
				break;

			case SDL_MOUSEBUTTONDOWN:
			case SDL_MOUSEBUTTONUP:
				if (menuvram != NULL) {
					if (e.button.button == SDL_BUTTON_LEFT) {
						menubase_moving(e.button.x, e.button.y,
										(e.type == SDL_MOUSEBUTTONDOWN) ? 1 : 2);
					}
				}
				else if (e.button.which != SDL_TOUCH_MOUSEID) {
					/* 外部マウス */
					if (e.button.button == SDL_BUTTON_LEFT) {
						mousemng_hold(MOUSEMNG_LEFT, MOUSEMNG_BYMOUSE, e.type == SDL_MOUSEBUTTONDOWN);
					}
					else if (e.button.button == SDL_BUTTON_RIGHT) {
						mousemng_hold(MOUSEMNG_RIGHT, MOUSEMNG_BYMOUSE, e.type == SDL_MOUSEBUTTONDOWN);
					}
				}
				break;

			case SDL_KEYDOWN:
				if (e.key.keysym.sym == SDLK_F11) {
					if (menuvram == NULL) {
						sysmenu_menuopen(0, 0, 0);
					}
					else {
						menubase_close();
					}
				}
				else {
					sdlkbd_keydown(e.key.keysym.sym);
				}
				break;

			case SDL_KEYUP:
				sdlkbd_keyup(e.key.keysym.sym);
				break;

			case SDL_WINDOWEVENT:
				switch (e.window.event) {
					case SDL_WINDOWEVENT_FOCUS_LOST:
						/* フォーカスを失ったら押しっぱなしを防ぐ */
						keystat_allrelease();
						mousemng_releaseall();
						touch_reset();
						break;

					case SDL_WINDOWEVENT_SIZE_CHANGED:
					case SDL_WINDOWEVENT_RESIZED:
					case SDL_WINDOWEVENT_EXPOSED:
					case SDL_WINDOWEVENT_SHOWN:
					case SDL_WINDOWEVENT_RESTORED:
					case SDL_WINDOWEVENT_FOCUS_GAINED:
						/*
						 * 画面の回転・復帰で描画面が作り直されると表示が消える。np2 は変化した部分しか
						 * 描かないため、静止画面 (DOS のプロンプト等) では黒いままになるので全体を描き直す。
						 */
						redraw_request();
						break;
				}
				break;

			case SDL_APP_DIDENTERBACKGROUND:
				/*
				 * バックグラウンドへ移った。Android はこの後プロセスを予告なく止めることがあり
				 * np2_main 終了時のレジューム保存は当てにできないので、ここで保存しておく。
				 * SDL はこのイベントをアプリが受け取るまでスレッドを止めない (SDL_androidevents.c) ので、
				 * ここでの保存は止められる前に必ず終わる。
				 *
				 * ディスクの書き込みはレジューム保存より先にファイルへ出す。レジュームにはイメージの
				 * 更新日時が記録されるので、後から書くと次回起動時に「ディスクが更新された」扱いになる。
				 * D88 のトラックバッファは次のアクセスか取り出しまで書き戻されず、HDD も FILE* の
				 * バッファに残っているので、ここで出してから SAF の fd を fsync する。
				 */
				s_background = TRUE;	/* ANDROID-BGSTOP: ここから表に戻るまで、ゲストを動かさない */
				fddd88_flush();
				sxsi_allflash();
				np2_saveresume();
				safio_syncall();
				syncimages();
				np2pgo_write();			/* ANDROID-PGO: 記録を取るビルドだけ */
				break;

			case SDL_APP_WILLENTERFOREGROUND:
			case SDL_APP_DIDENTERFOREGROUND:
				/* ANDROID-BGSTOP: 裏と表を素早く繰り返しても、SDL は裏のイベント 1 つごとに、後で必ず表のイベントを送る */
				s_background = FALSE;
				break;

			case SDL_QUIT:
				task_avail = FALSE;
				break;
		}
	}
}

BOOL taskmng_sleep(UINT32 tick) {

	UINT32	base;

	base = GETTICK();
	while((task_avail) && ((GETTICK() - base) < tick)) {
		taskmng_rol();
		SDL_Delay(1);
	}
	return(task_avail);
}

/*
 * ANDROID-WAIT: ゲストが時間より先に進んだときの待ち。
 * 前は 1ms 眠っては入力を見るのを繰り返していた (何もしていないとき 1 秒に約 700 回起きる)。
 * 今は、入力を見た後、次のこまの時刻まで (呼び出し側が ms で渡す) 1 回で眠る。
 * SDL の Android 版には入力が来るまで眠る仕組みが無いので、SDL のイベントの見張り
 * (SDL_AddEventWatch。イベントが積まれるたびに、積んだスレッドで呼ばれる) でセマフォを上げ、
 * キー・タッチ・マウス・np2bridge のイベントが来たらすぐ起きる。
 */
static int SDLCALL wake_watch(void *userdata, SDL_Event *e) {

	Uint32	t;

	/* 起こすのは、入力・アプリの状態・np2bridge のイベントだけ。SDL_PollEvent は呼ぶたびに
	   SDL_POLLSENTINEL を積むので、それで起こすと待ちがすぐ終わって空回りする (テストで確認) */
	t = e->type;
	if ((t >= SDL_QUIT && t <= 0x1ff) ||					/* 終了・アプリの状態 */
		(t >= SDL_WINDOWEVENT && t <= 0x7ff && t != SDL_POLLSENTINEL &&
		 (t < 0x600 || t >= SDL_FINGERDOWN)) ||			/* 窓・キー・マウス・タッチ (ジョイスティックなどは除く) */
		(t >= SDL_USEREVENT)) {								/* np2bridge */
		if (s_wakesem != NULL) {
			SDL_SemPost(s_wakesem);
		}
	}
	(void)userdata;
	return(1);
}

BOOL taskmng_wait(UINT32 ms) {

	if (s_wakesem == NULL) {
		s_wakesem = SDL_CreateSemaphore(0);
		if (s_wakesem != NULL) {
			SDL_AddEventWatch(wake_watch, NULL);
		}
	}
	taskmng_rol();
	if ((task_avail) && (ms != 0)) {
		if (s_wakesem != NULL) {
			SDL_SemWaitTimeout(s_wakesem, ms);
			while (SDL_SemTryWait(s_wakesem) == 0) {
				/* 溜まった分を捨てる (次の待ちがすぐ返らないように) */
			}
		}
		else {
			SDL_Delay(ms);
		}
	}
	return(task_avail);
}
