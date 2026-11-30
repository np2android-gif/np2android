
#ifdef __cplusplus
extern "C" {
#endif

extern	BOOL	task_avail;

void taskmng_initialize(void);
void taskmng_exit(void);
void taskmng_rol(void);
#define	taskmng_isavail()		(task_avail)
BOOL taskmng_sleep(UINT32 tick);
#if defined(__ANDROID__)	/* ANDROID-WAIT: 入力が来るまで、または ms まで眠る (port/taskmng.c、Q19b) */
BOOL taskmng_wait(UINT32 ms);
#endif

#ifdef __cplusplus
}
#endif

