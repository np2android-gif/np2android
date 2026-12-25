# 漢字のフォントのデータ（font16.bin）

アプリに同梱する `app/src/main/assets/font16.bin` の作り方です。アプリは、作業フォルダに `font.tmp`（漢字 ROM の代わり）を作るときに、このファイルから字の形を取ります（`FontGlyphs.kt`、[np2/font/README-ANDROID.txt](../../app/src/main/cpp/np2/font/README-ANDROID.txt)）。

## もとにしたフォント

| フォント | 使うファイル | 入手した場所 | SHA-256 | ライセンス |
| --- | --- | --- | --- | --- |
| DotGothic16 Version 1.101 | `DotGothic16-Regular.ttf` | https://raw.githubusercontent.com/fontworks-fonts/DotGothic16/Version1.101/fonts/ttf/DotGothic16-Regular.ttf | 155da8f318553c11d9dffc2affbc7c2114c6a46f9740bcf639ed5568af92be71 | SIL Open Font License 1.1 |

Google Fonts で配布されているものは Version 1.100 で、漢字の既定の字形が違うので使いません（`mkfont16.py` は 1.101 でなければ止まります）。

font16.bin と `override/` の字は DotGothic16 の改変版にあたるので、同じ SIL Open Font License 1.1 で配布します。ライセンスの文は `app/src/main/assets/licenses/fonts.txt` にあり、アプリの「このアプリについて」で見られます。TTF はアプリにもリポジトリにも入れません。

v0.86-a23〜a56 は、東雲フォントと JFドットJISKan16s（と、手直しした 219 字）から作っていました。そのときの作り方と字は、v0.86-a56 のタグにあります。

## 何をどこに使うか

- DotGothic16 は、16 ドットの字の点を 1 つずつ正方形の輪郭にした TTF です。輪郭を縮小して描くのではなく、点の並びを求めて、点の中心が輪郭の中にあるかだけを見て、元の点に戻します。
- 全角: Shift JIS を MS932 で Unicode にして取り出し、JIS の区点に置きます。Unicode の割り当てが無い異体字（﨑・朗 など）は、グリフ名で取り出します（`GLYPH_NAMES`）。PC-98 で使う 7,336 字がすべてそろい、アプリが端末のフォントで描く字はありません。漢字は横 1〜15 列、縦 0〜14 段に入ります。
- 半角: JIS X 0201 の並びです。5C は ¥ で、7C と 7E は実機の漢字 ROM に合わせて ¦ と ~ にします。
- 点の数が偶数の字は、元のフォントでは真ん中にそろえるために半分ずれています。左に寄せて置きます。
- 罫線（8 区）は、マスの端まで線が届き、隣とつながるように置きます。ただし 8 区は PC-98 に無い字として `font.tmp` では空白になり、PC-98 の罫線（12 区）はアプリの内蔵の字で出ます。
- 飴・餅・辻 などは、1.101 の既定の字形（JIS X 0213:2004 の例示字形）です。

## 作り方

Python 3 と fontTools・Pillow（`pip install fonttools pillow`）が要ります。

```
python mkfont16.py build DotGothic16-Regular.ttf ../../app/src/main/assets/font16.bin
```

区ごとに、DotGothic16 から入れた字と差し替えた字（override）の数を表示します。今の `override/` で作ると、DotGothic16 7,335 字・全角の差し替え 1 字、半角 158 字（うち差し替え 1 字）、287,993 バイトで、SHA-256 は 2b82cab4ef5b448c9151b2ac490cdcf802abaf2f05ea41d95b6eab33e662200d です（FontGlyphs.VERSION 4）。

ファイルの形は `mkfont16.py` の先頭に書いてあります。

## 字を直す（差し替え）

字ごとに形を直せます。直した字は `override/` に「編集用の PNG」と「一覧の CSV」の組で置き、`build` のときに DotGothic16 と端末のフォントより優先して入ります。

1. 直したい字を書き出します。字は区点（`89-15`）、半角の文字コード（`H7C`）、Unicode（`U+4EFC`）、文字そのもの（`飴餅`）、一覧のファイル（`@一覧.txt`）で指定します。

   ```
   python mkfont16.py export ../../app/src/main/assets/font16.bin 作業/食偏 飴 餅 餌
   ```

   `作業/食偏.png`（編集用）、`作業/食偏.csv`（一覧）、`作業/食偏_view.png`（4 倍に拡大した見本）ができます。font16.bin に無い字は、空白のマスになります。

2. 編集用の PNG を、画像ソフトで拡大して直します。
   - 1 字は 16×16 のマス（半角は左の 8×16）で、1 画素がそのまま 1 点です。黒（#000000）が点、白（#FFFFFF）が空きです。
   - マスの間の灰色（#808080）の線と、半角のマスの右半分の灰色は、そのままにしてください。
   - ほかの色（ぼかしの中間色など）や透明な画素、ずれた線があると、`build` はどの字のどの点かを表示して止まります。字を描かずに空白のまま残したマスでも止まります。
   - 漢字は DotGothic16 に合わせて、左端の 1 列と下端の 1 段を空け、横は 1〜15 列、縦は 0〜14 段に収めます。

3. PNG と CSV を、同じ名前のまま `override/` に置きます。CSV の「作り方」の列には、元にした字や直した所を書いておきます（`build` は「マス」と「区点」の列だけを読みます）。同じ字が 2 つのファイルにあると止まります。

4. `build` で font16.bin を作り直します。font16.bin が変わったら、今後も必ずアプリの `FontGlyphs.VERSION` を上げ、`versions.txt` に新しい版と font16.bin の SHA-256 の行を足します（上げないと、もう作った font.tmp が作り直されません）。アプリのビルドのとき（`checkFont16`）に、font16.bin の SHA-256 が今の版の行と合わないと止まります。

## 手直しした字（override/）

| ファイル | 字の数 | 中身 |
| --- | --- | --- |
| `dotgothic_fix` | 1 | Ё（7-07）。元の輪郭は上の点と「Е」の部分が半分ずれていて、そのままでは 16 段に置けないので、点を直した |
| `zero_slash` | 1 | 半角の 0（H30）。英字の O と見分けやすいように、内側に斜めの線を足した。DotGothic16 にも斜線つきの 0 があるが、線が字の外へ出て隣の字とつながるので使わない。全角の０は元のまま |
