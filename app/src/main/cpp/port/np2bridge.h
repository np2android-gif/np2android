/**
 * @file	np2bridge.h
 * @brief	Kotlin (UI スレッド) → エミュレータスレッドのコマンド橋渡し
 *
 * JNI 関数は SDL_PushEvent で SDL_USEREVENT を積むだけで、エミュレータの状態には
 * 一切触れない。実際の処理は taskmng_rol() から np2bridge_handle() で行う。
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum {
	NP2CMD_KEYDOWN = 1,		/* data1 = PC-98 キーコード (0x00-0x7f) */
	NP2CMD_KEYUP,
	NP2CMD_KEYALLRELEASE,
	NP2CMD_MOUSEMOVE,		/* data1/data2 = (intptr_t) dx, dy  PC-98 画素単位 */
	NP2CMD_MOUSEBUTTON,		/* data1 = button, data2 = down(0/1) */
	NP2CMD_SETFDD,			/* data1 = drive, data2 = char* path (NULL で取り出し) */
	NP2CMD_SETHDD,			/* data1 = sxsi drive, data2 = char* path (NULL で取り出し) */
	NP2CMD_MENU,			/* np2 内蔵メニューの開閉 */
	NP2CMD_RESET,
	NP2CMD_STATESAVE,		/* data1 = slot */
	NP2CMD_STATELOAD,		/* data1 = slot */
	NP2CMD_EXIT,
	NP2CMD_REDRAW,			/* 描画面が作り直されたので全体を描き直す */
	NP2CMD_SETCD,			/* data2 = char* path (NULL で取り出し)。CD-ROM (IDE セカンダリ・マスター) */
	NP2CMD_SETHOSTDRV,		/* ホストドライブの設定 (setHostDrv で保存した値) を反映する */
	NP2CMD_SETSYSIOMSK,		/* I/O ポートの見分け方 (setSysIoMask で保存した値) を np2cfg に反映する */
	NP2CMD_SETMACHINE,		/* ANDROID-CFG: data1 = 拡張メモリ (MB)、data2 = CPU 倍率。np2cfg に入れて np2.cfg を書く */
	NP2CMD_SETSOUND,		/* ANDROID-SNDCFG: data1 = ボード | 86 の設定 << 8 | 26K の設定 << 16、data2 = 遅れ (ms)。リセットで反映される */
	NP2CMD_SETSOUNDVOL,		/* ANDROID-SNDCFG: data1 = FM | SSG << 8 | ADPCM << 16 | PCM << 24、data2 = リズム | BEEP << 8。すぐ反映される */
	NP2CMD_SETSCREEN,		/* ANDROID-WAB: data1 = ウィンドウアクセラレータを使うか (0/1)。np2cfg に入れて np2.cfg を書く。リセットで反映される */
	NP2CMD_SETLAN,			/* ANDROID-LAN: data1 = LAN (LGY-98) を使うか (0/1)、data2 = IRQ (3・5・6・12)。np2cfg に入れて np2.cfg を書く。リセットで反映される */
	NP2CMD_SETCDPOS,		/* ANDROID-CDPOS: data1 = CD-ROM をプライマリ・スレーブに置くか (0/1)。np2cfg に入れて np2.cfg を書く。リセットで反映される */
	NP2CMD_SETCPU			/* ANDROID-CPU586: data1 = 586 と名乗るか (0/1)。np2cfg に入れて np2.cfg を書く。リセットで反映される */
};

/**
 * ANDROID-IO: Kotlin から setSysIoMask で渡された設定を np2cfg.sysiomsk に反映する。
 * 反映されるのは次に I/O の表を作るとき (リセット・ステートロード)。
 * 起動時 (initload の後) と NP2CMD_SETSYSIOMSK で、エミュレータスレッドから呼ぶ
 */
void np2bridge_sysiomsk(void);

/**
 * ANDROID-FONT: Kotlin から字の形 (DotGothic16 の字) をもらい、_MALLOC したバイト列を返す
 * (形は androidfont.c)。描けなかったときは NULL。エミュレータスレッドから呼ぶ
 */
UINT8 *np2bridge_renderfont(UINT *size);

/**
 * ANDROID-HOSTDRV: Kotlin から setHostDrv で渡された設定を np2cfg.hdrvroot / hdrvacc に反映する。
 * 有効なら <作業フォルダ>/HOSTDRV/ を作ってルートにする。無効ならルートを空にし、マウント中なら外す。
 * 起動時 (initload の後) と NP2CMD_SETHOSTDRV で、エミュレータスレッドから呼ぶ
 */
void np2bridge_hostdrv(void);

/** 一定時間、画面全体を描き直し続ける (port/taskmng.c) */
void taskmng_requestredraw(void);

/** taskmng_rol() から呼ぶ。処理したら TRUE */
BOOL np2bridge_handle(const SDL_Event *e);

/** np2_main 終了後に呼ぶ。ユーザー操作による終了なら Kotlin に通知する */
void np2bridge_onexit(void);

/** SAF で開いたイメージへの書き込みが失敗したことを Kotlin に通知する (エミュレータスレッドから呼ぶ) */
void np2bridge_diskerror(const char *path);

/**
 * ANDROID-CPU: CPU が止まる例外 (トリプルフォルトなど、ia32_panic) でリセットしたことを Kotlin に
 * 通知する。レジスタは ia32_panic の msgbox で logcat に出ている。エミュレータスレッドから呼ぶ
 */
void np2bridge_cpureset(void);

/**
 * ANDROID-KBD: 起動処理 (リセットとレジュームの読み込み) が終わったことを Kotlin に通知する。
 * ソフトキーの CAPS・カナの表示をエミュレータのロック状態に合わせてもらう。エミュレータスレッドから呼ぶ
 */
void np2bridge_startupdone(void);

/**
 * ANDROID-KBD: メカニカル SHIFT・CTRL・GRPH の有効・無効と、SHIFT・CTRL・GRPH が押されているかを前と比べ、
 * 変わったら Kotlin に知らせる (ソフトキーの色と刻印の明るい文字に使う)。エミュレータのループから 1 こまに 1 回呼ぶ
 */
void np2bridge_keycheck(void);

/**
 * FDD の挿入 (diskdrv_readyfddex) の結果を Kotlin に通知する (エミュレータスレッドから呼ぶ)。
 * 形式やサイズが合わないイメージは np2 がマウントを拒否するので、失敗を表示できるようにする。
 */
void np2bridge_fddresult(REG8 drv, const char *path, BOOL success);

/** リセット時に、設定されているのに開けなかった HDD を Kotlin に通知する (エミュレータスレッドから呼ぶ) */
void np2bridge_hddfailed(REG8 drv, const char *path);

/**
 * 起動時 (pccore_reset の後、レジュームの前) に呼ぶ。Kotlin が前回の CD-ROM のパスを
 * 渡していれば挿入する (CD のパスは np2.cfg に保存されないため)。エミュレータスレッドから呼ぶ
 */
void np2bridge_startupcd(void);

/**
 * 起動時のレジューム ([path] のステート)。セーブ時とディスクが違えば Kotlin のダイアログで確認し、
 * 答えが来るまで待つ。ロードしたら np2.cfg の HDD を実際に開いたものに合わせる。
 * エミュレータスレッドから呼ぶ。終了を選ばれたら TRUE
 */
BOOL np2bridge_resume(const char *path);

/**
 * ANDROID-HALT: ゲストが止まった (割り込みを止めた HLT が 2 秒続いた) かを確認し、止まったら Kotlin に
 * 確認の画面を出してもらう。エミュレータのループから 1 こまに 1 回呼ぶ
 */
void np2bridge_haltcheck(void);

/** ANDROID-HALT: ゲストが止まったと見分けているとき TRUE。このときレジュームは書かない */
BOOL np2bridge_halted(void);

/** taskmng_exit() (メニューの終了) で止めたとき TRUE */
extern BOOL taskmng_userexit;

/** タッチ操作の移動倍率 (Kotlin から設定) */
extern float np2bridge_mousespeed;

/**
 * ANDROID-MOUSE: 「ダブルタップ＆ドラッグ」を使うか (Kotlin から設定。既定は使う)。
 * 使うときは 1 回のタップのクリックを DOUBLETAP_GAP 待ってから送る。使わないときは待たずに送る
 */
extern volatile int np2bridge_tapdrag;

#ifdef __cplusplus
}
#endif
