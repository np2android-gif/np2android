
#ifdef __cplusplus
extern "C" {
#endif

extern	BOOL	task_avail;

void taskmng_initialize(void);
void taskmng_exit(void);
void taskmng_rol(void);
#define	taskmng_isavail()		(task_avail)
BOOL taskmng_sleep(UINT32 tick);
#if defined(__ANDROID__)	/* ANDROID-WAIT: 入力が来るまで、または ms まで眠る (port/taskmng.c) */
BOOL taskmng_wait(UINT32 ms);
/* ANDROID-BGSTOP: 裏に回ってレジュームを保存してから、表に戻るまで TRUE */
BOOL taskmng_isbackground(void);
#endif

#ifdef __cplusplus
}
#endif

