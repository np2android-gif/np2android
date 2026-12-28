#include	<compiler.h>
#include	<dosio.h>
#include	<pccore.h>
#include	<io/iocore.h>

#ifdef SUPPORT_KAI_IMAGES

#include	<diskimage/fddfile.h>
#include	"diskimage/fd/fdd_xdf.h"
#include	"diskimage/fd/fdd_dcp.h"

typedef struct {
	UINT8		mediatype;
	_XDFINFO	xdf;
} __DCPINFO;

//	全トラック格納イメージチェック用
static const __DCPINFO supportdcp[] = {
	{0x01, {162, 154,  8, 3, DISKTYPE_2HD, 0}},	//	01h	2HD- 8セクタ(1.25MB)
	{0x02, {162, 160, 15, 2, DISKTYPE_2HD, 0}},	//	02h	2HD-15セクタ(1.21MB)
	{0x03, {162, 160, 18, 2, DISKTYPE_2HD, 1}},	//	03h	2HQ-18セクタ(1.44MB)
	{0x04, {162, 160,  8, 2, DISKTYPE_2DD, 0}},	//	04h	2DD- 8セクタ( 640KB)
	{0x05, {162, 160,  9, 2, DISKTYPE_2DD, 0}},	//	05h	2DD- 9セクタ( 720KB)
	{0x08, {162, 154,  9, 3, DISKTYPE_2HD, 0}},	//	08h	2HD- 9セクタ(1.44MB)
	{0x11, {162, 154, 26, 1, DISKTYPE_2HD, 0}},	//	11h	BASIC-2HD
	{0x19, {162, 160, 16, 1, DISKTYPE_2DD, 0}},	//	19h	BASIC-2DD
	{0x21, {162, 154, 26, 1, DISKTYPE_2HD, 0}},	//	21h	2HD-26セクタ
};

/* ANDROID-BASTRK0: BASIC の 2HD (DCP の 11h と BKDSK の .hdb) は、シリンダ 0 の表の面だけが
 * FM・128 バイト/セクタ (N=0) で、ほかは MFM・256 バイト/セクタ (N=1)。D88 にしたときと同じ見え方にする。
 * 前は N=1 と答え、データは半分しか入れず、N=0 で読むとエラーにしていた。 */
static BOOL isbasictrack0(FDDFILE fdd, UINT track) {

	return((track == 0) && (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS));
}

static UINT8 secn_dcp(FDDFILE fdd, UINT track) {

	return(isbasictrack0(fdd, track) ? 0 : fdd->inf.xdf.n);
}

BRESULT fdd_seeksector_dcp(FDDFILE fdd) {

	UINT8	mf;
	BRESULT	r;

	if (!isbasictrack0(fdd, (fdc.treg[fdc.us] << 1) + fdc.hd)) {
		return(fdd_seeksector_common(fdd));
	}
	//	密度の判定だけが逆になる
	mf = fdc.mf;
	if (mf == 0x40) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	fdc.mf = 0xff;
	r = fdd_seeksector_common(fdd);
	fdc.mf = mf;
	return(r);
}

BRESULT fdd_readid_dcp(FDDFILE fdd) {

	if (!isbasictrack0(fdd, (fdc.treg[fdc.us] << 1) + fdc.hd)) {
		return(fdd_readid_common(fdd));
	}
	fddlasterror = 0x00;
	if ((fdc.mf == 0x40) ||
		(fdc.rpm[fdc.us] != fdd->inf.xdf.rpm) ||
		(CTRL_FDMEDIA != fdd->inf.xdf.disktype)) {
		fddlasterror = 0xe0;
		return(FAILURE);
	}
	if (fdc.crcn >= fdd->inf.xdf.sectors) {
		fdc.crcn = 0;
	}
	fdc.C = 0;
	fdc.H = 0;
	fdc.R = ++fdc.crcn;
	fdc.N = 0;
	return(SUCCESS);
}

BRESULT fdd_set_dcp(FDDFILE fdd, FDDFUNC fdd_fn, const OEMCHAR *fname, int ro) {

const __DCPINFO	*dcp;
	short		attr;
	FILEH		fh;
	UINT32		fdsize;
	UINT		size;
	UINT		rsize;
	UINT		tracksize;
	UINT32		trackptr;
	UINT		i;

	attr = file_attr(fname);
	if (attr & 0x18) {
		return(FAILURE);
	}
	if(!ro) {
		if(attr & FILEATTR_READONLY) {
			ro = 1;
		}
	}
	if(ro) {
		fh = file_open_rb(fname);
	} else {
		fh = file_open(fname);
	}
	if (fh == FILEH_INVALID) {
		return(FAILURE);
	}
	fdsize = (UINT32)file_getsize(fh);
	rsize = file_read(fh, &fdd->inf.dcp.head, DCP_HEADERSIZE);	//	DCPヘッダ読込
	file_close(fh);
	if (rsize != DCP_HEADERSIZE) {
		return(FAILURE);
	}

	//	全トラック格納イメージチェック
	dcp = supportdcp;
	while(dcp < (supportdcp + NELEMENTS(supportdcp))) {
		if (fdd->inf.dcp.head.mediatype == dcp->mediatype) {
			if (fdd->inf.dcp.head.alltrackflg == 0x01) {
				//	全トラック格納フラグが0x01の場合、ファイルサイズチェック
				size = dcp->xdf.tracks;
				size *= dcp->xdf.sectors;
				size <<= (7 + dcp->xdf.n);
				size += dcp->xdf.headersize;
				/* ANDROID-BASTRK0: BASIC-2HD は track 0 が半分の長さ (下のオフセットの計算と同じ) */
				if ((dcp->mediatype == DCP_DISK_2HD_BAS) &&
					(fdsize == size - ((dcp->xdf.sectors << (7 + dcp->xdf.n)) / 2))) {
					size = fdsize;
				}
				if (size != fdsize) {
					return(FAILURE);
				}
			}
			fdd->type = DISKTYPE_DCP;
			fdd->protect = ((attr & 0x01) || (ro)) ? TRUE : FALSE;
			fdd->inf.xdf = dcp->xdf;

			//	ディスクアクセス時用に各トラックのオフセットを算出
			tracksize = fdd->inf.xdf.sectors * (128 << fdd->inf.xdf.n);
//			trackptr = 0;
			trackptr = DCP_HEADERSIZE;
			for(i = 0; i < fdd->inf.xdf.tracks; i++) {
				if (fdd->inf.dcp.head.trackmap[i] == 0x01 || fdd->inf.dcp.head.alltrackflg == 0x01) {
					//	トラックデータが存在する(trackmap[i] = 0x01)
					//	or 全トラック格納フラグが0x01
					fdd->inf.dcp.ptr[i] = trackptr;
					if (i == 0 && fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS) {
						trackptr += tracksize / 2;	//	BASIC-2HD、track 0用小細工
					}
					else {
						trackptr += tracksize;
					}
				}
				else {
					//	イメージファイル上に存在しないトラック
					fdd->inf.dcp.ptr[i] = 0;
				}
			}

			//	処理関数群を登録
			//	※read、write以外は構造体の小細工でxdf系と共用
			fdd_fn->eject		= fdd_eject_xxx;
			fdd_fn->diskaccess	= fdd_diskaccess_common;
			fdd_fn->seek		= fdd_seek_common;
			fdd_fn->seeksector	= fdd_seeksector_dcp;
			fdd_fn->read		= fdd_read_dcp;
			fdd_fn->write		= fdd_write_dcp;
			fdd_fn->readid		= fdd_readid_dcp;
			fdd_fn->writeid		= fdd_dummy_xxx;
			fdd_fn->formatinit	= fdd_dummy_xxx;
			fdd_fn->formating	= fdd_formating_xxx;
			fdd_fn->isformating	= fdd_isformating_xxx;

			return(SUCCESS);
		}
		dcp++;
	}

	return(FAILURE);
}

BRESULT fdd_read_dcp(FDDFILE fdd) {

	FILEH	hdl;
	UINT	track;
	UINT	secsize;
	long	seekp;

	fddlasterror = 0x00;
	if (fdd_seeksector_dcp(fdd)) {
		return(FAILURE);
	}
	if (fdc.N != secn_dcp(fdd, (fdc.treg[fdc.us] << 1) + fdc.hd)) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	/* 170101 ST modified to work on Windows 9x/2000 form ... */
	if (fdc.eot > fdd->inf.xdf.sectors) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	/* 170101 ST modified to work on Windows 9x/2000 ... to */

	track = (fdc.treg[fdc.us] << 1) + fdc.hd;
	secsize = 128 << fdd->inf.xdf.n;
	if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && track == 0) {
		//	BASIC-2HD、track 0用小細工
		secsize /= 2;
	}
	if ((fdd->type == DISKTYPE_BETA) ||
		(fdd->type == DISKTYPE_DCP && fdd->inf.dcp.head.trackmap[track] == 0x01) ||
		(fdd->type == DISKTYPE_DCP && fdd->inf.dcp.head.alltrackflg == 0x01)) {

		seekp = fdc.R - 1;
		seekp <<= (7 + fdd->inf.xdf.n);
		if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && track == 0) {
			//	BASIC-2HD、track 0用小細工
			seekp /= 2;
		}
		seekp += fdd->inf.dcp.ptr[track];
//		seekp += fdd->inf.xdf.headersize;

		hdl = file_open_rb(fdd->fname);
		if (hdl == FILEH_INVALID) {
			fddlasterror = 0xe0;
			return(FAILURE);
		}
		if ((file_seek(hdl, seekp, FSEEK_SET) != seekp) ||
			(file_read(hdl, fdc.buf, secsize) != secsize)) {
			file_close(hdl);
			fddlasterror = 0xe0;
			return(FAILURE);
		}
		file_close(hdl);
	}
	else {
		//	ファイル上にデータの存在しないセクタは0xE5で埋めて返す
		//	※DCUだと違う？
		FillMemory(fdc.buf, secsize, 0xe5);
	}
#if 0
	if (fdd->inf.dcp.head.trackmap[track] != 0x01) {
//	if (fdd->inf.dcp.ptr[track] == 0) {
		//	ファイル上にデータの存在しないセクタは0xE5で埋めて返す
		//	※DCUだと違う？
		FillMemory(fdc.buf, secsize, 0xe5);
	}
	else {
		seekp = fdc.R - 1;
		seekp <<= (7 + fdd->inf.xdf.n);
		if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && track == 0) {
			//	BASIC-2HD、track 0用小細工
			seekp /= 2;
		}
		seekp += fdd->inf.dcp.ptr[track];
		seekp += fdd->inf.xdf.headersize;

		hdl = file_open_rb(fdd->fname);
		if (hdl == FILEH_INVALID) {
			fddlasterror = 0xe0;
			return(FAILURE);
		}
		if ((file_seek(hdl, seekp, FSEEK_SET) != seekp) ||
			(file_read(hdl, fdc.buf, secsize) != secsize)) {
			file_close(hdl);
			fddlasterror = 0xe0;
			return(FAILURE);
		}
		file_close(hdl);
	}
#endif
	fdc.bufcnt = secsize;
	fddlasterror = 0x00;
	return(SUCCESS);
}

//	E5hで埋める(新規トラックの初期値。存在しないトラックを読んだときと同じ)
static BRESULT filltrack_dcp(FILEH hdl, UINT32 pos, UINT32 length) {

	UINT8	tmp[0x0400];
	UINT	size;

	FillMemory(tmp, sizeof(tmp), 0xe5);
	if (file_seek(hdl, (FILEPOS)pos, FSEEK_SET) != (FILEPOS)pos) {
		return(FAILURE);
	}
	while(length) {
		size = (length < sizeof(tmp)) ? (UINT)length : (UINT)sizeof(tmp);
		if (file_write(hdl, tmp, size) != size) {
			return(FAILURE);
		}
		length -= size;
	}
	return((file_flush(hdl) == 0) ? SUCCESS : FAILURE);
}

BRESULT makenewtrack_dcp(FDDFILE fdd) {

#if 1
	FILEH	hdl;
	UINT	newtrack;

	UINT32	fulltrack;
	UINT32	tracksize;
	UINT32	length;
	UINT	size;
	UINT8	tmp[0x0400];

	UINT	i;
	UINT32	ptr;
	UINT32	end;
	UINT32	fdsize;

	if (fdd->protect) {
		fddlasterror = 0x70;
		return(FAILURE);
	}
	newtrack = (fdc.treg[fdc.us] << 1) + fdc.hd;
	if (newtrack >= DCP_TRACKMAX) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}

	hdl = file_open(fdd->fname);
	if (hdl == FILEH_INVALID) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}

	fdsize = (UINT32)file_getsize(hdl);

	fulltrack = fdd->inf.xdf.sectors * (128 << fdd->inf.xdf.n);
	tracksize = fulltrack;
	if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && newtrack == 0) {
		tracksize /= 2;
	}
	//	新しいトラックの位置(ptr)と、今あるトラックの終わり(end)を、オフセットの表から求める
	ptr = DCP_HEADERSIZE;
	end = DCP_HEADERSIZE;
	for (i = 0; i < DCP_TRACKMAX; i++) {
		if (fdd->inf.dcp.ptr[i] != 0) {
			end = fdd->inf.dcp.ptr[i];
			if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && i == 0) {
				end += fulltrack / 2;
			}
			else {
				end += fulltrack;
			}
			if (i < newtrack) {
				ptr = end;
			}
		}
	}
	if (end < fdsize) {
		end = fdsize;
	}

	//	先に末尾へ1トラック分足す。容量が足りなければ、今の中身に触れる前にここで失敗する
	if (filltrack_dcp(hdl, end, tracksize) != SUCCESS) {
		file_setsize(hdl, fdsize);
		goto mntd_err;
	}
	//	新しいトラックより後ろを、終わりの方から1トラック分ずらす
	length = end - ptr;
	if (length) {
		while(length) {
			size = (length < sizeof(tmp)) ? (UINT)length : (UINT)sizeof(tmp);
			length -= size;
			if ((file_seek(hdl, (FILEPOS)ptr + length, FSEEK_SET) != (FILEPOS)ptr + length) ||
				(file_read(hdl, tmp, size) != size) ||
				(file_seek(hdl, (FILEPOS)ptr + length + tracksize, FSEEK_SET) != (FILEPOS)ptr + length + tracksize) ||
				(file_write(hdl, tmp, size) != size)) {
				goto mntd_err;
			}
		}
		if (filltrack_dcp(hdl, ptr, tracksize) != SUCCESS) {
			goto mntd_err;
		}
	}
	if (file_close(hdl) != 0) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}

	//	書けたので、各トラックのオフセットを変える
	fdd->inf.dcp.ptr[newtrack] = ptr;
	for (i = newtrack+1; i < DCP_TRACKMAX; i++) {
		if (fdd->inf.dcp.ptr[i] != 0) {
			fdd->inf.dcp.ptr[i] += tracksize;
		}
	}
	return(SUCCESS);

mntd_err:
	file_close(hdl);
	fddlasterror = 0xc0;
	return(FAILURE);
#else
	return(FAILURE);
#endif
}

BRESULT refreshheader_dcp(FDDFILE fdd) {

	FILEH	hdl;

	if (fdd->protect) {
		hdl = file_open_rb(fdd->fname);
	} else {
		hdl = file_open(fdd->fname);
	}
	if (hdl == FILEH_INVALID) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	/* ANDROID-FDERR: ヘッダを書けないと、足したトラックが次に入れたときに見えない */
	if ((file_seek(hdl, 0, FSEEK_SET) != 0) ||
		(file_write(hdl, &fdd->inf.dcp.head, DCP_HEADERSIZE) != DCP_HEADERSIZE) ||
		(file_flush(hdl) != 0)) {
		file_close(hdl);
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	file_close(hdl);

	return(SUCCESS);
}


BRESULT fdd_write_dcp(FDDFILE fdd) {

	FILEH	hdl;
	UINT	track;
	UINT	secsize;
	long	seekp;

	fddlasterror = 0x00;
	if (fdd_seeksector_dcp(fdd)) {
		fddlasterror = 0xe0;
		return(FAILURE);
	}
	if (fdd->protect) {
		fddlasterror = 0x70;
		return(FAILURE);
	}
	if (fdc.N != secn_dcp(fdd, (fdc.treg[fdc.us] << 1) + fdc.hd)) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	/* 170101 ST modified to work on Windows 9x/2000 form ... */
	if (fdc.eot > fdd->inf.xdf.sectors) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	/* 170101 ST modified to work on Windows 9x/2000 ... to */

	track = (fdc.treg[fdc.us] << 1) + fdc.hd;

	if ((fdd->type == DISKTYPE_BETA) ||
		(fdd->type == DISKTYPE_DCP && fdd->inf.dcp.head.trackmap[track] == 0x01) ||
		(fdd->type == DISKTYPE_DCP && fdd->inf.dcp.head.alltrackflg == 0x01)) {

		secsize = 128 << fdd->inf.xdf.n;
		seekp = fdc.R - 1;
		seekp <<= (7 + fdd->inf.xdf.n);
		if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && track == 0) {
			//	BASIC-2HD、track 0用小細工
			secsize /= 2;
			seekp /= 2;
		}
		seekp += fdd->inf.dcp.ptr[track];
//		seekp += fdd->inf.xdf.headersize;

		hdl = file_open(fdd->fname);
		if (hdl == FILEH_INVALID) {
			fddlasterror = 0xc0;
			return(FAILURE);
		}
		if ((file_seek(hdl, seekp, FSEEK_SET) != seekp) ||
			(file_write(hdl, fdc.buf, secsize) != secsize) ||
			(file_flush(hdl) != 0)) {	/* ANDROID-FDERR: 書き出すまで失敗は分からない */
			file_close(hdl);
			fddlasterror = 0xc0;
			return(FAILURE);
		}
		file_close(hdl);
	}
	else {
		//	新規トラック挿入後、再帰呼び出し
		BRESULT	r;
		if (fdd->inf.dcp.ptr[track] == 0) {		/* 0 でなければ、前にヘッダだけ書けなかったトラック */
			r = makenewtrack_dcp(fdd);
			if (r != SUCCESS) {
				return r;
			}
		}
		fdd->inf.dcp.head.trackmap[track] = 0x01;
		r = refreshheader_dcp(fdd);
		if (r != SUCCESS) {
			fdd->inf.dcp.head.trackmap[track] = 0x00;
			return r;
		}
		return(fdd_write_dcp(fdd));
	}
#if 0
	if (fdd->inf.dcp.head.trackmap[track] != 0x01) {
//	if (fdd->inf.dcp.ptr[track] == 0) {
		//	データの存在しないトラックはエラーにしとく
//		fddlasterror = 0xc0;
//		return(FAILURE);
		//	新規トラック挿入＆ヘッダ部更新後、
		//	再帰呼び出し
		BRESULT	r;
		r = makenewtrack_dcp(fdd);
		if (r != SUCCESS) {
			return r;
		}
		//	r = refreshheader_dcp(fdd);
		//	if (r != SUCCESS) {
		//		return r;
		//	}
		return(fdd_write_dcp(fdd));
	}

	secsize = 128 << fdd->inf.xdf.n;
	seekp = fdc.R - 1;
	seekp <<= (7 + fdd->inf.xdf.n);
	if (fdd->inf.dcp.head.mediatype == DCP_DISK_2HD_BAS && track == 0) {
		//	BASIC-2HD、track 0用小細工
		secsize /= 2;
		seekp /= 2;
	}
	seekp += fdd->inf.dcp.ptr[track];
	seekp += fdd->inf.xdf.headersize;

	hdl = file_open(fdd->fname);
	if (hdl == FILEH_INVALID) {
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	if ((file_seek(hdl, seekp, FSEEK_SET) != seekp) ||
		(file_write(hdl, fdc.buf, secsize) != secsize)) {
		file_close(hdl);
		fddlasterror = 0xc0;
		return(FAILURE);
	}
	file_close(hdl);
#endif
	fdc.bufcnt = secsize;
	fddlasterror = 0x00;
	if (fdd->type == DISKTYPE_DCP ) {
		if (fdd->inf.dcp.head.trackmap[track] != 0x01) {
			fdd->inf.dcp.head.trackmap[track] = 0x01;
			if (refreshheader_dcp(fdd) != SUCCESS) {
				fdd->inf.dcp.head.trackmap[track] = 0x00;
				return(FAILURE);
			}
		}
	}
	return(SUCCESS);
}

#endif
