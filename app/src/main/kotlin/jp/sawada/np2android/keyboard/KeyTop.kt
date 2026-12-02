package jp.sawada.np2android.keyboard

/**
 * メインキーボードのキートップの刻印。PC-98 のキーボードと同じく、左上 = SHIFT、左下 = そのまま、
 * 右下 = カナ、右上 = カナ＋SHIFT の文字を描く ([SoftKeyboardView])。
 *
 * 値は、MS-DOS で各キーを 4 つの状態 (そのまま・SHIFT・カナ・カナ＋SHIFT) で実際に打ち、INT 18h で受け取った
 * 文字コードを記録した表から作った (記憶や一般の JIS 配列からは作っていない)。この表は np2 の互換 BIOS の
 * bios/keytable.res の値と全部同じだった。半角カナは全角で、¥ は 5Ch。その状態で文字が出ないときは null
 * (「_」のキーはそのままでは何も出ない)。
 */
object KeyTop {
    class Legend(val normal: String?, val shift: String?, val kana: String?, val kanaShift: String?) {
        /** 英字のキー (SHIFT で大文字になるだけ。英字は大きく 1 文字で描く) */
        val isLetter = normal != null && normal.length == 1 && normal[0] in 'a'..'z'
    }

    private val table: Map<Int, Legend> = mapOf(
        0x01 to Legend("1", "!", "ヌ", "ヌ"),
        0x02 to Legend("2", "\"", "フ", "フ"),
        0x03 to Legend("3", "#", "ア", "ァ"),
        0x04 to Legend("4", "\$", "ウ", "ゥ"),
        0x05 to Legend("5", "%", "エ", "ェ"),
        0x06 to Legend("6", "&", "オ", "ォ"),
        0x07 to Legend("7", "'", "ヤ", "ャ"),
        0x08 to Legend("8", "(", "ユ", "ュ"),
        0x09 to Legend("9", ")", "ヨ", "ョ"),
        0x0A to Legend("0", "0", "ワ", "ヲ"),
        0x0B to Legend("-", "=", "ホ", "ホ"),
        0x0C to Legend("^", "`", "ヘ", "ヘ"),
        0x0D to Legend("¥", "|", "ー", "ー"),
        0x10 to Legend("q", "Q", "タ", "タ"),
        0x11 to Legend("w", "W", "テ", "テ"),
        0x12 to Legend("e", "E", "イ", "ィ"),
        0x13 to Legend("r", "R", "ス", "ス"),
        0x14 to Legend("t", "T", "カ", "カ"),
        0x15 to Legend("y", "Y", "ン", "ン"),
        0x16 to Legend("u", "U", "ナ", "ナ"),
        0x17 to Legend("i", "I", "ニ", "ニ"),
        0x18 to Legend("o", "O", "ラ", "ラ"),
        0x19 to Legend("p", "P", "セ", "セ"),
        0x1A to Legend("@", "~", "゛", "゛"),
        0x1B to Legend("[", "{", "゜", "「"),
        0x1D to Legend("a", "A", "チ", "チ"),
        0x1E to Legend("s", "S", "ト", "ト"),
        0x1F to Legend("d", "D", "シ", "シ"),
        0x20 to Legend("f", "F", "ハ", "ハ"),
        0x21 to Legend("g", "G", "キ", "キ"),
        0x22 to Legend("h", "H", "ク", "ク"),
        0x23 to Legend("j", "J", "マ", "マ"),
        0x24 to Legend("k", "K", "ノ", "ノ"),
        0x25 to Legend("l", "L", "リ", "リ"),
        0x26 to Legend(";", "+", "レ", "レ"),
        0x27 to Legend(":", "*", "ケ", "ケ"),
        0x28 to Legend("]", "}", "ム", "」"),
        0x29 to Legend("z", "Z", "ツ", "ッ"),
        0x2A to Legend("x", "X", "サ", "サ"),
        0x2B to Legend("c", "C", "ソ", "ソ"),
        0x2C to Legend("v", "V", "ヒ", "ヒ"),
        0x2D to Legend("b", "B", "コ", "コ"),
        0x2E to Legend("n", "N", "ミ", "ミ"),
        0x2F to Legend("m", "M", "モ", "モ"),
        0x30 to Legend(",", "<", "ネ", "、"),
        0x31 to Legend(".", ">", "ル", "。"),
        0x32 to Legend("/", "?", "メ", "・"),
        0x33 to Legend(null, "_", "ロ", "ロ"),
    )

    fun of(pc98: Int): Legend? = table[pc98]

    /** 小さいカナ (縮めて下に寄せて描き、普通のカナと見分けやすくする) */
    fun isSmallKana(s: String) = s.length == 1 && s[0] in "ァィゥェォャュョッ"
}
