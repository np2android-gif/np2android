#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"cs4231io.h"
#include	"sound.h"
#include	"fmboard.h"

/* ANDROID-WSS: F40h～F47h・F4Ah～F4Bh の動きとレジスタの初期値は NP21/W rev107 (cbus/cs4231io.c) から取り込んだ。
 * 修正 BSD ライセンス (NP2 developer team)。C24h～C2Dh は今までのまま。
 * Mate-X PCM のボードは cs4231io_resetwss で IRQ・DMA・ID のポートを決める */

static const UINT8 cs4231dma[] = {0xff,0x00,0x01,0x03,0xff,0x00,0x01,0x03};
/* ANDROID-WSSIRQ5: F40h のビット 3～5 が 2 のときは IRQ 5 (INT1)。元の表は 6 で、IRQ 5 を選ぶとドライバが割り込みを
 * 受け取れず、LAN (IRQ 6) の割り込みにもなっていた */
static const UINT8 cs4231irq[] = {0xff,0x03,0x05,0x0a,0x0c,0xff,0xff,0xff};

static int s_acicounter;

/* ANDROID-WSSNT4: PC-9801-86 + Mate-X PCM で、Windows NT 4.0 の 2 つのドライバを両方動かすためのしるし。
 * 86 と Mate-X PCM のドライバは、どちらも音源の ID を A460h だけで調べ、B460h は見ない。1 つの値では
 * 両方は動かない。Mate-X PCM のドライバは、A460h を見る直前に「548Eh に 03h を書く → F43h を読む」ので、
 * この並びの次の 1 回だけ、A460h で Mate-X PCM の ID を答える (実機には無い動き)。そのほかは 86 の値のまま。
 * しるしは起動のときの一瞬だけ使うので、ステートには入れない。立つのは PC-9801-86 + Mate-X PCM のときだけ
 * 0: なし、1: 548Eh に 03h を書いた、2: 続けて F43h を読んだ */
static UINT8 s_idstep;

void cs4231io_idstart(void) {

	s_idstep = 1;
}

BOOL cs4231io_idtake(void) {

	BOOL	r;

	r = (s_idstep == 2);
	s_idstep = 0;
	return(r);
}


static void IOOUTCALL csctrl_oc24(UINT port, REG8 dat) {

	cs4231.portctrl = dat;
	(void)port;
}

static void IOOUTCALL csctrl_oc2b(UINT port, REG8 dat) {

	UINT	num;

	if ((cs4231.portctrl & 0x28) == 0x20) {
		num = cs4231.portctrl & 7;
		if ((num == 0) || (num == 5)) {
			cs4231.port[num] &= 0xff00;
			cs4231.port[num] |= dat;
		}
	}
	(void)port;
}

static void IOOUTCALL csctrl_oc2d(UINT port, REG8 dat) {

	UINT	num;

	if ((cs4231.portctrl & 0x2f) == 0x20) {
		num = cs4231.portctrl & 7;
		if ((num == 0) || (num == 5)) {
			cs4231.port[num] &= 0x00ff;
			cs4231.port[num] |= (dat << 8);
		}
	}
	(void)port;
}

static REG8 IOINPCALL csctrl_ic24(UINT port) {

	(void)port;
	return(0x80 | cs4231.portctrl);
}

static REG8 IOINPCALL csctrl_ic2b(UINT port) {

	UINT	num;

	(void)port;
	num = cs4231.portctrl & 0x07;
	return((REG8)(cs4231.port[num] & 0xff));
}

static REG8 IOINPCALL csctrl_ic2d(UINT port) {

	UINT	num;

	(void)port;
	num = cs4231.portctrl & 0x07;
	return((REG8)(cs4231.port[num] >> 8));
}


// ----

/* ANDROID-WSS: レジスタの初期値 (NP21/W の cs4231io_reset_ex。PC-9821Nr166 の値) */
static void setinitreg(REG8 chipid) {

	cs4231.reg.aux1_l = 0x88;
	cs4231.reg.aux1_r = 0x88;
	cs4231.reg.aux2_l = 0x88;
	cs4231.reg.aux2_r = 0x88;
	cs4231.reg.iface = 0x08;
	cs4231.reg.mode_id = 0xca;			// ID 1010b、ビット 7 は 1
	cs4231.reg.featurefunc[0] = 0x80;
	cs4231.reg.line_l = 0x88;
	cs4231.reg.line_r = 0x88;
	cs4231.reg.reserved1 = 0x80;
	cs4231.reg.reserved2 = 0x80;
	cs4231.reg.chipid = chipid;
	cs4231.reg.monoinput = 0xc0;
	cs4231.reg.reserved3 = 0x80;
	cs4231.reg.reserved4 = 0x80;
	cs4231.intflag = 0xcc;
	s_acicounter = 0;
}

static void setadrs(REG8 adrs) {

	cs4231.adrs = adrs;
	cs4231.dmairq = cs4231irq[(adrs >> 3) & 7];
	cs4231.dmach = cs4231dma[adrs & 7];
}

static void attachdma(void) {

	if (cs4231.dmach != 0xff) {
		dmac_attach(DMADEV_CS4231, cs4231.dmach);
	}
}

void cs4231io_reset(void) {

	s_idstep = 0;
	cs4231.enable = 1;
	setadrs(0x22);
	cs4231.port[0] = 0x0f40;
	cs4231.port[1] = 0xa460;
	cs4231.port[2] = 0x0f48;
	cs4231.port[4] = 0x0188;
	cs4231.port[5] = 0x0f4a;
	setinitreg(0xa2);
	attachdma();

	TRACEOUT(("CS4231 - IRQ = %d", cs4231.dmairq));
	TRACEOUT(("CS4231 - DMA channel = %d", cs4231.dmach));
}

/* ANDROID-WSS: Mate-X PCM。irq は 3・5・10・12、dma は 0・1・3、idport は A460h (Mate-X PCM) か B460h (86 と一緒のとき) */
void cs4231io_resetwss(UINT8 irq, UINT8 dma, UINT16 idport) {

	REG8	adrs;

	s_idstep = 0;
	cs4231.enable = 1;
	adrs = 0;
	switch (irq) {
		case 3:		adrs |= (1 << 3);	break;
		case 5:		adrs |= (2 << 3);	break;
		case 10:	adrs |= (3 << 3);	break;
		case 12:	adrs |= (4 << 3);	break;
	}
	switch (dma) {
		case 0:		adrs |= 1;	break;
		case 1:		adrs |= 2;	break;
		case 3:		adrs |= 3;	break;
	}
	setadrs(adrs);
	cs4231.port[0] = 0x0f40;
	cs4231.port[1] = idport;
	cs4231.port[2] = 0x0f48;
	cs4231.port[5] = 0x0f4a;
	setinitreg(0x80);
	attachdma();
}

void cs4231io_bind(void) {

	sound_streamregist(&cs4231, (SOUNDCB)cs4231_getpcm);
	iocore_attachout(0xc24, csctrl_oc24);
	iocore_attachout(0xc2b, csctrl_oc2b);
	iocore_attachout(0xc2d, csctrl_oc2d);
	iocore_attachinp(0xc24, csctrl_ic24);
	iocore_attachinp(0xc2b, csctrl_ic2b);
	iocore_attachinp(0xc2d, csctrl_ic2d);
}

void IOOUTCALL cs4231io0_w8(UINT port, REG8 value) {

	s_idstep = 0;
	switch(port - cs4231.port[0]) {
		case 0x00:		// IRQ・DMA
			setadrs((REG8)(value & ~0x40));
			dmac_detach(DMADEV_CS4231);
			if (cs4231.dmach != 0xff) {
				if ((cs4231.adrs >> 2) & 1) {
					dmac_attach(DMADEV_NONE, (REG8)((cs4231.dmach == 0) ? 1 : 0));
				}
				dmac_attach(DMADEV_CS4231, cs4231.dmach);
			}
			break;

		case 0x04:		// Index Address Register (R0)
			if (!(cs4231.index & MCE) && (value & MCE) && (cs4231.reg.iface & (CAL0 | CAL1))) {
				s_acicounter = 1;
			}
			if (!(cs4231.index & MCE)) {
				cs4231.intflag |= (PRDY | CRDY);
			}
			cs4231.index = value & ~(INIT | TRD);
			break;

		case 0x05:		// Indexed Data Register (R1)
			cs4231_control(cs4231.index & 0x1f, value);
			break;

		case 0x06:		// Status Register (R2): 書くと割り込みを消す
			if ((cs4231.intflag & INt) && (cs4231.dmairq != 0xff)) {
				pic_resetirq(cs4231.dmairq);
			}
			cs4231.intflag &= ~INt;
			cs4231.reg.featurestatus &= ~(PI | TI | CI);
			break;

		case 0x07:		// PIO Data Register (R3)
			cs4231_datasend(value);
			break;
	}
}

REG8 IOINPCALL cs4231io0_r8(UINT port) {

	switch(port - cs4231.port[0]) {
		case 0x00:
			return(cs4231.adrs);

		case 0x03:		// Windows Sound System ID
			if (s_idstep == 1) {
				s_idstep = 2;
			}
			return(0x04);

		case 0x04:		// Index Address Register (R0)
			return(cs4231.index & ~(INIT | TRD | MCE));

		case 0x05:		// Indexed Data Register (R1)
			switch (cs4231.index & 0x1f) {
				case 0x0b:		// I11: キャリブレーションの間は ACI を 1 回立てる
					if (s_acicounter) {
						s_acicounter--;
						cs4231.reg.errorstatus |= ACI;
					}
					else {
						cs4231.reg.errorstatus &= ~ACI;
					}
					break;

				case 0x0d:		// I13
					return(0);
			}
			return(*(((UINT8 *)(&cs4231.reg)) + (cs4231.index & 0x1f)));

		case 0x06:		// Status Register (R2)
			if (cs4231.reg.errorstatus & (1 << 6)) {
				cs4231.intflag |= SER;
			}
			return(cs4231.intflag);

		case 0x07:		// PIO Data Register (R3)
			/* ANDROID-WSSCAP: 録音中は、録音の形式の無音を返す */
			if ((cs4231.reg.iface & (CEN | CPIO)) == (CEN | CPIO)) {
				return(cs4231_capsilence());
			}
			return(0x80);
	}
	return(0);
}

void IOOUTCALL cs4231io5_w8(UINT port, REG8 value) {

	switch(port - cs4231.port[5]) {
		case 0x00:
			cs4231.extindex = value;
			break;

		case 0x01:
			switch (cs4231.extindex) {
				case 0x02: case 0x03: case 0x30: case 0x31: case 0x32:
				case 0x33: case 0x34: case 0x35: case 0x36:
					cs4231.devvolume[cs4231.extindex] = value;
					break;
			}
			break;
	}
}

REG8 IOINPCALL cs4231io5_r8(UINT port) {

	switch(port - cs4231.port[5]) {
		case 0x00:
			return(cs4231.extindex);

		case 0x01:
			switch (cs4231.extindex) {
				case 0x01:
					return(0);				// means opna int5
				case 0x02: case 0x03: case 0x30: case 0x31: case 0x32:
				case 0x33: case 0x34: case 0x35: case 0x36:
					return(cs4231.devvolume[cs4231.extindex]);
			}
			break;
	}
	return(0xff);
}
