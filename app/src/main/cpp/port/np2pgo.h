/**
 * @file	np2pgo.h
 * @brief	ANDROID-PGO: 最適化の記録を取るビルドで、記録をファイルに書く (pgo/README.txt)
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* 記録を取るビルド (NP2_PGO_GENERATE) のほかでは、何もしない */
void np2pgo_init(const char *dir);
void np2pgo_write(void);

#ifdef __cplusplus
}
#endif
