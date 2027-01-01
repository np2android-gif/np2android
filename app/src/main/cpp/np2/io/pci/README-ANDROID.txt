PCI バスと PCI の CL-GD5446 (印は ANDROID-PCI)
================================================================

取り込み元とライセンス
  - NP2kai (AZO、5939e0c) の io/pcidev.c・io/pcidev.h・io/pci/cbusbridge.c・io/pci/98graphbridge.c・bios/bios1a.c の
    PCI の部分 (NP21/W の SimK 由来) をもとに、使う部分だけを書き直した。ライセンスは np2kai・NP21/W のもの
    (アプリの assets/licenses/np2kai.txt・np21w.txt)。
  - CL-GD5446 の本体は、もともと wab/cirrus_vga.c の SUPPORT_PCI の中にある (wab/README-ANDROID.txt)。

いつ動くか
  - 「設定」の「画面」の「PCI バスを使う」(np2.cfg の USE98PCI、NP2kai と同じ名前) がオンのときと、CL-GD5446 を選んだとき
    (USEGD5430=true・GD5430TYPE=160) に、リセットで pcidev.enable が 1 になる (pcidev_cfgenable)。CL-GD5446 を
    選んでも USE98PCI の値は変えない。USE98PCI の無い np2.cfg は、CL-GD5446 を選んでいたときだけオンから始める。
  - オンで CL-GD5430 かオフのときは、デバイス 10 (CL-GD5446) だけが無い。Windows 2000 の STOP 0x7B は PCI バスの有無で
    決まるので、オンのままなら、ウィンドウアクセラレータを替えても起動する。
  - pcidev.enable が 0 のとき、I/O CFCh〜CFFh・PCI BIOS・ステートは PCI を取り込む前と同じに動く。

作り
  - I/O CF8h (32 ビット) に番地、CFCh〜CFFh で読み書き (Configuration Mechanism #1)。バスは 0 だけ。
  - デバイス: 0 = ホストブリッジ 8086:04A3 (82434LX)、6 = PCI - C バスブリッジ 1033:0001、
    7 = PCI - 98 グラフィックバスブリッジ 1033:0009、10 = CL-GD5446 1013:00B8。
    CL-GD5446 の窓は F0000000h から 32MB (初めの 16MB が VRAM、次の 4MB が BitBLT のデータ) と、
    F2000000h から 4KB (MMIO)。ゲストが動かせる。割り込みは使わない。
  - PCI BIOS は INT 1Ah AH=B1h (B4h は Plug and Play) と INT 1Fh AH=CCh。
  - ステートは "PCI" の節に、コンフィギュレーションレジスタだけを書く (statsave.c)。関数の番地は書かない。
    選んでいる機種や PCI バスのオン・オフが違うステートは読まない (statsave_check)。
  - VRAM の近道 (i386c/README-ANDROID.txt の ANDROID-VRAM) は、CL-GD5446 の窓の初めの 16MB でも使う。

NP2kai と違うところ
  - PCI - C バスブリッジの 60h〜63h (INT#A〜D の IRQ) の初めの値を 80h (使わない) にした。NP2kai は 3・5・6・12 で、
    Windows 98 の「PCI ステアリング用 IRQ ホルダ」が空いている番号を押さえ、Mate-X PCM と競合した。割り込みを使う PCI の
    デバイスは無い。Windows 2000 は、起動のときに自分で 80h を書く。
  - BIOS32 と、実機の PCI BIOS のファイル (pci.rom など) を読む部分は入れていない。ホストブリッジは 82434LX だけ。
  - NP2kai は構造体のずれで、割り込みの線・ピンが 3Ch・3Dh でなく 40h・41h にあり、ゲストには 3Ch・3Dh がいつも 0 に
    見えていた。ここでは構造体を規格どおりにして、中の値を 0 にした (ゲストから見える値は NP2kai と同じ)。
  - ホストブリッジの 67h への書き込み (D0000h〜DFFFFh の RAM) は、PCI がオフのときと同じ番地で受ける。
  - 番地の最上位ビットが 0 のとき、CFCh〜CFFh は読み書きできない。
  - PCI BIOS の書き込みも、I/O と同じく読み出し専用のビットを変えず、CL-GD5446 の窓を動かす。
    番地が 2・4 の倍数でない 16・32 ビットの読み書きは、規格どおり誤り (87h) にする。
  - INT 1Ah の CF は NP2kai と同じく呼んだ人に戻らず、INT 1Fh AH=CCh はいつも CF=1 で戻る。
    直すと Windows が PCI BIOS を見つける道筋が NP21/W と変わるので、動作を確認するまでそのままにしている。
  - CL-GD5446 の BitBLT (wab/cirrus_vga.c、cirrus_vga_rop2.h)。86Box の実装と比べて直した。
    - GR33 (拡張モード) はいつでも書ける。NP21/W は Part ID を読むまで書き込みを捨て、初めの値を 04h にしていた。
    - GR33 bit0 (白黒のデータを 4 バイト単位で受け取る) のとき、1 行の長さを 1/4 に数え違えていた (QEMU にもある)。
    - GR33 bit3 (左端の切り取りは背景だけ) と、GR2F bit6-5 (行の初めの 0〜3 バイトを読み飛ばす) を足した。
    - 行の間隔 (GR24〜GR27) が 0 の VRAM の中の BitBLT も描く。NP21/W は描かずに捨てていた。
