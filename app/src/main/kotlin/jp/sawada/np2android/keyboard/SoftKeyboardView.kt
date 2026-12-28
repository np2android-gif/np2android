package jp.sawada.np2android.keyboard

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.util.SparseArray
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import android.view.ViewConfiguration

/**
 * マルチタッチ対応のソフトキーボード。
 *
 * android.inputmethodservice.KeyboardView (API 29 で非推奨、2 本目の指で 1 本目が離される) の代わり。
 * 指ごと (pointerId) に押したキーを記録し、その指が離れたときにだけそのキーを離す。
 * 押した後に指がずれても、押したキーは変わらない (ゲーム操作で誤って別キーに移らないように)。
 * 画面の操作のキー (MENU・⌨・▦・ページ切り替え) は、指をキーの外へずらして離すか、タッチが取り消されると実行しない。
 *
 * ANDROID-KBD: クイックセーブ・ロード (121・122) は、[LONG_PRESS_MS] 押し続けたときだけ、その場で 1 回実行する
 * (誤って触れて今の状態を上書き・巻き戻ししないように)。それより早く離すか、指がキーの外へずれたら取り消す。
 * 実行したら振動で知らせ、離すまで茶色で表示する。物理キーボードの keymap の割り当ては Np2Activity が扱い、長押しにしない。
 */
@SuppressLint("ViewConstructor")
class SoftKeyboardView(
    context: Context,
    private val pages: List<KeyLayout>,
    private val controller: KeyboardController,
) : View(context) {

    private class KeyRect(val key: KeyLayout.Key, val rect: RectF)

    private var page = 0
    private var keyRects: List<KeyRect> = emptyList()
    private val pointers = SparseArray<KeyRect>()
    /** 長押しのキー: 指ごとの待ちの処理と、実行し終えたキー */
    private val longTasks = SparseArray<Runnable>()
    private val longFired = HashSet<KeyRect>()

    private var density = resources.displayMetrics.density
    private val inset get() = 2f * density
    private val corner get() = 6f * density
    /** 離すときの指のわずかなずれは、キーの上とみなす */
    private val slop = ViewConfiguration.get(context).scaledTouchSlop.toFloat()

    private val bgPaint = Paint().apply { color = Color.argb(0x40, 0, 0, 0) }
    private val keyPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(0x70, 0x30, 0x38, 0x48) }
    private val pressedPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(0xC0, 0x4A, 0x90, 0xE2) }
    private val lockedPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(0xA0, 0xE2, 0xA0, 0x4A) }
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 1f * density
        color = Color.argb(0x90, 0xFF, 0xFF, 0xFF)
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
    }

    /** キーを押したときに振動するか */
    var haptics = true

    /** メインキーボードのキーに PC-98 と同じ刻印 (最大 4 文字) を描くか。false なら今までどおり 1 文字 */
    var legends = true
        set(v) {
            if (field != v) { field = v; invalidate() }
        }

    private val dimText = Color.argb(0x80, 0xFF, 0xFF, 0xFF)

    init {
        isHapticFeedbackEnabled = true
    }

    /** 端末の表示サイズが変わったら、枠と文字の大きさを合わせ直す */
    fun updateDensity() {
        val d = resources.displayMetrics.density
        if (d == density) return
        density = d
        strokePaint.strokeWidth = 1f * d
        layoutKeys()
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        layoutKeys()
    }

    private fun layoutKeys() {
        val layout = pages[page]
        val total = layout.rows.sumOf { it.weight.toDouble() }.toFloat().takeIf { it > 0 } ?: return
        val unit = height / total
        var y = 0f
        val list = ArrayList<KeyRect>()
        for (row in layout.rows) {
            val h = row.weight * unit
            for (k in row.keys) {
                val l = k.x * width / 100f
                val r = (k.x + k.width) * width / 100f
                list.add(KeyRect(k, RectF(l + inset, y + inset, r - inset, y + h - inset)))
            }
            y += h
        }
        keyRects = list
        invalidate()
    }

    private fun hit(x: Float, y: Float): KeyRect? {
        // 隙間 (inset) をタッチしても隣のキーとして扱えるよう、少し広げて判定する
        return keyRects.firstOrNull {
            x >= it.rect.left - inset && x < it.rect.right + inset &&
                y >= it.rect.top - inset && y < it.rect.bottom + inset
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val i = e.actionIndex
                val kr = hit(e.getX(i), e.getY(i)) ?: return true
                val id = e.getPointerId(i)
                pointers.put(id, kr)
                when {
                    isLongPressKey(kr.key.code) -> startLongPress(id, kr)
                    kr.key.code != SoftKeyCodes.PAGE -> controller.press(kr.key.code)
                }
                if (haptics) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
                invalidate()
            }
            MotionEvent.ACTION_MOVE -> {
                // 長押しを待っているキーから指が外れたら取り消す
                for (i in 0 until e.pointerCount) {
                    val id = e.getPointerId(i)
                    val kr = pointers.get(id) ?: continue
                    if (longTasks.get(id) == null) continue
                    if (!contains(kr, e.getX(i), e.getY(i))) {
                        cancelLongPress(id)
                        pointers.remove(id)
                        invalidate()
                    }
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                val i = e.actionIndex
                val id = e.getPointerId(i)
                val kr = pointers.get(id) ?: return true
                pointers.remove(id)
                cancelLongPress(id)
                longFired.remove(kr)
                releaseKey(kr, cancelled = !contains(kr, e.getX(i), e.getY(i), slop))
            }
            MotionEvent.ACTION_CANCEL -> releaseAll()
        }
        // キーの無い場所も含めて消費し、下の画面 (マウス操作) へ漏らさない
        return true
    }

    private fun contains(kr: KeyRect, x: Float, y: Float, extra: Float = 0f): Boolean {
        val m = inset + extra
        return x >= kr.rect.left - m && x < kr.rect.right + m && y >= kr.rect.top - m && y < kr.rect.bottom + m
    }

    private fun isLongPressKey(code: Int) =
        code == SoftKeyCodes.STATE_SAVE || code == SoftKeyCodes.STATE_LOAD

    private fun startLongPress(id: Int, kr: KeyRect) {
        cancelLongPress(id)
        val task = Runnable {
            longTasks.remove(id)
            if (pointers.get(id) !== kr) return@Runnable
            longFired.add(kr)
            if (haptics) performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
            invalidate()
            controller.longPress(kr.key.code)
        }
        longTasks.put(id, task)
        postDelayed(task, LONG_PRESS_MS)
    }

    private fun cancelLongPress(id: Int) {
        longTasks.get(id)?.let { removeCallbacks(it) }
        longTasks.remove(id)
    }

    private fun releaseKey(kr: KeyRect, cancelled: Boolean) {
        if (isLongPressKey(kr.key.code)) {
            // 長押しのキーは押したときも離したときもエミュレータへは何も送らない
        } else if (kr.key.code == SoftKeyCodes.PAGE) {
            if (pages.size > 1 && !cancelled) {
                releaseAll()
                page = (page + 1) % pages.size
                layoutKeys()
            }
        } else {
            controller.release(kr.key.code, cancelled)
        }
        invalidate()
    }

    /** このビューで押されているキーをすべて離す (指が離れたわけではないので、画面の操作のキーは実行しない) */
    fun releaseAll() {
        for (i in 0 until pointers.size()) {
            val kr = pointers.valueAt(i)
            if (kr.key.code != SoftKeyCodes.PAGE && !isLongPressKey(kr.key.code)) {
                controller.release(kr.key.code, cancelled = true)
            }
        }
        for (i in 0 until longTasks.size()) removeCallbacks(longTasks.valueAt(i))
        longTasks.clear()
        longFired.clear()
        pointers.clear()
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), bgPaint)
        for (kr in keyRects) {
            val code = kr.key.code
            // ANDROID-KBD: 青 (押している) はこのパネルで指が触れているキーだけ。CAPS・カナを押すと全パネルが
            // 描き直されるので、パネルをまたいだ押下を見ると、反対側のパネルの同じキーが青のまま残っていた
            val paint = when {
                kr in longFired -> lockedPaint
                isHeldHere(kr) -> pressedPaint
                // ANDROID-KBD: メカニカル SHIFT・CTRL・GRPH の「押した」状態も、CAPS・カナのロック中と同じ色
                controller.isLocked(code) || controller.isMechanicalHeld(code) -> lockedPaint
                else -> keyPaint
            }
            canvas.drawRoundRect(kr.rect, corner, corner, paint)
            canvas.drawRoundRect(kr.rect, corner, corner, strokePaint)
            drawLabel(canvas, kr)
        }
    }

    private fun isHeldHere(kr: KeyRect): Boolean {
        for (i in 0 until pointers.size()) if (pointers.valueAt(i) === kr) return true
        return false
    }

    /**
     * ANDROID-KBD: 刻印を PC-98 と同じ位置に描く (左上 SHIFT・左下そのまま・右下カナ・右上カナ＋SHIFT)。
     * 英字のキーは左に大文字を大きく 1 文字。今の状態 (SHIFT・カナ) で入る文字だけを白の太字にし、ほかは半透明。
     * CTRL・GRPH を押している間は、どの文字も入らないので全部を半透明にする
     */
    private fun drawLegend(canvas: Canvas, r: RectF, lg: KeyTop.Legend) {
        val shift = controller.isModifierDown(KeyboardController.PC98_SHIFT)
        val kana = controller.isLocked(KeyboardController.PC98_KANA)
        val other = controller.isModifierDown(KeyboardController.PC98_CTRL) ||
            controller.isModifierDown(KeyboardController.PC98_GRPH)
        // 同じ文字になる位置は描かない (0 の SHIFT、カナ＋SHIFT がカナと同じキー)
        val ul = if (lg.isLetter) null else lg.shift?.takeIf { it != lg.normal }
        val ll = if (lg.isLetter) lg.shift else lg.normal
        val ur = lg.kanaShift?.takeIf { it != lg.kana }
        val active = when {
            other -> -1
            kana && shift -> if (ur != null) UR else LR
            kana -> LR
            shift -> if (ul != null) UL else LL
            else -> LL
        }
        val size = minOf(r.height(), r.width()) * 0.40f
        textPaint.textSize = size
        val off = -(textPaint.descent() + textPaint.ascent()) / 2f
        val xl = r.left + r.width() * 0.27f
        val xr = r.left + r.width() * 0.73f
        val yt = r.top + r.height() * 0.28f + off
        val yb = r.top + r.height() * 0.72f + off
        if (lg.isLetter) {
            // 英字は左半分の中ほどに大きく
            textPaint.textSize = minOf(r.height() * 0.55f, r.width() * 0.5f)
            val yc = r.centerY() - (textPaint.descent() + textPaint.ascent()) / 2f
            drawLegendText(canvas, ll, r.left + r.width() * 0.30f, yc, active == LL, false)
            textPaint.textSize = size
        } else {
            drawLegendText(canvas, ul, xl, yt, active == UL, false)
            drawLegendText(canvas, ll, xl, yb, active == LL, false)
        }
        drawLegendText(canvas, lg.kana, xr, yb, active == LR, false)
        drawLegendText(canvas, ur, xr, yt, active == UR, ur != null && KeyTop.isSmallKana(ur))
        textPaint.color = Color.WHITE
        textPaint.isFakeBoldText = false
    }

    /** [small] は小さいカナ: 75% に縮め、同じベースラインに置く (下に寄る) */
    private fun drawLegendText(canvas: Canvas, s: String?, x: Float, y: Float, bright: Boolean, small: Boolean) {
        s ?: return
        val size = textPaint.textSize
        if (small) textPaint.textSize = size * 0.75f
        textPaint.color = if (bright) Color.WHITE else dimText
        textPaint.isFakeBoldText = bright
        canvas.drawText(s, x, y, textPaint)
        textPaint.textSize = size
    }

    private fun drawLabel(canvas: Canvas, kr: KeyRect) {
        if (legends) KeyTop.of(SoftKeyCodes.toPc98(kr.key.code))?.let { drawLegend(canvas, kr.rect, it); return }
        val label = kr.key.label
        if (label.isEmpty()) return
        val r = kr.rect
        var size = minOf(r.height() * 0.45f, 22f * density)
        textPaint.textSize = size
        val w = textPaint.measureText(label)
        if (w > r.width() * 0.9f) {
            size *= r.width() * 0.9f / w
            textPaint.textSize = size
        }
        val baseline = r.centerY() - (textPaint.descent() + textPaint.ascent()) / 2f
        canvas.drawText(label, r.centerX(), baseline, textPaint)
    }

    companion object {
        /** クイックセーブ・ロードを実行するまで押し続ける時間 */
        const val LONG_PRESS_MS = 500L

        // 刻印の位置 (左上・左下・右下・右上)
        private const val UL = 0
        private const val LL = 1
        private const val LR = 2
        private const val UR = 3
    }
}
