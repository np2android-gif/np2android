/*
 * ANDROID-LAN: LGY-98 と外をつなぐ所。NP21/W の network/net.c (Windows の TAP-Win32) の代わり。
 *
 * Android のアプリは TAP を作れないので、アプリの中の NAT (libslirp) につなぐ。
 *   - libslirp は専用のスレッド 1 本で動かす (poll とタイマー)。libslirp の関数はこのスレッドからだけ呼ぶ。
 *   - ゲストが送ったパケット (エミュレータのスレッド) は送り列に入れ、eventfd でスレッドを起こす。
 *   - libslirp がゲストへ送るパケットは受け列に入れ、エミュレータのスレッドが 1 フレームに 1 回
 *     (np2net_android_poll)、LGY-98 の受信バッファに入るだけ渡す。NP21/W は TAP を読むスレッドから
 *     直接ボードに書き込んでいたが、ここではボードを触るのはエミュレータのスレッドだけにした。
 *   - 保護: ポート転送 (hostfwd) と libslirp の「手助け」(enable_emu) は使わないので、外から入る口は無い。
 *     disable_host_loopback で端末の中 (127.0.0.1) へ行かせない。IPv6 は使わない。家の LAN などの
 *     私用のアドレスとマルチキャストへは行かせない (slirp_android_dest_allowed。libslirp の socket.c から呼ぶ)。
 *   - DNS: Android には /etc/resolv.conf が無いので、アプリ (Kotlin の ConnectivityManager) が渡した
 *     端末の DNS サーバーへ転送する (slirp_android_get_dns。libslirp の slirp.c から呼ぶ)。
 *
 * ゲストから見たネットワークは QEMU の user ネットワークと同じ: 10.0.2.0/24、ゲートウェイ 10.0.2.2、
 * DNS 10.0.2.3、DHCP で 10.0.2.15 から配る。
 */

#include	"compiler.h"

#if defined(SUPPORT_NET)

#include	<stdlib.h>
#include	<pthread.h>
#include	<poll.h>
#include	<errno.h>
#include	<time.h>
#include	<unistd.h>
#include	<sys/eventfd.h>
#include	<arpa/inet.h>
#include	<android/log.h>

#include	"pccore.h"
#include	"sysmng.h"
#include	"netandroid.h"
#if defined(SUPPORT_LGY98)
#include	"lgy98.h"
#endif
#include	"../../libslirp/src/libslirp.h"

#define	LOG_TAG		"np2-lan"
#define	LOGI(...)	__android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define	LOGW(...)	__android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

	NP2NET	np2net;


// ---- パケットの列 (送り・受け。どちらも 1 本のスレッドが入れ、1 本のスレッドが出す)

#define	PKT_MAXLEN		1536		/* イーサネットのフレーム (1514) が入る大きさ */
#define	PKTQ_LEN		128			/* 列の長さ (2 のべき乗) */

typedef struct {
	UINT16	len;
	UINT8	data[PKT_MAXLEN];
} NETPKT;

typedef struct {
	NETPKT			*slot;
	unsigned int	head;			/* 次に出す位置 */
	unsigned int	tail;			/* 次に入れる位置 */
	unsigned int	dropped;
	pthread_mutex_t	lock;
} PKTQ;

static PKTQ		s_txq;				/* ゲスト → NAT */
static PKTQ		s_rxq;				/* NAT → ゲスト */

static int pktq_alloc(PKTQ *q) {

	q->slot = (NETPKT *)malloc(sizeof(NETPKT) * PKTQ_LEN);
	q->head = q->tail = q->dropped = 0;
	return (q->slot != NULL) ? 0 : -1;
}

static void pktq_free(PKTQ *q) {

	pthread_mutex_lock(&q->lock);
	free(q->slot);
	q->slot = NULL;
	q->head = q->tail = 0;
	pthread_mutex_unlock(&q->lock);
}

/* 入れる。いっぱいなら捨てる (TCP は送り直す) */
static void pktq_push(PKTQ *q, const UINT8 *buf, int len) {

	pthread_mutex_lock(&q->lock);
	if ((q->slot != NULL) && (len > 0) && (len <= PKT_MAXLEN)) {
		if ((q->tail - q->head) < PKTQ_LEN) {
			NETPKT *p = &q->slot[q->tail & (PKTQ_LEN - 1)];
			p->len = (UINT16)len;
			memcpy(p->data, buf, len);
			q->tail++;
		}
		else {
			q->dropped++;
		}
	}
	pthread_mutex_unlock(&q->lock);
}

/* 出す。無ければ 0 を返す */
static int pktq_pop(PKTQ *q, UINT8 *buf) {

	int		len = 0;

	pthread_mutex_lock(&q->lock);
	if ((q->slot != NULL) && (q->head != q->tail)) {
		NETPKT *p = &q->slot[q->head & (PKTQ_LEN - 1)];
		len = p->len;
		memcpy(buf, p->data, len);
		q->head++;
	}
	pthread_mutex_unlock(&q->lock);
	return len;
}

static int pktq_empty(PKTQ *q) {

	int		ret;

	pthread_mutex_lock(&q->lock);
	ret = (q->slot == NULL) || (q->head == q->tail);
	pthread_mutex_unlock(&q->lock);
	return ret;
}


// ---- DNS (Kotlin から渡される。NAT のスレッドが読む)

#define	DNS_MAX		4

static pthread_mutex_t	s_dnslock = PTHREAD_MUTEX_INITIALIZER;
static UINT32			s_dns[DNS_MAX];		/* ネットワークのバイト順 */
static int				s_dnscount;

void np2net_android_setdns(const UINT32 *addrs, int count) {

	int		i;

	if (count < 0) {
		count = 0;
	}
	if (count > DNS_MAX) {
		count = DNS_MAX;
	}
	pthread_mutex_lock(&s_dnslock);
	for (i=0; i<count; i++) {
		s_dns[i] = addrs[i];
	}
	s_dnscount = count;
	pthread_mutex_unlock(&s_dnslock);
	LOGI("dns servers: %d", count);
}

/* libslirp (slirp.c の get_dns_addr) から呼ばれる。1 つ目の DNS サーバーを返す */
int slirp_android_get_dns(struct in_addr *pdns_addr, uint16_t *pdns_port) {

	int		ret = -1;

	pthread_mutex_lock(&s_dnslock);
	if (s_dnscount > 0) {
		pdns_addr->s_addr = s_dns[0];
		*pdns_port = htons(53);
		ret = 0;
	}
	pthread_mutex_unlock(&s_dnslock);
	return ret;
}


// ---- 行き先の制限 (家の LAN・端末の中・マルチキャストへは行かせない)

/* libslirp (socket.c の sotranslate_out4 と ip_icmp.c の icmp_input) から呼ばれる。addr はネットワークのバイト順 */
bool slirp_android_dest_allowed(struct in_addr addr) {

	static const struct {
		UINT32	net;
		UINT32	mask;
	} s_deny[] = {
		{0x00000000, 0xff000000},	/* 0.0.0.0/8 */
		{0x0a000000, 0xff000000},	/* 10.0.0.0/8 (家の LAN。ゲストの 10.0.2.0/24 もここ) */
		{0x64400000, 0xffc00000},	/* 100.64.0.0/10 (携帯会社の中のネットワーク) */
		{0x7f000000, 0xff000000},	/* 127.0.0.0/8 (端末の中) */
		{0xa9fe0000, 0xffff0000},	/* 169.254.0.0/16 (リンクローカル) */
		{0xac100000, 0xfff00000},	/* 172.16.0.0/12 (家の LAN) */
		{0xc0000000, 0xffffff00},	/* 192.0.0.0/24 */
		{0xc0a80000, 0xffff0000},	/* 192.168.0.0/16 (家の LAN) */
		{0xc6120000, 0xfffe0000},	/* 198.18.0.0/15 */
		{0xe0000000, 0xf0000000},	/* 224.0.0.0/4 (マルチキャスト) */
		{0xf0000000, 0xf0000000},	/* 240.0.0.0/4 (予約、ブロードキャスト) */
	};
	UINT32	a = ntohl(addr.s_addr);
	UINT	i;

	for (i=0; i<NELEMENTS(s_deny); i++) {
		if ((a & s_deny[i].mask) == s_deny[i].net) {
			return false;
		}
	}
	return true;
}


// ---- libslirp のタイマー (NAT のスレッドだけで使う)

typedef struct tagNetTimer {
	SlirpTimerCb		cb;
	void				*opaque;
	int64_t				expire;		/* ms。-1 なら止まっている */
	struct tagNetTimer	*next;
} NETTIMER;

static NETTIMER	*s_timers;

static int64_t clock_ms(void) {

	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void *cb_timer_new(SlirpTimerCb cb, void *cb_opaque, void *opaque) {

	NETTIMER	*t;

	(void)opaque;
	t = (NETTIMER *)calloc(1, sizeof(NETTIMER));
	if (t != NULL) {
		t->cb = cb;
		t->opaque = cb_opaque;
		t->expire = -1;
		t->next = s_timers;
		s_timers = t;
	}
	return t;
}

static void cb_timer_free(void *timer, void *opaque) {

	NETTIMER	**pp;

	(void)opaque;
	for (pp=&s_timers; *pp; pp=&(*pp)->next) {
		if (*pp == (NETTIMER *)timer) {
			*pp = ((NETTIMER *)timer)->next;
			free(timer);
			return;
		}
	}
}

static void cb_timer_mod(void *timer, int64_t expire_time, void *opaque) {

	(void)opaque;
	((NETTIMER *)timer)->expire = expire_time;
}

static void timers_freeall(void) {

	while (s_timers) {
		NETTIMER *t = s_timers;
		s_timers = t->next;
		free(t);
	}
}

/* 時間が来たタイマーを呼ぶ。次のタイマーまでの ms を返す (無ければ -1) */
static int timers_run(void) {

	int64_t		now;
	int64_t		next = -1;
	NETTIMER	*t;
	int			fired;

	do {
		fired = 0;
		now = clock_ms();
		for (t=s_timers; t; t=t->next) {
			if ((t->expire >= 0) && (t->expire <= now)) {
				t->expire = -1;
				t->cb(t->opaque);
				fired = 1;
				break;				/* cb の中でタイマーが増減しうるので、初めから見直す */
			}
		}
	} while (fired);
	for (t=s_timers; t; t=t->next) {
		if ((t->expire >= 0) && ((next < 0) || (t->expire < next))) {
			next = t->expire;
		}
	}
	return (next < 0) ? -1 : (int)((next > now) ? (next - now) : 0);
}


// ---- NAT のスレッド

static pthread_t		s_thread;
static volatile int		s_running;			/* スレッドが動いている (エミュレータのスレッドだけが変える) */
static volatile int		s_stop;
static int				s_evfd = -1;
static Slirp			*s_slirp;

static struct pollfd	*s_pfd;
static int				s_pfdcount;
static int				s_pfdmax;

static void wakeup(void) {

	uint64_t	v = 1;

	if (s_evfd >= 0) {
		(void)write(s_evfd, &v, sizeof(v));
	}
}

static slirp_ssize_t cb_send_packet(const void *buf, size_t len, void *opaque) {

	(void)opaque;
	pktq_push(&s_rxq, (const UINT8 *)buf, (int)len);
	return (slirp_ssize_t)len;
}

static void cb_guest_error(const char *msg, void *opaque) {

	(void)opaque;
	LOGW("guest error: %s", msg);
}

static int64_t cb_clock_get_ns(void *opaque) {

	struct timespec ts;

	(void)opaque;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void cb_notify(void *opaque) {

	(void)opaque;
	wakeup();
}

static void cb_register_socket(slirp_os_socket fd, void *opaque) {

	(void)fd;
	(void)opaque;
}

static const SlirpCb s_slirpcb = {
	.send_packet = cb_send_packet,
	.guest_error = cb_guest_error,
	.clock_get_ns = cb_clock_get_ns,
	.timer_new = cb_timer_new,
	.timer_free = cb_timer_free,
	.timer_mod = cb_timer_mod,
	.notify = cb_notify,
	.register_poll_socket = cb_register_socket,
	.unregister_poll_socket = cb_register_socket,
};

static int cb_add_poll(slirp_os_socket fd, int events, void *opaque) {

	struct pollfd	*p;
	short			ev = 0;

	(void)opaque;
	if (s_pfdcount >= s_pfdmax) {
		int newmax = (s_pfdmax) ? (s_pfdmax * 2) : 32;
		p = (struct pollfd *)realloc(s_pfd, sizeof(struct pollfd) * newmax);
		if (p == NULL) {
			return -1;
		}
		s_pfd = p;
		s_pfdmax = newmax;
	}
	if (events & SLIRP_POLL_IN) {
		ev |= POLLIN;
	}
	if (events & SLIRP_POLL_OUT) {
		ev |= POLLOUT;
	}
	if (events & SLIRP_POLL_PRI) {
		ev |= POLLPRI;
	}
	p = &s_pfd[s_pfdcount];
	p->fd = fd;
	p->events = ev;
	p->revents = 0;
	return s_pfdcount++;
}

static int cb_get_revents(int idx, void *opaque) {

	short	rev;
	int		ret = 0;

	(void)opaque;
	if ((idx < 0) || (idx >= s_pfdcount)) {
		return 0;
	}
	rev = s_pfd[idx].revents;
	if (rev & POLLIN) {
		ret |= SLIRP_POLL_IN;
	}
	if (rev & POLLOUT) {
		ret |= SLIRP_POLL_OUT;
	}
	if (rev & POLLPRI) {
		ret |= SLIRP_POLL_PRI;
	}
	if (rev & (POLLERR | POLLNVAL)) {
		ret |= SLIRP_POLL_ERR;
	}
	if (rev & POLLHUP) {
		ret |= SLIRP_POLL_HUP;
	}
	return ret;
}

static Slirp *slirp_open(void) {

	SlirpConfig	cfg;

	memset(&cfg, 0, sizeof(cfg));
	cfg.version = 7;
	cfg.restricted = 0;
	cfg.in_enabled = true;
	inet_pton(AF_INET, "10.0.2.0", &cfg.vnetwork);
	inet_pton(AF_INET, "255.255.255.0", &cfg.vnetmask);
	inet_pton(AF_INET, "10.0.2.2", &cfg.vhost);
	inet_pton(AF_INET, "10.0.2.15", &cfg.vdhcp_start);
	inet_pton(AF_INET, "10.0.2.3", &cfg.vnameserver);
	cfg.in6_enabled = false;			/* IPv6 は使わない */
	cfg.disable_host_loopback = true;	/* 端末の中 (127.0.0.1) へ行かせない */
	cfg.enable_emu = false;				/* FTP などの手助けは、外から入る口を開けるので使わない */
	cfg.disable_dns = false;
	cfg.disable_dhcp = false;
	cfg.forward_broadcast = false;
	/* tftp_path・bootfile は無し (TFTP は使わない)。ポート転送 (slirp_add_hostfwd) は使わない */
	return slirp_new(&cfg, &s_slirpcb, NULL);
}

static void *net_thread(void *arg) {

	UINT8		buf[PKT_MAXLEN];
	int			len;

	(void)arg;
	s_slirp = slirp_open();
	if (s_slirp == NULL) {
		LOGW("slirp_new failed");
		return NULL;
	}
	LOGI("NAT started");
	while (!s_stop) {
		uint32_t	timeout = 1000;
		int			tnext;
		int			n;

		s_pfdcount = 0;
		cb_add_poll(s_evfd, SLIRP_POLL_IN, NULL);
		slirp_pollfds_fill_socket(s_slirp, &timeout, cb_add_poll, NULL);
		tnext = timers_run();
		if ((tnext >= 0) && ((uint32_t)tnext < timeout)) {
			timeout = (uint32_t)tnext;
		}
		if (!pktq_empty(&s_txq)) {
			timeout = 0;
		}
		n = poll(s_pfd, s_pfdcount, (int)timeout);
		if ((n > 0) && (s_pfd[0].revents & POLLIN)) {
			uint64_t v;
			(void)read(s_evfd, &v, sizeof(v));
		}
		slirp_pollfds_poll(s_slirp, (n < 0) && (errno != EINTR), cb_get_revents, NULL);

		/* ゲストが送ったパケットを NAT へ */
		while ((!s_stop) && ((len = pktq_pop(&s_txq, buf)) > 0)) {
			slirp_input(s_slirp, buf, len);
		}
		(void)timers_run();
	}
	slirp_cleanup(s_slirp);
	s_slirp = NULL;
	timers_freeall();
	free(s_pfd);
	s_pfd = NULL;
	s_pfdcount = s_pfdmax = 0;
	LOGI("NAT stopped (dropped tx %u, rx %u)", s_txq.dropped, s_rxq.dropped);
	return NULL;
}

/* ゲストがパケットを送った (エミュレータのスレッド。lgy98.c から np2net.send_packet で呼ばれる) */
static void android_send_packet(const UINT8 *buf, int size) {

	pktq_push(&s_txq, buf, size);
	wakeup();
}

static void default_send_packet(const UINT8 *buf, int size) {

	(void)buf;
	(void)size;
}

static void default_recieve_packet(const UINT8 *buf, int size) {

	(void)buf;
	(void)size;
}

static void net_stop(void) {

	if (!s_running) {
		return;
	}
	s_stop = 1;
	wakeup();
	pthread_join(s_thread, NULL);
	s_running = 0;
	s_stop = 0;
	close(s_evfd);
	s_evfd = -1;
	pktq_free(&s_txq);
	pktq_free(&s_rxq);
	np2net.send_packet = default_send_packet;
}

static void net_start(void) {

	net_stop();
	s_evfd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	if (s_evfd < 0) {
		LOGW("eventfd failed (%d)", errno);
		return;
	}
	if ((pktq_alloc(&s_txq) != 0) || (pktq_alloc(&s_rxq) != 0)) {
		LOGW("no memory");
		pktq_free(&s_txq);
		pktq_free(&s_rxq);
		close(s_evfd);
		s_evfd = -1;
		return;
	}
	s_stop = 0;
	if (pthread_create(&s_thread, NULL, net_thread, NULL) != 0) {
		LOGW("pthread_create failed");
		pktq_free(&s_txq);
		pktq_free(&s_rxq);
		close(s_evfd);
		s_evfd = -1;
		return;
	}
	s_running = 1;
	np2net.send_packet = android_send_packet;
}


// ---- NP21/W の net.c と同じ入り口

void np2net_init(void) {

	pthread_mutex_init(&s_txq.lock, NULL);
	pthread_mutex_init(&s_rxq.lock, NULL);
	np2net.send_packet = default_send_packet;
	np2net.recieve_packet = default_recieve_packet;
}

/* リセットとステートのロードで呼ばれる (cbuscore_reset)。オンなら NAT を作り直す (前の接続は切れる)。
 * オフなら止める */
void np2net_reset(const NP2CFG *pConfig) {

	if (pConfig->uselgy98) {
		np2net_android_ensuremac();		/* np2.cfg を手で書いてオンにしたとき。lgy98_reset より先に呼ばれる */
		net_start();
	}
	else {
		net_stop();
	}
}

/* LGY-98 の MAC アドレス (np2cfg.lgy98mac) が全部 0 なら作る。前半は MELCO の番号 (NP21/W の既定と同じ
 * 00:40:26)、後半は乱数。作ったら np2.cfg に書く */
void np2net_android_ensuremac(void) {

	UINT	i;
	UINT32	r;

	for (i=0; i<6; i++) {
		if (np2cfg.lgy98mac[i]) {
			return;
		}
	}
	r = arc4random();
	np2cfg.lgy98mac[0] = 0x00;
	np2cfg.lgy98mac[1] = 0x40;
	np2cfg.lgy98mac[2] = 0x26;
	np2cfg.lgy98mac[3] = (UINT8)(r >> 16);
	np2cfg.lgy98mac[4] = (UINT8)(r >> 8);
	np2cfg.lgy98mac[5] = (UINT8)r;
	sysmng_update(SYS_UPDATECFG);
}

void np2net_bind(void) {
}

void np2net_shutdown(void) {

	net_stop();
#if defined(SUPPORT_LGY98)
	lgy98_shutdown();
#endif
}

int np2net_android_running(void) {

	return s_running;
}

/* NAT から届いたパケットを、LGY-98 の受信バッファに入るだけ渡す (エミュレータのスレッド、1 フレームに 1 回) */
void np2net_android_poll(void) {

	UINT8	buf[PKT_MAXLEN];
	int		len;

	if (!s_running) {
		return;
	}
#if defined(SUPPORT_LGY98)
	while (lgy98_canreceive()) {
		len = pktq_pop(&s_rxq, buf);
		if (len <= 0) {
			break;
		}
		np2net.recieve_packet(buf, len);
	}
#endif
	(void)buf;
	(void)len;
}

#endif	/* SUPPORT_NET */
