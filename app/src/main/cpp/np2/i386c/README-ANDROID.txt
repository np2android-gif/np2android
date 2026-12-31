i386c/ (IA-32 CPU コア)
=======================

xnp2 の i386c をそのまま使っている。Android 向けに変えたところを書く。
変更箇所には /* ANDROID-CPU */ の印を付けている。FPU の変更には /* ANDROID-FPU */ の印を付けている (下の「FPU」)。

ia32_panic でアプリを終了させない (IA32_REBOOT_ON_PANIC)
  ia32_panic はトリプルフォルトや未実装の命令など、CPU が先に進めないときに呼ばれる。xnp2 の既定は
  exit(1) でアプリごと終了する。実機ではトリプルフォルトで CPU がリセットされるので、
  CMakeLists.txt の NP2_CPU_DEFINES に IA32_REBOOT_ON_PANIC を足し、エミュレータをリセットするようにした
  (np2kai と同じ定義)。
  ただし xnp2 の IA32_REBOOT_ON_PANIC の処理 (pccore_reset() を呼んで siglongjmp) は、そのままでは使えない。
  pccore_reset() の nevent_allreset() がフレームのイベント (NEVENT_FLAMES) まで消し、pccore_exec の
  ループが終わらなくなるため。ia32/interface.c で次のように置き換えた:
    - CPU_RESETREQ を立てる (pccore_exec の次の周で CPU_SHUT()、CPU だけのリセット)
    - pcstat.hardwarereset を立てる (フレームの終わりで pccore_reset()、メニューのリセットと同じ)
    - port/np2bridge.c の np2bridge_cpureset() で Kotlin に通知し、トースト
      「CPU が停止したためリセットしました」を出す。レジスタは ia32_panic の msgbox (SDL_Log) で
      logcat に出る
    - siglongjmp(exec_1step_jmpbuf, 2) で ia32() / ia32_step() に戻る
  siglongjmp で戻れるのは ia32() / ia32_step() の sigsetjmp の内側を実行している間だけなので、
  ia32_in_exec で見分ける。外側 (pccore_exec の pic_irq() からの割り込みの受け付けなど) で
  ia32_panic になったときは、今までどおり終了する。
  注意 (未対応): pic_irq() からの割り込みで例外 (EXCEPTION) が起きると、exception() は
  siglongjmp(exec_1step_jmpbuf, 1) で、すでに戻った ia32() の jmpbuf に飛ぶ。xnp2 から変わらない動きで、
  今回は手を付けていない。
  確認したこと (2026-11-12、XZ3): IDT のリミットを 0 にして INT 3 を実行する .COM でトリプルフォルトを
  起こし、アプリが終了せずにリセットしてトーストが出ること。MS-DOS 6.2・FreeDOS(98) の起動、
  a8 で保存したステートのロードが変わらないこと。

FPU (SoftFloat 3e 版、CMake の NP2_FPU、/* ANDROID-FPU */)
  取り込み元: NP2kai (https://github.com/AZO234/NP2kai、wx_alpha 5939e0c) の i386c/ia32/instructions/fpu/。
  ライセンス: すべて BSD (GPL のものは無い)。アプリの「このアプリについて」の fpu.txt・softfloat3.txt に
  著作権表示を載せている (app/src/main/assets/licenses/)。
    instructions/fpu/fpemul_softfloat3.cpp  BSD 2 条項 (Copyright (c) 2012 NONAKA Kimihiro、modified by SimK)
    instructions/fpu/fpumem.h               BSD 2 条項 (Copyright (c) 2018 SimK)
    instructions/fpu.c の SoftFloat 版の部分 BSD 2 条項 (Copyright (c) 2012 NONAKA Kimihiro。NP2kai の fpu.c から)
    instructions/fpu/softfloat3/            BSD 3 条項 (Berkeley SoftFloat 3e、The Regents of the University of
                                            California)。COPYING.txt をそのまま残している
  softfloat3/ の .c はリンクに要る 45 個だけにした (NP2kai の 304 個のうち)。MSVC 用の include/stdbool.h と
  opts-MSVC.h (ライセンスの文が無く、_MSC_VER のときだけ読まれる) は入れていない。DOSBox 版の FPU (GPL) も入れていない。

  ビルド: CMakeLists.txt の option NP2_FPU (既定 OFF)。app/build.gradle.kts で ON にしている。OFF にすると
  今までどおり fpdummy.c だけの 486SX になる (FPU が原因の不具合を切り分けるときに使う)。
  CPUID・CR0 は xnp2 の cpu.h・system_inst.c のまま USE_FPU で変わる (486DX、ファミリー 4・モデル 1、EDX bit0。
  CR0 は ET=1・EM=0)。

  取り込んだファイルから変えたところ:
    fpemul_softfloat3.cpp
      - FLDL2T・FLDL2E・FLDPI・FLDLG2・FLDLN2 は、80 ビットの値 (Intel の資料と同じ最近接偶数) を直接入れる。
        NP2kai は double の定数から変換するので、仮数の下 11 ビットが 0 になっていた (FLDPI は …C000、
        実機は …C235)。丸めのモード (RC) で最後のビットが変わる実機の動きは真似ていない。
      - ia32_panic 2 か所を #UD にした (ESC1 の default と SF_FPU_FXSAVERSTOR の default)。どちらも xnp2 からは
        来ない (ESC1 の idx は 0〜7 がすべて case にあり、SF_FPU_FXSAVERSTOR は呼ばれない)。今は届かないが、
        先々 NP2kai から命令表などを取り込んで届くようになったときの備えとして #UD にしている。
      - 制御ワードの精度の指定 (PC、bit 8〜9) を SoftFloat の extF80_roundingPrecision に渡す (FLDCW・FNINIT など。
        ステートのロードの後は fpu_statesave_load)。FYL2X・FYL2XP1・FSCALE の掛け算は常に 80 ビット。
      - FCOM・FCOMI・FTST は、どの NaN でも無効演算 (IE) を立てる。FUCOM・FUCOMI は SNaN のときだけ。
      - FPREM・FPREM1 は、余りを 1 ビットずつ正確に計算する。指数の差が 64 以上のときは途中まで減らし、C2 を立てる。
      - FBSTP は、今の丸めのモードで丸める。18 桁に入らない値・無限大・NaN では、不定値を書いて IE を立てる。
    softfloat3/s_roundToI16.c  16 ビットに入らない値の判定のマスクを直した (FIST m16)。
    以上は、本物の Intel の CPU の結果と比べて確認した。超越関数の最後のビットなど、違いが残る所もある。
  xnp2 の側で変えたところ:
    ia32/cpu.h      FPU_REGS_S・FPU_STAT_S (NP2kai と同じ配置。SSE・MMX・DOSBox 版の項目は除く)。
                    FPU の状態は I386STAT に入れず、別の i386fpu に置く (下の「ステート」)。
    ia32/ia32.c     i386fpu の実体
    ia32/ia32.mcr   GET_MODRM_PCBYTE (fpemul_softfloat3.cpp が使う)
    instructions/fpu.c  NP2kai の fpu.c から SoftFloat 版で使う部分 (命令表の差し替え、ステートのロード後の
                    丸めとフラグ、メモリの読み書き)。FWAIT は Intel の仕様どおり MP と TS が両方立っているとき
                    だけ #NM
    ia32/interface.c  ia32_initreg で fpu_initialize(1) (命令表を SoftFloat 版にし、FNINIT 相当)
    statsave.c・statsave.tbl  下の「ステート」
  ステート:
    FPU の状態はステートの "FPU" の項目に入れる (statsave.tbl)。"CPU286" の大きさは FPU 無しの版と同じなので、
    a6〜a12 のレジュームとスロットはそのまま読める。"FPU" が無いファイルを読んだときは、ロードの前の CPU_RESET で
    FNINIT 相当になったまま動く。statsave_load の最後 (全部の項目を読んだ後) で fpu_statesave_load() が
    SoftFloat の丸めとフラグを FPU の状態に合わせる。
    "FPU" の入ったステートを FPU 無しの版 (a12 以前) で読むと、知らない項目なので statsave_check が
    STATFLAG_WARNING を返し、アプリは読まずに断る。
    注意: FPU 無しの版で保存した、Windows 2000 などが動いている最中のステートを読むと、ゲストは
    「FPU が無い」と決めたまま動く。読んだ後は一度ゲストを再起動するのがよい (リリースノートに書く)。
  586 と名乗る設定 (印 ANDROID-CPU586):
    np2.cfg の USE_I586 (既定 0)。リセットで CPU_MODE586 に入る。0 なら CPUID は今までどおり 486。
    - CPUID はファミリ 5・モデル 2・ステップ 12 (Pentium P54C)、機能に TSC と CX8 を足す。RDMSR・WRMSR は TSC (10h)
      だけなので、MSR のビットは立てない。4MB ページ (PSE) なども無い。
    - TSC はエミュレータの CPU のクロックで進む (nevent_progress と CPU_BASECLOCK - CPU_REMCLOCK)。
    - 586 のときだけ I/O 43Bh がある (io/necio.c)。bit2 で 15〜16MB を RAM にし、0:0401h を 120 にする。FreeBSD は
      これが無いと 14MB までしか使わない。ウィンドウアクセラレータを使うときは、窓があるので RAM にできない。
    - 486 のとき、RDTSC は #UD にした (元は ia32_panic で、ゲストがリセットされた)。
    - ステートの "CPU586" の節は、586 で動いているときだけ書く。無いステートを読むと 486 で動く。
      586 のステートを前の版 (0.86-a58 まで) で読むと断られる。
  記録だけ (直していない):
    - CR0.NE=0 のときも、FPU のエラーは常に #MF になる (PC-98 の割り込みにはつながない)。既定の制御ワードでは
      起きない。
    - FPU 有りでは MOV CR0 で EM が常に 0 になる (xnp2 の元のまま)。
    - CPUID の CMOV のビットが立っている (xnp2 の元のまま。486 には無い命令)。

BOUND (instructions/ctrl_trans.c)
  添字と上下の限界を、符号つきの数として比べる (元は符号なしで、負の値の範囲で #BR になっていた)。

メモリの読み書きの近道 (CMake の NP2_TLB_HOSTPTR、既定 ON、/* ANDROID-TLB */)
  読み書きのたびに TLB を引く関数と、番地の種類を調べる関数 (memp_*) を通っていた。普通の RAM のページは、ホスト側の
  場所を表 (ia32_tlb_fast) に覚え、当たったときは関数を呼ばずに直接読み書きする (ia32/paging.h の tlb_hostptr)。
  TLB の大きさ・入れ替え・消し方と、CPU のクロックの数え方は変えていない。
    - 近道を使うのは 8・16・32 ビットの読み書きと、読んで書く命令。64・80 ビット (FPU) とページをまたぐものは元のまま。
    - 場所を覚えるのは、物理アドレスが 0〜9FFFFh か、A20 がオンのときの HMA (100000〜10FFFFh) と拡張メモリの近道の上限
      (CPU_EXTFASTLIMIT16・CPU_EXTFASTLIMIT) の下のページだけ。98 の VRAM・EMS・ROM・PEGC は覚えない。
      ウィンドウアクセラレータの VRAM は、下の「ANDROID-VRAM」のときだけ覚える。
    - ページングが有効なときは、TLB の項目 1 つに表の項目 1 つが対応する。許可 (特権・書き込み・CR0.WP) とダーティは
      覚えるときに調べ、許される使い方の tag だけを有効にする。例外・A/D ビット・TLB の入れ替えは元の関数だけが行う。
    - ページングが無効なとき (MS-DOS、リアル モード) は、リニア アドレス = 物理アドレスとして同じ表に覚える。
      ページングを切り替えると tlb_flush(1) で全部消えるので、混ざらない。
    - 表を忘れさせる (tlb_drop_hostptr) のは、A20 の切り替え (CPU_A20EN・ia32a20enable)、拡張メモリの確保
      (ia32_setextsize)、窓と上限の変更 (memp_update_extfastlimit。586 の I/O 43Bh で 15〜16MB を切り替える
      ia32_setextram16 もここを通る)、CR0.WP の変更。RAM の割り当てを変える処理を足すときは、ここに足すこと。
      リセットとステートのロードは tlb_init で全部消える。
    - 忘れさせた項目は TLB_FAST_STALE にする。TLB の項目は残っているので、次に元の関数を通ったとき (paging) に覚え直す。
      TLB から消えた項目や、許されない使い方は TLB_FAST_NONE のまま。
    - 表はステートに入らない。ステートの形式は変わらない。
  ウィンドウアクセラレータの VRAM (/* ANDROID-VRAM */): リニアの窓 (0FAAh/0FABh の 02h で決まる番地。PCI の CL-GD5446 では窓の初めの 16MB) のページは、
  読み書きが VRAM のそのままの読み書きになる間だけ、同じ表に覚える。条件は wab/cirrus_vga.c の pc98_cirrus_vga_hostptr。
  BitBLT のデータの受け渡し中、4 プレーンや拡張の書き込みモード、MMIO のある最後のページでは覚えない。命令の読み込みにも使わない。
    - Cirrus の状態が変わったら tlb_drop_vram で VRAM の項目だけを忘れる (cirrus_update_memory_access と SR のレジスタ)。
      状態を変える処理を足すときは、ここに足すこと。
    - 直接書くと「画面が変わった」の印 (cirrusvga_updated) が立たないので、画面を作るたびに tlb_protect_vram で書き込みの
      近道だけを外す。次に書いたときに元の関数を通り、印が立って、また覚える。
    - 窓の登録 (memp_mmio_range_add) は、前と同じなら何もしない。前はレジスタを書くたびに RAM の項目まで全部忘れていた。
  命令の読み込み (cpu_codefetch*) は、今の CS で読んでよいページ内の範囲を 1 つ覚え (ia32_codefetch)、EIP がその中なら
  直接読む。CS の記述子・特権・命令用の表が変わったら忘れさせる (cpu_codefetch_forget)。CS の記述子や CPL を
  書き換える処理を足すときは、ここに足すこと。
  テスト用: NP2_TLB_VERIFY=ON で、近道のたびに元の引き方と比べ、違いを logcat の np2tlb に出す (とても遅い)。

命令の実行の中心 (/* ANDROID-EXEC */)
  exec_1step (ia32/cpu.c) は、前置きも文字列の命令でもないとき (大半)、命令の関数へそのまま進む。前置きと
  繰り返しの処理は exec_1step_prefix に分けた。処理の順番は変えていない。

よく使う命令の専用のループ (CMake の NP2_FASTLOOP、既定 ON、/* ANDROID-FAST */)
  exec_1step は 1 命令ごとに、命令・アドレスの計算・メモリの読み書きの関数を順に呼び、EIP・クロック・フラグを毎回メモリに
  書く。ia32/fastloop.c は、よく使う命令を、それらを引数 (レジスタ) に載せたまま、命令の関数から次の命令の関数へ直接
  進めて実行する (clang の musttail。戻らないので、スタックは増えない)。
  結果 (レジスタ、フラグ、メモリ、クロックの数、割り込みを受ける場所) は exec_1step と同じ。
    - 入るのは、オペランド・アドレス・スタックの大きさがそろった 32 ビットのコード (保護モード) と 16 ビットのコード。
    - fastloop.mcr を 32 用と 16 用に 2 回、その中で fastops.mcr を、前置きなし・66h・セグメントの前置きつきの 3 回
      読み込む。命令を足すときは fastops.mcr に OPBEG〜OPEND (0F の後の命令は OPBEG2) で書き、fastloop.mcr の表に足す。
    - メモリは上の近道 (ia32_tlb_fast) だけで読み書きする。近道が無い、例外になりうる、ここに無い命令、ページの終わりに
      近い、などのときは、何も変えないうちに GOTO_SLOW で命令の先頭に戻り、その 1 命令を exec_1step に任せる。
      そのため、レジスタやメモリは、GOTO_SLOW に進むことがなくなってから変えること。
    - MOV だけは、近道が無いとき (VRAM・ウィンドウアクセラレータなど) も、EIP などを書き戻して cpu_vmemory* を呼ぶ。
    - ROM (E8000〜FFFFF) の命令は、ページングが無効なときだけ直接読む (cpumem.c の memp_rom_hostptr)。バンクは I/O で
      切り替わるので、範囲は exec_1step のたびに調べ直す。
    - 命令を直接読めない所 (ページングが有効なときの ROM など) では、続けて 16 命令を exec_1step で進めてから調べ直す
      (1 命令ごとに調べると、専用のループが無いときより遅くなる)。
    - フラグは結果 (fr) と桁上がり (fc) の 2 つで持つ。表せない組 (ZF と SF が両方 1 など) のときは exec_1step で進む。
    - ENABLE_TRAP・IA32_INSTRUCTION_TRACE・DEBUG を定義したビルドでは使わない。
