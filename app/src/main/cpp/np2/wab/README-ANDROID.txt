wab/ のウィンドウアクセラレータ (PC-9821Xe10 内蔵 CL-GD5430)
================================================================

Android 向けの変更 (変更箇所には ANDROID-WAB の印を付けている)

取り込み元とライセンス
  - Neko Project 21/W rev107 の wab/ から取り込んだ。文字コードと改行は元のまま (Shift_JIS、LF。
    元の CRLF は LF にした)。
      cirrus_vga.c・cirrus_vga.h・cirrus_vga_extern.h・cirrus_vga_rop.h・cirrus_vga_rop2.h・vga_int.h
        QEMU の Cirrus CLGD 54xx VGA Emulator (Fabrice Bellard、Makoto Suzuki)。MIT ライセンス
        (cirrus_vga.c の先頭と、アプリの assets/licenses/gd54xx.txt。NP21/W の LICENSES/LICENSE-GD54XX.TXT)。
      wab.c・wab.h
        ウィンドウアクセラレータの共通部分 (SimK)。NP21/W の修正 BSD ライセンス (assets/licenses/np21w.txt)。
        Windows 専用の書き方なので、Android で使う部分だけを残して書き直した (下の「wab.c・wab.h」)。
  - 取り込んでいないもの: TGUI9680 (GPLv2)、GA-1280A、NPDISP、PCI の
    カードを選ぶ自動選択、MELCO WAB・I-O DATA GA-98NB の外付けボードの設定画面、
    VGA の mode X (SUPPORT_VGA_MODEX)、HAXM・WHPX。cirrus_vga.c の中のこれらの部分は、
    元の #if のまま外れる。

使う機種と設定
  - 機種は、PC-9821Xe10 内蔵の CL-GD5430 (np2cfg.gd5430type = 0x5B、VRAM 4MB) と、PCI の CL-GD5446
    (0xA0、VRAM 2MB。ANDROID-PCI、PCI バスの説明は io/pci/README-ANDROID.txt)。
    NP21/W の Xe10 + GD5430 のドライバで、Windows 2000 が 800×600・High Color (16bit) で動くことを確認してから取り込んだ。
  - 使うかどうかは np2cfg.usegd5430 (np2.cfg の USEGD5430、NP21/W と同じ名前)。既定はオフ。
    アプリの「設定」の「画面」で切り替え、リセットで反映される (port/np2bridge.c の setScreenCfg)。
    機種は np2.cfg の GD5430TYPE (10 進)。ほかの項目は np2.cfg に置かない。
  - port/compiler.h で、IA-32 版のときだけ SUPPORT_WAB・SUPPORT_CL_GD5430 を定義する。

オフのとき (既定)
  - pc98_cirrus_vga_reset が np2clvga.enabled = 0 にして、すぐ戻る。np2wab_bind・pc98_cirrus_vga_bind も
    I/O を付けない (NP21/W の np2wab_bind は FACh をいつも付けるが、Android 版はオンのときだけにした)。
  - io/iocore.c の 16・32 ビットの I/O と、i386c/cpumem.c の memp_read8・16、memp_write8・16 の分かれ目は、
    np2clvga.enabled を見て何もしない。
  - ステートには何も足していない (ステートの形は今までと同じ)。

io/iocore.c
  - iocore_out16・iocore_inp16 に 0C44h (VRAM 窓の番地) を、16・32 ビットに MELCO WAB のポートを、
    NP21/W と同じ中身で足した。中身は iocore_wab_out16 などの関数として外に出し、オンのときだけ呼ぶ。
  - NP21/W の iocore_detachout・iocore_detachinp を足した (Cirrus が I/O を外すのに使う)。

i386c/cpumem.c
  - memp_read8・16、memp_write8・16 に、NP21/W と同じ VRAM 窓・MMIO の分かれ目を足した
    (GDC の 256 色のビットの意味は xnp2 も同じ)。
    NP21/W は分かれ目を関数の中に書いているが、そのままでは clang がメイン メモリを読み書きする速い経路にも
    スタック フレームを作り、オフのときでも W2K の起動が 5% ほど遅くなった。そこで、分かれ目の中身
    (NP21/W と同じ) を memp_wab_read8 などに外に出し、元の関数を memp_read8_main などにして、
    memp_read8 などはオンで分かれ目にかかるときだけ memp_read8_wab などを呼ぶようにした。
  - NP21/W の memp_mmio_range_add・memp_mmio_range_remove は、NP21/W の速い経路の表に、
    直接読み書きしてはいけない範囲を登録するもの。このポートの速い経路は、拡張メモリを直接読み書きする
    memp_read32・memp_write32・memp_reads・memp_writes (16MB 未満) だけなので、16MB 未満を 64KB ごとに
    数える表 (memp_mmioblk) を作り、数が 0 でないところでは速い経路を使わないようにした。
    オフのときは何も登録されないので、今までと同じに動く。

pccore.c・cbus/cbuscore.c
  - 起動で np2wab_init・pc98_cirrus_vga_init、終わりで pc98_cirrus_vga_shutdown・np2wab_shutdown を呼ぶ。
  - リセットと I/O を付ける順は NP21/W と同じ (pc98_cirrus_vga_reset → np2wab_reset、
    np2wab_bind → pc98_cirrus_vga_bind)。
  - CPU だけのリセット (CPU_RESETREQ) で、リレーと解像度を初めに戻す (NP21/W と同じ。オンのときだけ)。

wab.c・wab.h
  - 外したもの: 別窓 (WndProc)、描画スレッド (ga_ThreadFunc とクリティカルセクション)、
    Windows の HDC・HBITMAP、ini の読み書き (wabwin_readini など)、BMP 保存、リレーの音、NPDISP・GA-1280A。
  - 描画は同期 (vram/scrndraw.c の scrndraw_draw から np2wab_drawframe を呼ぶ)。描画先は
    np2wabwnd.pBuffer (32bit、curWidth × curHeight)。バッファはオンのときだけ取る。
  - np2wab_drawframe は、描画関数が「変わった」と返したときだけ sdl2/scrnmng.c の scrnmng_bltwab で
    画面に出す。描き直しを頼まれたとき (np2wab_forceupdate) は paletteChanged を立てて全体を描かせる。
    大きさの上限は 1280×1024 (NP21/W は 4096×4096)。
  - NP2WAB (np2wab) の形は NP21/W と同じにしてある。

cirrus_vga.c・cirrus_vga.h・cirrus_vga_extern.h
  - __fastcall (MSVC) を IOINPCALL・IOOUTCALL に変えた。
  - int8_t などを自前で typedef していたのをやめ、<stdint.h> のものを使う (uint16_t_・uint32_t_ だけ残す)。
  - struct DisplayState を先に宣言した (clang では、宣言の前に関数ポインタの引数に書くと型が合わない)。
  - リセットで描画先 (Windows の hDCBuf) を消す BitBlt を、_WIN32 のときだけにした。
  - 画面の絵を作る cirrusvga_drawGraphic に、Android 用 (__ANDROID__) の部分を足した。Windows では GDI に
    任せている色の変換 (8 ビットはパレット、15・16・24・32 ビット) と、ハードウェアカーソル (32×32・64×64) の
    重ね合わせを、pBuffer (0x00RRGGBB) に書く。Windows (_WIN32) と GTK (NP2_X11) の部分はそのまま。
    NP2kai の汎用の部分は参考に読んだだけで、コードは取り込んでいない。
  - pc98_cirrus_vga_save は書いた長さを返すようにした (statsave.c が節の大きさに使う)。
  - pc98_cirrus_vga_load の終わりで、メモリの近道を使わない範囲 (i386c/cpumem.c) を作り直す。
  - 「cirrusvga_updated も palette も vramoffs も変わっていなければ描かない」の行は、NP21/W rev107 では
    生きている (コメントにしているのは NP2kai)。元のままにしてある。

変わった行だけを描く (印 ANDROID-ROWS。cirrus_vga.c・wab.c・wab.h・sdl2/scrnmng.c)
  - VRAM に書く所 (リニアの窓・A0000h の窓・BitBLT・TLB の近道 pc98_cirrus_vga_hostptr) は、書いた 4KB の
    ページに印を付ける (cirrus_vram_dirty)。描くときは、印のページにかかる行だけを pBuffer に変換し、その行だけを
    テクスチャに送る (scrnmng.c の wab_upload。近い行はまとめ、送るのは 1 画面で 4 回まで)。
  - cirrusvga_updated は、ビット 0 が「どこが変わったか分からないので全部描く」、ビット 1 が「印のページ・カーソル・
    レジスタだけ」。VRAM に書く所を足すときは、cirrus_vram_dirty を呼ぶか、cirrusvga_updated = 1 にする。
    忘れると、その行が古いまま残る。
  - 大きさ・色数・1 行の長さ・表示の開始位置・パレットが変わったとき、描き直しを頼まれたとき、リセットと
    ステートの読み込みの後は、全部の行を描く。
  - ハードウェアカーソルは、位置・形・色が前と違えば、前と今のカーソルの行を変換し直して重ねる。反転の色が
    あるので、変換し直した行だけに重ねる。
  - 見える所が何も変わっていなければ、画面に出さない。

24 ビットの BitBLT の左端の読み飛ばし (印 ANDROID-PCI。cirrus_vga_rop2.h)
  - GR2F の下 5 ビットは、24 ビットのときだけ画素の数ではなくバイト数 (1 画素 3)。元のソース (NP21/W・QEMU) は、
    色の模様の塗りでバイト数を画素の番号として使い、白黒の展開 (背景も描く形) では下 3 ビットを画素の数として
    使っていた。Windows 2000 の 800×600・24 ビットで、スクロールバーなどに色の点の線が出た。
    どちらもバイト数として扱う (背景を描かない形は元から正しい)。

画面への表示 (sdl2/scrnmng.c・vram/scrndraw.c・pccore.c・port/taskmng.c)
  - リレーがウィンドウアクセラレータ側の間は、pccore.c の drawscreen が 98 の画面を作らず、毎フレーム
    scrndraw_draw を呼ぶ (NP21/W と同じ)。scrndraw_draw は np2wab_drawframe を呼んで戻る。
  - アクセラレータの画面は、98 の画面 (640×480) とは別のテクスチャに、その解像度で置く。解像度が変わったら
    テクスチャを作り直し、SDL の論理サイズもその解像度にする (縦画面では高さを幅の 3/4 以上にする)。
  - リレーが 98 の画面に戻ったら、テクスチャを捨て、98 の画面を全部描き直す。
  - メニューを開いている間は、アクセラレータの画面を 640×480 に縮めて 98 の描画面に写し、その上に
    メニューを重ねる (メニューの座標は今までどおり 640×480)。閉じたら描き直して出す。
  - タッチの移動量の換算は、画面に出している幅と高さ (scrnmng_getdispwidth・scrnmng_getdispheight) を使う。

ステート (statsave.c・statsave.tbl)
  - オンのときだけ "WAB" の節 (np2wab・np2clvga・pc98_cirrus_vga_save の中身) を書く。オフのときは書かない
    ので、ステートは今までの版と同じになる。
  - "WAB" の節があるステートは、オフの今は読まない (statsave_check が警告を返し、互換が無い扱いになる)。
  - オンの今に "WAB" の節の無いステートを読むと、ウィンドウアクセラレータはリセットしたときの状態になる。

A0000h の窓からの BitBLT (cirrus_vga.c の cirrus_vga_mem_writeb)
  1 バイトごとに書く位置を 2 つ進めていたのを 1 つにした。この関数を呼ぶのは SUPPORT_VGA_MODEX のときだけなので、
  今のビルドの動きは変わらない (先々使うときの備え)。
