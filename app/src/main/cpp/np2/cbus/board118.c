/**
 * @file	board118.c
 * @brief	Implementation of PC-9801-118
 */

#include "compiler.h"
#include "board118.h"
#include "pccore.h"
#include "iocore.h"
#include "cbuscore.h"
#include "cs4231io.h"
#include "sound/fmboard.h"
#include "sound/sound.h"
#include "sound/soundrom.h"

static void IOOUTCALL ymf_o188(UINT port, REG8 dat)
{
	g_opna[0].s.addrl = dat;
	g_opna[0].s.addrh = 0;
	g_opna[0].s.data = dat;
	(void)port;
}

static void IOOUTCALL ymf_o18a(UINT port, REG8 dat)
{
	g_opna[0].s.data = dat;
	if (g_opna[0].s.addrh != 0) {
		return;
	}

	opna_writeRegister(&g_opna[0], g_opna[0].s.addrl, dat);

	(void)port;
}

static void IOOUTCALL ymf_o18c(UINT port, REG8 dat)
{
	if (g_opna[0].s.extend)
	{
		g_opna[0].s.addrl = dat;
		g_opna[0].s.addrh = 1;
		g_opna[0].s.data = dat;
	}
	(void)port;
}

static void IOOUTCALL ymf_o18e(UINT port, REG8 dat)
{
	if (!g_opna[0].s.extend)
	{
		return;
	}
	g_opna[0].s.data = dat;

	if (g_opna[0].s.addrh != 1)
	{
		return;
	}

	opna_writeExtendedRegister(&g_opna[0], g_opna[0].s.addrl, dat);

	(void)port;
}

static REG8 IOINPCALL ymf_i188(UINT port)
{
	(void)port;
	return g_opna[0].s.status;
}

static REG8 IOINPCALL ymf_i18a(UINT port)
{
	UINT nAddress;

	if (g_opna[0].s.addrh == 0)
	{
		nAddress = g_opna[0].s.addrl;
		if (nAddress == 0x0e)
		{
			return fmboard_getjoy(&g_opna[0]);
		}
		else if (nAddress < 0x10)
		{
			return opna_readRegister(&g_opna[0], nAddress);
		}
		else if (nAddress == 0xff)
		{
			return 1;
		}
	}

	(void)port;
	return g_opna[0].s.data;
}

static REG8 IOINPCALL ymf_i18c(UINT port)
{
	if (g_opna[0].s.extend)
	{
		return (g_opna[0].s.status & 3);
	}

	(void)port;
	return 0xff;
}

static void extendchannel(REG8 enable)
{
	g_opna[0].s.extend = enable;
	if (enable)
	{
		opngen_setcfg(&g_opna[0].opngen, 6, OPN_STEREO | 0x007);
	}
	else
	{
		opngen_setcfg(&g_opna[0].opngen, 3, OPN_MONORAL | 0x007);
		rhythm_setreg(&g_opna[0].rhythm, 0x10, 0xff);
	}
}

static void IOOUTCALL ymf_oa460(UINT port, REG8 dat)
{
	cs4231.extfunc = dat;
	extendchannel((REG8)(dat & 1));
	(void)port;
}

static REG8 IOINPCALL ymf_ia460(UINT port)
{
	(void)port;
	return (0x80 | (cs4231.extfunc & 1));
}


// ----

static const IOOUT ymf_o[4] = {
			ymf_o188,	ymf_o18a,	ymf_o18c,	ymf_o18e};

static const IOINP ymf_i[4] = {
			ymf_i188,	ymf_i18a,	ymf_i18c,	NULL};

/**
 * Reset
 * @param[in] pConfig A pointer to a configure structure
 */
void board118_reset(const NP2CFG *pConfig)
{
	opna_reset(&g_opna[0], OPNA_MODE_2608 | OPNA_HAS_TIMER | OPNA_S98);
	opna_timer(&g_opna[0], 0xd0, NEVENT_FMTIMERA, NEVENT_FMTIMERB);

	opngen_setcfg(&g_opna[0].opngen, 3, OPN_STEREO | 0x038);
	cs4231io_reset();
	soundrom_load(0xcc000, OEMTEXT("118"));
	fmboard_extreg(extendchannel);

	(void)pConfig;
}

/**
 * Bind
 */
void board118_bind(void)
{
	opna_bind(&g_opna[0]);
	cs4231io_bind();
	cbuscore_attachsndex(0x188, ymf_o, ymf_i);
	iocore_attachout(0xa460, ymf_oa460);
	iocore_attachinp(0xa460, ymf_ia460);
}


/* ANDROID-WSS: Mate-X PCM (Windows Sound System)。NP21/W rev107 (cbus/board118.c) と同じく、CS4231 と
 * ID のポート (Mate-X PCM は A460h、86 と一緒のときは B460h) と 881Eh だけを付ける。FM は無い */

static REG8 s_wssid;

static void IOOUTCALL wss_oa460(UINT port, REG8 dat)
{
	cs4231.extfunc = dat;
	(void)port;
}

REG8 board118_wssid(void)
{
	return (REG8)(s_wssid | (cs4231.extfunc & 1));
}

static REG8 IOINPCALL wss_ia460(UINT port)
{
	(void)port;
	return board118_wssid();
}

/* ANDROID-WSSNT4: Windows NT 4.0 の Mate-X PCM のドライバが調べ始めた (cs4231io.c を参照)。読みの答えは変えない */
static void IOOUTCALL wss_o548e(UINT port, REG8 dat)
{
	if (dat == 0x03)
	{
		cs4231io_idstart();
	}
	(void)port;
}

/* ソフトウェア DIP スイッチ (NP21/W の wss_i881e と同じ値) */
static REG8 IOINPCALL wss_i881e(UINT port)
{
	UINT ret;

	ret = 0x64 | ((cs4231.dmairq - 1) << 3);
	if (((cs4231.dmairq - 1) == 1) || ((cs4231.dmairq - 1) == 2))
	{
		ret |= 0x80;
	}
	(void)port;
	return (REG8)ret;
}

/**
 * Reset (Mate-X PCM)
 * @param[in] pConfig A pointer to a configure structure
 * @param[in] with86 TRUE when used with PC-9801-86
 */
void board118_resetwss(const NP2CFG *pConfig, BOOL with86)
{
	s_wssid = pConfig->sndwssid;
	cs4231io_resetwss(pConfig->sndwssirq, pConfig->sndwssdma, (with86) ? 0xb460 : 0xa460);
}

/**
 * Bind (Mate-X PCM)
 */
void board118_bindwss(void)
{
	cs4231io_bind();
	iocore_attachout(cs4231.port[1], wss_oa460);
	iocore_attachinp(cs4231.port[1], wss_ia460);
	iocore_attachinp(0x881e, wss_i881e);
	if (cs4231.port[1] == 0xb460)
	{
		iocore_attachout(0x548e, wss_o548e);		/* ANDROID-WSSNT4: 86 と一緒のときだけ */
	}
}
