#include	"compiler.h"
// #include	<sys/time.h>
// #include	<signal.h>
// #include	<unistd.h>
#include	"scrnmng.h"
#include	"scrndraw.h"
#include	"vramhdl.h"
#include	"menubase.h"
#include	<android/log.h>		/* ANDROID-SCRN */
#if defined(SUPPORT_WAB)
#include	"pccore.h"
#include	"wab/wab.h"			/* ANDROID-WAB */
#endif

static SDL_Window *s_sdlWindow;
static SDL_Renderer *s_renderer;
static SDL_Texture *s_texture;
static SDL_Surface *s_surface;

typedef struct {
	BOOL		enable;
	int			width;
	int			height;
	int			bpp;
	SDL_Surface	*surface;
	VRAMHDL		vram;
} SCRNMNG;

typedef struct {
	int		width;
	int		height;
} SCRNSTAT;

static const char app_name[] = "Neko Project II";

static	SCRNMNG		scrnmng;
static	SCRNSTAT	scrnstat;
static	SCRNSURF	scrnsurf;

/*
 * ANDROID-SCRN: 描画面は 640x480 で作り、画面に出す高さ (s_disph) はゲストが使う高さに合わせて
 * 400 か 480 にする。ゲストが 400 ラインより多く描くとき (Windows 2000 のセットアップなどの
 * 640x480) だけ 480 にし、それ以外は今までどおり 640x400 を出す。高さは xnp2 本体の
 * dispsync.c が scrnmng_setheight() で知らせる (dsync.scrnymax)。
 */
static	int			s_disph = 400;
static	int			s_logh = 400;		/* SDL の論理サイズの高さ (400 か 480) */
static	int			s_outw = 0;			/* ANDROID-SCRN: 論理サイズを決めたときの描く先の幅と高さ */
static	int			s_outh = 0;
static	int			s_logw = 640;		/* ANDROID-WAB: SDL の論理サイズの幅 */

#if defined(SUPPORT_WAB)
/*
 * ANDROID-WAB: ウィンドウアクセラレータの画面は、98 の画面 (s_texture、640x480) とは別のテクスチャに
 * その解像度 (640x480 から 1280x1024) で置き、出している間は論理サイズもその解像度にする。
 * 描くのも出すのも SDL_main のスレッド (エミュレーションと同じ) なので、作り直しはここで行う。
 */
static	SDL_Texture	*s_wabtex;
static	int			s_wabtexw;			/* テクスチャの大きさ */
static	int			s_wabtexh;
static	int			s_wabw;				/* 出している絵の大きさ */
static	int			s_wabh;

static void wab_shrinktovram(void);

/* アクセラレータの画面を出しているか (メニューを開いている間は 98 の描画面に縮めて出す) */
static BOOL wab_showing(void) {

	return((np2wabwnd.shown) && (s_wabtex != NULL) && (menuvram == NULL));
}
#endif

typedef struct {
	int		xalign;
	int		yalign;
	int		width;
	int		height;
	int		srcpos;
	int		dstpos;
} DRAWRECT;

static BRESULT calcdrawrect(SDL_Surface *surface,
								DRAWRECT *dr, VRAMHDL s, const RECT_T *rt) {

	int		pos;

	dr->xalign = surface->format->BytesPerPixel;
	dr->yalign = surface->pitch;
	dr->srcpos = 0;
	dr->dstpos = 0;
	dr->width = min(scrnmng.width, s->width);
	dr->height = min(scrnmng.height, s->height);
	if (rt) {
		pos = max(rt->left, 0);
		dr->srcpos += pos;
		dr->dstpos += pos * dr->xalign;
		dr->width = min(rt->right, dr->width) - pos;

		pos = max(rt->top, 0);
		dr->srcpos += pos * s->width;
		dr->dstpos += pos * dr->yalign;
		dr->height = min(rt->bottom, dr->height) - pos;
	}
	if ((dr->width <= 0) || (dr->height <= 0)) {
		return(FAILURE);
	}
	return(SUCCESS);
}


void scrnmng_initialize(void) {

	scrnstat.width = 640;
	scrnstat.height = 400;
}

BRESULT scrnmng_create(int width, int height) {

	SDL_Surface		*surface;
	SDL_PixelFormat	*fmt;
	BOOL			r;

	if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
		fprintf(stderr, "Error: SDL_Init: %s\n", SDL_GetError());
		return(FAILURE);
	}
	/*
	 * Android: 全画面のウィンドウとして作る。0 (全画面でない) だと SDL の Java 側が
	 * FLAG_FORCE_NOT_FULLSCREEN を付け、Android 10 以前ではアプリ側でシステムバーを隠しても
	 * ステータスバーが表示されたままになり、エミュレータ画面の上端と重なっていた
	 * (Android 11 以降はこのフラグが無視されるので問題が出ない)。
	 * Android では画面モードの切り替えは起きず、描画面の大きさも変わらない。
	 */
	s_sdlWindow = SDL_CreateWindow(app_name, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, width, height, SDL_WINDOW_FULLSCREEN_DESKTOP);
	s_renderer = SDL_CreateRenderer(s_sdlWindow, -1, 0);
	SDL_RenderSetLogicalSize(s_renderer, width, s_logh);	/* ANDROID-SCRN: 表示は 400 ラインから */
#if defined(SCREEN_BPP) && (SCREEN_BPP == 32)
	/*
	 * Android: GLES2 レンダラーは RGB565 テクスチャを持てず、SDL_UpdateTexture のたびに CPU で
	 * 32bit へ変換していた (Blit_RGB565_32、CPU 時間の約 4%)。np2 の RGB32 (メモリ上 B,G,R,X) と
	 * 同じ SDL_PIXELFORMAT_RGB888 で描けば変換なしで転送できる。
	 */
	s_texture = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, width, height);
	s_surface = SDL_CreateRGBSurface(SDL_SWSURFACE, width, height, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0);
#else
	s_texture = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, width, height);
	s_surface = SDL_CreateRGBSurface(SDL_SWSURFACE, width, height, 16, 0xf800, 0x07e0, 0x001f, 0);
#endif

	surface = s_surface;
	r = FALSE;
	fmt = surface->format;
#if defined(SUPPORT_8BPP)
	if (fmt->BitsPerPixel == 8) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_16BPP)
	if ((fmt->BitsPerPixel == 16) && (fmt->Rmask == 0xf800) &&
		(fmt->Gmask == 0x07e0) && (fmt->Bmask == 0x001f)) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_24BPP)
	if (fmt->BitsPerPixel == 24) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_32BPP)
	if (fmt->BitsPerPixel == 32) {
		r = TRUE;
	}
#endif
#if defined(SCREEN_BPP)
	if (fmt->BitsPerPixel != SCREEN_BPP) {
		r = FALSE;
	}
#endif
	if (r) {
		scrnmng.enable = TRUE;
		scrnmng.width = width;
		scrnmng.height = height;
		scrnmng.bpp = fmt->BitsPerPixel;
		return(SUCCESS);
	}
	else {
		fprintf(stderr, "Error: Bad screen mode");
		return(FAILURE);
	}
}

void scrnmng_destroy(void) {

	scrnmng.enable = FALSE;
}

RGB16 scrnmng_makepal16(RGB32 pal32) {

	RGB16	ret;

	ret = (pal32.p.r & 0xf8) << 8;
#if defined(SIZE_QVGA)
	ret += (pal32.p.g & 0xfc) << (3 + 16);
#else
	ret += (pal32.p.g & 0xfc) << 3;
#endif
	ret += pal32.p.b >> 3;
	return(ret);
}

void scrnmng_setwidth(int posx, int width) {

	scrnstat.width = width;
}

void scrnmng_setheight(int posy, int height) {

	scrnstat.height = height;
}

/* ANDROID-SCRN: 画面に出している高さ (400 か 480)。タッチの移動量の換算 (port/taskmng.c) に使う */
int scrnmng_getdispheight(void) {

#if defined(SUPPORT_WAB)
	if (wab_showing()) {
		return(s_wabh);		/* ANDROID-WAB */
	}
#endif
	return(s_disph);
}

/* ANDROID-WAB: 画面に出している幅 (98 の画面は 640、アクセラレータの画面はその解像度) */
int scrnmng_getdispwidth(void) {

#if defined(SUPPORT_WAB)
	if (wab_showing()) {
		return(s_wabw);
	}
#endif
	return(scrnmng.width);
}

/* ANDROID-SCRN: 描画面のうち、ゲストが使う高さの分だけを画面に出す。メニューを開いている間は
   メニューを作ったときの高さのまま変えない。
   ウィンドウが 640x480 の比より縦長のとき (縦画面。Kotlin 側が枠を 4:3 にする) は、論理サイズを
   常に 640x480 にして絵を上に寄せる。640x400 のときは下に 80 ライン分の黒い帯が出るが、絵の大きさと
   上端は 640x480 のときと変わらない。横長のとき (横画面) は論理サイズを表示する高さに合わせ、
   高さいっぱいに出す */
static void present(void) {

	SDL_Rect	rect;
	SDL_Texture	*tex;
	int			h;
	int			ww;
	int			wh;
	int			srcw;
	int			srch;
	int			logw;
	int			logh;

	tex = s_texture;
	srcw = scrnmng.width;
#if defined(SUPPORT_WAB)
	if (wab_showing()) {
		/* ANDROID-WAB: アクセラレータの画面をその解像度のまま出す */
		tex = s_wabtex;
		srcw = s_wabw;
		srch = s_wabh;
	}
	else
#endif
	{
		if (menuvram == NULL) {
			h = (scrnstat.height > 400) ? 480 : 400;
			if (h != s_disph) {
				s_disph = h;
			}
		}
		srch = s_disph;
	}
	ww = 0;
	wh = 0;
	SDL_GetRendererOutputSize(s_renderer, &ww, &wh);
	/* ANDROID-WAB: 縦長の窓では、論理サイズの高さを幅の 3/4 以上にして絵を上に寄せる
	   (98 の画面では今までどおり 640x480) */
	logw = srcw;
	logh = srch;
	if ((ww > 0) && (wh * 4 >= ww * 3) && (logh < (srcw * 3 / 4))) {
		logh = srcw * 3 / 4;
	}
	/* ANDROID-SCRN: 描く先の大きさが変わったときも設定し直す。起動の直後は窓が一度縦いっぱい
	   (キーボードの分を引く前) で作られてから縮む。その知らせを SDL が取りこぼすと、絵が縦いっぱいの
	   窓の真ん中に置かれたまま残り、下にずれる */
	if ((logw != s_logw) || (logh != s_logh) || (ww != s_outw) || (wh != s_outh)) {
		if ((ww != s_outw) || (wh != s_outh) || (logw != s_logw)) {
			__android_log_print(ANDROID_LOG_INFO, "NP2SCRN", "output %dx%d -> %dx%d, logical %dx%d",
								s_outw, s_outh, ww, wh, logw, logh);
		}
		s_logw = logw;
		s_logh = logh;
		s_outw = ww;
		s_outh = wh;
		SDL_RenderSetLogicalSize(s_renderer, logw, logh);
	}
	rect.x = 0;
	rect.y = 0;
	rect.w = srcw;
	rect.h = srch;
	SDL_RenderClear(s_renderer);
	SDL_RenderCopy(s_renderer, tex, &rect, &rect);
	SDL_RenderPresent(s_renderer);
}

const SCRNSURF *scrnmng_surflock(void) {

	SDL_Surface	*surface;

	if (scrnmng.vram == NULL) {
		surface = s_surface;
		if (surface == NULL) {
			return(NULL);
		}
		SDL_LockSurface(surface);
		scrnmng.surface = surface;
		scrnsurf.ptr = (UINT8 *)surface->pixels;
		scrnsurf.xalign = surface->format->BytesPerPixel;
		scrnsurf.yalign = surface->pitch;
		scrnsurf.bpp = surface->format->BitsPerPixel;
	}
	else {
		scrnsurf.ptr = scrnmng.vram->ptr;
		scrnsurf.xalign = scrnmng.vram->xalign;
		scrnsurf.yalign = scrnmng.vram->yalign;
		scrnsurf.bpp = scrnmng.vram->bpp;
	}
	scrnsurf.width = min(scrnstat.width, 640);
	scrnsurf.height = min(scrnstat.height, 480);		/* ANDROID-SCRN */
	/* ANDROID-SCRN: メニューを開いている間は、メニューを開いたときの大きさで作った scrnmng.vram に描く。
	   その間にゲストが 400 ラインから 480 ラインに変わっても (Windows 2000 の起動など)、vram の外に
	   書かないよう vram の大きさで切る。閉じたときに scrnmng_leavemenu で全体を描き直す */
	if (scrnmng.vram != NULL) {
		scrnsurf.width = min(scrnsurf.width, scrnmng.vram->width);
		scrnsurf.height = min(scrnsurf.height, scrnmng.vram->height);
	}
	scrnsurf.extend = 0;
	return(&scrnsurf);
}

static void draw_onmenu(void) {

	RECT_T		rt;
	SDL_Surface	*surface;
	DRAWRECT	dr;
const UINT8		*p;
	UINT8		*q;
const UINT8		*a;
	int			salign;
	int			dalign;
	int			x;

	rt.left = 0;
	rt.top = 0;
	rt.right = min(scrnstat.width, 640);
	rt.bottom = s_disph;		/* ANDROID-SCRN */
#if defined(SIZE_QVGA)
	rt.right >>= 1;
	rt.bottom >>= 1;
#endif

	surface = s_surface;
	if (surface == NULL) {
		return;
	}
	SDL_LockSurface(surface);
	if (calcdrawrect(surface, &dr, menuvram, &rt) == SUCCESS) {
		switch(scrnmng.bpp) {
#if defined(SUPPORT_16BPP)
			case 16:
				p = scrnmng.vram->ptr + (dr.srcpos * 2);
				q = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							*(UINT16 *)q = *(UINT16 *)(p + (x * 2));
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 2;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_24BPP)
			case 24:
				p = scrnmng.vram->ptr + (dr.srcpos * 3);
				q = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							q[0] = p[x*3+0];
							q[1] = p[x*3+1];
							q[2] = p[x*3+2];
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 3;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_32BPP)
			case 32:
				p = scrnmng.vram->ptr + (dr.srcpos * 4);
				q = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							*(UINT32 *)q = *(UINT32 *)(p + (x * 4));
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 4;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
		}
	}
	SDL_UnlockSurface(surface);

	SDL_UpdateTexture(s_texture, NULL, surface->pixels, surface->pitch);
	present();		/* ANDROID-SCRN */
}

void scrnmng_surfunlock(const SCRNSURF *surf) {

	SDL_Surface	*surface;

	if (surf) {
		if (scrnmng.vram == NULL) {
			if (scrnmng.surface != NULL) {
				surface = scrnmng.surface;
				scrnmng.surface = NULL;
				SDL_UnlockSurface(surface);

				SDL_UpdateTexture(s_texture, NULL, surface->pixels, surface->pitch);
				present();		/* ANDROID-SCRN */
			}
		}
		else {
			if (menuvram) {
				draw_onmenu();
			}
		}
	}
}


// ----

BRESULT scrnmng_entermenu(SCRNMENU *smenu) {

	if (smenu == NULL) {
		goto smem_err;
	}
	vram_destroy(scrnmng.vram);
#if defined(SUPPORT_WAB)
	if (np2wabwnd.shown) {
		s_disph = 480;		/* ANDROID-WAB: メニューの下はアクセラレータの画面を 640x480 に縮めて出す */
	}
#endif
	scrnmng.vram = vram_create(scrnmng.width, s_disph, FALSE,	/* ANDROID-SCRN */
																scrnmng.bpp);
	if (scrnmng.vram == NULL) {
		goto smem_err;
	}
#if defined(SUPPORT_WAB)
	if (np2wabwnd.shown) {
		wab_shrinktovram();
	}
	else
#endif
	scrndraw_redraw();
	smenu->width = scrnmng.width;
	smenu->height = s_disph;		/* ANDROID-SCRN */
	smenu->bpp = (scrnmng.bpp == 32)?24:scrnmng.bpp;
	return(SUCCESS);

smem_err:
	return(FAILURE);
}

void scrnmng_leavemenu(void) {

	VRAM_RELEASE(scrnmng.vram);
	/* ANDROID-SCRN: メニューの間に描かなかった部分 (高さが 480 に変わったときの下の 80 ライン) が
	   残らないよう、今の高さで全体を描き直す。終了の処理 (scrnmng_destroy の後) では描かない
	   (ANDROID-WAB: アクセラレータの画面のときは、その画面を描き直して出す) */
	if (scrnmng.enable) {
		scrndraw_redraw();
	}
}

#if defined(SUPPORT_WAB)
/* ANDROID-ROWS: np2wabwnd.pBuffer の変わった行 (rows が NULL なら全部) をテクスチャに送る。
   近いかたまりはまとめ、SDL_UpdateTexture は 1 画面で WAB_MAXBANDS 回まで */
#define	WAB_BANDGAP		32
#define	WAB_MAXBANDS	4

static BOOL	s_wabstale;			/* 送れなかった行がある。次は全部送る */

static void wab_upload(int w, int h, const UINT8 *rows) {

	SDL_Rect	r;
	int			n;
	int			y;
	int			top;
	int			end;

	if (rows == NULL) {
		SDL_UpdateTexture(s_wabtex, NULL, np2wabwnd.pBuffer, w * 4);
		return;
	}
	n = 0;
	y = 0;
	while ((y < h) && (!rows[y])) {
		y++;
	}
	while (y < h) {
		top = y;
		end = y + 1;
		for (y++; (y < h) && ((n == WAB_MAXBANDS - 1) || (y - end < WAB_BANDGAP)); y++) {
			if (rows[y]) {
				end = y + 1;
			}
		}
		r.x = 0;
		r.y = top;
		r.w = w;
		r.h = end - top;
		SDL_UpdateTexture(s_wabtex, &r, np2wabwnd.pBuffer + ((size_t)top * w), w * 4);
		n++;
		while ((y < h) && (!rows[y])) {
			y++;
		}
	}
}

/* ANDROID-WAB: アクセラレータの画面が変わったとき (wab/wab.c の np2wab_drawframe から) に、
   np2wabwnd.pBuffer をテクスチャに送って出す。メニューを開いている間は送るだけにする */
void scrnmng_bltwab(void) {

const UINT8	*rows;
	int		w;
	int		h;

	w = np2wab.realWidth;
	h = np2wab.realHeight;
	if ((!scrnmng.enable) || (s_renderer == NULL) || (np2wabwnd.pBuffer == NULL) ||
		(w <= 0) || (h <= 0) || (w > np2wabwnd.curWidth) || (h > np2wabwnd.curHeight)) {
		s_wabstale = 1;
		return;
	}
	rows = np2wabwnd.rows;
	if (s_wabstale) {
		s_wabstale = 0;
		rows = NULL;
	}
	if ((s_wabtex == NULL) || (w != s_wabtexw) || (h != s_wabtexh)) {
		if (s_wabtex != NULL) {
			SDL_DestroyTexture(s_wabtex);
		}
		s_wabtex = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, w, h);
		__android_log_print(ANDROID_LOG_INFO, "NP2SCRN", "wab texture %dx%d%s", w, h,
							(s_wabtex != NULL) ? "" : " failed");
		if (s_wabtex == NULL) {
			s_wabtexw = 0;
			s_wabtexh = 0;
			return;
		}
		rows = NULL;
		/* ANDROID-WAB: 800x600 や 1024x768 を画面の枠に合わせると倍率が整数にならず、最近傍では
		   線の太さがそろわない。アクセラレータの画面だけ線形で拡大縮小する */
		SDL_SetTextureScaleMode(s_wabtex, SDL_ScaleModeLinear);
		s_wabtexw = w;
		s_wabtexh = h;
	}
	wab_upload(w, h, rows);
	s_wabw = w;
	s_wabh = h;
	np2wabwnd.shown = 1;
	if (menuvram == NULL) {
		present();
	}
}

/* ANDROID-WAB: リレーが 98 の画面に戻ったとき (vram/scrndraw.c から)。この後 98 の画面を全部描き直す */
void scrnmng_leavewab(void) {

	np2wabwnd.shown = 0;
	if (s_wabtex != NULL) {
		SDL_DestroyTexture(s_wabtex);
		s_wabtex = NULL;
	}
	s_wabtexw = 0;
	s_wabtexh = 0;
	/* メニューを開いている間なら、メニューの下に出していた縮めた絵を消す */
	if (scrnmng.vram != NULL) {
		ZeroMemory(scrnmng.vram->ptr, scrnmng.vram->scrnsize * scrnmng.vram->xalign);
	}
}

/* ANDROID-WAB: メニューを開くとき、アクセラレータの画面を scrnmng.vram (640x480) に縮めて写す。
   メニューの外側は描画面 (s_surface) に残っている絵がそのまま出るので、描画面にも写す。
   800x600 や 1024x768 の文字がつぶれないよう、縮めた 1 画素に入る元の画素の色を平均する */
static void wab_shrinktovram(void) {

	VRAMHDL		vram;
	SDL_Surface	*surface;
const UINT32	*src;
	UINT8		*dst;
	UINT32		c;
	UINT32		r;
	UINT32		g;
	UINT32		b;
	UINT32		n;
	int			x;
	int			y;
	int			sx;
	int			sy;
	int			sx0;
	int			sx1;
	int			sy0;
	int			sy1;

	vram = scrnmng.vram;
	surface = s_surface;
	if ((vram == NULL) || (vram->bpp != 32) || (np2wabwnd.pBuffer == NULL) ||
		(s_wabw <= 0) || (s_wabh <= 0)) {
		return;
	}
	for (y = 0; y < vram->height; y++) {
		sy0 = y * s_wabh / vram->height;
		sy1 = (y + 1) * s_wabh / vram->height;
		if (sy1 <= sy0) {
			sy1 = sy0 + 1;
		}
		dst = vram->ptr + (y * vram->yalign);
		for (x = 0; x < vram->width; x++) {
			sx0 = x * s_wabw / vram->width;
			sx1 = (x + 1) * s_wabw / vram->width;
			if (sx1 <= sx0) {
				sx1 = sx0 + 1;
			}
			r = 0;
			g = 0;
			b = 0;
			for (sy = sy0; sy < sy1; sy++) {
				src = np2wabwnd.pBuffer + (sy * s_wabw);
				for (sx = sx0; sx < sx1; sx++) {
					c = src[sx];
					r += (c >> 16) & 0xff;
					g += (c >> 8) & 0xff;
					b += c & 0xff;
				}
			}
			n = (UINT32)((sx1 - sx0) * (sy1 - sy0));
			*(UINT32 *)(dst + (x * 4)) = ((r / n) << 16) | ((g / n) << 8) | (b / n);
		}
	}
	if ((surface != NULL) && (surface->format->BitsPerPixel == 32)) {
		SDL_LockSurface(surface);
		for (y = 0; (y < vram->height) && (y < surface->h); y++) {
			CopyMemory((UINT8 *)surface->pixels + (y * surface->pitch),
						vram->ptr + (y * vram->yalign), min(vram->width, surface->w) * 4);
		}
		SDL_UnlockSurface(surface);
		SDL_UpdateTexture(s_texture, NULL, surface->pixels, surface->pitch);
	}
}
#endif

void scrnmng_menudraw(const RECT_T *rct) {

	SDL_Surface	*surface;
	DRAWRECT	dr;
const UINT8		*p;
const UINT8		*q;
	UINT8		*r;
	UINT8		*a;
	int			salign;
	int			dalign;
	int			x;

	if ((!scrnmng.enable) && (menuvram == NULL)) {
		return;
	}
	surface = s_surface;
	if (surface == NULL) {
		return;
	}
	SDL_LockSurface(surface);
	if (calcdrawrect(surface, &dr, menuvram, rct) == SUCCESS) {
		switch(scrnmng.bpp) {
#if defined(SUPPORT_16BPP)
			case 16:
				p = scrnmng.vram->ptr + (dr.srcpos * 2);
				q = menuvram->ptr + (dr.srcpos * 2);
				r = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								*(UINT16 *)r = *(UINT16 *)(q + (x * 2));
							}
							else {
								a[x] = 0;
								*(UINT16 *)r = *(UINT16 *)(p + (x * 2));
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 2;
					q += salign * 2;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_24BPP)
			case 24:
				p = scrnmng.vram->ptr + (dr.srcpos * 3);
				q = menuvram->ptr + (dr.srcpos * 3);
				r = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								r[RGB24_B] = q[x*3+0];
								r[RGB24_G] = q[x*3+1];
								r[RGB24_R] = q[x*3+2];
							}
							else {
								a[x] = 0;
								r[0] = p[x*3+0];
								r[1] = p[x*3+1];
								r[2] = p[x*3+2];
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 3;
					q += salign * 3;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_32BPP)
			case 32:
				p = scrnmng.vram->ptr + (dr.srcpos * 4);
				q = menuvram->ptr + (dr.srcpos * 3);
				r = (UINT8 *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								((RGB32 *)r)->p.b = q[x*3+0];
								((RGB32 *)r)->p.g = q[x*3+1];
								((RGB32 *)r)->p.r = q[x*3+2];
							//	((RGB32 *)r)->p.e = 0;
							}
							else {
								a[x] = 0;
								*(UINT32 *)r = *(UINT32 *)(p + (x * 4));
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 4;
					q += salign * 3;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
		}
	}
	SDL_UnlockSurface(surface);

	SDL_UpdateTexture(s_texture, NULL, surface->pixels, surface->pitch);
	present();		/* ANDROID-SCRN */
}

