package jp.sawada.np2android

import android.app.AlertDialog
import android.content.Context
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.SeekBar
import android.widget.Switch
import android.widget.TextView

/** アプリ側 (Kotlin) の設定。エミュレータ本体の設定は np2.cfg (内蔵メニュー) 側にある */
class Settings(context: Context) {

    private val prefs = context.getSharedPreferences("ui", Context.MODE_PRIVATE)

    /** タッチパッド操作の移動倍率 */
    var mouseSpeed: Float
        get() = prefs.getFloat("mouse_speed", 1.0f)
        set(v) = prefs.edit().putFloat("mouse_speed", v).apply()

    /** フルキーボードの高さ (画面の高さに対する割合) */
    var keyboardHeight: Float
        get() = prefs.getFloat("keyboard_height", 0.5f)
        set(v) = prefs.edit().putFloat("keyboard_height", v).apply()

    /** ソフトキーの不透明度 */
    var keyOpacity: Float
        get() = prefs.getFloat("key_opacity", 1.0f)
        set(v) = prefs.edit().putFloat("key_opacity", v).apply()

    var haptics: Boolean
        get() = prefs.getBoolean("haptics", true)
        set(v) = prefs.edit().putBoolean("haptics", v).apply()

    /** キートップの刻印: true = PC-98 と同じ (最大 4 文字。既定)、false = 1 文字 (a28 までの表示) */
    var keyLegends: Boolean
        get() = prefs.getBoolean("key_legends", true)
        set(v) = prefs.edit().putBoolean("key_legends", v).apply()

    var showKeyboard: Boolean
        get() = prefs.getBoolean("show_keyboard", false)
        set(v) = prefs.edit().putBoolean("show_keyboard", v).apply()

    var showSide: Boolean
        get() = prefs.getBoolean("show_side", true)
        set(v) = prefs.edit().putBoolean("show_side", v).apply()

    /** 画面の向き: [ORIENTATION_AUTO] / [ORIENTATION_LANDSCAPE] / [ORIENTATION_PORTRAIT] */
    var orientation: Int
        get() = prefs.getInt("orientation", ORIENTATION_AUTO)
        set(v) = prefs.edit().putInt("orientation", v).apply()

    /**
     * ホストドライブ (作業フォルダの HOSTDRV/ を DOS から使う)。設定の正はここで、np2.cfg には保存しない。
     * 変えたら [applyHostDrv] でエミュレータに渡す
     */
    var hostDrv: Boolean
        get() = prefs.getBoolean("hostdrv", false)
        set(v) = prefs.edit().putBoolean("hostdrv", v).apply()

    var hostDrvWrite: Boolean
        get() = prefs.getBoolean("hostdrv_write", false)
        set(v) = prefs.edit().putBoolean("hostdrv_write", v).apply()

    /**
     * Windows NT/2000 用のホストドライブ (NP21/W の hostdrvnt.c。ゲストに専用のドライバを入れて使う) にも応える。
     * 既定はオフ。オフならポートを付けないので a17 までと同じ。効くのはゲストのリセットから
     */
    var hostDrvNt: Boolean
        get() = prefs.getBoolean("hostdrv_nt", false)
        set(v) = prefs.edit().putBoolean("hostdrv_nt", v).apply()

    /**
     * 削除・名前の変更を許可 (NP21/W の権限の 4)。効くのは Windows NT 用だけ (xnp2 の DOS 版 hostdrv は
     * 削除・名前の変更に対応していない)。名前の変更には書き込みの権限も要るので、書き込みを許可していなければ渡さない
     */
    var hostDrvDelete: Boolean
        get() = prefs.getBoolean("hostdrv_delete", false)
        set(v) = prefs.edit().putBoolean("hostdrv_delete", v).apply()

    /** ホストドライブの設定をエミュレータに渡す。起動時はエミュレータスレッドが動き出す前 (onCreate) に呼ぶ */
    fun applyHostDrv() = Np2Native.setHostDrv(hostDrv, hostDrvWrite, hostDrvWrite && hostDrvDelete, hostDrvNt)

    /**
     * I/O ポートを 16 ビットで見分ける (PC-9821。NP21/W の SYSIOMSK=ff00 と同じ)。オフにすると古い PC-98 と同じく
     * 本体の機器が上位バイトを無視する。設定の正はここで、np2.cfg には保存しない。
     * 変えたら [applySysIoMask] でエミュレータに渡す (効くのはゲストのリセットから)
     */
    var ioPort16: Boolean
        get() = prefs.getBoolean("io_port16", true)
        set(v) = prefs.edit().putBoolean("io_port16", v).apply()

    /** I/O ポートの見分け方をエミュレータに渡す。起動時はエミュレータスレッドが動き出す前 (onCreate) に呼ぶ */
    fun applySysIoMask() = Np2Native.setSysIoMask(ioPort16)

    /**
     * ダブルタップ＆ドラッグ。オンなら 1 回のタップのクリックを 300ms 待ってから送る。
     * オフなら待たずに送る。設定の正はここで、np2.cfg には保存しない
     */
    var tapDrag: Boolean
        get() = prefs.getBoolean("tap_drag", true)
        set(v) = prefs.edit().putBoolean("tap_drag", v).apply()

    /** 「ファイル管理」の注意書きを表示済みか */
    var fileManagerNoticeShown: Boolean
        get() = prefs.getBoolean("file_manager_notice_shown", false)
        set(v) = prefs.edit().putBoolean("file_manager_notice_shown", v).apply()

    /**
     * font.tmp を作った仕組みの版 ([FontGlyphs.VERSION])。字の形を渡せたときだけ記録する。
     * 0 は記録なし (a22 までは英数字だけの font.tmp を作っていた)
     */
    var fontTmpVersion: Int
        get() = prefs.getInt("font_tmp_version", 0)
        set(v) = prefs.edit().putInt("font_tmp_version", v).apply()

    /**
     * font.tmp の字の形を渡した時刻 (System.currentTimeMillis)。font.tmp の更新時刻と比べて、
     * このアプリが作ったものかを見分ける (版 2 から。0 は記録なし)
     */
    var fontTmpMadeAt: Long
        get() = prefs.getLong("font_tmp_made_at", 0L)
        set(v) = prefs.edit().putLong("font_tmp_made_at", v).apply()

    companion object {
        const val ORIENTATION_AUTO = 0
        const val ORIENTATION_LANDSCAPE = 1
        const val ORIENTATION_PORTRAIT = 2
    }
}

/** 設定ダイアログ。値は変更した瞬間に [onChanged] で反映される */
object SettingsDialog {

    /** keymap ファイル (.key) の読み込み・解除 (SAF を使うので Activity が担当) */
    interface KeymapHost {
        fun keymapStatus(): String
        fun importKeymap()
        fun clearKeymap()
    }

    fun show(context: Context, settings: Settings, keymap: KeymapHost, onChanged: () -> Unit) {
        val dp = context.resources.displayMetrics.density
        val pad = (20 * dp).toInt()
        val root = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, 0)
        }

        fun slider(title: String, min: Float, max: Float, step: Float, value: Float,
                   format: (Float) -> String, set: (Float) -> Unit) {
            val label = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            }
            val steps = ((max - min) / step).toInt()
            fun update(v: Float) { label.text = "$title: ${format(v)}" }
            update(value)
            root.addView(label)
            root.addView(SeekBar(context).apply {
                this.max = steps
                progress = ((value - min) / step).toInt().coerceIn(0, steps)
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(s: SeekBar, p: Int, fromUser: Boolean) {
                        val v = min + p * step
                        update(v)
                        if (fromUser) { set(v); onChanged() }
                    }
                    override fun onStartTrackingTouch(s: SeekBar) {}
                    override fun onStopTrackingTouch(s: SeekBar) {}
                })
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { bottomMargin = (12 * dp).toInt() })
        }

        fun switch(title: String, value: Boolean, set: (Boolean) -> Unit) {
            root.addView(Switch(context).apply {
                text = title
                isChecked = value
                gravity = Gravity.CENTER_VERTICAL
                setOnCheckedChangeListener { _, b -> set(b); onChanged() }
            })
        }

        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            text = "画面の向き"
        })
        root.addView(RadioGroup(context).apply {
            orientation = RadioGroup.HORIZONTAL
            val labels = listOf(
                Settings.ORIENTATION_AUTO to "自動",
                Settings.ORIENTATION_LANDSCAPE to "横",
                Settings.ORIENTATION_PORTRAIT to "縦",
            )
            for ((value, label) in labels) {
                addView(RadioButton(context).apply {
                    id = View.generateViewId()
                    text = label
                    isChecked = settings.orientation == value
                    setOnClickListener { settings.orientation = value; onChanged() }
                })
            }
        }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { bottomMargin = (12 * dp).toInt() })

        slider("マウスの速さ", 0.25f, 3.0f, 0.25f, settings.mouseSpeed,
            { "×%.2f".format(it) }) { settings.mouseSpeed = it }
        slider("フルキーボードの高さ (横画面)", 0.3f, 0.7f, 0.05f, settings.keyboardHeight,
            { "${(it * 100).toInt()}%" }) { settings.keyboardHeight = it }
        slider("ソフトキーの不透明度", 0.2f, 1.0f, 0.1f, settings.keyOpacity,
            { "${(it * 100).toInt()}%" }) { settings.keyOpacity = it }
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            text = context.getString(R.string.key_legends)
        })
        root.addView(RadioGroup(context).apply {
            orientation = RadioGroup.HORIZONTAL
            for ((value, label) in listOf(true to R.string.key_legends_pc98, false to R.string.key_legends_single)) {
                addView(RadioButton(context).apply {
                    id = View.generateViewId()
                    text = context.getString(label)
                    isChecked = settings.keyLegends == value
                    setOnClickListener { settings.keyLegends = value; onChanged() }
                })
            }
        }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { bottomMargin = (12 * dp).toInt() })
        switch("右の余白にキーを表示 (横画面)", settings.showSide) { settings.showSide = it }
        switch("キーを押したときに振動", settings.haptics) { settings.haptics = it }
        switch(context.getString(R.string.tap_drag), settings.tapDrag) { settings.tapDrag = it }
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            text = context.getString(R.string.tap_drag_note)
        })

        // ---- 拡張メモリ・CPU 倍率 (np2.cfg。内蔵メニューと同じ値。効くのはリセットから) -----
        val machine = Np2Native.machineCfg()
        var extMem = machine?.extMem ?: 0
        var multiple = machine?.multiple ?: 1
        if (machine != null) {
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                text = context.getString(R.string.machine_title)
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = (16 * dp).toInt() })
            val pending = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            fun updatePending() {
                val parts = mutableListOf<String>()
                if (extMem != machine.runningExtMem) {
                    parts += context.getString(R.string.machine_extmem_value, machine.runningExtMem)
                }
                if (multiple != machine.runningMultiple) {
                    parts += context.getString(R.string.machine_clock_value,
                        machine.runningMultiple, mhz(machine.baseClock, machine.runningMultiple))
                }
                pending.text = if (parts.isEmpty()) "" else context.getString(R.string.machine_pending, parts.joinToString("・"))
                pending.visibility = if (parts.isEmpty()) View.GONE else View.VISIBLE
            }
            fun intSlider(title: String, min: Int, max: Int, value: Int, format: (Int) -> String, commit: (Int) -> Unit) {
                val label = TextView(context).apply {
                    setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                }
                fun update(v: Int) { label.text = "$title: ${format(v)}" }
                update(value)
                root.addView(label)
                root.addView(SeekBar(context).apply {
                    this.max = max - min
                    progress = (value - min).coerceIn(0, max - min)
                    setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                        var tracking = false
                        override fun onProgressChanged(s: SeekBar, p: Int, fromUser: Boolean) {
                            update(min + p)
                            // 指で動かしている間は保存せず、離したときに np2.cfg に書く (キーで動かしたときはすぐ)
                            if (fromUser && !tracking) commit(min + p)
                        }
                        override fun onStartTrackingTouch(s: SeekBar) { tracking = true }
                        override fun onStopTrackingTouch(s: SeekBar) { tracking = false; commit(min + s.progress) }
                    })
                }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                    .apply { bottomMargin = (4 * dp).toInt() })
            }
            intSlider(context.getString(R.string.machine_extmem), 0, machine.maxExtMem, extMem,
                { context.getString(R.string.machine_extmem_value, it) }) {
                extMem = it
                Np2Native.setMachineCfg(extMem, multiple)
                updatePending()
            }
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.machine_extmem_note)
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { bottomMargin = (12 * dp).toInt() })
            intSlider(context.getString(R.string.machine_clock), 1, machine.maxMultiple, multiple,
                { context.getString(R.string.machine_clock_value, it, mhz(machine.baseClock, it)) }) {
                multiple = it
                Np2Native.setMachineCfg(extMem, multiple)
                updatePending()
            }
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.machine_clock_note)
            })
            updatePending()
            root.addView(pending)
        }

        // ---- ホストドライブ ----
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            text = context.getString(R.string.hostdrv_title)
        }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { topMargin = (16 * dp).toInt() })
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            text = context.getString(R.string.hostdrv_note)
        })
        // 削除・名前の変更 (Windows NT 用だけに効く)。書き込みを許可しているときだけ選べ、オンにするときは確かめる
        val hdDelete = Switch(context).apply {
            text = context.getString(R.string.hostdrv_delete)
            isChecked = settings.hostDrvDelete
            isEnabled = settings.hostDrv && settings.hostDrvWrite
            gravity = Gravity.CENTER_VERTICAL
            setOnCheckedChangeListener { sw, b ->
                if (!b) {
                    settings.hostDrvDelete = false
                    settings.applyHostDrv()
                    return@setOnCheckedChangeListener
                }
                if (settings.hostDrvDelete) return@setOnCheckedChangeListener
                android.app.AlertDialog.Builder(context, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                    .setTitle(R.string.hostdrv_delete)
                    .setMessage(R.string.hostdrv_delete_confirm)
                    .setPositiveButton(R.string.hostdrv_delete_allow) { _, _ ->
                        settings.hostDrvDelete = true
                        settings.applyHostDrv()
                    }
                    .setNegativeButton(R.string.cancel) { _, _ -> sw.isChecked = false }
                    .setOnCancelListener { sw.isChecked = false }
                    .show()
            }
        }
        val hdWrite = Switch(context).apply {
            text = context.getString(R.string.hostdrv_write)
            isChecked = settings.hostDrvWrite
            isEnabled = settings.hostDrv
            gravity = Gravity.CENTER_VERTICAL
            setOnCheckedChangeListener { _, b ->
                settings.hostDrvWrite = b
                settings.applyHostDrv()
                hdDelete.isEnabled = b
            }
        }
        val hdNt = Switch(context).apply {
            text = context.getString(R.string.hostdrv_nt)
            isChecked = settings.hostDrvNt
            isEnabled = settings.hostDrv
            gravity = Gravity.CENTER_VERTICAL
            setOnCheckedChangeListener { _, b -> settings.hostDrvNt = b; settings.applyHostDrv() }
        }
        root.addView(Switch(context).apply {
            text = context.getString(R.string.hostdrv_enable)
            isChecked = settings.hostDrv
            gravity = Gravity.CENTER_VERTICAL
            setOnCheckedChangeListener { _, b ->
                settings.hostDrv = b
                settings.applyHostDrv()
                hdWrite.isEnabled = b
                hdDelete.isEnabled = b && settings.hostDrvWrite
                hdNt.isEnabled = b
            }
        })
        root.addView(hdWrite)
        root.addView(hdNt)
        root.addView(hdDelete)
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            text = context.getString(R.string.hostdrv_nt_note)
        })

        // ---- I/O ポート ----
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            text = context.getString(R.string.io_port16_title)
        }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { topMargin = (16 * dp).toInt() })
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            text = context.getString(R.string.io_port16_note)
        })
        root.addView(Switch(context).apply {
            text = context.getString(R.string.io_port16)
            isChecked = settings.ioPort16
            gravity = Gravity.CENTER_VERTICAL
            setOnCheckedChangeListener { _, b -> settings.ioPort16 = b; settings.applySysIoMask() }
        })

        // ---- 物理キーの割り当て (旧版の keymap ファイル) ----
        val status = TextView(context)
        fun updateStatus() { status.text = "物理キーの割り当て: ${keymap.keymapStatus()}" }
        updateStatus()
        root.addView(status, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { topMargin = (16 * dp).toInt() })

        lateinit var dialog: AlertDialog
        root.addView(LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(android.widget.Button(context).apply {
                text = "keymap ファイルを読み込む…"
                isAllCaps = false
                setOnClickListener { dialog.dismiss(); keymap.importKeymap() }
            })
            addView(android.widget.Button(context).apply {
                text = "標準に戻す"
                isAllCaps = false
                setOnClickListener { keymap.clearKeymap(); updateStatus() }
            })
        })

        dialog = AlertDialog.Builder(context, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("設定")
            .setView(android.widget.ScrollView(context).apply { addView(root) })
            .setPositiveButton("閉じる", null)
            .show()
        // 拡張メモリ・CPU 倍率を変えて、今動いている値と違うなら、リセットするかを聞く (勝手にはリセットしない)
        if (machine != null) {
            dialog.setOnDismissListener {
                val changed = (extMem != machine.extMem) || (multiple != machine.multiple)
                val differs = (extMem != machine.runningExtMem) || (multiple != machine.runningMultiple)
                if (changed && differs) {
                    AlertDialog.Builder(context, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                        .setTitle(R.string.machine_title)
                        .setMessage(R.string.machine_reset_ask)
                        .setPositiveButton(R.string.machine_reset_now) { _, _ -> Np2Native.reset() }
                        .setNegativeButton(R.string.machine_reset_later, null)
                        .show()
                }
            }
        }
    }

    /** CPU 倍率のときのクロック (MHz、小数 1 桁) */
    private fun mhz(baseClock: Int, multiple: Int): String = "%.1f".format(baseClock.toLong() * multiple / 1_000_000.0)
}
