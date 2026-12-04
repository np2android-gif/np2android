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
Windows 2000 の音が出ることを確かめている。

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
  - 値と ID のポートは NP21/W と同じ。118 は今までどおり (IRQ 12・DMA 1、C24h〜C2Dh、A460h の 80h)。
  - IRQ・DMA・ID の既定は np2.cfg の optwssip (3)・optwssdm (1)・optwssid (70h) (NP21/W と同じ名前)。
    アプリの「設定」には出さない。Windows のドライバは自分で IRQ・DMA を F40h に書き、
    エミュレータはそれに従うので、Windows とエミュレータの IRQ が食い違うことはない。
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
