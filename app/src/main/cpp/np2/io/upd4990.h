
#define UPD4990_REGLEN	8

typedef struct {
	UINT8	last;
	UINT8	cmd;
	UINT8	serial;
	UINT8	parallel;
	UINT8	reg[UPD4990_REGLEN];
	UINT	pos;
	UINT8	cdat;
	UINT8	regsft;
} _UPD4990, *UPD4990;

/* ANDROID-HRTIMER: PC-9821 の高分解能タイマー (NP21/W rev107 の SUPPORT_HRTIMER と同じ動き)。
 * ステートの "uPD4990HRT" に入る */
typedef struct {
	UINT32	div;			/* IRQ15 の間隔 (1 秒に何回か。64・32・16、0 は止める) */
	UINT32	io22;			/* I/O 22h に書いた値 */
	UINT32	divcounter;		/* 1/64 秒のイベントを数える (IRQ15 用) */
	UINT32	divcounter32;	/* 同 (0000:04F1 を 1/32 秒ごとに足す用) */
} _UPD4990HRT, *UPD4990HRT;

/* 0000:04F3 の上 2 ビット (経過日数) の初めの値 (NP21/W は 0x400000) */
#ifndef UPD4990HRT_DAYBITS
#define UPD4990HRT_DAYBITS	0
#endif


#ifdef __cplusplus
extern "C" {
#endif

void uPD4990_reset(const NP2CFG *pConfig);
void uPD4990_bind(void);
void uPD4990_hrtimer_statreset(void);
void uPD4990_hrtimer_biosinit(void);
void upd4990_hrtimer_proc(struct _neventitem *item);

#ifdef __cplusplus
}
#endif

