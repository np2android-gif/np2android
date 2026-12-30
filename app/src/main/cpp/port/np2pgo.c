/**
 * @file	np2pgo.c
 * @brief	ANDROID-PGO: 最適化の記録を取るビルドで、記録をファイルに書く (pgo/README.txt)
 *
 * Android ではプロセスが予告なく止められ、終了のときの自動の書き出しは当てにできない。裏に回ったときに書く。
 * 数は起動から積み重なるので、同じファイルに上書きしてよい。呼ぶ側はどのビルドでも同じ形にして、記録を取る
 * ビルドと使うビルドで関数の形が変わらないようにしている (変わると、その関数の記録が使われない)。
 */

#include "compiler.h"
#include "np2pgo.h"

#if defined(NP2_PGO_GENERATE)

#include <errno.h>
#include <sys/stat.h>
#include <android/log.h>

/* clang の compiler-rt (profile) の関数 */
extern void __llvm_profile_set_filename(const char *name);
extern int __llvm_profile_write_file(void);

static	char	s_path[MAX_PATH];

void np2pgo_init(const char *dir) {

	char	sub[MAX_PATH];

	SDL_snprintf(sub, sizeof(sub), "%spgo", dir);
	if ((mkdir(sub, 0770) != 0) && (errno != EEXIST)) {
		__android_log_print(ANDROID_LOG_ERROR, "np2pgo", "mkdir %s: %s", sub, strerror(errno));
	}
	/* %p はプロセスの番号。起動のたびに別のファイルになる */
	SDL_snprintf(s_path, sizeof(s_path), "%s/np2-%%p.profraw", sub);
	__llvm_profile_set_filename(s_path);
	__android_log_print(ANDROID_LOG_INFO, "np2pgo", "recording to %s", sub);
}

void np2pgo_write(void) {

	int		ret;

	ret = __llvm_profile_write_file();
	__android_log_print((ret == 0) ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR, "np2pgo", "write ret=%d", ret);
}

#else

void np2pgo_init(const char *dir) {

	(void)dir;
}

void np2pgo_write(void) {
}

#endif
