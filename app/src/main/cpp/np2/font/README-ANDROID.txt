font/ (漢字 ROM の代わりのフォント)
====================================

xnp2 の font/ をもとにしている。ここでは、font.tmp の字を DotGothic16 から作るために Android 向けに
変えたところを書く。変更箇所には /* ANDROID-FONT */ の印を付けている (port/androidfont.c、
port/np2bridge.c、Kotlin の FontGlyphs.kt・Np2Native.kt・Np2Activity.kt にも同じ印か説明がある)。

フォントを読む順番 (font.c の font_load。変えていない)
  作業フォルダの FONT.BMP → FONT.ROM → PC88.FNT の順に読み、まだ足りない字があれば font.tmp を読む。
  font.tmp が無ければ、makepc98bmp (fontmake.c) で作る。利用者が置いた FONT.BMP・FONT.ROM が優先される。

a22 までの font.tmp
  makepc98bmp は字の形を fontmng からもらう。Android 版の fontmng (sdl2/fontmng.c) は RESOURCE_US で
  英数字 (ank12) しか持たず、知らない字には「?」の形を返すので、font.tmp の漢字・かな・半角カナ・
  NEC 特殊文字は、すべて「?」になっていた。DOS の日本語は「????」と出た。

字の形を Kotlin から渡す (a23 から)
  - makepc98bmp が字の形をもらう先を、font.tmp を作るときだけ port/androidfont.c に切り替える
    (fontmake.c の getfont)。PC-98 に無い字の除外 (ispc98jis)、78/83 JIS の入れ替え、内蔵の字
    (fontdata_16・29〜2c) の上書きは makepc98bmp のまま。内蔵メニューの文字 (fontmng) は変えていない。
  - androidfont_create は JNI で Kotlin の Np2Native.renderFontGlyphs (FontGlyphs.render) を 1 回だけ
    呼び、全部の字 (半角 256 字と全角 94 区 x 94 点) のバイト列をもらう。1 字ずつは呼ばない。

字の形の出どころ (FontGlyphs.render)
  - assets の font16.bin。DotGothic16 (Version 1.101) の 16 ドットの字を、PC で 1 つにまとめたもの
    (作り方とファイルの形は tools/font16/README.md と mkfont16.py)。拡大・縮小せず、元の点のまま置く。
    a23 は東雲フォントと JFドットJISKan16s、a24 からはそれに手直しした字を足したものだった。
    - 全角: 漢字は横 1〜15 列、縦 0〜14 段。PC-98 で使う字 (13 区と 89〜92 区を含む) がすべてある。
    - 半角: 5C は ¥。7C と 7E は、FONT.ROM に合わせて ¦ と ~。
  - font16.bin に無い全角の字は、端末のフォント (既定のフォント、textLocale = ja) で描く。今の font16.bin
    では 0 字。Shift JIS を MS932 (windows-31j) として Unicode にし、アンチエイリアスなしで描く。端末の
    フォントにも無い字は空白。どの区の字を端末のフォントで描いたかは logcat の np2font に出る。
  - 78/83 JIS の入れ替え (makepc98bmp) で、竈・蠅 などは font16.bin と違う区点に入る。実機の漢字 ROM と
    同じ並びにするためで、誤りではない。
  - XZ3 で 60〜100 ミリ秒。描いている間の「フォントを準備しています」は、0.3 秒より短ければ出ない。
  - font16.bin が読めなかったときは、今までどおり fontmng で英数字だけの font.tmp を作る。

古い font.tmp の作り直し
  - Kotlin の Settings に「font.tmp を作った仕組みの版」(font_tmp_version、FontGlyphs.VERSION) と、
    字の形を渡した時刻 (font_tmp_made_at) を置く。字の形を渡せたときだけ記録する。
    版 1 は端末のフォントで描いたもの (a23 の前のテスト版だけ)、版 2・3 は東雲フォントなど、
    版 4 は DotGothic16。
  - 起動時 (エミュレータのスレッドが動き出す前) に、記録した版が古く、次のどれかなら font.tmp を消す。
    次の font_load で作り直される。
    - a22 までの「?」のもの (「亜」(JIS 3021) が全角の「？」(JIS 2129) と同じ形)
    - 版 1 の記録がある (版 1 は時刻を記録していない)
    - 版 2 から: font.tmp の更新時刻が、記録した時刻の 5 秒前から 60 秒後まで (このアプリが作ったもの)
    外から写した font.tmp (漢字の入ったもの) や、FONT.BMP・FONT.ROM は消さない。
  - ステートセーブ (statsave.c の gaiji) に入るのは外字の部分だけで、漢字 ROM の全体は入らない。
    レジュームやステートロードの後も、作り直した font.tmp の字が使われる。
