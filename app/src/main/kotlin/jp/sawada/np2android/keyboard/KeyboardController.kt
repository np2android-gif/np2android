package jp.sawada.np2android.keyboard

import android.os.Handler
import android.os.Looper
import jp.sawada.np2android.Np2Menu
import jp.sawada.np2android.Np2Native

/**
 * ソフトキー (複数の [SoftKeyboardView]) の押下状態をまとめて管理する。
 *
 * - 同じコードが複数の指・複数のパネルで押されても、エミュレータへは 1 回の押下/解放だけ送る
 * - 0x70 未満のキーは押し続けるとリピートする (PC-98 のキーボードと同様)
 * - CAPS / カナ はロック式キーなので、表示用にロック状態を保持する
 *
 * UI スレッドからのみ呼ぶこと。
 */
class KeyboardController(private val actions: Actions) {

    /** エミュレータ以外の操作 (表示切替など) は Activity に任せる */
    interface Actions {
        fun openMenu()
        fun toggleKeyboard()
        fun toggleSide()
        fun onLockStateChanged()
    }

    private val handler = Handler(Looper.getMainLooper())
    private val pressCount = HashMap<Int, Int>()
    private val locked = HashSet<Int>()
    private var repeatPc98 = -1

    private val repeatTask = object : Runnable {
        override fun run() {
            if (repeatPc98 >= 0) {
                Np2Native.keyDown(repeatPc98)
                handler.postDelayed(this, REPEAT_INTERVAL_MS)
            }
        }
    }

    /**
     * ANDROID-KBD: エミュレータから受け取った SHIFT・CTRL・GRPH の状態 (Np2Native.getLockState と同じ形。
     * bit2〜4 = メカニカルが有効、bit5〜7 = 押されている。並びは SHIFT・CTRL・GRPH)
     */
    private var keyState = 0

    fun isLocked(code: Int) = SoftKeyCodes.toPc98(code) in locked

    /** メカニカル SHIFT・CTRL・GRPH が有効で、「押した」状態か (CAPS・カナのロック中と同じ色にする) */
    fun isMechanicalHeld(code: Int): Boolean {
        val i = MODIFIERS.indexOf(SoftKeyCodes.toPc98(code))
        return i >= 0 && keyState and (0x04 shl i) != 0 && keyState and (0x20 shl i) != 0
    }

    /**
     * SHIFT (CTRL・GRPH) が押されているか。ソフトキーで押している間 (エミュレータからの知らせを待たずにすぐ)、
     * メカニカルの「押した」状態、外付けキーボードで押している間のどれでも true
     */
    fun isModifierDown(pc98: Int): Boolean {
        val i = MODIFIERS.indexOf(pc98)
        return (pressCount[pc98] ?: 0) > 0 || (i >= 0 && keyState and (0x20 shl i) != 0)
    }

    /** エミュレータから SHIFT・CTRL・GRPH の状態が変わったと知らせが来た (CAPS・カナの表示はそのまま) */
    fun onKeyState(state: Int) {
        keyState = state and 0xFC
        actions.onLockStateChanged()
    }

    fun press(code: Int) {
        val n = (pressCount[code] ?: 0) + 1
        pressCount[code] = n
        if (n > 1) return
        // 刻印の明るい文字を、エミュレータからの知らせを待たずに全パネルで変える
        if (code in MODIFIERS) actions.onLockStateChanged()

        val pc98 = SoftKeyCodes.toPc98(code)
        when {
            isLockKey(pc98) -> toggleLock(pc98)
            pc98 >= 0 -> {
                Np2Native.keyDown(pc98)
                if (pc98 < 0x70) startRepeat(pc98)
            }
            code == SoftKeyCodes.MOUSE_LEFT -> Np2Native.mouseButton(Np2Native.MOUSE_LEFT, true)
            code == SoftKeyCodes.MOUSE_RIGHT -> Np2Native.mouseButton(Np2Native.MOUSE_RIGHT, true)
        }
    }

    /** [cancelled] = true なら、指をキーの外へずらしたか、タッチが取り消された。画面の操作 (MENU など) を実行しない */
    fun release(code: Int, cancelled: Boolean = false) {
        val n = (pressCount[code] ?: 0) - 1
        if (n > 0) {
            pressCount[code] = n
            return
        }
        pressCount.remove(code)
        if (code in MODIFIERS) actions.onLockStateChanged()

        val pc98 = SoftKeyCodes.toPc98(code)
        when {
            isLockKey(pc98) -> {}  // ロック式キーは離しても何も送らない (次に押したときに解除)
            pc98 >= 0 -> {
                if (pc98 == repeatPc98) stopRepeat()
                Np2Native.keyUp(pc98)
            }
            code == SoftKeyCodes.MOUSE_LEFT -> Np2Native.mouseButton(Np2Native.MOUSE_LEFT, false)
            code == SoftKeyCodes.MOUSE_RIGHT -> Np2Native.mouseButton(Np2Native.MOUSE_RIGHT, false)
            // 以下はキーの上で離したときだけ実行 (押した指をずらせばキャンセルできる)
            cancelled -> {}
            code == SoftKeyCodes.MENU -> actions.openMenu()
            code == SoftKeyCodes.TOGGLE_KEYBOARD -> actions.toggleKeyboard()
            code == SoftKeyCodes.TOGGLE_SIDE -> actions.toggleSide()
        }
    }

    /**
     * ANDROID-KBD: クイックセーブ・ロードは長押し (SoftKeyboardView が押し続けた時間を数え、達したら呼ぶ)。
     * press・release では何もしない。
     */
    fun longPress(code: Int) {
        when (code) {
            SoftKeyCodes.STATE_SAVE -> Np2Native.saveState(Np2Menu.QUICK_SLOT)
            // ディスクがセーブ時と違うときは Np2Menu のリスナーが確認ダイアログを出す
            SoftKeyCodes.STATE_LOAD -> Np2Native.loadState(Np2Menu.QUICK_SLOT, false)
        }
    }

    /** 画面から指が離れた扱いにする (onPause・パネル非表示時など) */
    fun releaseAll() {
        stopRepeat()
        for (code in pressCount.keys.toList()) {
            val pc98 = SoftKeyCodes.toPc98(code)
            when {
                isLockKey(pc98) -> {}  // ロックは指を離しても保つ
                pc98 >= 0 -> Np2Native.keyUp(pc98)
                code == SoftKeyCodes.MOUSE_LEFT -> Np2Native.mouseButton(Np2Native.MOUSE_LEFT, false)
                code == SoftKeyCodes.MOUSE_RIGHT -> Np2Native.mouseButton(Np2Native.MOUSE_RIGHT, false)
            }
        }
        pressCount.clear()
        actions.onLockStateChanged()
    }

    /**
     * CAPS / カナのロックを切り替える。実機のこの 2 つはメカニカルロック式で、ロック中はキーが
     * 押し下げられたままになる。そのためロックしたら押下だけ、解除したら解放だけを送る
     * (押下と解放を続けて送ると、ロックがすぐに外れて効かない)。物理キーボードからも呼ぶ。
     */
    fun toggleLock(pc98: Int) {
        if (locked.remove(pc98)) {
            Np2Native.keyUp(pc98)
        } else {
            locked.add(pc98)
            Np2Native.keyDown(pc98)
        }
        actions.onLockStateChanged()
    }

    /**
     * CAPS / カナ (と SHIFT・CTRL・GRPH) の表示をエミュレータの状態に合わせる。ステートのロード
     * (起動時のレジュームを含む) でエミュレータ側のロック状態が変わるので、そのあとに呼ぶ。
     */
    fun syncLocks() {
        val state = Np2Native.getLockState()
        locked.clear()
        if (state and 1 != 0) locked.add(PC98_CAPS)
        if (state and 2 != 0) locked.add(PC98_KANA)
        keyState = state and 0xFC
        actions.onLockStateChanged()
    }

    private fun startRepeat(pc98: Int) {
        stopRepeat()
        repeatPc98 = pc98
        handler.postDelayed(repeatTask, REPEAT_DELAY_MS)
    }

    private fun stopRepeat() {
        repeatPc98 = -1
        handler.removeCallbacks(repeatTask)
    }

    companion object {
        const val PC98_CAPS = 0x71
        const val PC98_KANA = 0x72
        const val PC98_SHIFT = 0x70
        const val PC98_GRPH = 0x73
        const val PC98_CTRL = 0x74
        /** getLockState のビットの並び (SHIFT・CTRL・GRPH)。ソフトキーのコードも PC-98 のコードと同じ */
        private val MODIFIERS = intArrayOf(PC98_SHIFT, PC98_CTRL, PC98_GRPH)

        fun isLockKey(pc98: Int) = pc98 == PC98_CAPS || pc98 == PC98_KANA
        private const val REPEAT_DELAY_MS = 500L
        private const val REPEAT_INTERVAL_MS = 60L
    }
}
