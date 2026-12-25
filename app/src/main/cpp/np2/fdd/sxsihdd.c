#include	<compiler.h>
#include	<common/strres.h>
#include	<dosio.h>
#include	<sysmng.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<fdd/sxsi.h>
#ifdef SUPPORT_VPCVHD
#include "hdd_vpc.h"
#endif

const char sig_vhd[8] = "VHD1.00";
const char sig_nhd[15] = "T98HDDIMAGE.R0";
const char sig_slh[] = "HDIM";

const SASIHDD sasihdd[7] = {
				{33, 4, 153},			// 5MB
				{33, 4, 310},			// 10MB
				{33, 6, 310},			// 15MB
				{33, 8, 310},			// 20MB
				{33, 4, 615},			// 20MB (not used!)
				{33, 6, 615},			// 30MB
				{33, 8, 615}};			// 40MB


// ----

static BRESULT hdd_reopen(SXSIDEV sxsi) {

	FILEH	fh;

	fh = file_open(sxsi->fname);
	if (fh != FILEH_INVALID) {
		sxsi->hdl = (INTPTR)fh;
		return(SUCCESS);
	}
	else {
		return(FAILURE);
	}
}

static REG8 hdd_read(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size) {

	FILEH	fh;
	FILEPOS	r;
	UINT	rsize;

	if (sxsi_prepare(sxsi) != SUCCESS) {
		return(0x60);
	}
	if ((pos < 0) || (pos >= sxsi->totals)) {
		return(0x40);
	}
	pos = pos * sxsi->size + sxsi->headersize;
	fh = (FILEH)sxsi->hdl;
	r = file_seek(fh, pos, FSEEK_SET);
	if (pos != r) {
		return(0xd0);
	}
	while(size) {
		rsize = MIN(size, sxsi->size);
		CPU_REMCLOCK -= rsize;
		if (file_read(fh, buf, rsize) != rsize) {
			return(0xd0);
		}
		buf += rsize;
		size -= rsize;
	}
	return(0x00);
}

static REG8 hdd_write(SXSIDEV sxsi, FILEPOS pos, const UINT8 *buf, UINT size) {

	FILEH	fh;
	FILEPOS	r;
	UINT	wsize;

	if (sxsi_prepare(sxsi) != SUCCESS) {
		return(0x60);
	}
	if ((pos < 0) || (pos >= sxsi->totals)) {
		return(0x40);
	}
	pos = pos * sxsi->size + sxsi->headersize;
	fh = (FILEH)sxsi->hdl;
	r = file_seek(fh, pos, FSEEK_SET);
	if (pos != r) {
		return(0xd0);
	}
	while(size) {
		wsize = MIN(size, sxsi->size);
		CPU_REMCLOCK -= wsize;
		if (file_write(fh, buf, wsize) != wsize) {
			return(0x70);
		}
		buf += wsize;
		size -= wsize;
	}
#if defined(__ANDROID__)	/* ANDROID-FLUSH: 書いたらすぐ端末に渡す (sdl2/dosio.c の file_flush) */
	file_flush(fh);
#endif
	return(0x00);
}

static REG8 hdd_format(SXSIDEV sxsi, FILEPOS pos) {

	FILEH	fh;
	FILEPOS	r;
	UINT16	i;
	UINT8	work[256];
	UINT	size;
	UINT	wsize;

	if (sxsi_prepare(sxsi) != SUCCESS) {
		return(0x60);
	}
	if ((pos < 0) || (pos >= sxsi->totals)) {
		return(0x40);
	}
	pos = pos * sxsi->size + sxsi->headersize;
	fh = (FILEH)sxsi->hdl;
	r = file_seek(fh, pos, FSEEK_SET);
	if (pos != r) {
		return(0xd0);
	}
	FillMemory(work, sizeof(work), 0xe5);
	for (i=0; i<sxsi->sectors; i++) {
		size = sxsi->size;
		while(size) {
			wsize = MIN(size, sizeof(work));
			size -= wsize;
			CPU_REMCLOCK -= wsize;
			if (file_write(fh, work, wsize) != wsize) {
				return(0x70);
			}
		}
	}
#if defined(__ANDROID__)	/* ANDROID-FLUSH */
	file_flush(fh);
#endif
	return(0x00);
}

static void hdd_close(SXSIDEV sxsi) {

	file_close((FILEH)sxsi->hdl);
}


// ----

// SASI規格HDDかチェック
static UINT8 gethddtype(SXSIDEV sxsi) {

const SASIHDD	*sasi;
	UINT		i;

	if (sxsi->size == 256) {
		sasi = sasihdd;
		for (i=0; i<NELEMENTS(sasihdd); i++, sasi++) {
			if ((sxsi->sectors == sasi->sectors) &&
				(sxsi->surfaces == sasi->surfaces) &&
				(sxsi->cylinders == sasi->cylinders)) {
				return((UINT8)i);
			}
		}
	}
	return(SXSIMEDIA_INVSASI + 7);
}

#if defined(__ANDROID__)	/* ANDROID-RAWHDD */

// ヘッダの無いベタの HDD イメージ (.img・.raw)。
// 形 (面数・セクタ数) は、先頭が PC-98 の IPL ("IPL1") なら領域の表 (2 セクタ目) の終わりの位置から決める。
// 決められないときは、PC-98 の IDE と同じ 8 面 17 セクタ (4351MB 以上は 16 面 63 セクタ) にする。
#define	RAWHDD_MINSECS		(4L * 1024 * 2)			// これより小さいもの (FD のベタなど) は開かない
#define	RAWHDD_LARGESECS	(4351L * 1024 * 2)

static BOOL rawhdd_geometry(const UINT8 *work, FILEPOS total, UINT32 *surfaces, UINT32 *sectors) {

	UINT		i;
const UINT8		*e;
	UINT32		hd;
	UINT32		sc;
	UINT32		lastcy;

	if (memcmp(work + 4, "IPL1", 4)) {
		return(FALSE);
	}
	hd = 0;
	sc = 0;
	lastcy = 0;
	for (i=0; i<16; i++) {
		e = work + 512 + (i * 32);
		if ((e[0] == 0) || (e[1] == 0)) {
			continue;
		}
		if (LOADINTELWORD(e + 14) < LOADINTELWORD(e + 10)) {
			return(FALSE);
		}
		if (lastcy < LOADINTELWORD(e + 14)) {
			lastcy = LOADINTELWORD(e + 14);
		}
		if ((e[12] == 0) || (e[13] == 0)) {		// 終わりをシリンダだけで書いたもの
			continue;
		}
		if ((hd != 0) && ((hd != (UINT32)e[13] + 1) || (sc != (UINT32)e[12] + 1))) {
			return(FALSE);
		}
		hd = (UINT32)e[13] + 1;
		sc = (UINT32)e[12] + 1;
	}
	if ((hd == 0) || (hd >= 256) || (sc < 8) || (sc >= 256) ||
		(((FILEPOS)lastcy + 1) * hd * sc > total)) {
		return(FALSE);
	}
	*surfaces = hd;
	*sectors = sc;
	return(TRUE);
}

static BRESULT rawhdd_check(FILEH fh, UINT32 *surfaces, UINT32 *cylinders, UINT32 *sectors) {

static const UINT8 cdsync[12] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff,
								0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
	FILEPOS		fsize;
	FILEPOS		total;
	FILEPOS		cy;
	UINT8		work[1024];

	fsize = file_seek(fh, 0, FSEEK_END);		// file_getsize は 32 ビットなので、4GB 以上では使えない
	if ((fsize <= 0) || (fsize % 512) || (fsize / 512 < RAWHDD_MINSECS) ||
		(file_seek(fh, 0, FSEEK_SET) != 0) ||
		(file_read(fh, work, sizeof(work)) != sizeof(work)) ||
		(!memcmp(work, cdsync, sizeof(cdsync)))) {		// CD の生イメージ
		return(FAILURE);
	}
	total = fsize / 512;
	if (!rawhdd_geometry(work, total, surfaces, sectors)) {
		if (total < RAWHDD_LARGESECS) {
			*surfaces = 8;
			*sectors = 17;
		}
		else {
			*surfaces = 16;
			*sectors = 63;
		}
	}
	cy = total / ((FILEPOS)*surfaces * *sectors);
	if (cy >= 65536) {
		return(FAILURE);
	}
	*cylinders = (UINT32)cy;
	return(SUCCESS);
}
#endif

BRESULT sxsihdd_open(SXSIDEV sxsi, const OEMCHAR *fname) {

	FILEH		fh;
const OEMCHAR	*ext;
	REG8		iftype;
	FILEPOS		totals;
	UINT32		headersize;
	UINT32		surfaces;
	UINT32		cylinders;
	UINT32		sectors;
	UINT32		size;

	fh = file_open(fname);
	if (fh == FILEH_INVALID) {
		goto sxsiope_err1;
	}
	ext = file_getext(fname);
	iftype = sxsi->drv & SXSIDRV_IFMASK;
	if ((iftype == SXSIDRV_SASI) && (!file_cmpname(ext, str_thd))) {
		THDHDR thd;						// T98 HDD (IDE)
		if (file_read(fh, &thd, sizeof(thd)) != sizeof(thd)) {
			goto sxsiope_err2;
		}
		headersize = 256;
		surfaces = 8;
		cylinders = LOADINTELWORD(thd.cylinders);
		sectors = 33;
		size = 256;
		totals = (FILEPOS)cylinders * sectors * surfaces;
	}
	else if ((iftype == SXSIDRV_SASI || iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_nhd))) {
		NHDHDR nhd;						// T98Next HDD (IDE)
		if ((file_read(fh, &nhd, sizeof(nhd)) != sizeof(nhd)) ||
			(memcmp(nhd.sig, sig_nhd, 15))) {
			goto sxsiope_err2;
		}
		headersize = LOADINTELDWORD(nhd.headersize);
		surfaces = LOADINTELWORD(nhd.surfaces);
		cylinders = LOADINTELDWORD(nhd.cylinders);
		sectors = LOADINTELWORD(nhd.sectors);
		size = LOADINTELWORD(nhd.sectorsize);
		totals = (FILEPOS)cylinders * sectors * surfaces;
	}
	else if ((iftype == SXSIDRV_SASI || iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_hdi))) {
		HDIHDR hdi;						// ANEX86 HDD (SASI) thanx Mamiya
		if (file_read(fh, &hdi, sizeof(hdi)) != sizeof(hdi)) {
			goto sxsiope_err2;
		}
		headersize = LOADINTELDWORD(hdi.headersize);
		surfaces = LOADINTELDWORD(hdi.surfaces);
		cylinders = LOADINTELDWORD(hdi.cylinders);
		sectors = LOADINTELDWORD(hdi.sectors);
		size = LOADINTELDWORD(hdi.sectorsize);
		totals = (FILEPOS)cylinders * sectors * surfaces;
	}
	else if ((iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_hdd))) {
		VHDHDR vhd;						// Virtual98 HDD (SCSI)
		if ((file_read(fh, &vhd, sizeof(vhd)) != sizeof(vhd)) ||
			(memcmp(vhd.sig, sig_vhd, 5))) {
			goto sxsiope_err2;
		}
		headersize = sizeof(vhd);
		surfaces = vhd.surfaces;
		cylinders = LOADINTELWORD(vhd.cylinders);
		sectors = vhd.sectors;
		size = LOADINTELWORD(vhd.sectorsize);
		totals = (SINT32)LOADINTELDWORD(vhd.totals);
	}
	else if ((iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_hdn))) {
		// RaSCSI flat disk image for NEC PC-9801-55
		FILELEN fsize = file_getsize(fh);
		headersize = 0;
		size = 512;
		surfaces = 8;
#if defined(__ANDROID__)	/* ANDROID-SAF: np2cfg に rascsi92 が無いので 0 (25 セクタ) に固定する */
		if(0){
#else
		if(np2cfg.rascsi92){
#endif
			sectors = 32;
		}else{
			sectors = 25;
		}
		cylinders = (UINT32)(fsize / ((FILELEN)sectors * surfaces * size));
		totals = fsize / size;
		// totals = (FILEPOS)cylinders * sectors * surfaces;
	}
	else if ((iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_hds))) {
		// RaSCSI flat disk image
		FILELEN fsize = file_getsize(fh);
		headersize = 0;
		size = 512;
		surfaces = 8;
		sectors = 32;
		cylinders = (UINT32)(fsize / ((FILELEN)sectors * surfaces * size));
		totals = fsize / size;
		// totals = (FILEPOS)cylinders * sectors * surfaces;
	}
	else if ((iftype == SXSIDRV_SASI) && (!file_cmpname(ext, str_slh))) {
		SLHHDR slh;						// SL9821 HDD (IDE)
		if ((file_read(fh, &slh, sizeof(slh)) != sizeof(slh)) ||
			(memcmp(slh.sig, sig_slh, 4))) {
			goto sxsiope_err2;
		}
		headersize = 512;
		surfaces = LOADINTELDWORD(slh.surfaces);
		cylinders = LOADINTELDWORD(slh.cylinders);
		sectors = LOADINTELDWORD(slh.sectors);
		size = LOADINTELDWORD(slh.sectorsize);
		totals = (FILEPOS)cylinders * sectors * surfaces;
	}
#if defined(__ANDROID__)	/* ANDROID-RAWHDD */
	else if ((iftype == SXSIDRV_SASI) &&
			((!file_cmpname(ext, str_img)) || (!file_cmpname(ext, str_raw)))) {
		if (rawhdd_check(fh, &surfaces, &cylinders, &sectors) != SUCCESS) {
			goto sxsiope_err2;
		}
		headersize = 0;
		size = 512;
		totals = (FILEPOS)cylinders * sectors * surfaces;
	}
#endif
#ifdef SUPPORT_VPCVHD
	else if ((iftype == SXSIDRV_SASI || iftype == SXSIDRV_SCSI) && (!file_cmpname(ext, str_vhd))) {
		// Microsoft VirtualPC VHD (SASI/IDE)
		BRESULT rc = sxsihdd_vpcvhd_mount(sxsi, fh);
		if (rc == FAILURE) {
			file_close(fh);
		}
		return (rc);
	}
#endif
	else {
		goto sxsiope_err2;
	}

	// フォーマット確認〜
	if ((surfaces == 0) || (surfaces >= 256) ||
		(cylinders == 0) || (cylinders >= 65536) ||
		(sectors == 0) || (sectors >= 256) ||
		(size == 0) || ((size & (size - 1)) != 0)) {
		goto sxsiope_err2;
	}
	if (iftype == SXSIDRV_SCSI) {
		if (!(size & 0x700)) {			// not 256,512,1024
			goto sxsiope_err2;
		}
	}
	sxsi->reopen = hdd_reopen;
	sxsi->read = hdd_read;
	sxsi->write = hdd_write;
	sxsi->format = hdd_format;
	sxsi->close = hdd_close;

	sxsi->hdl = (INTPTR)fh;
	sxsi->totals = totals;
	sxsi->cylinders = (UINT16)cylinders;
	sxsi->size = (UINT16)size;
	sxsi->sectors = (UINT8)sectors;
	sxsi->surfaces = (UINT8)surfaces;
	sxsi->headersize = headersize;
	sxsi->mediatype = gethddtype(sxsi);
	return(SUCCESS);

sxsiope_err2:
	file_close(fh);

sxsiope_err1:
	return(FAILURE);
}

#ifdef SUPPORT_VPCVHD
#define HDD_VPC_INCLUDE
#include "hdd_vhd.h"
#endif
