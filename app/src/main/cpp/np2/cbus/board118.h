/**
 * @file	board118.h
 * @brief	Interface of PC-9801-118
 */

#pragma once

#include "pccore.h"

#ifdef __cplusplus
extern "C"
{
#endif

void board118_reset(const NP2CFG *pConfig);
void board118_bind(void);
void board118_resetwss(const NP2CFG *pConfig, BOOL with86);	/* ANDROID-WSS */
void board118_bindwss(void);
REG8 board118_wssid(void);		/* ANDROID-WSSNT4 */

#ifdef __cplusplus
}
#endif
