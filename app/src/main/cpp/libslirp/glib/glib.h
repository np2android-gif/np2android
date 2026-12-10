/* ANDROID-LAN: the small part of glib that libslirp uses, written for np2android so that glib
 * itself is not needed on Android. Same license as the np2android code (modified BSD). */
#ifndef NP2_SLIRP_GLIB_H
#define NP2_SLIRP_GLIB_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef char gchar;
typedef int gint;
typedef unsigned int guint;
typedef int gboolean;
typedef void *gpointer;
typedef const void *gconstpointer;
typedef size_t gsize;
typedef ssize_t gssize;
typedef int32_t gint32;
typedef uint32_t guint32;
typedef uint8_t guint8;
typedef uint16_t guint16;
typedef uint64_t guint64;
typedef int64_t gint64;
typedef int GPid;
typedef gchar **GStrv;

#define TRUE 1
#define FALSE 0

#define GLIB_MAJOR_VERSION 2
#define GLIB_MINOR_VERSION 80
#define GLIB_CHECK_VERSION(a, b, c) \
    (GLIB_MAJOR_VERSION > (a) || (GLIB_MAJOR_VERSION == (a) && GLIB_MINOR_VERSION >= (b)))
#if UINTPTR_MAX == 0xffffffffffffffffULL
#define GLIB_SIZEOF_VOID_P 8
#else
#define GLIB_SIZEOF_VOID_P 4
#endif
#define G_OS_UNIX 1
#define G_LITTLE_ENDIAN 1234
#define G_BIG_ENDIAN 4321
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define G_BYTE_ORDER G_BIG_ENDIAN
#else
#define G_BYTE_ORDER G_LITTLE_ENDIAN
#endif
/* byte swaps to and from big endian (Android is little endian: arm64-v8a, x86_64) */
#if G_BYTE_ORDER == G_BIG_ENDIAN
#error "np2android glib.h assumes a little-endian CPU"
#endif
#define GUINT16_TO_BE(x) ((guint16)__builtin_bswap16((guint16)(x)))
#define GUINT16_FROM_BE(x) GUINT16_TO_BE(x)
#define GINT16_TO_BE(x) ((int16_t)__builtin_bswap16((guint16)(x)))
#define GINT16_FROM_BE(x) GINT16_TO_BE(x)
#define GUINT32_TO_BE(x) ((guint32)__builtin_bswap32((guint32)(x)))
#define GUINT32_FROM_BE(x) GUINT32_TO_BE(x)
#define GINT32_TO_BE(x) ((gint32)__builtin_bswap32((guint32)(x)))
#define GINT32_FROM_BE(x) GINT32_TO_BE(x)
#define G_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define G_LIKELY(x) __builtin_expect(!!(x), 1)
#define G_N_ELEMENTS(a) (sizeof(a) / sizeof((a)[0]))
#define G_STATIC_ASSERT(e) _Static_assert(e, #e)
#define G_SIZEOF_MEMBER(t, m) sizeof(((t *)0)->m)
#define G_GNUC_PRINTF(f, a) __attribute__((format(printf, f, a)))
#define GLIB_UNUSED_PARAM(x) (void)(x)
#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif

/* logging: to logcat (tag "np2-slirp"); g_debug is dropped */
void slirp_glib_log(int level, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
#define g_debug(...) slirp_glib_log(0, __VA_ARGS__)
#define g_warning(...) slirp_glib_log(1, __VA_ARGS__)
#define g_warning_once(...) slirp_glib_log(1, __VA_ARGS__)
#define g_critical(...) slirp_glib_log(2, __VA_ARGS__)
#define g_error(...) do { slirp_glib_log(3, __VA_ARGS__); abort(); } while (0)
#define g_assert(e) do { if (!(e)) { slirp_glib_log(3, "assert %s", #e); abort(); } } while (0)
#define g_assert_not_reached() do { slirp_glib_log(3, "not reached %s:%d", __FILE__, __LINE__); abort(); } while (0)
#define g_return_val_if_fail(e, v) do { if (!(e)) { slirp_glib_log(2, "fail %s", #e); return (v); } } while (0)
#define g_return_if_fail(e) do { if (!(e)) { slirp_glib_log(2, "fail %s", #e); return; } } while (0)
#define g_warn_if_fail(e) do { if (!(e)) slirp_glib_log(1, "warn %s", #e); } while (0)
#define g_warn_if_reached() slirp_glib_log(1, "reached %s:%d", __FILE__, __LINE__)

/* memory */
void *g_malloc(gsize n);
void *g_malloc0(gsize n);
void *g_realloc(void *p, gsize n);
#define g_free free
#define g_malloc_n(n, s) g_malloc((gsize)(n) * (gsize)(s))
#define g_new(t, n) ((t *)g_malloc(sizeof(t) * (gsize)(n)))
#define g_new0(t, n) ((t *)g_malloc0(sizeof(t) * (gsize)(n)))

/* strings */
gchar *g_strdup(const gchar *s);
#define g_strerror strerror
#define g_snprintf snprintf
#define g_vsnprintf vsnprintf
#define g_ascii_strcasecmp strcasecmp
gsize g_strlcpy(gchar *d, const gchar *s, gsize n);
gboolean g_str_has_prefix(const gchar *s, const gchar *p);
gchar *g_strstr_len(const gchar *h, gssize len, const gchar *n);
guint g_strv_length(gchar **v);
void g_strfreev(gchar **v);
#define g_getenv getenv

typedef struct { gchar *str; gsize len; gsize allocated_len; } GString;
GString *g_string_new(const gchar *init);
void g_string_append_printf(GString *s, const gchar *fmt, ...) G_GNUC_PRINTF(2, 3);
gchar *g_string_free(GString *s, gboolean free_segment);

/* debug keys */
typedef struct { const gchar *key; guint value; } GDebugKey;
guint g_parse_debug_string(const gchar *s, const GDebugKey *keys, guint n);

/* random */
typedef struct GRand GRand;
GRand *g_rand_new(void);
void g_rand_free(GRand *r);
gint32 g_rand_int_range(GRand *r, gint32 begin, gint32 end);

/* errors and spawning: guest "exec" forwarding is not supported on Android */
typedef struct { guint32 domain; gint code; gchar *message; } GError;
void g_error_free(GError *e);
typedef void (*GSpawnChildSetupFunc)(gpointer user_data);
typedef enum { G_SPAWN_DEFAULT = 0, G_SPAWN_SEARCH_PATH = 1 << 2 } GSpawnFlags;
gboolean g_shell_parse_argv(const gchar *cmd, gint *argc, gchar ***argv, GError **err);
gboolean g_spawn_async_with_fds(const gchar *wd, gchar **argv, gchar **envp, GSpawnFlags f,
                                GSpawnChildSetupFunc cs, gpointer ud, GPid *pid,
                                gint ifd, gint ofd, gint efd, GError **err);

#ifdef __cplusplus
}
#endif
#endif
