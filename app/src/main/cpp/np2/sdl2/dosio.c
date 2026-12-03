#include "compiler.h"
#include <sys/stat.h>
#include <time.h>
#if defined(WIN32) && defined(OSLANG_UTF8)
#include "codecnv/codecnv.h"
#endif
#include "dosio.h"
#if defined(__ANDROID__)	/* ANDROID-SAF */
#include <stdio_ext.h>
#include <unistd.h>
#include "android_safio.h"
#endif
#if defined(WIN32)
#include <direct.h>
#else
#include <dirent.h>
#endif

static	char	curpath[MAX_PATH] = "./";
static	char	*curfilep = curpath + 2;

/* ファイル操作 */
FILEH file_open(const char *path) {

#if defined(__ANDROID__)	/* ANDROID-SAF */
	if (safio_isvirtual(path)) {
		return(safio_fopen(path, "rb+"));
	}
#endif
#if defined(WIN32) && defined(OSLANG_UTF8)
	char	sjis[MAX_PATH];
	codecnv_utf8tosjis(sjis, sizeof(sjis), path, (UINT)-1);
	return(fopen(sjis, "rb+"));
#else
	return(fopen(path, "rb+"));
#endif
}

FILEH file_open_rb(const char *path) {

#if defined(__ANDROID__)	/* ANDROID-SAF */
	if (safio_isvirtual(path)) {
		return(safio_fopen(path, "rb"));
	}
#endif
#if defined(WIN32) && defined(OSLANG_UTF8)
	char	sjis[MAX_PATH];
	codecnv_utf8tosjis(sjis, sizeof(sjis), path, (UINT)-1);
	return(fopen(sjis, "rb"));
#else
	return(fopen(path, "rb"));
#endif
}

FILEH file_create(const char *path) {

#if defined(__ANDROID__)	/* ANDROID-SAF: 仮想パスには新規作成しない */
	if (safio_isvirtual(path)) {
		return(FILEH_INVALID);
	}
#endif
#if defined(WIN32) && defined(OSLANG_UTF8)
	char	sjis[MAX_PATH];
	codecnv_utf8tosjis(sjis, sizeof(sjis), path, (UINT)-1);
	return(fopen(sjis, "wb+"));
#else
	return(fopen(path, "wb+"));
#endif
}

long file_seek(FILEH handle, long pointer, int method) {

#if defined(__ANDROID__)	/* ANDROID-SAF: fseek はバッファの書き出しも行うので失敗を知らせる */
	if (fseek(handle, pointer, method) != 0) {
		safio_ioerror(handle);
	}
#else
	fseek(handle, pointer, method);
#endif
	return(ftell(handle));
}

UINT file_read(FILEH handle, void *data, UINT length) {

	return((UINT)fread(data, 1, length, handle));
}

UINT file_write(FILEH handle, const void *data, UINT length) {

#if defined(__ANDROID__)	/* ANDROID-SAF */
	UINT	ret;

	ret = (UINT)fwrite(data, 1, length, handle);
	if (ret != length) {
		safio_ioerror(handle);
	}
	return(ret);
#else
	return((UINT)fwrite(data, 1, length, handle));
#endif
}

short file_close(FILEH handle) {

	/*
	 * Android: fclose の結果を返す。書き込みはバッファされるので、容量不足などの失敗は
	 * close 時に初めて分かることが多い (safesave_commit で壊れたファイルに置き換えないため)。
	 */
#if defined(__ANDROID__)	/* ANDROID-SAF: fclose で失敗すると fd が分からなくなるので先に書き出す */
	if ((__fwritable(handle)) && (fflush(handle) != 0)) {	/* 読み取り専用の fflush は EBADF になる */
		safio_ioerror(handle);
	}
#endif
	return((fclose(handle) == 0) ? 0 : -1);
}

#if defined(__ANDROID__)	/* ANDROID: np2kai の diskimage/ (NFD) が使う */
/* ファイルの長さを変える。fwrite のバッファを先に書き出してから切り詰め・延長する */
short file_setsize(FILEH handle, FILELEN length) {

	if ((fflush(handle) != 0) || (ftruncate(fileno(handle), (off_t)length) != 0)) {
		safio_ioerror(handle);
		return(-1);
	}
	return(0);
}

/*
 * ANDROID-FLUSH: fwrite のバッファを書き出す (fsync はしない)。ディスクイメージに書いたすぐ後に呼ぶ。
 * 書き出さないと、ゲストに「書けた」と答えたセクタが、次にそのイメージを読み書きするまで
 * バッファに残り、その前にアプリが止められると消える。端末の OS まで渡せば、アプリが止められても消えない。
 */
short file_flush(FILEH handle) {

	if (fflush(handle) != 0) {
		safio_ioerror(handle);
		return(-1);
	}
	return(0);
}

/* ANDROID-SAF: np2kai の fdd/hdd_vhd.h (可変サイズ VHD) が使う。バッファを書き出して fsync する */
short file_sync(FILEH handle) {

	if ((fflush(handle) != 0) || (fsync(fileno(handle)) != 0)) {
		safio_ioerror(handle);
		return(-1);
	}
	return(0);
}
#endif

UINT file_getsize(FILEH handle) {

	struct stat sb;

	if (fstat(fileno(handle), &sb) == 0)
	{
		return (UINT)sb.st_size;
	}
	return(0);
}

short file_attr(const char *path) {

struct stat	sb;
	short	attr;

#if defined(__ANDROID__)	/* ANDROID-SAF */
	if (safio_isvirtual(path)) {
		return(safio_attr(path));
	}
#endif
#if defined(WIN32) && defined(OSLANG_UTF8)
	char	sjis[MAX_PATH];
	codecnv_utf8tosjis(sjis, sizeof(sjis), path, (UINT)-1);
	if (stat(sjis, &sb) == 0)
#else
	if (stat(path, &sb) == 0)
#endif
	{
#if defined(WIN32)
		if (sb.st_mode & _S_IFDIR) {
			attr = FILEATTR_DIRECTORY;
		}
		else {
			attr = 0;
		}
		if (!(sb.st_mode & S_IWRITE)) {
			attr |= FILEATTR_READONLY;
		}
#else
		if (S_ISDIR(sb.st_mode)) {
			return(FILEATTR_DIRECTORY);
		}
		attr = 0;
		if (!(sb.st_mode & S_IWUSR)) {
			attr |= FILEATTR_READONLY;
		}
#endif
		return(attr);
	}
	return(-1);
}

static BRESULT cnv_sttime(time_t *t, DOSDATE *dosdate, DOSTIME *dostime) {

struct tm	*ftime;

	ftime = localtime(t);
	if (ftime == NULL) {
		return(FAILURE);
	}
	if (dosdate) {
		dosdate->year = ftime->tm_year + 1900;
		dosdate->month = ftime->tm_mon + 1;
		dosdate->day = ftime->tm_mday;
	}
	if (dostime) {
		dostime->hour = ftime->tm_hour;
		dostime->minute = ftime->tm_min;
		dostime->second = ftime->tm_sec;
	}
	return(SUCCESS);
}

short file_getdatetime(FILEH handle, DOSDATE *dosdate, DOSTIME *dostime) {

struct stat sb;

	if (fstat(fileno(handle), &sb) == 0) {
		if (cnv_sttime(&sb.st_mtime, dosdate, dostime) == SUCCESS) {
			return(0);
		}
	}
	return(-1);
}

short file_delete(const char *path) {

#if defined(__ANDROID__)	/* ANDROID-SAF: 元のファイルは消さない */
	if (safio_isvirtual(path)) {
		return(-1);
	}
#endif
	return(remove(path));
}

short file_dircreate(const char *path) {

#if defined(WIN32)
	return((short)mkdir(path));
#else
	return((short)mkdir(path, 0777));
#endif
}


/* カレントファイル操作 */
void file_setcd(const char *exepath) {

	file_cpyname(curpath, exepath, sizeof(curpath));
	curfilep = file_getname(curpath);
	*curfilep = '\0';
}

char *file_getcd(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(curpath);
}

FILEH file_open_c(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(file_open(curpath));
}

FILEH file_open_rb_c(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(file_open_rb(curpath));
}

FILEH file_create_c(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(file_create(curpath));
}

short file_delete_c(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(file_delete(curpath));
}

short file_attr_c(const char *path) {

	file_cpyname(curfilep, path, NELEMENTS(curpath) - (UINT)(curfilep - curpath));
	return(file_attr(curpath));
}

#if defined(WIN32)
static BRESULT cnvdatetime(FILETIME *file, DOSDATE *dosdate, DOSTIME *dostime) {

	FILETIME	localtime;
	SYSTEMTIME	systime;

	if ((FileTimeToLocalFileTime(file, &localtime) == 0) ||
		(FileTimeToSystemTime(&localtime, &systime) == 0)) {
		return(FAILURE);
	}
	if (dosdate) {
		dosdate->year = (UINT16)systime.wYear;
		dosdate->month = (UINT8)systime.wMonth;
		dosdate->day = (UINT8)systime.wDay;
	}
	if (dostime) {
		dostime->hour = (UINT8)systime.wHour;
		dostime->minute = (UINT8)systime.wMinute;
		dostime->second = (UINT8)systime.wSecond;
	}
	return(SUCCESS);
}

static BRESULT setflist(WIN32_FIND_DATA *w32fd, FLINFO *fli) {

	if ((w32fd->dwFileAttributes & FILEATTR_DIRECTORY) &&
		((!file_cmpname(w32fd->cFileName, ".")) ||
		(!file_cmpname(w32fd->cFileName, "..")))) {
		return(FAILURE);
	}
	fli->caps = FLICAPS_SIZE | FLICAPS_ATTR;
	fli->size = w32fd->nFileSizeLow;
	fli->attr = w32fd->dwFileAttributes;
	if (cnvdatetime(&w32fd->ftLastWriteTime, &fli->date, &fli->time)
																== SUCCESS) {
		fli->caps |= FLICAPS_DATE | FLICAPS_TIME;
	}
#if defined(OSLANG_UTF8)
	codecnv_sjistoutf8(fli->path, sizeof(fli->path),
												w32fd->cFileName, (UINT)-1);
#else
	file_cpyname(fli->path, w32fd->cFileName, sizeof(fli->path));
#endif
	return(SUCCESS);
}

FLISTH file_list1st(const char *dir, FLINFO *fli) {

	char			path[MAX_PATH];
	HANDLE			hdl;
	WIN32_FIND_DATA	w32fd;

	file_cpyname(path, dir, sizeof(path));
	file_setseparator(path, sizeof(path));
	file_catname(path, "*.*", sizeof(path));
	hdl = FindFirstFile(path, &w32fd);
	if (hdl != INVALID_HANDLE_VALUE) {
		do {
			if (setflist(&w32fd, fli) == SUCCESS) {
				return(hdl);
			}
		} while(FindNextFile(hdl, &w32fd));
		FindClose(hdl);
	}
	return(FLISTH_INVALID);
}

BRESULT file_listnext(FLISTH hdl, FLINFO *fli) {

	WIN32_FIND_DATA	w32fd;

	while(FindNextFile(hdl, &w32fd)) {
		if (setflist(&w32fd, fli) == SUCCESS) {
			return(SUCCESS);
		}
	}
	return(FAILURE);
}

void file_listclose(FLISTH hdl) {

	FindClose(hdl);
}
#else
/*
 * ANDROID-HOSTDRV: 列挙先のディレクトリを覚えておき、stat はフルパスで行う。
 * 元はファイル名だけで stat していたため、カレントディレクトリ以外を列挙すると
 * サイズ・日付が取れなかった (hostdrv の DIR でサイズ 0、日付なしになる)。
 * FLISTH (long) にはこの構造体へのポインタを入れる (LP64 / ILP32 ともポインタと同じ幅)。
 */
typedef struct {
	DIR		*dir;
	char	path[MAX_PATH];		/* 列挙先。空でなければ末尾は '/' */
} _FLISTDIR, *FLISTDIR;

FLISTH file_list1st(const char *dir, FLINFO *fli) {

	FLISTDIR	fld;

	fld = (FLISTDIR)malloc(sizeof(_FLISTDIR));
	if (fld == NULL) {
		goto ff1_err1;
	}
	fld->dir = opendir(dir);
	if (fld->dir == NULL) {
		goto ff1_err2;
	}
	file_cpyname(fld->path, dir, NELEMENTS(fld->path));
	file_setseparator(fld->path, NELEMENTS(fld->path));
	if (file_listnext((FLISTH)(intptr_t)fld, fli) == SUCCESS) {
		return((FLISTH)(intptr_t)fld);
	}
	closedir(fld->dir);

ff1_err2:
	free(fld);

ff1_err1:
	return(FLISTH_INVALID);
}

BRESULT file_listnext(FLISTH hdl, FLINFO *fli) {

	FLISTDIR		fld;
struct dirent	*de;
struct stat		sb;
	char			path[MAX_PATH];

	fld = (FLISTDIR)(intptr_t)hdl;
	de = readdir(fld->dir);
	if (de == NULL) {
		return(FAILURE);
	}
	if (fli) {
		memset(fli, 0, sizeof(*fli));
		fli->caps = FLICAPS_ATTR;
		fli->attr = 0;

		file_cpyname(path, fld->path, NELEMENTS(path));
		file_catname(path, de->d_name, NELEMENTS(path));
		if (stat(path, &sb) == 0) {
			/* d_type は DT_UNKNOWN を返す FS があり、DT_DIR のビット判定は DT_SOCK でも真になるので st_mode で見る */
			if (S_ISDIR(sb.st_mode)) {
				fli->attr |= FILEATTR_DIRECTORY;
			}
			fli->caps |= FLICAPS_SIZE;
			fli->size = (UINT)sb.st_size;
			if (!(sb.st_mode & S_IWUSR)) {
				fli->attr |= FILEATTR_READONLY;
			}
			if (cnv_sttime(&sb.st_mtime, &fli->date, &fli->time) == SUCCESS) {
				fli->caps |= FLICAPS_DATE | FLICAPS_TIME;
			}
		}
		else if (de->d_type == DT_DIR) {
			fli->attr |= FILEATTR_DIRECTORY;
		}
		milstr_ncpy(fli->path, de->d_name, sizeof(fli->path));
	}
	return(SUCCESS);
}

void file_listclose(FLISTH hdl) {

	FLISTDIR	fld;

	fld = (FLISTDIR)(intptr_t)hdl;
	closedir(fld->dir);
	free(fld);
}

/*
 * ANDROID-HOSTDRV: NP21/W rev107 の sdl2/dosio.c (Windows 以外の側) と同じ 4 つ。
 * Windows NT 用ホストドライブの短い名前 (generic/hostdrvsfn.c) が使う。
 * Android のファイルシステムには短い名前が無いので、file_getshortname は常に失敗し、shortpath は空。
 */
BRESULT file_getinfo(const char *path, FLINFO *fli) {

	struct stat	sb;
	const char	*name;

	if ((path == NULL) || (fli == NULL)) {
		return(FAILURE);
	}
	if (stat(path, &sb) != 0) {
		return(FAILURE);
	}
	memset(fli, 0, sizeof(*fli));
	fli->caps = FLICAPS_SIZE | FLICAPS_ATTR;
	fli->size = (UINT32)sb.st_size;
	if (S_ISDIR(sb.st_mode)) {
		fli->attr |= FILEATTR_DIRECTORY;
	}
	if (!(sb.st_mode & S_IWUSR)) {
		fli->attr |= FILEATTR_READONLY;
	}
	if (cnv_sttime(&sb.st_mtime, &fli->date, &fli->time) == SUCCESS) {
		fli->caps |= FLICAPS_DATE | FLICAPS_TIME;
	}
	name = file_getname(path);
	file_cpyname(fli->path, name, sizeof(fli->path));
	return(SUCCESS);
}

BRESULT file_getshortname(const char *path, char *shortname, UINT cchShortName) {

	(void)path;
	if ((shortname != NULL) && (cchShortName != 0)) {
		shortname[0] = '\0';
	}
	return(FAILURE);
}

BOOL file_islink(const char *path) {

	struct stat	sb;

	return ((path != NULL) && (lstat(path, &sb) == 0) && S_ISLNK(sb.st_mode)) ? TRUE : FALSE;
}

BOOL file_infoislink(const FLINFO *fli, const char *path) {

	(void)fli;
	return file_islink(path);
}
#endif

void file_catname(char *path, const char *name, int maxlen) {

	int		csize;

	while(maxlen > 0) {
		if (*path == '\0') {
			break;
		}
		path++;
		maxlen--;
	}
	file_cpyname(path, name, maxlen);
	while((csize = milstr_charsize(path)) != 0) {
		if ((csize == 1) && (*path == '\\')) {
			*path = '/';
		}
		path += csize;
	}
}

char *file_getname(const char *path) {

const char	*ret;
	int		csize;

	ret = path;
	while((csize = milstr_charsize(path)) != 0) {
		if ((csize == 1) && (*path == '/')) {
			ret = path + 1;
		}
		path += csize;
	}
	return((char *)ret);
}

void file_cutname(char *path) {

	char	*p;

	p = file_getname(path);
	*p = '\0';
}

char *file_getext(const char *path) {

const char	*p;
const char	*q;

	p = file_getname(path);
	q = NULL;
	while(*p != '\0') {
		if (*p == '.') {
			q = p + 1;
		}
		p++;
	}
	if (q == NULL) {
		q = p;
	}
	return((char *)q);
}

void file_cutext(char *path) {

	char	*p;
	char	*q;

	p = file_getname(path);
	q = NULL;
	while(*p != '\0') {
		if (*p == '.') {
			q = p;
		}
		p++;
	}
	if (q != NULL) {
		*q = '\0';
	}
}

void file_cutseparator(char *path) {

	int		pos;

	pos = (int)strlen(path) - 1;
	if ((pos > 0) &&							// 2文字以上でー
		(path[pos] == '/') &&					// ケツが \ でー
		((pos != 1) || (path[0] != '.'))) {		// './' ではなかったら
		path[pos] = '\0';
	}
}

void file_setseparator(char *path, int maxlen) {

	int		pos;

	pos = (int)strlen(path);
	if ((pos) && (path[pos-1] != '/') && ((pos + 2) < maxlen)) {
		path[pos++] = '/';
		path[pos] = '\0';
	}
}

