#include	"compiler.h"
#include	"pccore.h"
#include	"fdd/diskdrv.h"
#include	"fdd/fdd_mtr.h"
#include	"timing.h"


#define	MSSHIFT		16

typedef struct {
	UINT32	tick;
	UINT32	msstep;
	UINT	cnt;
	UINT32	fraction;
} TIMING;

static	TIMING	timing;


void timing_reset(void) {

	timing.tick = GETTICK();
	timing.cnt = 0;
	timing.fraction = 0;
}

void timing_setrate(UINT lines, UINT crthz) {

	timing.msstep = (crthz << (MSSHIFT - 3)) / lines / (1000 >> 3);
}

void timing_setcount(UINT value) {

	timing.cnt = value;
}

UINT timing_getcount(void) {

	UINT32	ticknow;
	UINT32	span;
	UINT32	fraction;

	ticknow = GETTICK();
	span = ticknow - timing.tick;
	if (span) {
		timing.tick = ticknow;
		fddmtr_callback(ticknow);

		if (span >= 1000) {
			span = 1000;
		}
		fraction = timing.fraction + (span * timing.msstep);
		timing.cnt += fraction >> MSSHIFT;
		timing.fraction = fraction & ((1 << MSSHIFT) - 1);
	}
	return(timing.cnt);
}

#if defined(__ANDROID__)
/* ANDROID-WAIT: こまの数が cnt になるまでの残りの時間 (ms、切り上げ)。もう cnt 以上なら 0 (Q19b)。
   processwait が、次のこままで 1 回で眠るのに使う */
UINT timing_getremain(UINT cnt) {

	UINT	now;
	UINT32	need;

	now = timing_getcount();
	if ((now >= cnt) || (timing.msstep == 0)) {
		return(0);
	}
	need = ((UINT32)(cnt - now) << MSSHIFT) - timing.fraction;
	return((need + timing.msstep - 1) / timing.msstep);
}
#endif

