#ifdef __cplusplus
extern "C" {
#endif

extern const OEMCHAR str_cue[];
extern const OEMCHAR str_ccd[];
extern const OEMCHAR str_cdm[];
extern const OEMCHAR str_mds[];
extern const OEMCHAR str_nrg[];
extern const OEMCHAR str_iso[];

#if defined(__ANDROID__)
/* ANDROID-SAF: 中継ぎの fdd/sxsicd.c (xnp2 の形のトラック表で見る) からも使うので、型を名前で指定する。
 * np2trk は sxsicd.c が作る xnp2 の形のトラック表 (ATAPI・CD-DA が使う) */
typedef struct {
	FILEH		fh;
	UINT		trks;
	_CDTRK_KAI	trk[100];
	OEMCHAR		path[MAX_PATH];
	_CDTRK_NP2	np2trk[100];
} _CDINFO, *CDINFO;
#else
typedef struct {
	FILEH	fh;
	UINT	trks;
	_CDTRK	trk[100];
	OEMCHAR	path[MAX_PATH];
} _CDINFO, *CDINFO;
#endif

BOOL isCDImage(const OEMCHAR *fname);	//	追加(kaiA)
long issec2048(FILEH fh);
long issec2352(FILEH fh);
long issec2448(FILEH fh);
long issec(FILEH fh, _CDTRK *trk, UINT trks);

long set_trkinfo(FILEH fh, _CDTRK *trk, UINT trks, FILELEN imagesize);

REG8 sec2048_read(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size);
REG8 sec2352_read(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size);
REG8 sec2352_read_with_ecc(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size);
REG8 sec2448_read(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size);
REG8 sec_read(SXSIDEV sxsi, FILEPOS pos, UINT8 *buf, UINT size);

#if defined(__ANDROID__)
/* ANDROID-CDIMG: CD 上の位置から、イメージの中の場所を求める (fdd/sxsicd.c も使う) */
BOOL cd_locate(const CDINFO cdinfo, UINT32 pos, UINT *track, FILEPOS *fpos);
#endif

BRESULT cd_reopen(SXSIDEV sxsi);
void cd_close(SXSIDEV sxsi);
void cd_destroy(SXSIDEV sxsi);

void set_secread(SXSIDEV sxsi, const _CDTRK *trk, UINT trks);

BRESULT setsxsidev(SXSIDEV sxsi, const OEMCHAR *path, const _CDTRK *trk, UINT trks);

#ifdef __cplusplus
}
#endif
