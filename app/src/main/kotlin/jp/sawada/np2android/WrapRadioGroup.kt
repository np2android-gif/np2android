package jp.sawada.np2android

import android.content.Context
import android.view.View
import android.widget.RadioGroup

/**
 * 横に並べ、入りきらない項目は次の行へ送る RadioGroup。
 * 標準の横並びは折り返さないので、画面の幅や言語によって右の項目が見えなくなる。
 */
class WrapRadioGroup(context: Context) : RadioGroup(context) {

    init {
        orientation = HORIZONTAL
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val limited = MeasureSpec.getMode(widthMeasureSpec) != MeasureSpec.UNSPECIFIED
        val avail = if (limited) MeasureSpec.getSize(widthMeasureSpec) - paddingLeft - paddingRight else Int.MAX_VALUE
        val cw = if (limited) MeasureSpec.makeMeasureSpec(maxOf(avail, 0), MeasureSpec.AT_MOST)
            else MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED)
        val ch = MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED)
        for (i in 0 until childCount) getChildAt(i).measure(cw, ch)
        var right = 0
        val bottom = place(avail) { v, x, _ -> right = maxOf(right, x + v.measuredWidth) }
        setMeasuredDimension(
            resolveSize(right + paddingLeft + paddingRight, widthMeasureSpec),
            resolveSize(bottom + paddingTop + paddingBottom, heightMeasureSpec))
    }

    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        place(r - l - paddingLeft - paddingRight) { v, x, y ->
            v.layout(paddingLeft + x, paddingTop + y, paddingLeft + x + v.measuredWidth, paddingTop + y + v.measuredHeight)
        }
    }

    /** 項目を左上から順に置き、全体の高さを返す */
    private inline fun place(avail: Int, put: (View, Int, Int) -> Unit): Int {
        var x = 0
        var y = 0
        var rowHeight = 0
        for (i in 0 until childCount) {
            val v = getChildAt(i)
            if (v.visibility == View.GONE) continue
            if (x > 0 && x + v.measuredWidth > avail) {
                x = 0
                y += rowHeight
                rowHeight = 0
            }
            put(v, x, y)
            x += v.measuredWidth
            rowHeight = maxOf(rowHeight, v.measuredHeight)
        }
        return y + rowHeight
    }
}
