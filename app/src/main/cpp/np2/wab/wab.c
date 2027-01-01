/**
 * @file	wab.c
 * @brief	Window Accelerator Board Interface
 *
 * @author	$Author: SimK $
 */

/*
 * ANDROID-WAB: NP21/W の wab.c から、Android で使う部分だけを残した。
 * 外したもの: 別窓 (WndProc)・描画スレッド (ga_ThreadFunc とクリティカルセクション)・
 * Windows の HDC/HBITMAP・ini の読み書き・BMP 保存・NPDISP・GA-1280A。
 * 描画は同期 (エミュレーションのスレッドで scrndraw から呼ぶ) で、描画先は np2wabwnd.pBuffer。
 * 画面への表示はまだしない (98 の画面のまま)。
 */

#include "compiler.h"

#if defined(SUPPORT_WAB)

#include "pccore.h"
#include "iocore.h"
#include "soundmng.h"
#include "scrnmng.h"
#include "wab.h"
#if defined(SUPPORT_CL_GD5430)
#include "cirrus_vga_extern.h"
#endif

NP2WAB		np2wab = {0};
NP2WABWND	np2wabwnd = {0};

static int		ga_lastwabwidth = 640;
static int		ga_lastwabheight = 480;
static int		np2wab_forceupdateflag = 0;

/* ANDROID-WAB: ウィンドウアクセラレータを使う設定か (オフのときは I/O を attach せず、バッファも取らない) */
static int np2wab_isenabled(void)
{
#if defined(SUPPORT_CL_GD5430)
	return np2clvga.enabled ? 1 : 0;
#else
	return 0;
#endif
}

/* ANDROID-WAB: 描画先のバッファを width × height 以上にする。取れなければ 0 を返す */
static int np2wab_allocbuffer(int width, int height)
{
	UINT32 *buf;

	if (width > WAB_MAX_WIDTH) width = WAB_MAX_WIDTH;
	if (height > WAB_MAX_HEIGHT) height = WAB_MAX_HEIGHT;
	if (np2wabwnd.pBuffer && np2wabwnd.curWidth >= width && np2wabwnd.curHeight >= height) {
		return 1;
	}
	buf = (UINT32 *)calloc((size_t)width * height, sizeof(UINT32));
	if (buf == NULL) {
		return 0;
	}
	if (np2wabwnd.pBuffer) {
		free(np2wabwnd.pBuffer);
	}
	np2wabwnd.pBuffer = buf;
	np2wabwnd.curWidth = width;
	np2wabwnd.curHeight = height;
	return 1;
}

static void np2wab_freebuffer(void)
{
	if (np2wabwnd.pBuffer) {
		free(np2wabwnd.pBuffer);
		np2wabwnd.pBuffer = NULL;
	}
	np2wabwnd.curWidth = 0;
	np2wabwnd.curHeight = 0;
}

/**
 * 画面更新を要求
 */
void np2wab_forceupdate(void)
{
	np2wab_forceupdateflag = 1;
}

/**
 * 画面サイズ設定
 */
void np2wab_setScreenSize(int width, int height)
{
	int bufWidth, bufHeight;
	if (width < 32 || height < 32) {
		width = 640;
		height = 480;
	}
	// 統合モードならエミュレーション領域サイズを更新する
	// (ANDROID-WAB: 画面の大きさを Android の表示に伝えるのは、表示を入れるときにする)
	np2wab.wndWidth = ga_lastwabwidth = width;
	np2wab.wndHeight = ga_lastwabheight = height;

	// バッファサイズ変更が必要なら変更
	if (np2wab_isenabled()) {
		bufWidth = MAX(width, WAB_RESERVED_WIDTH);
		bufHeight = MAX(height, WAB_RESERVED_HEIGHT);
		np2wab_allocbuffer(bufWidth, bufHeight);
	}
	// とりあえずパレットは更新しておく
	np2wab.paletteChanged = 1;

	// 画面更新
	np2wab_forceupdateflag = 1;
}

/**
 * 画面サイズ設定マルチスレッド対応版
 * ANDROID-WAB: 描画スレッドは使わないので、そのまま np2wab_setScreenSize を呼ぶ
 */
void np2wab_setScreenSizeMT(int width, int height)
{
	np2wab_setScreenSize(width, height);
}

/**
 * ANDROID-ROWS: 描画関数が、pBuffer の変わった行を知らせる (NULL なら全部)
 */
void np2wab_setrows(const UINT8 *rows)
{
	np2wabwnd.rows = rows;
}

/**
 * 同期描画
 */
void np2wab_drawframe(void)
{
	NP2WAB_DrawFrame drawFrameFunc;

	if (!np2wabwnd.ready || (np2wab.relay & 0x3) == 0 || np2wabwnd.pBuffer == NULL) {
		return;
	}
	// ANDROID-WAB: 描き直しを頼まれていたら、変化が無くても全体を描かせる
	if (np2wab_forceupdateflag) {
		np2wab.paletteChanged = 1;
		np2wab_forceupdateflag = 0;
	}
	drawFrameFunc = np2wabwnd.drawframe;
	if (drawFrameFunc != NULL && drawFrameFunc()) {
		// ANDROID-WAB: 変わったときだけ画面に出す
		scrnmng_bltwab();
	}
}

/**
 * 画面出力リレー制御
 */
static void IOOUTCALL np2wab_ofac(UINT port, REG8 dat) {
	TRACEOUT(("WAB: out FACh set relay %04X d=%02X", port, dat));
	dat = dat & ~0xfc;
	if(np2wab.relaystateext != dat){
		np2wab.relaystateext = dat & 0x3;
		np2wab_setRelayState(np2wab.relaystateint|np2wab.relaystateext); // リレーはORで･･･（暫定やっつけ修正）
	}
	(void)port;
	(void)dat;
}
static REG8 IOINPCALL np2wab_ifac(UINT port) {
	(void)port;
	return 0xfc | np2wab.relaystateext;
}

// NP2起動時の処理
void np2wab_init(void)
{
	// ANDROID-WAB: 別窓やバッファはここでは作らない (バッファはオンのときに np2wab_bind で取る)
	np2wabwnd.multiwindow = 0;
	np2wabwnd.ready = 0;
	np2wabwnd.pBuffer = NULL;
	np2wabwnd.curWidth = 0;
	np2wabwnd.curHeight = 0;
	np2wabwnd.shown = 0;
}

// リセット時に呼ばれる
void np2wab_reset(const NP2CFG *pConfig)
{
	(void)pConfig;

	// 描画を停止して設定初期化
	np2wabwnd.ready = 0;
	np2wab.lastWidth = 0;
	np2wab.lastHeight = 0;
	np2wab.realWidth = 0;
	np2wab.realHeight = 0;
	np2wab.relaystateint = 0;
	np2wab.relaystateext = 0;
	np2wab_setRelayState(np2wab.relaystateint|np2wab.relaystateext);

	// 設定値更新とか
	np2wab.wndWidth = 640;
	np2wab.wndHeight = 480;
	np2wab.fps = 60;
	ga_lastwabwidth = 0;
	ga_lastwabheight = 0;

	// パレットを更新させる
	np2wab.paletteChanged = 1;
}

// リセット時に呼ばれる（iocore_attach～が使える）
void np2wab_bind(void)
{
	// ANDROID-WAB: オフのときは I/O を attach しない (今までと同じ動きにする)
	if (!np2wab_isenabled()) {
		np2wab_freebuffer();
		np2wabwnd.ready = 0;
		return;
	}

	// I/Oポートマッピング（FAChは内蔵リレー切り替え）
	iocore_attachout(0xfac, np2wab_ofac);
	iocore_attachinp(0xfac, np2wab_ifac);

	// 描画先のバッファ
	np2wab_allocbuffer(WAB_RESERVED_WIDTH, WAB_RESERVED_HEIGHT);

	// パレットを更新させる
	np2wab.paletteChanged = 1;

	// 描画再開
	np2wabwnd.ready = 1;
}
// NP2終了時の処理
void np2wab_shutdown(void)
{
	np2wabwnd.ready = 0;
	np2wab_freebuffer();
}

// 内蔵ディスプレイ切り替えリレー状態を設定する。stateのbit0は外部ｱｸｾﾗ(=1)/内蔵ｱｸｾﾗ(=0)切替、bit1は内蔵ｱｸｾﾗ(=1)/98ｸﾞﾗﾌ(=0)切替。他は0。
// 外部・内部の区別をしていないので事実上どちらかのビットが1ならアクセラレータ表示になる
void np2wab_setRelayState(REG8 state)
{
	// bit0,1が変化しているか確認
	if((np2wab.relay & 0x3) != (state & 0x3)){
		np2wab.relay = state & 0x3;
		if(state&0x3){
			// リレーがON
			// ANDROID-WAB: リレーの音は鳴らさない。表示を乗っ取るのは表示を入れるときにする
			np2wab_setScreenSize(ga_lastwabwidth, ga_lastwabheight);
		}else{
			// リレーがOFF
			np2wab.lastWidth = 0;
			np2wab.lastHeight = 0;
		}
	}
}

#endif	/* SUPPORT_WAB */
