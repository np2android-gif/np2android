/* ANDROID-LAN: the small part of glib that libslirp uses (see glib.h). */
#include "glib.h"
#include <android/log.h>

void slirp_glib_log(int level, const char *fmt, ...)
{
    static const int prio[4] = { ANDROID_LOG_DEBUG, ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL };
    va_list ap;
    if (level <= 0) return; /* debug messages are dropped */
    va_start(ap, fmt);
    __android_log_vprint(prio[level & 3], "np2-slirp", fmt, ap);
    va_end(ap);
}

void *g_malloc(gsize n)
{
    void *p;
    if (n == 0) return NULL;
    p = malloc(n);
    if (!p) abort();
    return p;
}

void *g_malloc0(gsize n)
{
    void *p;
    if (n == 0) return NULL;
    p = calloc(1, n);
    if (!p) abort();
    return p;
}

void *g_realloc(void *p, gsize n)
{
    if (n == 0) { free(p); return NULL; }
    p = realloc(p, n);
    if (!p) abort();
    return p;
}

gchar *g_strdup(const gchar *s)
{
    gchar *d;
    size_t n;
    if (!s) return NULL;
    n = strlen(s) + 1;
    d = g_malloc(n);
    memcpy(d, s, n);
    return d;
}

gsize g_strlcpy(gchar *d, const gchar *s, gsize n)
{
    gsize len = strlen(s);
    if (n) {
        gsize c = len < n - 1 ? len : n - 1;
        memcpy(d, s, c);
        d[c] = '\0';
    }
    return len;
}

gboolean g_str_has_prefix(const gchar *s, const gchar *p)
{
    return strncmp(s, p, strlen(p)) == 0;
}

gchar *g_strstr_len(const gchar *h, gssize len, const gchar *n)
{
    size_t nl, i;
    if (len < 0) return strstr(h, n);
    nl = strlen(n);
    if (nl == 0) return (gchar *)h;
    for (i = 0; i + nl <= (size_t)len && h[i]; i++) {
        if (memcmp(h + i, n, nl) == 0) return (gchar *)(h + i);
    }
    return NULL;
}

guint g_strv_length(gchar **v)
{
    guint n = 0;
    if (!v) return 0;
    while (v[n]) n++;
    return n;
}

void g_strfreev(gchar **v)
{
    guint i;
    if (!v) return;
    for (i = 0; v[i]; i++) free(v[i]);
    free(v);
}

GString *g_string_new(const gchar *init)
{
    GString *s = g_new0(GString, 1);
    s->allocated_len = 64;
    s->str = g_malloc0(s->allocated_len);
    if (init) {
        size_t n = strlen(init);
        if (n + 1 > s->allocated_len) {
            s->allocated_len = n + 1;
            s->str = g_realloc(s->str, s->allocated_len);
        }
        memcpy(s->str, init, n + 1);
        s->len = n;
    }
    return s;
}

void g_string_append_printf(GString *s, const gchar *fmt, ...)
{
    va_list ap, ap2;
    int n;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n > 0) {
        if (s->len + (gsize)n + 1 > s->allocated_len) {
            s->allocated_len = (s->len + n + 1) * 2;
            s->str = g_realloc(s->str, s->allocated_len);
        }
        vsnprintf(s->str + s->len, s->allocated_len - s->len, fmt, ap2);
        s->len += n;
    }
    va_end(ap2);
}

gchar *g_string_free(GString *s, gboolean free_segment)
{
    gchar *r = s->str;
    if (free_segment) { free(r); r = NULL; }
    free(s);
    return r;
}

guint g_parse_debug_string(const gchar *s, const GDebugKey *keys, guint n)
{
    guint i, r = 0;
    if (!s) return 0;
    for (i = 0; i < n; i++) {
        if (strstr(s, keys[i].key) || strcmp(s, "all") == 0) r |= keys[i].value;
    }
    return r;
}

struct GRand { int unused; };

GRand *g_rand_new(void) { return g_new0(GRand, 1); }
void g_rand_free(GRand *r) { free(r); }

gint32 g_rand_int_range(GRand *r, gint32 begin, gint32 end)
{
    (void)r;
    if (end <= begin) return begin;
    return begin + (gint32)arc4random_uniform((uint32_t)(end - begin));
}

void g_error_free(GError *e)
{
    if (!e) return;
    free(e->message);
    free(e);
}

static void set_err(GError **err, const char *msg)
{
    if (err) {
        *err = g_new0(GError, 1);
        (*err)->message = g_strdup(msg);
    }
}

gboolean g_shell_parse_argv(const gchar *cmd, gint *argc, gchar ***argv, GError **err)
{
    (void)cmd; (void)argc; (void)argv;
    set_err(err, "exec forwarding is not supported");
    return FALSE;
}

gboolean g_spawn_async_with_fds(const gchar *wd, gchar **argv, gchar **envp, GSpawnFlags f,
                                GSpawnChildSetupFunc cs, gpointer ud, GPid *pid,
                                gint ifd, gint ofd, gint efd, GError **err)
{
    (void)wd; (void)argv; (void)envp; (void)f; (void)cs; (void)ud; (void)pid;
    (void)ifd; (void)ofd; (void)efd;
    set_err(err, "exec forwarding is not supported");
    return FALSE;
}
