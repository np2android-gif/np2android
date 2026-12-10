/*
 * ANDROID-LAN: LGY-98 と外をつなぐ所 (net_android.c)。NP21/W の net.c (Windows の TAP) の代わり。
 * 使う前に pccore.h を読み込んでおくこと (net.h が NP2CFG を使う)。
 */
#pragma once

#if defined(SUPPORT_NET)

#include	"net.h"

#ifdef __cplusplus
extern "C" {
#endif

/* NAT から届いたパケットを LGY-98 に渡す。エミュレータのスレッドから 1 フレームに 1 回呼ぶ */
void np2net_android_poll(void);

/* 端末の DNS サーバー (IPv4、ネットワークのバイト順) を渡す。count が 0 なら「無い」。どのスレッドから呼んでもよい */
void np2net_android_setdns(const UINT32 *addrs, int count);

/* NAT が動いているか (今の LGY-98 がオンか) */
int np2net_android_running(void);

/* LGY-98 の MAC アドレス (np2cfg.lgy98mac) が全部 0 なら作って np2.cfg に書く。エミュレータのスレッドから呼ぶ */
void np2net_android_ensuremac(void);

#ifdef __cplusplus
}
#endif

#endif	/* SUPPORT_NET */
