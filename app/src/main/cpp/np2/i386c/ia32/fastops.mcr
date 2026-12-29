/*
 * ANDROID-FAST: 命令の本体。fastloop.mcr から、OS (オペランドの大きさ)、V (ラベルの名前)、SEG_D・SEG_S (DS・SS を
 * 使うアドレスのセグメント) を変えて 3 回読み込む。クロックの数は、instructions/ の同じ命令と同じ。
 * どの命令も、近道の場所を全部得てから (goto slow が無くなってから) レジスタ・メモリ・フラグを変える
 */

#if OS == 32
#define	UV		UINT32
#define	SV		SINT32
#define	OSLEN		4
#define	REGV(n)		CPU_REGS_DWORD(n)
#define	LOADV(ptr)	LOADINTELDWORD(ptr)
#define	STOREV(ptr, v)	do { STOREINTELDWORD(ptr, (v)); } while (0)
#define	SETFV(r, c)	fr = (r); fc = (c)
#define	MSBV		0x80000000
#else
#define	UV		UINT16
#define	SV		SINT16
#define	OSLEN		2
#define	REGV(n)		CPU_REGS_WORD(n)
#define	LOADV(ptr)	((UINT32)LOADINTELWORD(ptr))
#define	STOREV(ptr, v)	do { STOREINTELWORD(ptr, (UINT16)(v)); } while (0)
#define	SETFV(r, c)	fr = (UINT32)(SINT32)(SINT16)(r); fc = ((c) << 16) | ((c) & 8)
#define	MSBV		0x8000
#endif

#define	RM		(op & 7)
#define	RG		((op >> 3) & 7)

	/* ADD OR ADC SBB AND SUB XOR CMP。w = 結果を書くか、cm = r/m がメモリのときのクロック (書く側)、ci = AL・EAX と即値 */
#define	ALUOPS(n, w, cm, ci, EA) \
V(n##ebgb): \
	op = *p++; \
	{ \
		const UINT32 s = FR8(RG); \
		UINT32 d, r, c; \
		if (op >= 0xc0) { \
			d = FR8(RM); \
			DO_##n(r, c, d, s); \
			if (w) \
				FR8(RM) = (UINT8)r; \
			SETF8(r, c); \
			NEXT(2); \
		} else { \
			UINT8 *ptr; \
			EA(op); \
			if (w) { \
				WRPTR(ptr, seg, ea, 1); \
			} else { \
				RDPTR(ptr, seg, ea, 1); \
			} \
			d = *ptr; \
			DO_##n(r, c, d, s); \
			if (w) \
				*ptr = (UINT8)r; \
			SETF8(r, c); \
			NEXT(cm); \
		} \
	} \
V(n##evgv): \
	op = *p++; \
	{ \
		const UINT32 s = REGV(RG); \
		UINT32 d, r, c; \
		if (op >= 0xc0) { \
			d = REGV(RM); \
			DO_##n(r, c, d, s); \
			if (w) \
				REGV(RM) = (UV)r; \
			SETFV(r, c); \
			NEXT(2); \
		} else { \
			UINT8 *ptr; \
			EA(op); \
			if (w) { \
				WRPTR(ptr, seg, ea, OSLEN); \
			} else { \
				RDPTR(ptr, seg, ea, OSLEN); \
			} \
			d = LOADV(ptr); \
			DO_##n(r, c, d, s); \
			if (w) \
				STOREV(ptr, r); \
			SETFV(r, c); \
			NEXT(cm); \
		} \
	} \
V(n##gbeb): \
	op = *p++; \
	{ \
		UINT32 s, r, c; \
		const UINT32 d = FR8(RG); \
		SINT32 clk = 2; \
		if (op >= 0xc0) { \
			s = FR8(RM); \
		} else { \
			const UINT8 *ptr; \
			EA(op); \
			RDPTR(ptr, seg, ea, 1); \
			s = *ptr; \
			clk = cm; \
		} \
		DO_##n(r, c, d, s); \
		if (w) \
			FR8(RG) = (UINT8)r; \
		SETF8(r, c); \
		NEXT(clk); \
	} \
V(n##gvev): \
	op = *p++; \
	{ \
		UINT32 s, r, c; \
		const UINT32 d = REGV(RG); \
		SINT32 clk = 2; \
		if (op >= 0xc0) { \
			s = REGV(RM); \
		} else { \
			const UINT8 *ptr; \
			EA(op); \
			RDPTR(ptr, seg, ea, OSLEN); \
			s = LOADV(ptr); \
			clk = cm; \
		} \
		DO_##n(r, c, d, s); \
		if (w) \
			REGV(RG) = (UV)r; \
		SETFV(r, c); \
		NEXT(clk); \
	} \
V(n##alib): \
	{ \
		UINT32 r, c; \
		const UINT32 d = CPU_AL; \
		const UINT32 s = *p++; \
		DO_##n(r, c, d, s); \
		if (w) \
			CPU_AL = (UINT8)r; \
		SETF8(r, c); \
		NEXT(ci); \
	} \
V(n##aiv): \
	{ \
		UINT32 r, c; \
		const UINT32 d = REGV(0); \
		const UINT32 s = LOADV(p); \
		p += OSLEN; \
		DO_##n(r, c, d, s); \
		if (w) \
			REGV(0) = (UV)r; \
		SETFV(r, c); \
		NEXT(ci); \
	}
	ALUOPS(ADD, 1, 7, 2, CALCEA_HOT)
	ALUOPS(OR, 1, 7, 3, CALCEA_CALL)
	ALUOPS(ADC, 1, 7, 2, CALCEA_CALL)
	ALUOPS(SBB, 1, 7, 2, CALCEA_CALL)
	ALUOPS(AND, 1, 7, 3, CALCEA_CALL)
	ALUOPS(SUB, 1, 7, 2, CALCEA_CALL)
	ALUOPS(XOR, 1, 7, 3, CALCEA_CALL)
	ALUOPS(CMP, 0, 5, 2, CALCEA_HOT)
#undef	ALUOPS

V(inc):
	{
		const UINT32 r = (UV)(REGV(RM) + 1);
		REGV(RM) = (UV)r;
		fr = (UINT32)(SINT32)(SV)r;
		SETF_INCDEC(r == MSBV, (r & 15) == 0);
		NEXT(2);
	}
V(dec):
	{
		const UINT32 r = (UV)(REGV(RM) - 1);
		REGV(RM) = (UV)r;
		fr = (UINT32)(SINT32)(SV)r;
		SETF_INCDEC(r == MSBV - 1, (r & 15) == 15);
		NEXT(2);
	}

#define	PUSHV(val, clk) \
do { \
	UINT8 *__ptr; \
	const UINT32 __v = (val); \
	const UINT32 __sp = EIPMASK(SPREG - OSLEN); \
	WRPTR(__ptr, CPU_SS_INDEX, __sp, OSLEN); \
	STOREV(__ptr, __v); \
	SPREG = __sp; \
	NEXT(clk); \
} while (/*CONSTCOND*/ 0)
V(push):
	PUSHV(REGV(RM), 3);
V(pushib):
	{
		const UINT32 v = IMM8S;
		p++;
		PUSHV(v, 3);
	}
V(pushiv):
	{
		const UINT32 v = LOADV(p);
		p += OSLEN;
		PUSHV(v, 3);
	}
V(pop):
	{
		const UINT8 *ptr;
		UINT32 v;
		RDPTR(ptr, CPU_SS_INDEX, SPREG, OSLEN);
		v = LOADV(ptr);
		SPREG += OSLEN;
		REGV(RM) = (UV)v;
		NEXT(5);
	}

	/* MUL・IMUL は ZF・SF・AF・PF を変えない */
#define	SETF_MUL(ov)	fc = (fc & 8) | ((ov) ? 0x80000000 : 0)
#define	IMULV(d, s, clk) \
do { \
	const SINT64 __r = (SINT64)(SV)(d) * (SV)(s); \
	REGV(RG) = (UV)__r; \
	SETF_MUL(__r != (SV)__r); \
	NEXT(clk); \
} while (/*CONSTCOND*/ 0)
#define	LOADRMV(s, clk, cr, cm) \
	if (op >= 0xc0) { \
		(s) = REGV(RM); \
		(clk) = (cr); \
	} else { \
		const UINT8 *__ptr; \
		CALCEA_CALL(op); \
		RDPTR(__ptr, seg, ea, OSLEN); \
		(s) = LOADV(__ptr); \
		(clk) = (cm); \
	}
V(imulgvev):
	op = *p++;
	{
		UINT32 s, d;
		SINT32 clk;
		LOADRMV(s, clk, 21, 27);
		d = REGV(RG);
		IMULV(d, s, clk);
	}
V(imulib):
	op = *p++;
	{
		UINT32 s, d;
		SINT32 clk;
		LOADRMV(s, clk, 21, 24);
		d = IMM8S;
		p++;
		IMULV(d, s, clk);
	}
V(imuliv):
	op = *p++;
	{
		UINT32 s, d;
		SINT32 clk;
		LOADRMV(s, clk, 21, 24);
		d = LOADV(p);
		p += OSLEN;
		IMULV(d, s, clk);
	}

V(g1eb):
	op = *p++;
	{
		UINT32 d, s, r, c;
		if (op >= 0xc0) {
			d = FR8(RM);
			s = *p++;
			DO_GRP1(RG, r, c, d, s);
			if (RG != 7)
				FR8(RM) = (UINT8)r;
			SETF8(r, c);
			NEXT(2);
		} else {
			UINT8 *ptr;
			CALCEA_CALL(op);
			s = *p++;
			if (RG != 7) {
				WRPTR(ptr, seg, ea, 1);
			} else {
				RDPTR(ptr, seg, ea, 1);
			}
			d = *ptr;
			DO_GRP1(RG, r, c, d, s);
			if (RG != 7)
				*ptr = (UINT8)r;
			SETF8(r, c);
			NEXT(7);
		}
	}
#define	GRP1V(getimm, immlen) \
	op = *p++; \
	{ \
		UINT32 d, s, r, c; \
		if (op >= 0xc0) { \
			d = REGV(RM); \
			s = getimm; \
			p += immlen; \
			DO_GRP1(RG, r, c, d, s); \
			if (RG != 7) \
				REGV(RM) = (UV)r; \
			SETFV(r, c); \
			NEXT(2); \
		} else { \
			UINT8 *ptr; \
			CALCEA_HOT(op); \
			s = getimm; \
			p += immlen; \
			if (RG != 7) { \
				WRPTR(ptr, seg, ea, OSLEN); \
			} else { \
				RDPTR(ptr, seg, ea, OSLEN); \
			} \
			d = LOADV(ptr); \
			DO_GRP1(RG, r, c, d, s); \
			if (RG != 7) \
				STOREV(ptr, r); \
			SETFV(r, c); \
			NEXT(7); \
		} \
	}
V(g1eviv):
	GRP1V(LOADV(p), OSLEN)
V(g1evib):
	GRP1V((UV)IMM8S, 1)
#undef	GRP1V

V(testeb):
	op = *p++;
	{
		UINT32 r;
		if (op >= 0xc0) {
			r = FR8(RM) & FR8(RG);
			SETF8(r, 0);
			NEXT(2);
		} else {
			const UINT8 *ptr;
			CALCEA_CALL(op);
			RDPTR(ptr, seg, ea, 1);
			r = *ptr & FR8(RG);
			SETF8(r, 0);
			NEXT(7);
		}
	}
V(testev):
	op = *p++;
	{
		UINT32 r;
		if (op >= 0xc0) {
			r = REGV(RM) & REGV(RG);
			SETFV(r, 0);
			NEXT(2);
		} else {
			const UINT8 *ptr;
			CALCEA_HOT(op);
			RDPTR(ptr, seg, ea, OSLEN);
			r = LOADV(ptr) & REGV(RG);
			SETFV(r, 0);
			NEXT(7);
		}
	}
V(testalib):
	{
		const UINT32 r = CPU_AL & *p++;
		SETF8(r, 0);
		NEXT(3);
	}
V(testaiv):
	{
		const UINT32 r = REGV(0) & LOADV(p);
		p += OSLEN;
		SETFV(r, 0);
		NEXT(3);
	}

V(xchgeb):
	op = *p++;
	{
		const UINT8 s = FR8(RG);
		if (op >= 0xc0) {
			FR8(RG) = FR8(RM);
			FR8(RM) = s;
			NEXT(3);
		} else {
			UINT8 *ptr;
			CALCEA_CALL(op);
			WRPTR(ptr, seg, ea, 1);
			FR8(RG) = *ptr;
			*ptr = s;
			NEXT(5);
		}
	}
V(xchgev):
	op = *p++;
	{
		const UV s = REGV(RG);
		if (op >= 0xc0) {
			REGV(RG) = REGV(RM);
			REGV(RM) = s;
			NEXT(3);
		} else {
			UINT8 *ptr;
			CALCEA_CALL(op);
			WRPTR(ptr, seg, ea, OSLEN);
			REGV(RG) = (UV)LOADV(ptr);
			STOREV(ptr, s);
			NEXT(5);
		}
	}
V(xchga):
	{
		const UV s = REGV(0);
		REGV(0) = REGV(RM);
		REGV(RM) = s;
		NEXT(3);
	}

V(movebgb):
	op = *p++;
	if (op >= 0xc0) {
		FR8(RM) = FR8(RG);
		NEXT(2);
	} else {
		UINT8 *ptr;
		CALCEA_HOT(op);
		WRPTR_MOV(ptr, seg, ea, 1, FR8(RG), 3);
		*ptr = FR8(RG);
		NEXT(3);
	}
V(movevgv):
	op = *p++;
	if (op >= 0xc0) {
		REGV(RM) = REGV(RG);
		NEXT(2);
	} else {
		UINT8 *ptr;
		CALCEA_HOT(op);
		WRPTR_MOV(ptr, seg, ea, OSLEN, REGV(RG), 3);
		STOREV(ptr, REGV(RG));
		NEXT(3);
	}
V(movgbeb):
	op = *p++;
	if (op >= 0xc0) {
		FR8(RG) = FR8(RM);
		NEXT(2);
	} else {
		const UINT8 *ptr;
		CALCEA_HOT(op);
		RDPTR_MOV(ptr, seg, ea, 1, RG, 5);
		FR8(RG) = *ptr;
		NEXT(5);
	}
V(movgvev):
	op = *p++;
	if (op >= 0xc0) {
		REGV(RG) = REGV(RM);
		NEXT(2);
	} else {
		const UINT8 *ptr;
		CALCEA_HOT(op);
		RDPTR_MOV(ptr, seg, ea, OSLEN, RG, 5);
		REGV(RG) = (UV)LOADV(ptr);
		NEXT(5);
	}
V(lea):
	op = *p++;
	if (UNLIKELY(op >= 0xc0))
		goto slow;
	CALCEA_HOT(op);
	(void)seg;
	REGV(RG) = (UV)ea;
	NEXT(2);
V(cbw):
#if OS == 32
	CPU_EAX = (UINT32)(SINT32)(SINT16)CPU_AX;
#else
	CPU_AX = (UINT16)(SINT16)(SINT8)CPU_AL;
#endif
	NEXT(2);
V(cwd):
#if OS == 32
	CPU_EDX = (UINT32)((SINT32)CPU_EAX >> 31);
#else
	CPU_DX = (UINT16)((SINT16)CPU_AX >> 15);
#endif
	NEXT(2);

#if FAST_AS == 32
#define	MOFFS()		ea = LOADINTELDWORD(p); p += 4
#else
#define	MOFFS()		ea = LOADINTELWORD(p); p += 2
#endif
V(movalob):
	{
		const UINT8 *ptr;
		MOFFS();
		seg = SEG_D;
		RDPTR_MOV(ptr, SEG_D, ea, 1, 0, 5);
		CPU_AL = *ptr;
		NEXT(5);
	}
V(movaov):
	{
		const UINT8 *ptr;
		MOFFS();
		seg = SEG_D;
		RDPTR_MOV(ptr, SEG_D, ea, OSLEN, 0, 5);
		REGV(0) = (UV)LOADV(ptr);
		NEXT(5);
	}
V(movobal):
	{
		UINT8 *ptr;
		MOFFS();
		seg = SEG_D;
		WRPTR_MOV(ptr, SEG_D, ea, 1, CPU_AL, 3);
		*ptr = CPU_AL;
		NEXT(3);
	}
V(movova):
	{
		UINT8 *ptr;
		MOFFS();
		seg = SEG_D;
		WRPTR_MOV(ptr, SEG_D, ea, OSLEN, REGV(0), 3);
		STOREV(ptr, REGV(0));
		NEXT(3);
	}
#undef	MOFFS

	/* 文字列の命令 (繰り返しなし) */
#define	STRDIR(n)	((CPU_FLAGH & (D_FLAG >> 8)) ? (0 - (UINT32)(n)) : (UINT32)(n))
V(movsb):
	{
		const UINT8 *sp;
		UINT8 *dp;
		RDPTR(sp, SEG_D, SIREG, 1);
		WRPTR(dp, CPU_ES_INDEX, DIREG, 1);
		*dp = *sp;
		SIREG += STRDIR(1);
		DIREG += STRDIR(1);
		NEXT(5);
	}
V(movsv):
	{
		const UINT8 *sp;
		UINT8 *dp;
		UINT32 v;
		RDPTR(sp, SEG_D, SIREG, OSLEN);
		WRPTR(dp, CPU_ES_INDEX, DIREG, OSLEN);
		v = LOADV(sp);
		STOREV(dp, v);
		SIREG += STRDIR(OSLEN);
		DIREG += STRDIR(OSLEN);
		NEXT(5);
	}
V(stosb):
	{
		UINT8 *dp;
		WRPTR(dp, CPU_ES_INDEX, DIREG, 1);
		*dp = CPU_AL;
		DIREG += STRDIR(1);
		NEXT(3);
	}
V(stosv):
	{
		UINT8 *dp;
		WRPTR(dp, CPU_ES_INDEX, DIREG, OSLEN);
		STOREV(dp, REGV(0));
		DIREG += STRDIR(OSLEN);
		NEXT(3);
	}
V(lodsb):
	{
		const UINT8 *sp;
		RDPTR(sp, SEG_D, SIREG, 1);
		CPU_AL = *sp;
		SIREG += STRDIR(1);
		NEXT(5);
	}
V(lodsv):
	{
		const UINT8 *sp;
		RDPTR(sp, SEG_D, SIREG, OSLEN);
		REGV(0) = (UV)LOADV(sp);
		SIREG += STRDIR(OSLEN);
		NEXT(5);
	}
#undef	STRDIR

V(movib):
	FR8(RM) = *p++;
	NEXT(2);
V(moviv):
	REGV(RM) = (UV)LOADV(p);
	p += OSLEN;
	NEXT(2);
V(movebib):
	op = *p++;
	if (op >= 0xc0) {
		FR8(RM) = *p++;
		NEXT(2);
	} else {
		UINT8 *ptr;
		CALCEA_CALL(op);
		op = *p++;
		WRPTR_MOV(ptr, seg, ea, 1, op, 7);
		*ptr = (UINT8)op;
		NEXT(7);
	}
V(moveviv):
	op = *p++;
	if (op >= 0xc0) {
		REGV(RM) = (UV)LOADV(p);
		p += OSLEN;
		NEXT(2);
	} else {
		UINT8 *ptr;
		UINT32 v;
		CALCEA_HOT(op);
		v = LOADV(p);
		p += OSLEN;
		WRPTR_MOV(ptr, seg, ea, OSLEN, v, 7);
		STOREV(ptr, v);
		NEXT(7);
	}

	/*
	 * グループ 2 (シフト)。RCL・RCR と、8・16 ビットのローテートは exec_1step に任せる。
	 * AF と、回数が 2 以上のときの OF (変えない) は instructions/shift_rotate.mcr に合わせた。one = D0・D1 の形
	 */
#define	SETF_SHIFT(cf, of, af) \
do { \
	const UINT32 __cf = (cf); \
	const UINT32 __of = (of); \
	fc = (__cf << 31) | ((__cf ^ __of) << 30) | ((af) ? 8 : 0); \
} while (/*CONSTCOND*/ 0)
#define	SHIFTV(d, r, cnt, one) \
do { \
	UINT32 __c, __o; \
	switch (RG) { \
	case 0: \
	case 1: \
		if (RG == 0) { \
			(r) = ((d) << (cnt)) | ((d) >> ((32 - (cnt)) & 31)); \
			__c = (r) & 1; \
		} else { \
			(r) = ((d) >> (cnt)) | ((d) << ((32 - (cnt)) & 31)); \
			__c = (r) >> 31; \
		} \
		__o = ((cnt) == 1) ? (((d) ^ (r)) >> 31) : 0; \
		SETF_SHIFT(__c, __o, fc & 8); \
		break; \
	case 4: \
	case 6: \
		__c = (OS == 32) ? (((d) >> (32 - (cnt))) & 1) : ((((d) << (cnt)) >> 16) & 1); \
		(r) = (UV)((d) << (cnt)); \
		__o = ((cnt) == 1) ? ((((d) ^ (r)) & MSBV) != 0) : F_OF; \
		SETF_SHIFT(__c, __o, 1); \
		fr = (UINT32)(SINT32)(SV)(r); \
		break; \
	case 5: \
		__c = ((d) >> ((cnt) - 1)) & 1; \
		(r) = (d) >> (cnt); \
		__o = ((cnt) == 1) ? (((d) & MSBV) != 0) : F_OF; \
		SETF_SHIFT(__c, __o, (one)); \
		fr = (UINT32)(SINT32)(SV)(r); \
		break; \
	default: \
		__c = ((SINT32)(SV)(d) >> ((cnt) - 1)) & 1; \
		(r) = (UV)((SINT32)(SV)(d) >> (cnt)); \
		__o = ((cnt) == 1) ? 0 : F_OF; \
		SETF_SHIFT(__c, __o, (one)); \
		fr = (UINT32)(SINT32)(SV)(r); \
		break; \
	} \
} while (/*CONSTCOND*/ 0)
#define	SHIFTB(d, r, cnt) \
do { \
	UINT32 __c, __o; \
	switch (RG) { \
	case 4: \
	case 6: \
		__c = (((d) << (cnt)) >> 8) & 1; \
		(r) = (UINT8)((d) << (cnt)); \
		__o = ((cnt) == 1) ? (((d) ^ (r)) >> 7) : F_OF; \
		break; \
	case 5: \
		__c = ((d) >> ((cnt) - 1)) & 1; \
		(r) = (d) >> (cnt); \
		__o = ((cnt) == 1) ? ((d) >> 7) : F_OF; \
		break; \
	default: \
		__c = ((SINT32)(SINT8)(d) >> ((cnt) - 1)) & 1; \
		(r) = (UINT8)((SINT32)(SINT8)(d) >> (cnt)); \
		__o = ((cnt) == 1) ? 0 : F_OF; \
		break; \
	} \
	SETF_SHIFT(__c, __o, 1); \
	fr = (UINT32)(SINT32)(SINT8)(r); \
} while (/*CONSTCOND*/ 0)
#define	GRP2V(getcnt, one, cr, cm) \
	op = *p++; \
	if ((RG & 6) == 2 || (OS == 16 && RG < 2)) \
		goto slow; \
	if (op >= 0xc0) { \
		UINT32 r; \
		const UINT32 d = REGV(RM); \
		const UINT32 cnt = (getcnt) & 0x1f; \
		if ((one) || cnt != 0) { \
			SHIFTV(d, r, cnt, one); \
			REGV(RM) = (UV)r; \
		} \
		NEXT((cr) + ((one) ? 0 : cnt)); \
	} else { \
		UINT8 *ptr; \
		UINT32 cnt; \
		CALCEA_CALL(op); \
		cnt = (getcnt) & 0x1f; \
		WRPTR(ptr, seg, ea, OSLEN); \
		if ((one) || cnt != 0) { \
			UINT32 r; \
			const UINT32 d = LOADV(ptr); \
			SHIFTV(d, r, cnt, one); \
			STOREV(ptr, r); \
		} \
		NEXT((cm) + ((one) ? 0 : cnt)); \
	}
#define	GRP2B(getcnt, one, cr, cm) \
	op = *p++; \
	if (RG < 4) \
		goto slow; \
	if (op >= 0xc0) { \
		UINT32 r; \
		const UINT32 d = FR8(RM); \
		const UINT32 cnt = (getcnt) & 0x1f; \
		if ((one) || cnt != 0) { \
			SHIFTB(d, r, cnt); \
			FR8(RM) = (UINT8)r; \
		} \
		NEXT((cr) + ((one) ? 0 : cnt)); \
	} else { \
		UINT8 *ptr; \
		UINT32 cnt; \
		CALCEA_CALL(op); \
		cnt = (getcnt) & 0x1f; \
		WRPTR(ptr, seg, ea, 1); \
		if ((one) || cnt != 0) { \
			UINT32 r; \
			const UINT32 d = *ptr; \
			SHIFTB(d, r, cnt); \
			*ptr = (UINT8)r; \
		} \
		NEXT((cm) + ((one) ? 0 : cnt)); \
	}
V(g2evib):
	GRP2V(*p++, 0, 5, 8)
V(g2ev1):
	GRP2V(1, 1, 2, 7)
V(g2evcl):
	GRP2V(CPU_CL, 0, 5, 8)
V(g2ebib):
	GRP2B(*p++, 0, 5, 8)
V(g2eb1):
	GRP2B(1, 1, 2, 7)
V(g2ebcl):
	GRP2B(CPU_CL, 0, 5, 8)
#undef	GRP2V
#undef	GRP2B
#undef	SHIFTV
#undef	SHIFTB
#undef	SETF_SHIFT

	/* SHLD・SHRD (32 ビットだけ)・BT・PUSHF。ほかは exec_1step に任せる */
#if OS == 32
#define	SHXD(getcnt, left) \
	op = *p++; \
	{ \
		UINT8 *ptr; \
		UINT32 d, r, cnt; \
		const UINT32 s = CPU_REGS_DWORD(RG); \
		ptr = NULL; \
		if (op >= 0xc0) { \
			cnt = (getcnt) & 0x1f; \
			d = CPU_REGS_DWORD(RM); \
		} else { \
			CALCEA_CALL(op); \
			cnt = (getcnt) & 0x1f; \
			WRPTR(ptr, seg, ea, 4); \
			d = LOADINTELDWORD(ptr); \
		} \
		if (cnt != 0) { \
			UINT32 cf, of; \
			if (left) { \
				r = (d << cnt) | (s >> (32 - cnt)); \
				cf = (d >> (32 - cnt)) & 1; \
				of = (cnt == 1) ? ((d ^ (d << 1)) >> 31) : 0; \
			} else { \
				r = (d >> cnt) | (s << (32 - cnt)); \
				cf = (d >> (cnt - 1)) & 1; \
				of = (cnt == 1) ? (((d >> 31) ^ s) & 1) : 0; \
			} \
			fr = r; \
			fc = (cf << 31) | ((cf ^ of) << 30); \
			if (ptr != NULL) { \
				STOREV(ptr, r); \
			} else { \
				CPU_REGS_DWORD(RM) = r; \
			} \
		} \
		NEXT((ptr != NULL) ? 7 : 3); \
	}
#else
#define	SHXD(getcnt, left)	goto slow;
#endif
V(shldib):
	SHXD(*p++, 1)
V(shldcl):
	SHXD(CPU_CL, 1)
V(shrdib):
	SHXD(*p++, 0)
V(shrdcl):
	SHXD(CPU_CL, 0)
#undef	SHXD
	/* CF だけを変え、OF は変えない */
#define	SETCF(c)	if (F_CF != (c)) fc ^= 0xc0000000
V(btevgv):
	op = *p++;
	{
		UINT32 c;
		if (op >= 0xc0) {
			c = (REGV(RM) >> (REGV(RG) & (OS - 1))) & 1;
			SETCF(c);
			NEXT(2);
		}
#if OS == 32
		else {
			const UINT8 *ptr;
			const UINT32 s = REGV(RG);
			CALCEA_CALL(op);
			ea += 4 * (UINT32)((SINT32)s >> 5);
			RDPTR(ptr, seg, ea, 4);
			c = (LOADINTELDWORD(ptr) >> (s & 31)) & 1;
			SETCF(c);
			NEXT(7);
		}
#else
		goto slow;
#endif
	}
V(g8):	/* BT Ev,Ib だけ */
	op = *p++;
	if (RG != 4)
		goto slow;
	{
		UINT32 c;
		if (op >= 0xc0) {
			c = (REGV(RM) >> (*p++ & (OS - 1))) & 1;
			SETCF(c);
			NEXT(2);
		} else {
			const UINT8 *ptr;
			CALCEA_CALL(op);
			RDPTR(ptr, seg, ea, OSLEN);
			c = (LOADV(ptr) >> (*p++ & (OS - 1))) & 1;
			SETCF(c);
			NEXT(6);
		}
	}
#undef	SETCF
V(pushf):
#if OS == 32
	if (CPU_STAT_VM86)
		goto slow;
	FLAGS_EXPORT();
	PUSHV(((REAL_EFLAGREG & ~(RF_FLAG|VM_FLAG)) & ALL_EFLAG) | 2, 3);
#else
	goto slow;
#endif

V(g3eb):	/* TEST Eb,Ib・NOT・NEG。ほかは exec_1step に任せる */
	op = *p++;
	{
		UINT8 *ptr;
		UINT32 d, r, c;
		switch (RG) {
		case 0:
		case 1:
			if (op >= 0xc0) {
				r = FR8(RM) & *p++;
				SETF8(r, 0);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				RDPTR(ptr, seg, ea, 1);
				r = *ptr & *p++;
				SETF8(r, 0);
				NEXT(6);
			}
		case 2:
			if (op >= 0xc0) {
				FR8(RM) = (UINT8)~FR8(RM);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				WRPTR(ptr, seg, ea, 1);
				*ptr = (UINT8)~*ptr;
				NEXT(5);
			}
		case 3:
			if (op >= 0xc0) {
				d = FR8(RM);
				DO_SUB(r, c, 0U, d);
				FR8(RM) = (UINT8)r;
				SETF8(r, c);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				WRPTR(ptr, seg, ea, 1);
				d = *ptr;
				DO_SUB(r, c, 0U, d);
				*ptr = (UINT8)r;
				SETF8(r, c);
				NEXT(7);
			}
		default:
			goto slow;
		}
	}
V(g3ev):	/* TEST Ev,Iv・NOT・NEG・MUL・IMUL。DIV・IDIV は例外があるので exec_1step に任せる */
	op = *p++;
	{
		UINT8 *ptr;
		UINT32 d, r, c;
		SINT32 clk;
		switch (RG) {
		case 0:
		case 1:
			if (op >= 0xc0) {
				r = REGV(RM) & LOADV(p);
				p += OSLEN;
				SETFV(r, 0);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				RDPTR(ptr, seg, ea, OSLEN);
				r = LOADV(ptr) & LOADV(p);
				p += OSLEN;
				SETFV(r, 0);
				NEXT(6);
			}
		case 2:
			if (op >= 0xc0) {
				REGV(RM) = (UV)~REGV(RM);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				WRPTR(ptr, seg, ea, OSLEN);
				d = ~LOADV(ptr);
				STOREV(ptr, d);
				NEXT(5);
			}
		case 3:
			if (op >= 0xc0) {
				d = REGV(RM);
				DO_SUB(r, c, 0U, d);
				REGV(RM) = (UV)r;
				SETFV(r, c);
				NEXT(2);
			} else {
				CALCEA_CALL(op);
				WRPTR(ptr, seg, ea, OSLEN);
				d = LOADV(ptr);
				DO_SUB(r, c, 0U, d);
				STOREV(ptr, r);
				SETFV(r, c);
				NEXT(7);
			}
		case 4:
			LOADRMV(d, clk, 21, 24);
			{
				const UINT64 r64 = (UINT64)REGV(0) * d;
				REGV(0) = (UV)r64;
				REGV(2) = (UV)(r64 >> OS);
				SETF_MUL((r64 >> OS) != 0);
			}
			NEXT(clk);
		case 5:
			LOADRMV(d, clk, 21, 24);
			{
				const SINT64 r64 = (SINT64)(SV)REGV(0) * (SV)d;
				REGV(0) = (UV)r64;
				REGV(2) = (UV)(r64 >> OS);
				SETF_MUL(r64 != (SV)r64);
			}
			NEXT(clk);
		default:
			goto slow;
		}
	}
V(g4):
	op = *p++;
	if (RG < 2) {
		UINT8 *ptr;
		UINT32 r;
		SINT32 clk;
		if (op >= 0xc0) {
			ptr = &FR8(RM);
			clk = 2;
		} else {
			CALCEA_CALL(op);
			WRPTR(ptr, seg, ea, 1);
			clk = 5;
		}
		if (RG == 0) {
			r = (UINT8)(*ptr + 1);
			SETF_INCDEC(r == 0x80, (r & 15) == 0);
		} else {
			r = (UINT8)(*ptr - 1);
			SETF_INCDEC(r == 0x7f, (r & 15) == 15);
		}
		*ptr = (UINT8)r;
		fr = (UINT32)(SINT32)(SINT8)r;
		NEXT(clk);
	}
	goto slow;
V(g5):
	op = *p++;
	{
		UINT8 *ptr;
		UINT32 r;
		SINT32 clk;
		switch (RG) {
		case 0:
		case 1:
			if (op >= 0xc0) {
				r = REGV(RM);
				ptr = (UINT8 *)&REGV(RM);
				clk = 2;
			} else {
				CALCEA_HOT(op);
				WRPTR(ptr, seg, ea, OSLEN);
				r = LOADV(ptr);
				clk = 5;
			}
			if (RG == 0) {
				r = (UV)(r + 1);
				SETF_INCDEC(r == MSBV, (r & 15) == 0);
			} else {
				r = (UV)(r - 1);
				SETF_INCDEC(r == MSBV - 1, (r & 15) == 15);
			}
			STOREV(ptr, r);
			fr = (UINT32)(SINT32)(SV)r;
			NEXT(clk);
#if !defined(OS_PREFIX)
		case 2:
			LOADRMV(r, clk, 7, 11);
			JMPCHECK(r);
			{
				const UINT32 ret = EIP_OF(p);
				const UINT32 sp = EIPMASK(SPREG - OSLEN);
				WRPTR(ptr, CPU_SS_INDEX, sp, OSLEN);
				STOREV(ptr, ret);
				SPREG = sp;
			}
			JMPTO(r, clk);
		case 4:
			LOADRMV(r, clk, 7, 11);
			JMPCHECK(r);
			JMPTO(r, clk);
#endif
		case 6:
			LOADRMV(r, clk, 2, 5);
			PUSHV(r, clk);
		default:
			goto slow;
		}
	}

V(esc0f):
	op = *p++;
	goto *OP2TBL[op];
#define	SETCC(n, cond) \
V(set##n): \
	{ \
		const UINT8 v = (cond) ? 1 : 0; \
		op = *p++; \
		if (op >= 0xc0) { \
			FR8(RM) = v; \
			NEXT(2); \
		} else { \
			UINT8 *ptr; \
			CALCEA_CALL(op); \
			WRPTR(ptr, seg, ea, 1); \
			*ptr = v; \
			NEXT(3); \
		} \
	}
	COND_CASES(SETCC)
#undef	SETCC
#define	MOVX(n, len, regsrc, memsrc) \
V(n): \
	op = *p++; \
	if (op >= 0xc0) { \
		REGV(RG) = (UV)regsrc; \
		NEXT(2); \
	} else { \
		const UINT8 *ptr; \
		CALCEA_HOT(op); \
		RDPTR(ptr, seg, ea, len); \
		REGV(RG) = (UV)memsrc; \
		NEXT(5); \
	}
	MOVX(movzxb, 1, FR8(RM), *ptr)
	MOVX(movzxw, 2, CPU_REGS_WORD(RM), LOADINTELWORD(ptr))
	MOVX(movsxb, 1, (SINT32)(SINT8)FR8(RM), (SINT32)(SINT8)*ptr)
	MOVX(movsxw, 2, (SINT32)(SINT16)CPU_REGS_WORD(RM), (SINT32)(SINT16)LOADINTELWORD(ptr))
#undef	MOVX

#undef	SETF_MUL
#undef	IMULV
#undef	LOADRMV
#undef	PUSHV
#undef	RM
#undef	RG
#undef	UV
#undef	SV
#undef	OSLEN
#undef	REGV
#undef	LOADV
#undef	STOREV
#undef	SETFV
#undef	MSBV
