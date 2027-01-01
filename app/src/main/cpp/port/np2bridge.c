/**
 * @file	np2bridge.c
 * @brief	Kotlin (jp.sawada.np2android.Np2Native) との JNI 境界
 */

#include "compiler.h"
#include <jni.h>
#include <android/log.h>
#include "np2bridge.h"
#include "dosio.h"
#include "mousemng.h"
#include "keystat.h"
#include "pccore.h"
#include "statsave.h"
#include "safesave.h"
#include "fdd/diskdrv.h"
#include "vramhdl.h"
#include "menubase.h"
#include "sysmenu.h"
#include "taskmng.h"
#include "android_safio.h"
#include "sysmng.h"
#include "cpucore.h"
#include "iocore.h"					/* ANDROID-PCI */
#include "np2.h"

#include "fdd/fddfile.h"
#include "diskimage/fd/fdd_d88.h"
#include "fdd/sxsi.h"
#include "cbus/ideio.h"				/* ANDROID-CDPOS */
#include "fdd/newdisk.h"
#include "hostdrv.h"
#if defined(SUPPORT_HOSTDRVNT)
#include "hostdrvnt.h"
#endif
#include "sound.h"
#include "beep.h"
#include "fmboard.h"
#if defined(SUPPORT_CL_GD5430)
#include "wab/cirrus_vga_extern.h"	/* ANDROID-WAB */
#endif
#if defined(SUPPORT_LGY98)
#include "network/lgy98.h"			/* ANDROID-LAN */
#include "network/netandroid.h"		/* ANDROID-LAN */
#endif
#include <errno.h>
#include <sys/stat.h>

#define LOG_TAG "np2"

float np2bridge_mousespeed = 1.0f;
volatile int np2bridge_tapdrag = 1;		/* ANDROID-MOUSE: タップして押し直すドラッグ */

/* ---- Kotlin へのコールバック (エミュレータスレッドから呼ぶ) ---------------- */

/* Np2Native.onNativeEvent(type, a, b, text) の type */
enum {
	EV_STATE_SAVED		= 1,	/* a = slot, b = 0:成功 / 1:失敗 */
	EV_STATE_LOADED		= 2,	/* a = slot, b = 0:成功 / 1:失敗(非互換) / 2:ファイル無し /
								   3:読めなかった (今の状態のまま) / 4:途中で読めなくなり、リセットした (ANDROID-LOADERR) */
	EV_STATE_CONFLICT	= 3,	/* a = slot, text = 差分情報 (force 付きで再ロードするか確認) */
	EV_USER_EXIT		= 4,	/* メニューから終了した (Activity 終了後にプロセスも終わらせてよい) */
	EV_DISK_ERROR		= 5,	/* text = SAF の仮想パス。書き込みに失敗した */
	EV_FDD_SET			= 6,	/* a = drive, b = 0:成功 / 1:成功 (書き込み禁止) / 2:失敗, text = パス */
	EV_HDD_FAILED		= 7,	/* a = sxsi drive, text = パス。リセット時に開けなかった */
	EV_CD_SET			= 8,	/* b = 0:挿入 / 1:失敗 / 2:ドライブ無し (IDE 無効) / 3:取り出し, text = パス */
	EV_RESUME			= 9,	/* b = 0:ディスクが違う (text = 差分。answerResume で答える。a = 1 なら、レジュームを
								   書いた後にゲストが HDD に書いている = 読むと壊れる。ANDROID-STALE) / 1:読めない */
	EV_CPU_RESET		= 10,	/* ANDROID-CPU: ia32_panic (トリプルフォルトなど) でリセットした */
	EV_LOCK_SYNC		= 11,	/* ANDROID-KBD: a = 0:起動処理 (レジュームの読み込みを含む) が終わった。ソフトキーの表示を全部合わせ直す /
									1:SHIFT・CTRL・GRPH (メカニカルの有効・無効と押されているか) が変わった。b = getLockState と同じ形の値 */
	EV_HALT				= 12	/* ANDROID-HALT: a = 1:ゲストが止まった (確認の画面を出す) / 0:動き出した (画面を閉じる) */
};

static jclass		s_nativeClass;
static jmethodID	s_onNativeEvent;
static jmethodID	s_renderFont;		/* ANDROID-FONT: Np2Native.renderFontGlyphs */

/*
 * エミュレータスレッド (SDL_main) は SDL が作ったネイティブスレッドで、そこでの FindClass は
 * システムのクラスローダーを使うためアプリのクラスが見つからない。ロード時に解決しておく。
 */
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved)
{
	JNIEnv *env;
	jclass cls;

	if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
		return JNI_ERR;
	}
	cls = (*env)->FindClass(env, "jp/sawada/np2android/Np2Native");
	if (cls != NULL) {
		s_nativeClass = (jclass)(*env)->NewGlobalRef(env, cls);
		s_onNativeEvent = (*env)->GetStaticMethodID(env, cls, "onNativeEvent",
													"(IIILjava/lang/String;)V");
		if (s_onNativeEvent != NULL) {
			s_renderFont = (*env)->GetStaticMethodID(env, cls, "renderFontGlyphs", "()[B");
			if (s_renderFont == NULL) {
				(*env)->ExceptionClear(env);
				__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "Np2Native.renderFontGlyphs not found");
			}
		}
		(*env)->DeleteLocalRef(env, cls);
	}
	if ((s_nativeClass == NULL) || (s_onNativeEvent == NULL)) {
		(*env)->ExceptionClear(env);
		__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "Np2Native.onNativeEvent not found");
	}
	return JNI_VERSION_1_6;
}

/* UTF-8 の 1 文字を取り出す。返すのはバイト数で、正しくない並びなら 0 (途中の '\0' より先は読まない) */
static int utf8char(const UINT8 *p, UINT32 *code)
{
	UINT32 c = p[0];
	int len;
	int i;

	if (c < 0x80) {
		len = 1;
	}
	else if ((c & 0xe0) == 0xc0) {
		len = 2;
		c &= 0x1f;
	}
	else if ((c & 0xf0) == 0xe0) {
		len = 3;
		c &= 0x0f;
	}
	else if ((c & 0xf8) == 0xf0) {
		len = 4;
		c &= 0x07;
	}
	else {
		return 0;
	}
	for (i = 1; i < len; i++) {
		if ((p[i] & 0xc0) != 0x80) {
			return 0;
		}
		c = (c << 6) | (p[i] & 0x3f);
	}
	if ((len == 4) && ((c < 0x10000) || (c > 0x10ffff))) {
		return 0;
	}
	*code = c;
	return len;
}

/*
 * C の文字列 (UTF-8) を Java の文字列にする。NewStringUTF は正しくないバイト列を渡すと CheckJNI で abort するので、
 * UTF-16 に変換して渡す。ファイル名やステート情報に SJIS 等が混ざっても落ちないよう、正しくないバイトは '?' に
 * 置き換える。「𠮷」や絵文字 (4 バイト) も元のまま渡す (Kotlin は、ここから受け取ったパスを使用中かの確認に使う)。
 * メモリが取れないときは NULL を返す (呼び出し側は NULL を「文字列なし」として扱う)。
 */
static jstring newstring(JNIEnv *env, const char *src)
{
	const UINT8 *p = (const UINT8 *)src;
	jchar *buf;
	jstring ret;
	UINT32 c;
	jsize n = 0;
	int len;

	/* UTF-16 の数は、元のバイト数を超えない */
	buf = (jchar *)SDL_malloc((SDL_strlen(src) + 1) * sizeof(jchar));
	if (buf == NULL) {
		return NULL;
	}
	while (*p != '\0') {
		len = utf8char(p, &c);
		if (len == 0) {
			c = '?';
			len = 1;
		}
		p += len;
		if (c >= 0x10000) {
			c -= 0x10000;
			buf[n++] = (jchar)(0xd800 | (c >> 10));
			c = 0xdc00 | (c & 0x3ff);
		}
		buf[n++] = (jchar)c;
	}
	ret = (*env)->NewString(env, buf, n);
	SDL_free(buf);
	return ret;
}

static void notify(int type, int a, int b, const char *text)
{
	JNIEnv *env;
	jstring jtext = NULL;

	if ((s_nativeClass == NULL) || (s_onNativeEvent == NULL)) {
		return;
	}
	env = (JNIEnv *)SDL_AndroidGetJNIEnv();
	if (env == NULL) {
		return;
	}
	if (text != NULL) {
		jtext = newstring(env, text);
	}
	(*env)->CallStaticVoidMethod(env, s_nativeClass, s_onNativeEvent, type, a, b, jtext);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionDescribe(env);
		(*env)->ExceptionClear(env);
	}
	if (jtext != NULL) {
		(*env)->DeleteLocalRef(env, jtext);
	}
}

/**
 * ANDROID-FONT: Kotlin (Np2Native.renderFontGlyphs) から字の形をもらう (DotGothic16 の字。FontGlyphs.kt)。
 * font.tmp を作るとき (makepc98bmp) に、エミュレータスレッドから呼ぶ。
 * 返すのは _MALLOC したバイト列 (形は androidfont.c)。描けなかったときは NULL
 */
UINT8 *np2bridge_renderfont(UINT *size)
{
	JNIEnv *env;
	jbyteArray arr;
	jsize len;
	UINT8 *ret = NULL;

	*size = 0;
	if ((s_nativeClass == NULL) || (s_renderFont == NULL)) {
		return NULL;
	}
	env = (JNIEnv *)SDL_AndroidGetJNIEnv();
	if (env == NULL) {
		return NULL;
	}
	arr = (jbyteArray)(*env)->CallStaticObjectMethod(env, s_nativeClass, s_renderFont);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionDescribe(env);
		(*env)->ExceptionClear(env);
		arr = NULL;
	}
	if (arr == NULL) {
		return NULL;
	}
	len = (*env)->GetArrayLength(env, arr);
	if (len > 0) {
		ret = (UINT8 *)_MALLOC(len, "font glyphs");
		if (ret != NULL) {
			(*env)->GetByteArrayRegion(env, arr, 0, len, (jbyte *)ret);
			*size = (UINT)len;
		}
	}
	(*env)->DeleteLocalRef(env, arr);
	return ret;
}

/* ---- UI スレッド側: イベントを積むだけ ---------------------------------- */

static void push(Sint32 code, intptr_t a, intptr_t b)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_USEREVENT;
	e.user.code = code;
	e.user.data1 = (void *)a;
	e.user.data2 = (void *)b;
	if (SDL_PushEvent(&e) <= 0) {
		/* キュー未初期化 (起動直後) などで積めなかったら所有権のある文字列を解放 */
		if ((code == NP2CMD_SETFDD) || (code == NP2CMD_SETHDD) || (code == NP2CMD_SETCD)) {
			SDL_free((void *)b);
		}
	}
}

static char *dupstring(JNIEnv *env, jstring s)
{
	const char *utf;
	char *ret;

	if (s == NULL) {
		return NULL;
	}
	utf = (*env)->GetStringUTFChars(env, s, NULL);
	if (utf == NULL) {
		return NULL;
	}
	ret = SDL_strdup(utf);
	(*env)->ReleaseStringUTFChars(env, s, utf);
	return ret;
}

#define NP2JNI(name)	JNIEXPORT void JNICALL Java_jp_sawada_np2android_Np2Native_##name

NP2JNI(keyDown)(JNIEnv *env, jclass cls, jint code)
{
	push(NP2CMD_KEYDOWN, code & 0x7f, 0);
}

NP2JNI(keyUp)(JNIEnv *env, jclass cls, jint code)
{
	push(NP2CMD_KEYUP, code & 0x7f, 0);
}

/* ANDROID-KBD: CAPS (bit0)・カナ (bit1) がロックされているか、メカニカル SHIFT・CTRL・GRPH が有効か (bit2〜4)、
   SHIFT・CTRL・GRPH が押されているか (bit5〜7。keystat_getlock)。ソフトキーの表示を合わせるのに使う。
   ほかの JNI と違ってキューを通さず、UI スレッドからエミュレータの変数 (keystat.ref と np2cfg.XSHIFT の
   1 バイトずつ) を直接読む。読むだけで、1 バイトの読み出しは途中の値にならないので、エミュレータのスレッドと
   重なっても壊れない (ずれても、次の知らせで合う) */
static volatile int s_lockready;	/* ANDROID-KBD: 起動処理が終わり、keystat が使える */
static REG8 s_keylast;				/* ANDROID-KBD: 前に知らせた SHIFT・CTRL・GRPH の状態 (bit2〜7) */

JNIEXPORT jint JNICALL Java_jp_sawada_np2android_Np2Native_getLockState(JNIEnv *env, jclass cls)
{
	/* 起動処理が終わる前は keystat が初期化されておらず、ロック中と読み違えるので 0 を返す
	   (終わったら EV_LOCK_SYNC で知らせ、そこで読み直してもらう) */
	if (!s_lockready) {
		return 0;
	}
	return (jint)keystat_getlock();
}

NP2JNI(releaseAllKeys)(JNIEnv *env, jclass cls)
{
	push(NP2CMD_KEYALLRELEASE, 0, 0);
}

NP2JNI(mouseButton)(JNIEnv *env, jclass cls, jint button, jboolean down)
{
	push(NP2CMD_MOUSEBUTTON, button, down ? 1 : 0);
}

NP2JNI(mouseMove)(JNIEnv *env, jclass cls, jint dx, jint dy)
{
	push(NP2CMD_MOUSEMOVE, dx, dy);
}

NP2JNI(setMouseSpeed)(JNIEnv *env, jclass cls, jfloat speed)
{
	/* float 1 個の書き込みなので atomic 扱いで十分 */
	np2bridge_mousespeed = speed;
}

/* ANDROID-MOUSE: 「ダブルタップ＆ドラッグ」を使うか。int 1 個の書き込みなので、移動倍率と同じく
   エミュレータのスレッドへは送らず直接書く。待っているタップのクリックは、オフにしても touch_update が送る */
NP2JNI(setTapDrag)(JNIEnv *env, jclass cls, jboolean enabled)
{
	np2bridge_tapdrag = enabled ? 1 : 0;
}

NP2JNI(setFdd)(JNIEnv *env, jclass cls, jint drive, jstring path)
{
	push(NP2CMD_SETFDD, drive, (intptr_t)dupstring(env, path));
}

NP2JNI(setHdd)(JNIEnv *env, jclass cls, jint drive, jstring path)
{
	push(NP2CMD_SETHDD, drive, (intptr_t)dupstring(env, path));
}

/* CD-ROM (IDE セカンダリ・マスター) の挿入・取り出し。HDD と違い、すぐに反映される */
NP2JNI(setCd)(JNIEnv *env, jclass cls, jstring path)
{
	push(NP2CMD_SETCD, 0, (intptr_t)dupstring(env, path));
}

/*
 * 起動時に挿入しておく CD-ROM のパス (null なら無し)。エミュレータスレッドが動き出す前
 * (onCreate) に呼ぶこと。np2bridge_startupcd() が使う。
 */
static char s_startupcd[MAX_PATH];

NP2JNI(setStartupCd)(JNIEnv *env, jclass cls, jstring path)
{
	const char *utf;

	s_startupcd[0] = '\0';
	if (path != NULL) {
		utf = (*env)->GetStringUTFChars(env, path, NULL);
		if (utf != NULL) {
			SDL_strlcpy(s_startupcd, utf, sizeof(s_startupcd));
			(*env)->ReleaseStringUTFChars(env, path, utf);
		}
	}
}

/*
 * ANDROID-HOSTDRV: ホストドライブの設定。設定の正は Kotlin の Settings で、np2.cfg には保存しない。
 * 起動時の値はエミュレータスレッドが動き出す前 (onCreate) に渡しておき、np2bridge_hostdrv() が
 * initload の後に読む。動作中の変更はイベントを積み、エミュレータスレッドで反映する。
 */
enum {
	HOSTDRV_ENABLE	= 0x01,
	HOSTDRV_WRITE	= 0x02,
	HOSTDRV_DELETE	= 0x04,
	HOSTDRV_NT		= 0x08		/* ANDROID-HOSTDRV: Windows NT/2000 用 (generic/hostdrvnt.c) にも応える */
};
static SDL_atomic_t s_hostdrv;

NP2JNI(setHostDrv)(JNIEnv *env, jclass cls, jboolean enabled, jboolean write, jboolean del, jboolean nt)
{
	int v;

	v = 0;
	if (enabled) {
		v |= HOSTDRV_ENABLE;
		if (write) {
			v |= HOSTDRV_WRITE;
		}
		if (del) {
			v |= HOSTDRV_DELETE;
		}
		if (nt) {
			v |= HOSTDRV_NT;
		}
	}
	SDL_AtomicSet(&s_hostdrv, v);
	push(NP2CMD_SETHOSTDRV, 0, 0);		/* 起動前で積めなくても、起動時に np2bridge_hostdrv() が読む */
}

/*
 * ANDROID-IO: I/O ポートを 16 ビットで見分けるか (np2cfg.sysiomsk)。設定の正は Kotlin の Settings で、
 * np2.cfg には保存しない。ホストドライブと同じく、起動時は onCreate で渡しておき、np2bridge_sysiomsk() が
 * initload の後に読む。I/O の表は起動・リセット・ステートロードで作り直すので、変更はその時に反映される
 */
static SDL_atomic_t s_sysiomsk = { 0xff00 };

NP2JNI(setSysIoMask)(JNIEnv *env, jclass cls, jboolean port16)
{
	SDL_AtomicSet(&s_sysiomsk, (port16) ? 0xff00 : 0x0000);
	push(NP2CMD_SETSYSIOMSK, 0, 0);		/* 起動前で積めなくても、起動時に np2bridge_sysiomsk() が読む */
}

/*
 * ANDROID-CFG: アプリの「設定」の拡張メモリと CPU 倍率。設定の正は np2.cfg (np2cfg.EXTMEM・multiple) で、
 * 内蔵メニューと同じ値を読み書きする。Kotlin の Settings には持たない。
 * 戻り値は {設定の拡張メモリ (MB), 設定の倍率, ベースクロック (Hz), 今動いている拡張メモリ, 今動いている倍率,
 * 拡張メモリの上限, 倍率の上限}。どれも int 1 個ずつの読み出しなので、UI スレッドから直接読む
 * (エミュレータのスレッドと重なっても、表示が一瞬古くなるだけ)
 */
#if defined(CPUCORE_IA32)
#define	CFG_EXTMEM_MAX	PCCORE_EXTMEM_MAX
#else
#define	CFG_EXTMEM_MAX	13
#endif

JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getMachineCfg(JNIEnv *env, jclass cls)
{
	jint v[7];
	jintArray ret;

	v[0] = (jint)np2cfg.EXTMEM;
	v[1] = (jint)np2cfg.multiple;
	v[2] = (np2cfg.baseclock < ((PCBASECLOCK25 + PCBASECLOCK20) / 2)) ? PCBASECLOCK20 : PCBASECLOCK25;
	v[3] = (jint)pccore.extmem;
	v[4] = (jint)pccore.multiple;
	v[5] = CFG_EXTMEM_MAX;
	v[6] = PCCORE_MULTIPLE_MAX;
	ret = (*env)->NewIntArray(env, 7);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 7, v);
	}
	return ret;
}

/* 値を np2cfg に入れるのはエミュレータのスレッドで行う (内蔵メニューの OK と同じスレッド)。次のリセットで反映される */
NP2JNI(setMachineCfg)(JNIEnv *env, jclass cls, jint extmem, jint multiple)
{
	push(NP2CMD_SETMACHINE, extmem, multiple);
}

static void setmachine(int extmem, int multiple)
{
	UINT update = 0;

	if ((extmem >= 0) && (extmem <= CFG_EXTMEM_MAX) && (np2cfg.EXTMEM != (UINT8)extmem)) {
		np2cfg.EXTMEM = (UINT8)extmem;
		update |= SYS_UPDATECFG | SYS_UPDATEMEMORY;
	}
	if ((multiple >= 1) && (multiple <= PCCORE_MULTIPLE_MAX) && (np2cfg.multiple != (UINT)multiple)) {
		np2cfg.multiple = (UINT)multiple;
		update |= SYS_UPDATECFG | SYS_UPDATECLOCK;
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "machine cfg: extmem=%u multiple=%u (running %u, x%u)",
						(UINT)np2cfg.EXTMEM, (UINT)np2cfg.multiple, (UINT)pccore.extmem, (UINT)pccore.multiple);
	if (update) {
		sysmng_update(update);		/* np2.cfg を書く */
	}
}

/*
 * ANDROID-CPU586: 586 (Pentium) と名乗るかの設定。設定の正は np2.cfg (np2cfg.cpu586 = USE_I586)。
 * 戻り値は {設定 (0/1), 今動いているか (0/1), このビルドで使えるか (0/1)}
 */
JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getCpuCfg(JNIEnv *env, jclass cls)
{
	jint v[3] = {0, 0, 0};
	jintArray ret;

#if defined(CPUCORE_IA32)
	v[0] = (np2cfg.cpu586) ? 1 : 0;
	v[1] = (CPU_MODE586) ? 1 : 0;
	v[2] = 1;
#endif
	ret = (*env)->NewIntArray(env, 3);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 3, v);
	}
	return ret;
}

/* 値を np2cfg に入れるのはエミュレータのスレッドで行う。次のリセットで反映される */
NP2JNI(setCpuCfg)(JNIEnv *env, jclass cls, jboolean i586)
{
	push(NP2CMD_SETCPU, (i586) ? 1 : 0, 0);
}

static void setcpu(int i586)
{
#if defined(CPUCORE_IA32)
	UINT8 v = (i586) ? 1 : 0;

	if (np2cfg.cpu586 != v) {
		np2cfg.cpu586 = v;
		sysmng_update(SYS_UPDATECFG);		/* np2.cfg を書く */
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "cpu cfg: i586=%u (running %u)",
						(UINT)np2cfg.cpu586, (UINT)CPU_MODE586);
#else
	(void)i586;
#endif
}

/*
 * ANDROID-CDPOS: CD-ROM を IDE のプライマリ・スレーブ (HDD2 の場所) に置くかの設定。設定の正は np2.cfg (np2cfg.cdpslave = CD_PSLAVE)。
 * 戻り値は {設定 (0/1), 今プライマリ・スレーブにあるか (0/1), HDD2 を選んでいるか (0/1。選んでいると、リセットしても移らない)}
 */
JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getCdPosCfg(JNIEnv *env, jclass cls)
{
	jint v[3];
	jintArray ret;

	v[0] = (np2cfg.cdpslave) ? 1 : 0;
	v[1] = (ideio_iscdpslave()) ? 1 : 0;
	v[2] = (np2cfg.sasihdd[1][0] != '\0') ? 1 : 0;
	ret = (*env)->NewIntArray(env, 3);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 3, v);
	}
	return ret;
}

/* 値を np2cfg に入れるのはエミュレータのスレッドで行う。次のリセットで反映される */
NP2JNI(setCdPosCfg)(JNIEnv *env, jclass cls, jboolean pslave)
{
	push(NP2CMD_SETCDPOS, (pslave) ? 1 : 0, 0);
}

static void setcdpos(int pslave)
{
	UINT8 v = (pslave) ? 1 : 0;

	if (np2cfg.cdpslave != v) {
		np2cfg.cdpslave = v;
		sysmng_update(SYS_UPDATECFG);		/* np2.cfg を書く */
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "cd pos cfg: pslave=%u (running %u)",
						(UINT)np2cfg.cdpslave, (UINT)ideio_iscdpslave());
}

/*
 * ANDROID-WAB: アプリの「設定」の「画面」。machine と同じく、設定の正は np2.cfg (np2cfg.usegd5430) で、
 * NP21/W と同じ USEGD5430 の名前で保存する。
 * ANDROID-PCI: 機種は GD5430TYPE、PCI バスは USE98PCI (NP2kai と同じ名前)。CL-GD5446 を選んでいる間は、USE98PCI に
 * 関係なく PCI バスもオンになる (io/pcidev.c の pcidev_cfgenable)。USE98PCI の値は変えないので、選び直すと元に戻る。
 * 戻り値は {設定のウィンドウアクセラレータ, 今動いているもの, このビルドで使えるか (0/1), 設定の USE98PCI (0/1),
 * 今 PCI バスがオンか (0/1)}。
 * ウィンドウアクセラレータは 0: なし、1: PC-9821Xe10 内蔵 CL-GD5430、2: PCI の CL-GD5446
 */
#if defined(SUPPORT_CL_GD5430)
static int screenmode(BOOL enabled, UINT type)
{
	if (!enabled) {
		return 0;
	}
	return (type == CIRRUS_98ID_PCI) ? 2 : 1;
}
#endif

JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getScreenCfg(JNIEnv *env, jclass cls)
{
	jint v[5];
	jintArray ret;

#if defined(SUPPORT_CL_GD5430)
	v[0] = screenmode(np2cfg.usegd5430, np2cfg.gd5430type);
	v[1] = screenmode(np2clvga.enabled, np2clvga.defgd54xxtype);
	v[2] = 1;
#else
	v[0] = 0;
	v[1] = 0;
	v[2] = 0;
#endif
#if defined(SUPPORT_PCI)
	v[3] = (np2cfg.usepci == 1) ? 1 : 0;
	v[4] = (pcidev.enable) ? 1 : 0;
#else
	v[3] = 0;
	v[4] = 0;
#endif
	ret = (*env)->NewIntArray(env, 5);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 5, v);
	}
	return ret;
}

/* 値を np2cfg に入れるのはエミュレータのスレッドで行う。次のリセットで反映される */
NP2JNI(setScreenCfg)(JNIEnv *env, jclass cls, jint wab, jboolean pci)
{
	push(NP2CMD_SETSCREEN, wab, (pci) ? 1 : 0);
}

/*
 * ANDROID-LAN: アプリの「設定」の「LAN」。設定の正は np2.cfg (np2cfg.uselgy98、NP21/W と同じ USELGY98)。
 * 戻り値は {LAN を使う設定か (0/1), 今動いているか (0/1), このビルドで使えるか (0/1), 設定の I/O, 設定の IRQ, 今動いている IRQ}。
 * 今動いている IRQ は np2cfg でなく lgy98cfg を見る (ステートを読んだ後は、保存したときの IRQ で動くため)
 */
JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getLanCfg(JNIEnv *env, jclass cls)
{
	jint v[6];
	jintArray ret;

#if defined(SUPPORT_LGY98)
	v[0] = (np2cfg.uselgy98) ? 1 : 0;
	v[1] = (lgy98cfg.enabled) ? 1 : 0;
	v[2] = 1;
	v[3] = (np2cfg.lgy98io) ? np2cfg.lgy98io : 0x10d0;
	v[4] = lgy98_cfgirq();
	v[5] = lgy98cfg.irq;
#else
	v[0] = v[1] = v[2] = v[3] = v[4] = v[5] = 0;
#endif
	ret = (*env)->NewIntArray(env, 6);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 6, v);
	}
	return ret;
}

/* 値を np2cfg に入れるのはエミュレータのスレッドで行う。次のリセットで反映される */
NP2JNI(setLanCfg)(JNIEnv *env, jclass cls, jboolean enabled, jint irq)
{
	push(NP2CMD_SETLAN, (enabled) ? 1 : 0, irq);
}

static void setlan(int enabled, int irq)
{
#if defined(SUPPORT_LGY98)
	UINT8 v = (enabled) ? 1 : 0;
	UINT8 oldirq = np2cfg.lgy98irq;

	if (v) {
		np2net_android_ensuremac();		/* MAC アドレスが無ければ作る (net_android.c) */
	}
	if ((irq != 6) || (oldirq != 0)) {		/* 0 (既定) は 6 と同じなので、6 のままなら 0 を残す */
		np2cfg.lgy98irq = (UINT8)irq;
		np2cfg.lgy98irq = lgy98_cfgirq();
	}
	if ((np2cfg.uselgy98 != v) || (np2cfg.lgy98irq != oldirq)) {
		np2cfg.uselgy98 = v;
		sysmng_update(SYS_UPDATECFG);		/* np2.cfg を書く */
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "lan cfg: uselgy98=%u irq=%u (running %u, irq %u)",
						(UINT)np2cfg.uselgy98, (UINT)lgy98_cfgirq(), (UINT)lgy98cfg.enabled, (UINT)lgy98cfg.irq);
#else
	(void)enabled;
	(void)irq;
#endif
}

/*
 * ANDROID-LAN: 端末の DNS サーバー (IPv4) を NAT に渡す。Kotlin が ConnectivityManager で見ていて、
 * 端末のネットワークが変わるたびに呼ぶ (UI スレッドなど、どのスレッドからでもよい)。
 * addrs は IPv4 アドレスを 4 バイトずつ並べたもの (ネットワークのバイト順)。null か空なら「無い」
 */
NP2JNI(setDnsServers)(JNIEnv *env, jclass cls, jbyteArray addrs)
{
#if defined(SUPPORT_NET)
	UINT32 dns[4];
	jbyte buf[16];
	jsize len = 0;
	int count, i;

	if (addrs != NULL) {
		len = (*env)->GetArrayLength(env, addrs);
		if (len > 16) {
			len = 16;
		}
		(*env)->GetByteArrayRegion(env, addrs, 0, len, buf);
	}
	count = len / 4;
	for (i=0; i<count; i++) {
		memcpy(&dns[i], buf + i * 4, 4);
	}
	np2net_android_setdns(dns, count);
#else
	(void)addrs;
#endif
}

static void setscreen(int wab, int pci)
{
#if defined(SUPPORT_CL_GD5430)
	UINT8 v = (wab) ? 1 : 0;
	UINT8 usepci = (pci) ? 1 : 0;
	UINT16 type = (wab == 2) ? CIRRUS_98ID_PCI : CIRRUS_98ID_Xe10;

	if ((np2cfg.usegd5430 != v) || (np2cfg.gd5430type != type) || (np2cfg.usepci != usepci)) {
		np2cfg.usegd5430 = v;
		np2cfg.gd5430type = type;
		np2cfg.usepci = usepci;
		sysmng_update(SYS_UPDATECFG);		/* np2.cfg を書く */
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "screen cfg: usegd5430=%u type=%02x pci=%u (running %u, %02x)",
						(UINT)np2cfg.usegd5430, (UINT)np2cfg.gd5430type, (UINT)np2cfg.usepci, (UINT)np2clvga.enabled, (UINT)np2clvga.defgd54xxtype);
#else
	(void)wab;
	(void)pci;
#endif
}

/*
 * ANDROID-SNDCFG: アプリの「設定」の「音」。machine と同じく、設定の正は np2.cfg (np2cfg) で、内蔵メニューと同じ値。
 * 戻り値は {ボード (SNDboard), 86 の設定 (opt86BRD), 26K の設定 (opt26BRD), 音量 FM・SSG・ADPCM・PCM・リズム (0〜128),
 * BEEP (0〜3), 遅れ (Latencys、ms), 今動いているボード, サンプリングの周波数 (Hz)}
 */
#define	SNDVOL_MAX		128
#define	SNDDELAY_MIN	50
#define	SNDDELAY_MAX	1000

static const UINT8 s_sndboards[] = {0x00, 0x01, 0x02, 0x04, 0x06, 0x14, 0x08, 0x60, 0x64, 0x20, 0x40, 0x32, 0x82, 0x80};

JNIEXPORT jintArray JNICALL Java_jp_sawada_np2android_Np2Native_getSoundCfg(JNIEnv *env, jclass cls)
{
	jint v[12];
	jintArray ret;

	v[0] = (jint)np2cfg.SOUND_SW;
	v[1] = (jint)np2cfg.snd86opt;
	v[2] = (jint)np2cfg.snd26opt;
	v[3] = (jint)np2cfg.vol_fm;
	v[4] = (jint)np2cfg.vol_ssg;
	v[5] = (jint)np2cfg.vol_adpcm;
	v[6] = (jint)np2cfg.vol_pcm;
	v[7] = (jint)np2cfg.vol_rhythm;
	v[8] = (jint)np2cfg.BEEP_VOL;
	v[9] = (jint)np2cfg.delayms;
	v[10] = (jint)pccore.sound;
	v[11] = (jint)np2cfg.samplingrate;
	ret = (*env)->NewIntArray(env, 12);
	if (ret != NULL) {
		(*env)->SetIntArrayRegion(env, ret, 0, 12, v);
	}
	return ret;
}

/* ボードとボードの設定と遅れ。次のリセットで反映される */
NP2JNI(setSoundCfg)(JNIEnv *env, jclass cls, jint board, jint opt86, jint opt26, jint delayms)
{
	push(NP2CMD_SETSOUND, (intptr_t)((board & 0xff) | ((opt86 & 0xff) << 8) | ((opt26 & 0xff) << 16)), delayms);
}

/* 音量。すぐ反映される */
NP2JNI(setSoundVol)(JNIEnv *env, jclass cls, jint fm, jint ssg, jint adpcm, jint pcm, jint rhythm, jint beep)
{
	push(NP2CMD_SETSOUNDVOL,
		 (intptr_t)(UINT32)((fm & 0xff) | ((ssg & 0xff) << 8) | ((adpcm & 0xff) << 16) | ((UINT32)(pcm & 0xff) << 24)),
		 (intptr_t)((rhythm & 0xff) | ((beep & 0xff) << 8)));
}

static void setsound(UINT32 a, UINT delayms)
{
	UINT update = 0;
	REG8 board = (REG8)(a & 0xff);
	UINT i;

	for (i = 0; i < NELEMENTS(s_sndboards); i++) {
		if (s_sndboards[i] == board) {
			break;
		}
	}
	if ((i < NELEMENTS(s_sndboards)) && (np2cfg.SOUND_SW != board)) {
		np2cfg.SOUND_SW = board;
		update |= SYS_UPDATECFG | SYS_UPDATESBOARD;
	}
	if (np2cfg.snd86opt != (UINT8)(a >> 8)) {
		np2cfg.snd86opt = (UINT8)(a >> 8);
		update |= SYS_UPDATECFG;
	}
	if (np2cfg.snd26opt != (UINT8)(a >> 16)) {
		np2cfg.snd26opt = (UINT8)(a >> 16);
		update |= SYS_UPDATECFG;
	}
	if ((delayms >= SNDDELAY_MIN) && (delayms <= SNDDELAY_MAX) && (np2cfg.delayms != (UINT16)delayms)) {
		np2cfg.delayms = (UINT16)delayms;
		soundrenewal = 1;		/* 次のリセットで音の出口を作り直す (内蔵メニューの Configure と同じ) */
		update |= SYS_UPDATECFG | SYS_UPDATESBUF;
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "sound cfg: board=%02x opt86=%02x opt26=%02x delay=%u (running %02x)",
						np2cfg.SOUND_SW, np2cfg.snd86opt, np2cfg.snd26opt, (UINT)np2cfg.delayms, (UINT)pccore.sound);
	if (update) {
		sysmng_update(update);		/* np2.cfg を書く */
	}
}

static UINT sndvol(UINT32 v)
{
	v &= 0xff;
	return (v > SNDVOL_MAX) ? SNDVOL_MAX : v;
}

static void setsoundvol(UINT32 a, UINT32 b)
{
	UINT i;

	np2cfg.vol_fm = (UINT8)sndvol(a);
	np2cfg.vol_ssg = (UINT8)sndvol(a >> 8);
	np2cfg.vol_adpcm = (UINT8)sndvol(a >> 16);
	np2cfg.vol_pcm = (UINT8)sndvol(a >> 24);
	np2cfg.vol_rhythm = (UINT8)sndvol(b);
	np2cfg.BEEP_VOL = (UINT8)((b >> 8) & 3);

	/* pccore.c の sound_init と同じ。リズムと ADPCM は、鳴っているトラックの音量も計算し直す */
	sound_sync();
	beep_setvol(np2cfg.BEEP_VOL);
	opngen_setvol(np2cfg.vol_fm);
	oplgen_setvol(np2cfg.vol_fm);
	psggen_setvol(np2cfg.vol_ssg);
	rhythm_setvol(np2cfg.vol_rhythm);
	adpcm_setvol(np2cfg.vol_adpcm);
	pcm86gen_setvol(np2cfg.vol_pcm);
	for (i = 0; i < OPNA_MAX; i++) {
		rhythm_update(&g_opna[i].rhythm);
		adpcm_update(&g_opna[i].adpcm);
	}
	sysmng_update(SYS_UPDATECFG);		/* np2.cfg を書く */
}

void np2bridge_sysiomsk(void)
{
	np2cfg.sysiomsk = (UINT16)SDL_AtomicGet(&s_sysiomsk);
}

void np2bridge_hostdrv(void)
{
	int		v;
	char	root[MAX_PATH];

	v = SDL_AtomicGet(&s_hostdrv);
	root[0] = '\0';
	if (v & HOSTDRV_ENABLE) {
		file_cpyname(root, file_getcd("HOSTDRV/"), NELEMENTS(root));
		if ((mkdir(root, 0777) != 0) && (errno != EEXIST)) {
			__android_log_print(ANDROID_LOG_ERROR, "NP2HDRV", "cannot create %s: %s", root, strerror(errno));
			root[0] = '\0';
		}
	}
	if ((root[0] == '\0') && (hostdrv.stat.is_mount)) {
		/* 開いているファイルを閉じて外す。HOSTDRV.COM は常駐したままなので、
		 * ゲストからの要求は次の処理に回されてエラーになる。使えるのはゲストを再起動して常駐し直してから */
		__android_log_print(ANDROID_LOG_INFO, "NP2HDRV", "unmount");
		hostdrv_reset();
	}
	file_cpyname(np2cfg.hdrvroot, root, NELEMENTS(np2cfg.hdrvroot));
	np2cfg.hdrvacc = HDFMODE_READ;
	if (root[0] != '\0') {
		if (v & HOSTDRV_WRITE) {
			np2cfg.hdrvacc |= HDFMODE_WRITE;
		}
		if (v & HOSTDRV_DELETE) {
			np2cfg.hdrvacc |= HDFMODE_DELETE;
		}
	}
#if defined(SUPPORT_HOSTDRVNT)
	/* ANDROID-HOSTDRV: NT 版。hdrvenable は呼び出しのたびに、hdrvntenable はポートを付けるとき (リセット) に反映される。
	 * ルートと権限は hostdrvNT_updateHDrvRoot で読み直すので、次の要求から効く。無効にしたときは、開いている
	 * ファイルを閉じる (DOS 版と同じ)。どちらもエミュレータのスレッドで呼ばれる */
	np2cfg.hdrvenable = (root[0] != '\0') ? 1 : 0;
	np2cfg.hdrvntenable = ((root[0] != '\0') && (v & HOSTDRV_NT)) ? 1 : 0;
	if (root[0] == '\0') {
		hostdrvNT_reset();
	}
	else {
		hostdrvNT_updateHDrvRoot();
	}
#endif
	__android_log_print(ANDROID_LOG_INFO, "NP2HDRV", "root=\"%s\" acc=%d nt=%d", np2cfg.hdrvroot, np2cfg.hdrvacc,
						np2cfg.hdrvntenable);
}

/*
 * SAF の fd を仮想パスとして登録する (android_safio.h)。fd は C 側で dup するので、
 * 呼び出し後に Kotlin 側で ParcelFileDescriptor を閉じてよい。
 * 戻り値の仮想パスを setFdd / setHdd に渡す。失敗したら null。
 */
JNIEXPORT jstring JNICALL Java_jp_sawada_np2android_Np2Native_safRegister(JNIEnv *env, jclass cls,
								jstring id, jstring name, jint fd, jboolean readOnly)
{
	char *cid;
	char *cname;
	char path[MAX_PATH];
	BRESULT r;

	cid = dupstring(env, id);
	cname = dupstring(env, name);
	r = FAILURE;
	if ((cid != NULL) && (cname != NULL)) {
		r = safio_register(cid, cname, fd, readOnly ? TRUE : FALSE, path, sizeof(path));
	}
	SDL_free(cid);
	SDL_free(cname);
	return (r == SUCCESS) ? newstring(env, path) : NULL;
}

/*
 * 空のディスクイメージを作る (np2 の newdisk.c)。ファイルを書くだけでエミュレータの状態には
 * 触れないので、呼び出し元のスレッド (Kotlin のワーカースレッド) でそのまま実行する。
 * newdisk_* は結果を返さないので、作ったファイルを開いてサイズで確認する。
 */
JNIEXPORT jboolean JNICALL Java_jp_sawada_np2android_Np2Native_createDisk(JNIEnv *env, jclass cls,
								jstring path, jint type, jint param)
{
	char *cpath;
	FILEH fh;
	UINT size;

	cpath = dupstring(env, path);
	if (cpath == NULL) {
		return JNI_FALSE;
	}
	switch (type) {
		case 0:		/* FDD (D88)。param = fd_type */
			newdisk_fdd(cpath, (REG8)param, "");
			break;

		case 1:		/* SASI (hdi)。param = SASI の型番 */
			newdisk_hdi(cpath, (UINT)param);
			break;

		case 2:		/* IDE (nhd)。param = MB */
			newdisk_nhd(cpath, (UINT)param);
			break;

		case 3:		/* SCSI (Virtual98 hdd)。param = MB */
			newdisk_vhd(cpath, (UINT)param);
			break;

		default:
			break;
	}
	size = 0;
	fh = file_open_rb(cpath);
	if (fh != FILEH_INVALID) {
		size = file_getsize(fh);
		file_close(fh);
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "newdisk type=%d param=%d %s: %u bytes",
						(int)type, (int)param, cpath, size);
	SDL_free(cpath);
	return (size > 0) ? JNI_TRUE : JNI_FALSE;
}

/* 登録を解除する。使用中のドライブがあれば、その後の読み書きは失敗する */
/* .cue が使う .bin を、登録済みの ID に付ける (android_safio.h)。fd は C 側で dup する */
JNIEXPORT jboolean JNICALL Java_jp_sawada_np2android_Np2Native_safRegisterSub(JNIEnv *env, jclass cls,
								jstring id, jint fd)
{
	char *cid;
	BRESULT r;

	cid = dupstring(env, id);
	r = (cid != NULL) ? safio_register_sub(cid, fd) : FAILURE;
	SDL_free(cid);
	return (r == SUCCESS) ? JNI_TRUE : JNI_FALSE;
}

NP2JNI(safUnregister)(JNIEnv *env, jclass cls, jstring id)
{
	char *cid;

	cid = dupstring(env, id);
	safio_unregister(cid);
	SDL_free(cid);
}

NP2JNI(toggleMenu)(JNIEnv *env, jclass cls)
{
	push(NP2CMD_MENU, 0, 0);
}

NP2JNI(reset)(JNIEnv *env, jclass cls)
{
	push(NP2CMD_RESET, 0, 0);
}

NP2JNI(requestRedraw)(JNIEnv *env, jclass cls)
{
	push(NP2CMD_REDRAW, 0, 0);
}

NP2JNI(saveState)(JNIEnv *env, jclass cls, jint slot)
{
	push(NP2CMD_STATESAVE, slot, 0);
}

NP2JNI(loadState)(JNIEnv *env, jclass cls, jint slot, jboolean force)
{
	push(NP2CMD_STATELOAD, slot, force ? 1 : 0);
}

NP2JNI(exit)(JNIEnv *env, jclass cls)
{
	push(NP2CMD_EXIT, 0, 0);
}

/*
 * 表示用の参照系。エミュレータスレッドと同期しないが、ポインタ/固定長文字列の読み取りだけで
 * 書き換え中に読んでも表示が一瞬古くなる程度なので許容する。
 */
JNIEXPORT jboolean JNICALL Java_jp_sawada_np2android_Np2Native_isMenuOpen(JNIEnv *env, jclass cls)
{
	return (menuvram != NULL) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_jp_sawada_np2android_Np2Native_getFdd(JNIEnv *env, jclass cls, jint drive)
{
	char buf[MAX_PATH];
	const char *name;

	if ((drive < 0) || (drive >= 4) || (!fdd_diskready((REG8)drive))) {
		return NULL;
	}
	name = fdd_diskname((REG8)drive);
	if ((name == NULL) || (name[0] == '\0')) {
		return NULL;
	}
	SDL_strlcpy(buf, name, sizeof(buf));
	return newstring(env, buf);
}

JNIEXPORT jstring JNICALL Java_jp_sawada_np2android_Np2Native_getHdd(JNIEnv *env, jclass cls, jint drive)
{
	char buf[MAX_PATH];
	const char *name;

	name = diskdrv_getsxsi((REG8)drive);
	if ((name == NULL) || (name[0] == '\0')) {
		return NULL;
	}
	SDL_strlcpy(buf, name, sizeof(buf));
	return newstring(env, buf);
}

/*
 * ドキュメントプロバイダー用: エミュレータが使っている (またはリセット後に使う) ディスクイメージのパス。
 * 上書きや削除で壊さないよう、プロバイダーはこれらへの書き込みを拒否する。
 * HDD は「実際に開いているファイル」と「np2.cfg 上の設定 (リセット後に開く)」の両方を返す。
 */
JNIEXPORT jobjectArray JNICALL Java_jp_sawada_np2android_Np2Native_getDisksInUse(JNIEnv *env, jclass cls)
{
	/* 0x02 は CD-ROM (np2.cfg には保存されないので、開いているファイルだけが返る) */
	static const REG8 hdds[] = {0x00, 0x01, 0x02, 0x20, 0x21, 0x22, 0x23};
	const char *names[4 + 2 * (sizeof(hdds) / sizeof(hdds[0]))];
	char buf[MAX_PATH];
	jclass strcls;
	jobjectArray ret;
	jstring s;
	int n = 0;
	int i;

	for (i = 0; i < 4; i++) {
		if (fdd_diskready((REG8)i)) {
			names[n++] = fdd_diskname((REG8)i);
		}
	}
	for (i = 0; i < (int)(sizeof(hdds) / sizeof(hdds[0])); i++) {
		names[n++] = sxsi_getfilename(hdds[i]);
		names[n++] = diskdrv_getsxsi(hdds[i]);
	}

	strcls = (*env)->FindClass(env, "java/lang/String");
	if (strcls == NULL) {
		return NULL;
	}
	ret = (*env)->NewObjectArray(env, n, strcls, NULL);
	if (ret == NULL) {
		return NULL;
	}
	for (i = 0; i < n; i++) {
		if ((names[i] == NULL) || (names[i][0] == '\0')) {
			continue;
		}
		SDL_strlcpy(buf, names[i], sizeof(buf));
		s = newstring(env, buf);
		if (s != NULL) {
			(*env)->SetObjectArrayElement(env, ret, i, s);
			(*env)->DeleteLocalRef(env, s);
		}
	}
	return ret;
}

/* ---- エミュレータスレッド側 ------------------------------------------- */

/* ---- ステートのディスクの確認 (16 章) ---- */

/* checkdisks() の戻り値に足すビット: Kotlin に確認するべき違いがある */
#define CHECK_CONFLICT	0x10000

#define DISKCHECK_MAX	16

typedef struct {
	char	dv[8];				/* "FDD1" / "SASI1" / "SCSI0" など (statsave.c の名前) */
	int		state;				/* 0: 変わっていない / 1: 書き換えられた / 2: 見つからない */
	char	path[MAX_PATH];		/* セーブ時のパス ("" = 空) */
} DISKCHECK;

static DISKCHECK s_diskcheck[DISKCHECK_MAX];
static int s_diskchecks;

static void diskcheck_cb(const char *dvname, const char *path, int state)
{
	DISKCHECK *d;

	if (s_diskchecks >= DISKCHECK_MAX) {
		return;
	}
	d = &s_diskcheck[s_diskchecks++];
	SDL_strlcpy(d->dv, dvname, sizeof(d->dv));
	SDL_strlcpy(d->path, path, sizeof(d->path));
	d->state = state;
}

/* 今そのドライブで開いているファイル ("" = 無し) */
static const char *sxsi_now(REG8 drv)
{
	SXSIDEV sxsi;

	sxsi = sxsi_getptr(drv);
	if ((sxsi != NULL) && (sxsi->flag & SXSIFLAG_READY)) {
		return sxsi->fname;
	}
	return "";
}

static const char *fdd_now(REG8 drv)
{
	const char *name;

	if (!fdd_diskready(drv)) {
		return "";
	}
	name = fdd_diskname(drv);
	return (name != NULL) ? name : "";
}

/* statsave.c の名前 → ドライブ番号。FDD なら *isfdd = TRUE */
static BOOL dvdrive(const char *dv, REG8 *drv, BOOL *isfdd)
{
	int n;

	if (SDL_strncmp(dv, "FDD", 3) == 0) {
		n = SDL_atoi(dv + 3) - 1;
		*isfdd = TRUE;
	}
	else if (SDL_strncmp(dv, "SASI", 4) == 0) {
		n = SDL_atoi(dv + 4) - 1;
		*isfdd = FALSE;
	}
	else if (SDL_strncmp(dv, "SCSI", 4) == 0) {
		n = 0x20 + SDL_atoi(dv + 4);
		*isfdd = FALSE;
	}
	else {
		return FALSE;
	}
	if (n < 0) {
		return FALSE;
	}
	*drv = (REG8)n;
	return TRUE;
}

#define CD_DRV	0x02	/* sxsi のドライブ番号 (pccore.c)。IDE の位置はセカンダリ・マスターで、ANDROID-CDPOS のときだけプライマリ・スレーブ */

/* HDD (CD-ROM 以外の sxsi のドライブ) か。違いがあれば確認を出す */
static BOOL ishdd(REG8 drv)
{
	return (drv == 0x00) || (drv == 0x01) || (drv >= 0x20);
}

/*
 * ANDROID-SAF: info に 1 行足す。"名前\t種類\tセーブ時の名前\t今の名前\tセーブ時の ID\t今の ID\n"。
 * ID は仮想パス (saf:/<id>/…) の <id> で、仮想パスでなければ空。Kotlin は ID で照らし合わせ、
 * 無ければ名前で照らす (同じ名前の別のイメージと取り違えないため)。
 * 1 行は名前 2 つ (MAX_PATH まで) と ID 2 つが入る大きさ。info に収まらない行は丸ごと落とす
 * (途中で切ると Kotlin が列を読み違える)
 */
#define CHECKLINE_SIZE	(MAX_PATH * 2 + 128)

static void addline(char *info, int size, const char *dv, const char *kind, const char *saved, const char *now)
{
	char line[CHECKLINE_SIZE];
	char savedid[48];
	char nowid[48];
	size_t used;
	size_t len;

	safio_getid(saved, savedid, sizeof(savedid));
	safio_getid(now, nowid, sizeof(nowid));
	SDL_snprintf(line, sizeof(line), "%s\t%s\t%s\t%s\t%s\t%s\n", dv, kind,
				 (saved[0]) ? file_getname(saved) : "", (now[0]) ? file_getname(now) : "", savedid, nowid);
	used = SDL_strlen(info);
	len = SDL_strlen(line);
	if ((len == 0) || (line[len - 1] != '\n') || (used + len >= (size_t)size)) {
		__android_log_print(ANDROID_LOG_WARN, LOG_TAG, "state check: line dropped (%s %s)", dv, kind);
		return;
	}
	SDL_memcpy(info + used, line, len + 1);
}

/*
 * ステートのディスクを今の状態と比べる。statsave_check() の結果を返し、Kotlin に確認するべき違いが
 * あれば CHECK_CONFLICT を足す (セーブ後に書き換えられた・見つからない HDD などがある、または
 * HDD が今つながっているものと違う)。info には違いを 1 行ずつ "名前\t種類\tセーブ時\t今\n" で入れる。
 * 種類: updated (書き換えられた) / notfound (見つからない) / change (ロードで切り替わる) /
 *       gone (ロードで外れる)。名前はファイル名だけ (表示用)。ANDROID-SAF: 行の後ろに ID の列が 2 つ付く (addline)
 */
static int checkdisks(const char *path, char *info, int size)
{
	char err[1024];
	BOOL seen[0x24];
	BOOL conflict;
	BOOL isfdd;
	REG8 drv;
	const char *now;
	int ret;
	int i;

	info[0] = '\0';
	err[0] = '\0';
	s_diskchecks = 0;
	statsave_diskcb = diskcheck_cb;
	ret = statsave_check(path, err, sizeof(err));
	statsave_diskcb = NULL;
	if (ret & (~STATFLAG_DISKCHG)) {
		return ret;
	}
	conflict = (ret & STATFLAG_DISKCHG) ? TRUE : FALSE;
	SDL_memset(seen, 0, sizeof(seen));
	for (i = 0; i < s_diskchecks; i++) {
		DISKCHECK *d = &s_diskcheck[i];
		if (!dvdrive(d->dv, &drv, &isfdd)) {
			continue;
		}
		now = (isfdd) ? fdd_now(drv) : sxsi_now(drv);
		if (!isfdd && drv < NELEMENTS(seen)) {
			seen[drv] = TRUE;
		}
		if (d->state == 1) {
			addline(info, size, d->dv, "updated", d->path, now);
		}
		else if (d->state == 2) {
			addline(info, size, d->dv, "notfound", d->path, now);
		}
		else if (d->path[0] == '\0') {
			/* セーブ時は空。FDD はそのまま (ロードで取り出されない)、sxsi は外れる */
			if ((!isfdd) && (now[0])) {
				addline(info, size, d->dv, "gone", d->path, now);
				conflict |= ishdd(drv);
			}
		}
		else if (SDL_strcmp(d->path, now) != 0) {
			addline(info, size, d->dv, "change", d->path, now);
			if (!isfdd) {
				conflict |= ishdd(drv);
			}
		}
	}
	/* セーブ時につながっていなかった sxsi のドライブは、ロードで外れる */
	for (drv = 0; drv < NELEMENTS(seen); drv++) {
		char dv[8];
		if ((drv >= 0x04) && (drv < 0x20)) {
			continue;
		}
		if (seen[drv]) {
			continue;
		}
		now = sxsi_now(drv);
		if (now[0] == '\0') {
			continue;
		}
		if (drv < 0x20) {
			SDL_snprintf(dv, sizeof(dv), "SASI%d", drv + 1);
		}
		else {
			SDL_snprintf(dv, sizeof(dv), "SCSI%d", drv - 0x20);
		}
		addline(info, size, dv, "gone", "", now);
		conflict |= ishdd(drv);
	}
	if (conflict) {
		ret |= CHECK_CONFLICT;
		__android_log_print(ANDROID_LOG_INFO, "NP2SAF", "state check: %s", info);
	}
	return ret;
}

/*
 * ロードのあと、np2.cfg の HDD を実際に開いているファイルに合わせる (メニューの表示と次のリセットを
 * ロードした状態と一致させる)。CD-ROM は np2.cfg に無いので Kotlin 側 (onStateLoaded) で合わせる
 */
static void syncdisks(void)
{
	BOOL changed = FALSE;
	const char *now;
	REG8 drv;

	for (drv = 0; drv < 2; drv++) {
		now = (sxsi_getdevtype(drv) == SXSIDEV_HDD) ? sxsi_now(drv) : "";
		if (SDL_strcmp(np2cfg.sasihdd[drv], now) != 0) {
			__android_log_print(ANDROID_LOG_INFO, "NP2SAF", "sync hdd%d: %s -> %s", drv, np2cfg.sasihdd[drv], now);
			file_cpyname(np2cfg.sasihdd[drv], now, NELEMENTS(np2cfg.sasihdd[0]));
			changed = TRUE;
		}
	}
#if defined(SUPPORT_SCSI)
	for (drv = 0; drv < 4; drv++) {
		now = (sxsi_getdevtype((REG8)(0x20 + drv)) == SXSIDEV_HDD) ? sxsi_now((REG8)(0x20 + drv)) : "";
		if (SDL_strcmp(np2cfg.scsihdd[drv], now) != 0) {
			__android_log_print(ANDROID_LOG_INFO, "NP2SAF", "sync scsi%d: %s -> %s", drv, np2cfg.scsihdd[drv], now);
			file_cpyname(np2cfg.scsihdd[drv], now, NELEMENTS(np2cfg.scsihdd[0]));
			changed = TRUE;
		}
	}
#endif
	if (changed) {
		sysmng_update(SYS_UPDATECFG | SYS_UPDATEHDD);	/* np2.cfg を書く */
	}
}

/* ---- ANDROID-HALT: ゲストが止まったことを見分ける ------------------------ */

/*
 * Windows 2000 はシャットダウンの後 (「電源を切ることができます」)、割り込みを止めたまま (IF=0) HLT し続ける。
 * 電源を切るための I/O ポートには書かない。IF=0 の HLT から抜けられるのはリセットと NMI だけなので、
 * これが実際の時間で HALT_TIME 続いたら「止まった」とする。DOS のキー待ち (NP2IDLE の STI・HLT) や
 * W2K の何もしていないときの HLT は IF=1 で、区別できる (調べて確認した)。
 * 数えるのはエミュレータが動いている間だけ。内蔵メニューを開いている間と、裏に回って止められていた間
 * (前に確認してから HALT_GAP より空いたとき) は数えない。内蔵メニューを開いている間に止まったと
 * 見分けたら、確認の画面はメニューを閉じてから出す。
 * 「止まった」は、HLT を抜けたとき (リセット・NMI など、理由を問わず) とステートのロードで解く。
 * 止まっている間はレジュームを書かず、np2sdl2.sav を消す (np2.c)
 */
#define HALT_TIME	2000	/* ms */
#define HALT_GAP	500		/* ms */

static BOOL		s_halted;		/* 止まったと見分けている */
static BOOL		s_haltnotify;	/* 確認の画面をまだ出していない (内蔵メニューを閉じるのを待っている) */
static UINT32	s_haltcount;	/* 条件がそろってから数えた時間 (ms) */
static UINT32	s_haltlast;		/* 前に確認した時刻 */

static void haltclear(void)
{
	if (s_halted) {
		s_halted = FALSE;
		__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "halt: cleared");
		notify(EV_HALT, 0, 0, NULL);
	}
	s_haltnotify = FALSE;
	s_haltcount = 0;
}

void np2bridge_haltcheck(void)
{
#if defined(CPUCORE_IA32)
	UINT32 now;
	UINT32 gap;

	now = GETTICK();
	gap = now - s_haltlast;
	s_haltlast = now;
	if ((!CPU_STAT_HLT) || (CPU_isEI)) {
		haltclear();
		return;
	}
	if (!s_halted) {
		if ((menuvram != NULL) || (gap > HALT_GAP)) {
			return;
		}
		s_haltcount += gap;
		if (s_haltcount < HALT_TIME) {
			return;
		}
		s_halted = TRUE;
		s_haltnotify = TRUE;
		__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "halt: guest halted (HLT with IF=0, eip %08x)", (unsigned)CPU_EIP);
		/* 強制終了などで終了の処理が走らなくても、止まる前の古いレジュームを読まないよう、ここで消す */
		np2_deleteresume();
	}
	if ((s_haltnotify) && (menuvram == NULL)) {
		s_haltnotify = FALSE;
		notify(EV_HALT, 1, 0, NULL);
	}
#endif
}

BOOL np2bridge_halted(void)
{
	return s_halted;
}

static void statefilename(char *path, int size, int slot)
{
	char name[32];

	SDL_snprintf(name, sizeof(name), "np2sdl2.s%02d", slot);
	file_cpyname(path, file_getcd(name), size);
}

static void statesave(int slot)
{
	char path[MAX_PATH];
	int ret;

	statefilename(path, sizeof(path), slot);
	/* D88 のトラックの書き残しを先にファイルへ出す。ステートにはイメージの更新日時が記録されるので、
	 * 後から書くと、ロードのときに「書き換えられている」扱いになる (taskmng.c の裏に回るときと同じ) */
	fddd88_flush();
	/* 失敗しても (途中で止められても) 前のセーブは残す */
	ret = safesave_statsave(path);
	__android_log_print(ret ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, LOG_TAG,
						"state save slot %d: %s", slot, ret ? "failed" : "ok");
	notify(EV_STATE_SAVED, slot, ret ? 1 : 0, NULL);
}

/*
 * ANDROID-SAF: checkdisks の結果の入れ物。行は最大で DISKCHECK_MAX 行と、外れる sxsi のドライブの行
 * (SASI 4 台と SCSI 4 台) で、どれも CHECKLINE_SIZE に収まる。スタックに置かないよう static にする。
 * ロード用 (stateload: エミュレータのスレッドの np2bridge_handle から) とレジューム用
 * (np2bridge_resume: エミュレータのスレッドの起動処理 np2.c から) は、今は同じスレッドだが、
 * 呼ばれ方が変わっても混ざらないよう別々に持つ
 */
#define CHECKINFO_SIZE	((DISKCHECK_MAX + 8) * CHECKLINE_SIZE)
static char s_loadinfo[CHECKINFO_SIZE];
static char s_resumeinfo[CHECKINFO_SIZE];

/*
 * ANDROID-LOADERR: 確認を通ったステートを読む。戻り値は 0:読めた / 3:読めず、今の状態のまま / 4:途中で読めなくなり、
 * リセットした (EV_STATE_LOADED の b と同じ)。途中までしか読めていない本体を動かすと、ゲストがディスクを壊しうる。
 * ディスクも外れているので、np2.cfg の HDD を外さないよう syncdisks は呼ばず、リセットでつなぎ直す。
 * リセットは CD-ROM を入れ直さないので、読む前に入っていたものをここで入れ直す
 */
static int loadstate(const char *path)
{
	char cd[MAX_PATH];
	int ret;

	file_cpyname(cd, sxsi_now(CD_DRV), sizeof(cd));
	ret = statsave_load(path);
	if (ret != STATFLAG_FAILURE) {
		syncdisks();
		return 0;
	}
	__android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "state load failed (%s): %s", (statsave_broken) ? "reset" : "kept", path);
	if (!statsave_broken) {
		return 3;
	}
	pccore_reset();
	if ((cd[0] != '\0') && (sxsi_getdevtype(CD_DRV) == SXSIDEV_CDROM)) {
		sxsi_devclose(CD_DRV);
		sxsi_devopen(CD_DRV, cd);
	}
	return 4;
}

static void stateload(int slot, BOOL force)
{
	char path[MAX_PATH];
	char *info = s_loadinfo;
	int ret;

	statefilename(path, sizeof(path), slot);
	if (file_attr(path) == -1) {
		notify(EV_STATE_LOADED, slot, 2, NULL);
		return;
	}
	/* D88 の書き残しは、比べる前に出す (残すと、セーブの後の書き込みを見逃し、ロードの途中で書かれる) */
	fddd88_flush();
	ret = checkdisks(path, info, sizeof(s_loadinfo));
	if (ret & (~(STATFLAG_DISKCHG | CHECK_CONFLICT))) {
		__android_log_print(ANDROID_LOG_WARN, LOG_TAG, "state load slot %d: incompatible (%d)", slot, ret);
		notify(EV_STATE_LOADED, slot, 1, NULL);
		return;
	}
	if ((ret & CHECK_CONFLICT) && (!force)) {
		/* ディスクがセーブ時と違う: Kotlin 側で確認して force=true で再要求してもらう */
		notify(EV_STATE_CONFLICT, slot, 0, info);
		return;
	}
	ret = loadstate(path);
	if (ret != 3) {
		haltclear();
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "state load slot %d: %s", slot, (ret) ? "failed" : "ok");
	notify(EV_STATE_LOADED, slot, ret, NULL);
}

static SDL_atomic_t s_resumeanswer;		/* -1 = 未回答 / 0 = ロード / 1 = ロードせず起動 / 2 = 終了 */

/* Kotlin: レジュームの確認の答え (Np2Native.answerResume → nativeAnswerResume) */
JNIEXPORT void JNICALL Java_jp_sawada_np2android_Np2Native_nativeAnswerResume(JNIEnv *env, jclass cls, jint answer)
{
	SDL_AtomicSet(&s_resumeanswer, answer);
}

BOOL np2bridge_resume(const char *path)
{
	char *info = s_resumeinfo;
	char stalepath[MAX_PATH];
	BOOL stale;
	int ret;
	int answer;
	SDL_Event e;

	if (file_attr(path) == -1) {
		return FALSE;		/* 初回起動など */
	}
	ret = checkdisks(path, info, sizeof(s_resumeinfo));
	if (ret & (~(STATFLAG_DISKCHG | CHECK_CONFLICT))) {
		__android_log_print(ANDROID_LOG_WARN, LOG_TAG, "resume: incompatible (%d)", ret);
		notify(EV_RESUME, 0, 1, NULL);
		return FALSE;
	}
	/* ANDROID-STALE: レジュームを書いた後にゲストが HDD に書いていれば (sdl2/np2.c の印)、必ず確認を出し、
	   「それでもレジューム」は出さない */
	file_cpyname(stalepath, path, sizeof(stalepath));
	file_catname(stalepath, ".stale", sizeof(stalepath));
	stale = (file_attr(stalepath) != -1) ? TRUE : FALSE;
	if (stale) {
		ret |= CHECK_CONFLICT;
	}
	if (ret & CHECK_CONFLICT) {
		/* Kotlin のダイアログの答えを待つ。Activity が終わるとき (SDL_QUIT) は終了扱い */
		SDL_AtomicSet(&s_resumeanswer, -1);
		notify(EV_RESUME, stale ? 1 : 0, 0, info);
		while ((answer = SDL_AtomicGet(&s_resumeanswer)) < 0) {
			SDL_Delay(50);
			SDL_PumpEvents();
			if (SDL_PeepEvents(&e, 1, SDL_PEEKEVENT, SDL_QUIT, SDL_QUIT) > 0) {
				answer = 2;
				break;
			}
		}
		__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "resume: answer %d", answer);
		if (answer == 2) {
			taskmng_userexit = TRUE;	/* メニューの「終了」と同じく、プロセスも終わらせる */
			return TRUE;
		}
		if ((answer != 0) || (stale)) {
			return FALSE;
		}
	}
	if (loadstate(path) != 0) {
		notify(EV_RESUME, 0, 1, NULL);
		return FALSE;
	}
	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, "resume: ok");
	return FALSE;
}

void np2bridge_diskerror(const char *path)
{
	notify(EV_DISK_ERROR, 0, 0, path);
}

/* ANDROID-KBD: 起動処理 (リセットとレジュームの読み込み) が終わった。ソフトキーの CAPS・カナの表示を
   エミュレータのロック状態に合わせてもらう */
void np2bridge_startupdone(void)
{
	s_keylast = keystat_getlock() & 0xfc;
	s_lockready = 1;
	notify(EV_LOCK_SYNC, 0, 0, NULL);
}

/* ANDROID-KBD: CAPS・カナ (bit0・1) は比べない。この 2 つは Kotlin がソフトキー・外付けキーボードで切り替えて
   表示も持っているので、ここから知らせると、切り替えた直後でキューがまだ届いていないときに古い値で戻してしまう */
void np2bridge_keycheck(void)
{
	REG8 now;

	if (!s_lockready) {
		return;
	}
	now = keystat_getlock() & 0xfc;
	if (now != s_keylast) {
		s_keylast = now;
		notify(EV_LOCK_SYNC, 1, now, NULL);
	}
}

void np2bridge_cpureset(void)
{
	__android_log_print(ANDROID_LOG_WARN, LOG_TAG, "cpu: stopped by ia32_panic, machine reset");
	notify(EV_CPU_RESET, 0, 0, NULL);
}

void np2bridge_fddresult(REG8 drv, const char *path, BOOL success)
{
	int result;

	if (!success) {
		result = 2;
	}
	else {
		result = fdd_diskprotect(drv) ? 1 : 0;
	}
	__android_log_print(success ? ANDROID_LOG_INFO : ANDROID_LOG_WARN, LOG_TAG,
						"fdd%d: %s %s", (int)drv, path, success ? "mounted" : "rejected");
	notify(EV_FDD_SET, drv, result, path);
}

void np2bridge_hddfailed(REG8 drv, const char *path)
{
	if ((path == NULL) || (path[0] == '\0')) {
		return;		/* 設定されていないだけ */
	}
	__android_log_print(ANDROID_LOG_WARN, LOG_TAG, "hdd%02x: %s rejected", (int)drv, path);
	notify(EV_HDD_FAILED, drv, 0, path);
}

/* ---- CD-ROM ---- */

/*
 * CD-ROM を入れ替える。path が NULL か空なら取り出すだけ。
 * sxsi_devopen() は前のイメージを閉じないので (fd とメモリが漏れる)、必ず先に sxsi_devclose() する。
 */
static BOOL cdset(const char *path, BOOL quiet)
{
	if (sxsi_getdevtype(CD_DRV) != SXSIDEV_CDROM) {
		__android_log_print(ANDROID_LOG_WARN, "NP2SAF", "cd: no drive (IDE disabled)");
		notify(EV_CD_SET, 0, 2, path);
		return FALSE;
	}
	sxsi_devclose(CD_DRV);
	if ((path == NULL) || (path[0] == '\0')) {
		__android_log_print(ANDROID_LOG_INFO, "NP2SAF", "cd: ejected");
		notify(EV_CD_SET, 0, 3, NULL);
		return TRUE;
	}
	if (sxsi_devopen(CD_DRV, path) != SUCCESS) {
		__android_log_print(ANDROID_LOG_WARN, "NP2SAF", "cd: %s rejected", path);
		notify(EV_CD_SET, 0, 1, path);
		return FALSE;
	}
	__android_log_print(ANDROID_LOG_INFO, "NP2SAF", "cd: %s inserted", path);
	if (!quiet) {
		notify(EV_CD_SET, 0, 0, path);
	}
	return TRUE;
}

void np2bridge_startupcd(void)
{
	if (s_startupcd[0] != '\0') {
		cdset(s_startupcd, TRUE);	/* 失敗だけ知らせる */
		s_startupcd[0] = '\0';
	}
}

void np2bridge_onexit(void)
{
	if (taskmng_userexit) {
		notify(EV_USER_EXIT, 0, 0, NULL);
	}
}

BOOL np2bridge_handle(const SDL_Event *e)
{
	const SDL_UserEvent *u;
	char *path;

	if (e->type != SDL_USEREVENT) {
		return FALSE;
	}
	u = &e->user;
	switch (u->code) {
		case NP2CMD_KEYDOWN:
#if !defined(NDEBUG)
			__android_log_print(ANDROID_LOG_DEBUG, "np2key", "down %02x", (int)(intptr_t)u->data1);
#endif
			keystat_keydown((REG8)(intptr_t)u->data1);
			break;

		case NP2CMD_KEYUP:
#if !defined(NDEBUG)
			__android_log_print(ANDROID_LOG_DEBUG, "np2key", "up   %02x", (int)(intptr_t)u->data1);
#endif
			keystat_keyup((REG8)(intptr_t)u->data1);
			break;

		case NP2CMD_KEYALLRELEASE:
			keystat_allrelease();
			mousemng_releaseall();
			break;

		case NP2CMD_MOUSEMOVE:
			mousemng_move((float)(intptr_t)u->data1, (float)(intptr_t)u->data2);
			break;

		case NP2CMD_MOUSEBUTTON:
			/* ANDROID-MOUSE: ソフトキー・物理キーボードの L・R */
			mousemng_hold((int)(intptr_t)u->data1, MOUSEMNG_BYKEY, (intptr_t)u->data2 != 0);
			break;

		case NP2CMD_SETFDD:
			path = (char *)u->data2;
			diskdrv_setfdd((REG8)(intptr_t)u->data1, path, 0);
			SDL_free(path);
			break;

		case NP2CMD_SETHDD:
			path = (char *)u->data2;
			diskdrv_setsxsi((REG8)(intptr_t)u->data1, path);
			SDL_free(path);
			break;

		case NP2CMD_SETCD:
			path = (char *)u->data2;
			cdset(path, FALSE);
			SDL_free(path);
			break;

		case NP2CMD_MENU:
			if (menuvram == NULL) {
				mousemng_releaseall();
				sysmenu_menuopen(0, 0, 0);
			}
			else {
				menubase_close();
			}
			break;

		case NP2CMD_RESET:
			pccore_cfgupdate();
			pccore_reset();
			haltclear();
			break;

		case NP2CMD_STATESAVE:
			statesave((int)(intptr_t)u->data1);
			break;

		case NP2CMD_STATELOAD:
			stateload((int)(intptr_t)u->data1, (intptr_t)u->data2 != 0);
			break;

		case NP2CMD_EXIT:
			taskmng_exit();
			break;

		case NP2CMD_REDRAW:
			taskmng_requestredraw();
			break;

		case NP2CMD_SETHOSTDRV:
			np2bridge_hostdrv();
			break;

		case NP2CMD_SETSYSIOMSK:
			np2bridge_sysiomsk();
			break;

		case NP2CMD_SETMACHINE:
			setmachine((int)(intptr_t)u->data1, (int)(intptr_t)u->data2);
			break;

		case NP2CMD_SETSOUND:
			setsound((UINT32)(intptr_t)u->data1, (UINT)(intptr_t)u->data2);
			break;

		case NP2CMD_SETSOUNDVOL:
			setsoundvol((UINT32)(intptr_t)u->data1, (UINT32)(intptr_t)u->data2);
			break;

		case NP2CMD_SETSCREEN:		/* ANDROID-WAB */
			setscreen((int)(intptr_t)u->data1, (int)(intptr_t)u->data2);
			break;

		case NP2CMD_SETLAN:			/* ANDROID-LAN */
			setlan((int)(intptr_t)u->data1, (int)(intptr_t)u->data2);
			break;

		case NP2CMD_SETCDPOS:		/* ANDROID-CDPOS */
			setcdpos((int)(intptr_t)u->data1);
			break;

		case NP2CMD_SETCPU:			/* ANDROID-CPU586 */
			setcpu((int)(intptr_t)u->data1);
			break;

		default:
			return FALSE;
	}
	return TRUE;
}
