sound/ と cbus/ の CS4231 (Mate-X PCM)
======================================

Android 向けの変更 (変更箇所には /* ANDROID-WSS */ の印を付けている)

Windows 2000 (PC-98 版) の音のドライバは Mate-X PCM (Windows Sound System、CS4231) 用だけで、
xnp2 の CS4231 では動かなかった。
  - ドライバは開始のときに CS4231 の I12 (MODE と ID) を読む。xnp2 はリセットでレジスタを全部 0 に
    するので 00h が返り、ドライバは開始をやめて「このデバイスを開始できません (コード 10)」になる。
  - I12 を直してドライバが動いても、音は流れない。Windows のドライバは再生のカウンタ (I14・I15) の
    PI 割り込みを頼りに DMA のバッファを回すが、xnp2 は 512 バイトのバッファに取り込み、DMA の
    ターミナル カウントでしか割り込みを上げない。Windows が使う 16 ビットのリトル エンディアン
    (I8 の形式 010b) も鳴らさない。

Neko Project 21/W rev107 (NP2 developer team、修正 BSD ライセンス) の CS4231 を取り込んだ。
Sawada が PC の NP21/W 0.86 rev107 で、「Mate-X PCM」と「PC-9801-86 + Mate-X PCM(B460)」の両方で
Windows 2000 の音が出ることを確認している。

取り込んだもの
  - sound/cs4231.h・cs4231c.c・cs4231g.c: NP21/W のもの。マルチスレッドの部分は外した。
    NP21/W の DMA にある startaddr・startcount の代わりに、この版の adrsorg・lengorg から求める
    (cs4231c.c の dmastartaddr・dmastartcount)。DMA の構造体とステートの形式は変えない。
  - cbus/cs4231io.c: F40h〜F47h (IRQ・DMA、インデックス、データ、状態、PIO) と F4Ah〜F4Bh (ミキサー)
    の動き、レジスタの初期値 (PC-9821Nr166 の値、I12 = CAh)。C24h〜C2Dh は xnp2 のまま。
    SB16・WaveStar・86 + 118 の部分は取り込んでいない。
  - cs4231io.c の頭の「一部のレジスタの動きは QEMU の cs4231.c を参考にした」は、I11・I25 を
    読み出し専用にし、I12 への書き込みで ID のビットを残す数行のこと (チップの資料どおりの動き)。
    QEMU の hw/audio/cs4231.c (Copyright (c) 2006 Fabrice Bellard) は MIT ライセンス。
    コードは NP21/W のものだけを取り込んだ。

音源ボード (pccore.h・sound/fmboard.c・cbus/board118.c)
  - SOUNDID_MATE_X_PCM (60h): CS4231 と ID のポート A460h (70h) と 881Eh だけ。FM は無い。
  - SOUNDID_PC_9801_86_WSS (64h): PC-9801-86 (ちびおと付き、86 + ADPCM と同じ) と Mate-X PCM。
    86 が A460h を使うので、Mate-X PCM の ID のポートは B460h。
    Windows NT 4.0 の Mate-X PCM のドライバは A460h だけを見るので、このボードに限り、「548Eh に 03h を書く →
    F43h を読む」の次の A460h の読みで、1 回だけ Mate-X PCM の ID を返す (印 ANDROID-WSSNT4)。実機には無い動き。
    F40h〜F47h への書き込み、リセット、ステートの読み込みで取り消す。ステートには入れない。
    Windows 98 の「ハードウェアの追加」の検出も F43h → A460h と読むが、548Eh には書かないので働かない。
  - 値と ID のポートは NP21/W と同じ。118 は今までどおり (IRQ 12・DMA 1、C24h〜C2Dh、A460h の 80h)。
  - IRQ・DMA・ID の既定は np2.cfg の optwssip (3)・optwssdm (1)・optwssid (70h) (NP21/W と同じ名前)。
    アプリの「設定」には出さない。Windows のドライバは自分で IRQ・DMA を F40h に書き、
    エミュレータはそれに従うので、Windows とエミュレータの IRQ が食い違うことはない。
  - F40h のビット 3〜5 の番号は、1 = IRQ 3、2 = IRQ 5、3 = IRQ 10、4 = IRQ 12。xnp2 と NP21/W の表は 2 が IRQ 6 で、
    ドライバが割り込みを受け取れなかったので、IRQ 5 に直した (印 ANDROID-WSSIRQ5)。118 も同じ表を使う。
  - bios/bios.c: 起動のときの FM のタイマーの初期化 (188h へ 27h、18Ah へ) を、Mate-X PCM のボードでは
    NP21/W と同じく 30h にする (タイマーの割り込みを有効にしない)。86 + Mate-X PCM で、Windows が
    Mate-X PCM に IRQ 12 を選んでも、86 の FM のタイマー (INT5 = IRQ 12) とぶつからない。

音量 (cs4231g.c)
  - DAC の減衰 (I6・I7) と「設定」の PCM の音量 (volume_P) を 1 つの係数にまとめて掛ける。
    PCM の音量が 64 で、xnp2 の CS4231 と同じ大きさ。NP21/W の式 (マスター音量も掛ける) のままだと
    32 ビットからあふれる組み合わせがあるので、まとめてから掛ける。

ステート (statsave.c の cs4231_sfload)
  - CS4231 の構造体が大きくなった (バッファ 512 → 2048 バイト、ポート 8 → 16、ミキサーなど)。
  - CS4231 を保存するのは、118・Mate-X PCM・86 + Mate-X PCM のときだけ。ほかのボードのステートは変わらない。
  - 118 のときは CS4231 が音の節の最後にあるので、残りの大きさで a31 までの形式を見分けて読む。
    古い形式なら、レジスタとポートの設定を写し、再生のバッファは空にする (I12 と I25 は新しい初期値)。
  - 新しい版で保存したステート (118・Mate-X PCM) は、a31 までの版では読めない。

作る長さをロックの中で決める (sound.c の sound_sync、印 ANDROID-SNDSYNC)
  - 音のスレッドは、音が足りないときにその場で作る (sound_isondemand)。本体のスレッドが長さをロックの外で
    決めると、ロックを待っている間に音のスレッドが lastclock を進め、古い長さでもう一度作ってしまう。
    lastclock が今より先になり、次の長さが負 (符号なしの大きな数) になって、数千サンプルを一度に作っていた。
  - 長さはロックの中で決める。負になったときは、作らずに lastclock を今に合わせる。

遅れている間の先読み (cs4231c.c・cs4231g.c、印 ANDROID-WSSAHEAD)
  - エミュレーションが実際の時間に追いつかない間だけ、再生の PCM を DMA で先に多めに読む。
    環状バッファだけでは足りずに、短い途切れが続くため。追いついているときの動きは変わらない。
  - 音のスレッドは、その場で作ったときに印 (cs4231_late) を付ける。DMA・nevent・PIC には触れない。
    本体のスレッドは、印を見てから 3 秒の間、環状バッファと補助のバッファ (s_ahead) を合わせて
    1536 サンプルまでためる。読む速さは、急ぐときと同じ 2 倍まで。終わると 4 分の 3 の速さで元の量に戻す。
  - 補助のバッファはステートに入れない。ステートの形は変わらず、保存すると補助のバッファの分 (最大約 35 ミリ秒) は
    捨てる。リセット、ステートの読み込み、DMA の開始、形式の変更で空にする。
  - DMA の中断では空にしない。再生を止めたときに、最後の部分まで鳴らすため。
  - DMA で再生のバッファに書く所は、音のロックで囲む。PIO で書く所 (cs4231_datasend) も同じ
    (印 ANDROID-SNDREG)。

音源のレジスタを書く所のロック (印 ANDROID-SNDREG)
  - 音のスレッドは、その場で音を作るときに、鳴っているかどうかの印や再生の位置を書き換える。本体のスレッドが同時に
    レジスタを書くと、リズムや FM の発音が抜けたり、リズムの再生の位置がデータの外に出たりすることがある。
  - sound_sync の後で、音源の状態を変える所を sound_enter・sound_leave で囲む。リズム (rhythmc.c)、FM (opngenc.c)、
    SSG (psggenc.c)、ADPCM (adpcmc.c・opna.c)、OPL (opl3.c)、BEEP (beepc.c)、FD のシーク音 (fdd_mtr.c)、
    AMD-98 のリズム (amd98.c)。32 ビットの値を 1 つ書くだけの所 (音量など) は囲まない。
  - 音源の処理を足すときは、sound_enter の中で return しないこと。MIDI (generic/cmver.c) は囲んでいない。

OPL3 のステート (opl3.c)
  ロードの後に、リズムのレジスタ (BDh) も書き直す (元は 2 つ目のバンクの 1BDh に書いていたので、リズムのモードが戻らなかった)。
