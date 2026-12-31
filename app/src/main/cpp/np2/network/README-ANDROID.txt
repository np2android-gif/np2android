network/ の LAN ボード (MELCO LGY-98、NE2000 互換)
=================================================

Android 向けの変更 (変更箇所には ANDROID-LAN の印を付けている)

取り込み元とライセンス
  - Neko Project 21/W rev107 の network/ から取り込んだ。文字コードは元のまま (Shift_JIS)、改行は LF にした。
      lgy98.c・lgy98.h・lgy98dev.h
        QEMU の NE2000 エミュレーション (Fabrice Bellard) を SimK 氏が LGY-98 に作り変えたもの。MIT ライセンス
        (各ファイルの先頭と、アプリの assets/licenses/lgy98.txt。NP21/W の LICENSES/LICENSE-LGY98.TXT)。
        NP2kai の network/lgy98.c も同じ中身 (インクルードの書き方だけが違う)。
      net.h
        np2net (送る関数と受ける関数の 2 つ) の宣言。NP21/W のまま。
  - 取り込んでいないもの: net.c (Windows の TAP-Win32 につなぐ所)。NP2kai の net.c (Linux・macOS の TAP) も
    使っていない。Android のアプリは TAP を作れないので、代わりに net_android.c を書いた。
  - net_android.c・netandroid.h は Android 版のために書いたもの (アプリと同じ修正 BSD ライセンス)。

使う設定
  - 使うかどうかは np2cfg.uselgy98 (np2.cfg の USELGY98、NP21/W と同じ名前)。既定はオフ。
    アプリの「設定」の「LAN」で切り替え、リセットで反映される (port/np2bridge.c の setlan)。
  - I/O と IRQ は np2.cfg の LGY98_IO・LGY98IRQ (NP21/W と同じ名前)。0 (項目が無い) なら
    10D0h・IRQ 6 (INT2)。NP21/W の既定は IRQ 5 だが、Mate-X PCM の選択肢 (3・5・10・12) とぶつからない 6 にした。
  - LGY98_IO は、このアプリの 16 進 (10d0) でも NP21/W の 10 進 (4304) でも読む (sdl2/ini.c の inird_lgy98io)。
    書くときは 16 進。選べるのは 00D0h〜70D0h の 8 つ (下 2 桁は D0) で、ほかの値は 10D0h にして logcat に書く。
    I/O は「設定」の画面には出さない。
  - LGY98IRQ は 3・5・6・12 (INT0・1・2・5)。アプリの「設定」の「LAN」で選び、リセットで反映される。
    ほかの値は 6 にして logcat に書く (lgy98.c の lgy98_cfgirq)。
  - MAC アドレスは np2.cfg の LGY98MAC。全部 0 なら、初めて LAN をオンにしたときに作る
    (前半は MELCO の 00:40:26、NP21/W の既定と同じ。後半は乱数。net_android.c の np2net_android_ensuremac)。
    np2.cfg を手で書いてオンにしたときは、リセットのときに作る。
  - port/compiler.h で、IA-32 版のときだけ SUPPORT_NET・SUPPORT_LGY98 を定義する。

オフのとき (既定)
  - np2net_reset が NAT のスレッドを止め (動いていなければ何もしない)、lgy98_bind は I/O を付けない。
  - io/iocore.c の iocore_out16・iocore_inp16 の分かれ目 (base+200h の 16 ビット) は、lgy98cfg.enabled を見て何もしない。
  - pccore.c の np2net_android_poll (1 フレームに 1 回) は、NAT が動いていなければすぐ戻る。
  - ステートには何も足さない (ステートの形は今までと同じ)。

lgy98.c
  - _countof を定義した (NP2kai と同じ)。
  - lgy98_reset の既定の IRQ を 6 にした。ボードで選べない IRQ も 6 にする (lgy98_cfgirq)。
  - lgy98_canreceive を足した (受信バッファにイーサネットの 1 フレームが入るか。中は NP21/W の ne2000_can_receive)。
  - ほかは NP21/W のまま (I/O 10D0h〜10DFh・10E8h・12D0h・13D0h〜13DFh、ボードの設定を読む謎のシーケンス、
    割り込みを 2ms に 1 回までにする工夫)。

net_android.c (NP21/W の net.c の代わり)
  - 外とは、アプリの中の NAT (libslirp、cpp/libslirp/) でつなぐ。ゲストから見たネットワークは QEMU の
    user ネットワークと同じ (10.0.2.0/24、ゲートウェイ 10.0.2.2、DNS 10.0.2.3、DHCP で 10.0.2.15 から)。
  - libslirp は専用のスレッド 1 本で動かし (poll とタイマー)、libslirp の関数はこのスレッドからだけ呼ぶ。
  - ゲストが送ったパケットは送り列に入れ、eventfd でスレッドを起こす。libslirp がゲストへ送るパケットは
    受け列に入れ、エミュレータのスレッドが 1 フレームに 1 回 (pccore.c の pccore_exec)、LGY-98 の受信バッファに
    入るだけ渡す。NP21/W は TAP を読むスレッドからロック無しでボードに書き込んでいたが、ここではボードを触るのは
    エミュレータのスレッドだけにした。列はどちらも 128 個で、いっぱいなら捨てる (TCP は送り直す)。
  - np2net_reset (リセットとステートのロード) で、オンなら NAT を作り直す。前の接続は切れる
    (NAT の接続はステートに入らない)。
  - 保護:
      ポート転送 (slirp_add_hostfwd) と libslirp の FTP・IRC などの手助け (enable_emu) は使わない。どちらも
      端末の上で待ち受けのポートを開けるため。外から PC-98 の中へ入る口は無い。
      disable_host_loopback で、ゲストから 10.0.2.2 (Android の 127.0.0.1) へ行かせない。
      IPv6 は使わない (in6_enabled をオフ)。
      家の LAN などへ行かせない: slirp_android_dest_allowed が、0/8・10/8・100.64/10・127/8・169.254/16・172.16/12・
      192.0.0/24・192.168/16・198.18/15・224/4 (マルチキャスト)・240/4 を断る。libslirp の socket.c
      (sotranslate_out4。TCP・UDP の外への宛先はここを通る) と ip_icmp.c (icmp_input。ping) から呼ぶ。DNS の転送先だけは、
      私用のアドレス (家のルーターなど) でも通す。
      TFTP は使わない (tftp_path を渡さない)。
  - DNS: Android には /etc/resolv.conf が無いので、Kotlin の LanDns.kt (ConnectivityManager) が端末の
    DNS サーバー (IPv4) を np2net_android_setdns で渡し、libslirp の get_dns_addr が 1 つ目を使う
    (slirp_android_get_dns)。端末のネットワークが変わる (Wi-Fi とモバイルの切り替えなど) たびに渡し直す。
    端末の DNS サーバーが IPv6 だけのときは、名前の解決ができない。
  - ログは logcat の np2-lan (net_android.c) と np2-slirp (libslirp)。

ステート (statsave.c・statsave.tbl)
  - オンのときだけ "LGY98" の節 (lgy98 と lgy98cfg。NP21/W の LGY98・LGY98CFG と同じ中身) を書く。オフのときは
    書かないので、ステートは今までの版と同じになる。
  - "LGY98" の節があるステートは、オフの今は読まない (statsave_check が警告を返し、互換が無い扱いになる。
    Windows のドライバがボードを見失うため。ウィンドウアクセラレータと同じ)。
  - オンの今に "LGY98" の節の無いステートを読むと、ボードはリセットしたときの状態になる。
  - 読んだボードの状態は、I/O を付け直した後 (statsave_load の終わり) に戻す。lgy98_bind がボードを
    リセットするため。I/O と IRQ は保存したときの値で付ける。

受信の範囲の確認 (lgy98.c の ne2000_receive、印 ANDROID-LAN)
  ゲストが書いた CURPAG・PSTOP が、ボードのメモリの外や逆の並びのときは、パケットを捨てる。元はメモリの外に
  書いたり、受信の処理が終わらなくなったりした。
