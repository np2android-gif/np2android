bios/ (互換 BIOS)
=====================

xnp2 の bios をそのまま使っている。Android 向けに変えたところを書く。
変更箇所には /* ANDROID-BIOS */・/* ANDROID-SERIAL */・/* ANDROID-W98IDE */ などの印を付けている。

0481h (BIOS_FLAG3) の bit6 を立てる (新しいキーボードの印)
  bios.c の bios_reinitbyswitch() で mem[MEMB_BIOS_FLAG3] |= 0x40 とする。biosmem.h に
  MEMB_BIOS_FLAG3 (0x00481) を足した。NP21/W・np2kai も SUPPORT_PC9801_119 のとき同じことをしている
  (np2kai wx_alpha 5939e0c6 の bios.c。np2kai: MIT License, Copyright (c) 2017 AZO)。
  Windows 2000 のセットアップ (NTDETECT) は 0481h の bit3・bit6 でキーボードの種類を決める。
  どちらも 0 だと古い機種のキーボードとして報告され、それは Windows 2000 が知らない種類なので、
  キーボードのデバイスが作られず、テキストモードのセットアップでキーが効かなかった。
  bios_reinitbyswitch() は起動の入口 (BIOSOFST_INIT) で bios_memclear() の後に呼ばれるので、
  リセットのたびに立つ (アプリの起動、メニューのリセット、トリプルフォルトのリセット)。
  レジュームやステートのロードでは、保存したときのメモリの値をそのまま使う。0.86-a9 までに保存した
  ステートでは bit6 が 0 のままで、次にリセットしたときに立つ。

F8E80h+11h の bit4 を立てる (115200bps に対応、0.86-a25)
  bios.c の bios_reinitbyswitch() で mem[0xf8e80 + 0x11] |= 0x10 とする (/* ANDROID-SERIAL */)。
  F8E80h からは PC-9821 の機能フラグで、NP21/W rev107 の bios.c は SUPPORT_RS232C_FIFO のときこの
  ビットを立てる (コメントは「115200bps support flag」。NP21/W: 修正 BSD ライセンス、SimK 氏・
  NP2 developer team)。xnp2 の互換 BIOS は F8E80h〜F8E85h しか書かないので、+11h は 0 のままだった。
  Windows 2000 (PC-98 版) の NTDETECT はこのビットを見て、内蔵の COM1 を FIFO 付き (*nEC1502) と
  報告する。0 だと FIFO なし (*nEC1501) になり、Windows 2000 にはその ID の INF が無いので、
  デバイス マネージャーで COM1 が「その他のデバイス」になり、コード 28 (ドライバが入っていない) に
  なっていた。立てると「通信ポート (COM1)」(serial のドライバ) として入る。
  FIFO のポート (0130h〜013Ah) はこのソースには無い。ドライバ (ser71051.sys) は起動できて COM1 を
  開くこともできるが、送信はできない。割り込みのたびに 0136h (割り込みの種類) を読み、FFh だと
  「割り込みなし」と見て何も送らず、文字も 0130h に書くため (echo > com1 が終わらない)。
  FIFO のポートを仮に足して試すと、CTS がオフの間は送信の割り込みを出さない形 (8251A の仕様書どおり)
  では同じように終わらず、CTS を見ない形では 10 バイト全部が送られて終わった。何もつながっていない
  今の COM1 では結果が変わらないので足していない。COM1 を何かにつなぐときは、FIFO のポートと CTS の
  両方が要る。
  リセットのたびに立つ。レジュームやステートのロードでは保存したときのメモリの値のままで、
  0.86-a24 までに保存したステートでは次にリセットしたとき (ゲストの再起動による CPU のリセットも
  bios_itfcall() を通るので含む) に立つ。既にインストールした Windows 2000 は、
  次の起動で COM1 が *nEC1502 として入り直す。

Windows 98 が IDE を保護モードのドライバで使えるようにする (0.86-a39)
  NP2kai (master 253ef651 の bios/bios.c・bios1b.c・sxsibios.c。np2kai: MIT License,
  Copyright (c) 2017 AZO) と同じ形を 3 つ取り込んだ (/* ANDROID-W98IDE */)。NP2kai の BIOS I/O
  エミュレーションは、NP2kai のソースに Neko Project 21/W ver0.86 rev46 から取り込んだとある
  (NP21/W: 修正 BSD ライセンス、SimK 氏・NP2 developer team)。
  1. bios.c の bios_reinitbyswitch() で、IDE のとき 0000:05BAh に IDE の装置のつながりを
     NP2kai と同じ式で書く。IDE でないときは下位 4 ビットを消す。
  2. bios1b.c で、HDD の INT 1Bh (AL の上位 4 ビットが 80h・00h) を IDE BIOS (D000:0018) に回さない。
  3. INT 1Bh の入口を「NOP (フック)・OUT DX,AL・NOP (フック)・IRET」に書き換え (bios_initialize())、
     sxsibios.c の HDD の読み込みで、IDE のレジスタへの書き込み (セクタ数・セクタ番号・シリンダ・
     ドライブとヘッド・バンク) と状態の読み込みを積み、入口の OUT の所で 1 つずつ実際に出す。
     積むのは、IDE のポートに V86 の I/O 許可ビットマップで罠が掛かっているとき
     (cpu_io_is_trapped_vm86()、0.86-a38 で NP21/W と同じ形で入れた判定) だけ。NP2kai の BIOS I/O
     エミュレーションのうち、ほかの BIOS の呼び出しの分は取り込んでいない。
  Windows 98 の IDE ドライバ (ESDI_506) は、05BAh で IDE の装置を探し、そのあと V86 で IDE の
  ポートに罠を掛けて INT 1Bh を呼び、BIOS がそのポートを使うかを見る。前の版では 05BAh が 0 で、
  INT 1Bh は IDE のポートを通らなかったので、Windows 98 はディスクを互換モード (BIOS 経由) で使い、
  ディスクを読むたびに Windows のタイマーの値がしばらく止まった (ようこその画面の「0 で除算」)。
  05BAh は起動とリセットのときに書く。入口のバイトも ROM の初期化で書くので、前の版のレジュームや
  ステートから続けたときは、入口が古い形のままで I/O は出さず、前の版と同じに動く。
  リセットで反映される。CD-ROM (NECCDD.SYS) は今までどおり互換モード。

DISKINIT のために 0000:0457h を書く (0.86-a45)
  bios.c の bios_reinitbyswitch() で、IDE のとき 0000:0457h に DA/UA 80h・81h の装置の種類を書く
  (/* ANDROID-DISKINIT */)。bit5〜3 が 80h、bit2〜0 が 81h で、111b はつながっていない。HDD は 010b に
  して bit7 (80h)・bit6 (81h) を立てる。値は Neko Project 21/W rev107 の bios.c と同じ。NP21/W は
  WINNTFIX のときで、IDE #1・#3 がないときだけ書き、ゲストからの書き込みを無視するが、このアプリは
  IDE のときはいつも書き、書き込みも無視しない (実機と同じ)。80h・81h は装置 0・1 (このアプリの
  055Dh と同じ割り当て)。Windows 98 の起動ディスクの DISKINIT.EXE は、ディスクに触る前に 055Dh と
  0457h だけを見て一覧を作り、0457h が 0 だと IDE の装置を出さない。起動とリセットのときに書くので、
  前の版のレジュームやステートから続けたときは、リセットで反映される。

INT 18h の表示の開始・停止を I/O で行う (0.86-a45)
  INT 18h の入口を INT 1Bh と同じ「NOP (フック)・OUT DX,AL・NOP (フック)・IRET」にし
  (bios_initialize()、/* ANDROID-W98DOS */)、bios18.c の AH=0Ch・0Dh (62h へ START・STOP) と
  AH=40h・41h (A2h へ START・STOP、0000:054Ch の bit7 も変える) で、GDC のポートに V86 の I/O 許可
  ビットマップで罠が掛かっているときだけ、C で表示を変えずに I/O を積み、入口の OUT の所で出す
  (Neko Project 21/W rev107 の bios18.c の BIOS I/O エミュレーションと同じ。13h・42h などの分は
  取り込んでいない)。Windows 98 の画面の仮想デバイスは、DOS 窓の中の GDC への I/O で窓ごとの表示の
  状態を覚える。前の版では DOS の中の INT 18h AH=0Ch が I/O を出さなかったので、DOS 窓は表示が
  止まったままと覚えられ、窓も全画面も黒くなっていた。キー入力を待つ (AH=00h) ときは IP を戻すので
  I/O は出さない。入口が古い形 (前の版のレジュームやステート) のときは I/O を出さず、前の版と同じに
  動く。リセットで反映される。

新しいディスクの HDD を区画から起動する (0.86-a46)
  アプリの新しいディスクは、先頭にダミーの IPL (fdd/hddboot.res、55AAh と IPL1 つき) を書く。
  Windows 98・2000 のセットアップは、先頭に 55AAh と IPL1 があると初期化済みと見て IPL を書かず、
  区画の表と区画の中だけを書くので、前の版ではダミーの IPL が動いて「フォーマットされていません」で
  止まっていた (Neko Project 21/W rev107 も、空のディスクを選ばないと同じダミーを書き、boot_hd は
  中身を見ないので同じになる)。bios1b.c の boot_hd() で、読んだ先頭のセクタがダミーの IPL と同じ
  ときだけ、boot_hd_part() で区画の表 (セクタ 1) から mid の bit7 が立った最初の区画を探す
  (/* ANDROID-NEWHDD */)。区画の先頭 2 セクタを読み、55AAh があれば 1F80:0000 に置き、1FC0:0000 に
  1F80:0000 への far JMP を書く。1FC0:0200 の区画の表は残す。レジスタは、本物の IPL が区画の先頭を
  INT 1Bh で読んだ直後と同じ形 (AL=DA/UA、AH=0、BX=400h、CX=シリンダ、DH=ヘッド、DL=セクタ、
  ES:BP=1F80:0000、SI=200h+項目の位置) にする。XZ3 で、FDISK・DISKINIT が書く IPL から区画に
  入ったときと、DI・SP・フラグのほかは同じことを確認した。起動できる区画が 2 つ以上あるときは
  最初の 1 つを使う (本物の IPL はメニューを出す)。区画がないとき・区画の先頭に 55AAh がないときは
  今までどおりダミーの IPL が動く。SCSI・セクタ 256 バイトのディスクは今までどおり。起動のときに
  動くので、前の版のレジュームやステートから続けたときも、リセットで反映される。
  ダミーの IPL には、FDISK が書く本物の IPL の 00FEh にある 55AAh が無かった。Windows 98 はこれが無い
  HDD を保護モードの IDE ドライバで使わず、互換モード (BIOS 経由) にするので、ようこその画面が
  「0 で除算」で止まることがあった。新しいディスク (セクタ 512 バイト) には 00FEh にも 55AAh を書き
  (fdd/newdisk.c)、前の版で作ったディスクは、上の形で区画から起動するとき、00FEh の 2 バイトが 0 なら
  55AAh を書き足す (bios1b.c の boot_hd_iplsig())。起動しないほうの IDE の HDD も、先頭がダミーの IPL の
  ままなら、HDD から起動するときに書き足す (boot_hd_iplsig2())。印は /* ANDROID-IPLSIG */。

V86 の INT 1Ch AH=02h・03h の I/O を x86 の命令で出す (0.86-a65)
  bios1c.c の AH=02h・03h (インターバルタイマー) は、I/O 71h・77h に V86 の I/O 許可ビットマップで
  罠が掛かっているとき、C からは I/O を出さない (/* ANDROID-W98TIMER */、0.86-a38)。それだけだと、
  Windows 98 の DOS 窓で INT 1Ch AH=02h を使うプログラムに INT 07h が来ず、FDISK の警告音などで
  待ち続けて止まる。そこで、FD80:03C0h に同じ I/O (77h に 36h、71h に 6000h か 4E00h、02h の bit0 を 0)
  を出す x86 の命令を置き (bios0x1c_initialize())、罠が掛かっているときは INT 1Ch の入口からそこへ移る
  (/* ANDROID-V86TIMER */)。Windows の VTD がこれを捕まえ、VM ごとのタイマーとして扱うので、
  Windows が決めたタイマーの周期は変わらない。その後の IRQ0 は biosfd80.res の INT 08h が受け、
  0000:058Ah を減らし、0 になると INT 07h を呼ぶ (元のまま)。
  INT 18h・1Bh の BIOS I/O エミュレーションを使わないのは、控えが 1 つしかなく、IRQ0 の処理から
  呼ばれる AH=03h が INT 1Bh の I/O の途中に入ると壊れるため。
  前の版のレジュームやステートの ROM には命令が無いので、前の版と同じく I/O を出さない。
  リセットで反映される。罠が掛かっていないとき (MS-DOS など) は今までどおり。

V86 の INT 18h AH=03h のキーボードの初期化を I/O で行う (0.86-a66)
  bios09.c の bios0x09_init() は、I/O 43h に 3Ah・32h・16h を書いてキーボードをリセットする。43h に V86 の
  I/O 許可ビットマップで罠が掛かっているときは、C から書かずに、INT 18h の BIOS I/O エミュレーションに
  積んで入口の OUT で出す (/* ANDROID-V86KBD */。Neko Project 21/W rev107 の bios18.c と同じ)。
  控えは後に積んだものから出るので、逆の順に積む。Windows 98 は DOS 窓を開くとき、VM の中でこれを
  呼ぶ。前の版では、VKD を通らずに keyboard_resetsignal() まで届き、keystat_resendstat() がロック中の
  キーを送り直した。Windows は DOS 窓を開くとき、キーボードに 9Dh・78h (カナのランプを点ける) と
  9Dh・70h (消す) を続けて送るので、その間に重なると 72h (カナキーを押した) が Windows に届き、
  Windows のカナの状態が反転したままになった。0000:0502h〜 のワークエリアの初期化は今までどおり。
  罠が掛かっていないとき (MS-DOS、起動とリセットのとき) は今までどおり直接書く。
  INT 18h の入口は 0.86-a45 から同じ形なので、それ以後の版のステートには、リセットしなくても効く。
