
#ifdef __cplusplus
extern "C" {
#endif

void timing_reset(void);
void timing_setrate(UINT lines, UINT crthz);
void timing_setcount(UINT value);
UINT timing_getcount(void);
#if defined(__ANDROID__)
UINT timing_getremain(UINT cnt);	/* ANDROID-WAIT (Q19b) */
#endif

#ifdef __cplusplus
}
#endif

