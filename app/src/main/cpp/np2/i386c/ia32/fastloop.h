/*
 * ANDROID-FAST: よく使う命令をまとめて実行するループ (fastloop.c)
 */

#ifndef	IA32_CPU_FASTLOOP_H__
#define	IA32_CPU_FASTLOOP_H__

/* 近道の表 (ANDROID-TLB) を使うので、近道が無いとき・ほかのコンパイラ・ビッグ エンディアンでは使わない */
#if defined(IA32_TLB_HOSTPTR) && !defined(IA32_NO_FASTLOOP) && defined(__GNUC__) && defined(BYTESEX_LITTLE) \
    && !defined(ENABLE_TRAP) && !defined(IA32_INSTRUCTION_TRACE) && !defined(DEBUG)
#define	IA32_FASTLOOP
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if defined(IA32_FASTLOOP)
void ia32_fastloop(void);
#endif

#ifdef __cplusplus
}
#endif

#endif	/* IA32_CPU_FASTLOOP_H__ */
