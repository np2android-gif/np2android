/**
 * @file	wab.h
 * @brief	Window Accelerator Board Interface
 *
 * @author	$Author: SimK $
 */

/*
 * ANDROID-WAB: NP21/W の wab.h から、Android で使う部分だけを残した。
 * 別窓・描画スレッド・Windows の HWND/HDC/HBITMAP・ini の読み書き・BMP 保存は外した。
 * 描画先は np2wabwnd.pBuffer (32bit、curWidth × curHeight) にする。
 */

#pragma once

// 最低限確保する画面サイズ
#define WAB_RESERVED_WIDTH	640
#define WAB_RESERVED_HEIGHT	480
// 動的確保できる最大画面サイズ
// ANDROID-WAB: NP21/W は 4096×4096。PC-9821Xe10 内蔵 CL-GD5430 (VRAM 4MB) では 1280×1024 で足りる
#define WAB_MAX_WIDTH	1280
#define WAB_MAX_HEIGHT	1024

#ifdef __cplusplus
extern "C" {
#endif

typedef int(*NP2WAB_DrawFrame)(void);
typedef struct {
	REG8 relay; // 画面出力リレー状態（bit0=内蔵ウィンドウアクセラレータ, bit1=RGB INスルー, それ以外のビットはReserved。bit0,1が00で98グラフィック
	REG8 paletteChanged; // パレット要更新フラグ
	int realWidth; // 画面解像度(幅)
	int realHeight; // 画面解像度(高さ)
	int wndWidth; // 描画領域サイズ(幅)
	int wndHeight; // 描画領域サイズ(高さ)
	int fps; // リフレッシュレート（大体合わせてくれるかもしれない･･･けど現時点で何もしていない）
	int lastWidth; // 前回のウィンドウアクセラレータの横解像度（デバイス再作成判定用）
	int lastHeight; // 前回のウィンドウアクセラレータの横解像度（デバイス再作成判定用）

	int	relaystateint;
	int	relaystateext;

	int vramoffs;
} NP2WAB;

typedef struct {
	int multiwindow; // 別窓モード (ANDROID-WAB: 常に 0)
	int ready; // 0以外なら描いても良いよ
	UINT32 *pBuffer; // ANDROID-WAB: 描画先 (32bit、curWidth × curHeight)
	NP2WAB_DrawFrame drawframe; // 画面描画関数。pBuffer にアクセラレータ画面データを転送する。
	int curWidth; // 実際に確保済み領域サイズ(幅)
	int curHeight; // 実際に確保済み領域サイズ(高さ)
	int shown; // ANDROID-WAB: 画面にアクセラレータの画面を出しているか (scrnmng が書く)
	const UINT8 *rows; // ANDROID-ROWS: 変わった行 (1 行 1 バイト)。NULL なら全部
} NP2WABWND;

void np2wab_init(void);
void np2wab_reset(const NP2CFG *pConfig);
void np2wab_bind(void);
void np2wab_drawframe(void);
void np2wab_setrows(const UINT8 *rows);	/* ANDROID-ROWS */
void np2wab_shutdown(void);

void np2wab_setRelayState(REG8 state);
void np2wab_setScreenSize(int width, int height);
void np2wab_setScreenSizeMT(int width, int height);

void np2wab_forceupdate(void);

extern NP2WAB		np2wab;
extern NP2WABWND	np2wabwnd;

#ifdef __cplusplus
}
#endif
