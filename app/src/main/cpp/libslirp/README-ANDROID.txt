libslirp (アプリの中の NAT・DHCP・DNS)
=====================================

LAN ボード (np2/network/、LGY-98) を外とつなぐのに使う。Android 向けの変更には ANDROID-LAN の印を付けている。

取り込み元とライセンス
  - libslirp 4.9.8 (https://gitlab.freedesktop.org/slirp/libslirp、2026-12-06 の 8fd8cf0) の src/ を取り込んだ。
    COPYRIGHT・LICENSE は元のまま。ライセンスは BSD-3-Clause (一部のファイルは MIT。各ファイルの先頭)。
    アプリの assets/licenses/libslirp.txt にも入れている。
  - 改行は LF。取り込まなかったもの: meson.build、test/、fuzzing/、libslirp.map などのビルドの設定。
  - src/libslirp-version.h は、meson が libslirp-version.h.in から作るものを手で作った (4.9.8)。
  - libslirp は保護の修正がときどき出る。新しい版を取り込むときは、ANDROID-LAN の所 (下) を付け直す。

glib の代わり (glib/glib.h・glib/glib_shim.c)
  - libslirp は glib に頼っているが、glib (と libffi・pcre2・libintl) を Android 用にビルドする代わりに、
    libslirp が使う所 (約 40 の関数と型) だけを Android 版のために書いた (アプリと同じ修正 BSD ライセンス)。
  - g_malloc・g_free・g_strdup・GString・g_rand_int_range (arc4random_uniform)・バイトの並びの変換など。
    g_warning などは logcat の np2-slirp に出す (g_debug は出さない)。g_error・g_assert が外れたときは
    glib と同じくアプリを止める。
  - 外部のコマンドを起動する機能 (g_spawn・g_shell_parse_argv。ゲストからの exec の転送に使う) は、
    いつも失敗させる。使わない機能で、無いほうが安全。
  - リトルエンディアン (arm64-v8a・x86_64) だけを考えている。

src/ の変更 (SLIRP_ANDROID_LAN を定義したときだけ効く。CMakeLists.txt で定義している)
  - slirp.c get_dns_addr: Android には /etc/resolv.conf が無いので、アプリが渡した DNS サーバーを使う
    (slirp_android_get_dns。np2/network/net_android.c)。get_dns6_addr は失敗を返す (IPv6 は使わない)。
  - socket.c sotranslate_out4: DNS の転送の後に、宛先が家の LAN などなら断る (slirp_android_dest_allowed)。
    sotranslate_out6 はいつも断る。
  - ip_icmp.c icmp_input: ping (ICMP echo) は sotranslate_out4 を通らないので、ここでも同じように断り、
    ICMP の到達不能を返す。
  - slirp.h: 上の 2 つの関数の宣言。

ビルド
  - CMakeLists.txt の slirp (静的ライブラリ) で、libmain.so に入れる。IA-32 版だけ。
  - APK の増えは、2 つの ABI を合わせて約 0.2 MB (Q22 の 1 回目の報告の見積もり)。
