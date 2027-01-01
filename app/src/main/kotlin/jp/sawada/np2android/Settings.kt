package jp.sawada.np2android

import android.app.AlertDialog
import android.content.Context
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.SeekBar
import android.widget.Switch
import android.widget.TextView
import kotlin.math.roundToInt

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
     * 既定はオフ。オフならポートを付けないので a17 までと同じ。ゲストのリセットで反映される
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
     * 変えたら [applySysIoMask] でエミュレータに渡す (ゲストのリセットで反映される)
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
            // 小数の誤差で 1 つ少なくならないよう、切り捨てずに四捨五入する
            val steps = ((max - min) / step).roundToInt()
            fun update(v: Float) { label.text = "$title: ${format(v)}" }
            update(value)
            root.addView(label)
            root.addView(SeekBar(context).apply {
                this.max = steps
                progress = ((value - min) / step).roundToInt().coerceIn(0, steps)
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
            text = context.getString(R.string.orientation_title)
        })
        root.addView(WrapRadioGroup(context).apply {
            val labels = listOf(
                Settings.ORIENTATION_AUTO to R.string.orientation_auto,
                Settings.ORIENTATION_LANDSCAPE to R.string.orientation_landscape,
                Settings.ORIENTATION_PORTRAIT to R.string.orientation_portrait,
            )
            for ((value, label) in labels) {
                addView(RadioButton(context).apply {
                    id = View.generateViewId()
                    text = context.getString(label)
                    isChecked = settings.orientation == value
                    setOnClickListener { settings.orientation = value; onChanged() }
                })
            }
        }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { bottomMargin = (12 * dp).toInt() })

        slider(context.getString(R.string.mouse_speed), 0.25f, 3.0f, 0.25f, settings.mouseSpeed,
            { "×%.2f".format(it) }) { settings.mouseSpeed = it }
        slider(context.getString(R.string.keyboard_height), 0.3f, 0.7f, 0.05f, settings.keyboardHeight,
            { "${(it * 100).roundToInt()}%" }) { settings.keyboardHeight = it }
        slider(context.getString(R.string.key_opacity), 0.2f, 1.0f, 0.1f, settings.keyOpacity,
            { "${(it * 100).roundToInt()}%" }) { settings.keyOpacity = it }
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            text = context.getString(R.string.key_legends)
        })
        root.addView(WrapRadioGroup(context).apply {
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
        switch(context.getString(R.string.show_side_keys), settings.showSide) { settings.showSide = it }
        switch(context.getString(R.string.key_haptics), settings.haptics) { settings.haptics = it }
        switch(context.getString(R.string.tap_drag), settings.tapDrag) { settings.tapDrag = it }
        root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            text = context.getString(R.string.tap_drag_note)
        })

        // ---- 拡張メモリ・CPU 倍率 (np2.cfg。内蔵メニューと同じ値。リセットで反映される) -----
        val machine = Np2Native.machineCfg()
        var extMem = machine?.extMem ?: 0
        var multiple = machine?.multiple ?: 1
        val cpu = Np2Native.cpuCfg()?.takeIf { it.supported }
        var i586 = cpu?.i586 ?: false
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
                if (cpu != null && i586 != cpu.running586) {
                    parts += context.getString(if (cpu.running586) R.string.cpu_586 else R.string.cpu_486)
                }
                pending.text = if (parts.isEmpty()) "" else context.getString(R.string.machine_pending, parts.joinToString(context.getString(R.string.list_separator)))
                pending.visibility = if (parts.isEmpty()) View.GONE else View.VISIBLE
            }
            // 上限が大きいので、1 刻みでなく、選べる値を並べて順番 (index) で選ぶ
            fun intSlider(title: String, values: List<Int>, value: Int, format: (Int) -> String, commit: (Int) -> Unit) {
                val label = TextView(context).apply {
                    setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                }
                fun update(v: Int) { label.text = "$title: ${format(v)}" }
                update(value)
                root.addView(label)
                root.addView(SeekBar(context).apply {
                    this.max = values.lastIndex
                    progress = values.indexOf(value).coerceAtLeast(0)
                    setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                        var tracking = false
                        override fun onProgressChanged(s: SeekBar, p: Int, fromUser: Boolean) {
                            update(values[p])
                            // 指で動かしている間は保存せず、離したときに np2.cfg に書く (キーで動かしたときはすぐ)
                            if (fromUser && !tracking) commit(values[p])
                        }
                        override fun onStartTrackingTouch(s: SeekBar) { tracking = true }
                        override fun onStopTrackingTouch(s: SeekBar) { tracking = false; commit(values[s.progress]) }
                    })
                }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                    .apply { bottomMargin = (4 * dp).toInt() })
            }
            intSlider(context.getString(R.string.machine_extmem), extMemSteps(machine.maxExtMem, extMem), extMem,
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
            intSlider(context.getString(R.string.machine_clock), multipleSteps(machine.maxMultiple, multiple), multiple,
                { context.getString(R.string.machine_clock_value, it, mhz(machine.baseClock, it)) }) {
                multiple = it
                Np2Native.setMachineCfg(extMem, multiple)
                updatePending()
            }
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.machine_clock_note)
            })
            if (cpu != null) {
                root.addView(Switch(context).apply {
                    text = context.getString(R.string.cpu_586_switch)
                    isChecked = i586
                    gravity = Gravity.CENTER_VERTICAL
                    setOnCheckedChangeListener { _, b ->
                        i586 = b
                        Np2Native.setCpuCfg(b)
                        updatePending()
                    }
                }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                    .apply { topMargin = (12 * dp).toInt() })
                root.addView(TextView(context).apply {
                    setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                    text = context.getString(R.string.cpu_586_note)
                })
            }
            updatePending()
            root.addView(pending)
        }

        // ---- 音 (np2.cfg。内蔵メニューと同じ値。ボード・ボードの設定・遅れはリセットで、音量はすぐ反映される) -----
        val sound = Np2Native.soundCfg()
        val soundEdit = sound?.let { SoundEdit(it.board, it.opt86, it.opt26, it.delayMs) }
        if (sound != null && soundEdit != null) {
            SoundSection(context, root, dp, sound, soundEdit).build()
        }

        // ---- 画面 (np2.cfg の USEGD5430・GD5430TYPE・USE98PCI。リセットで反映される) -----
        val screen = Np2Native.screenCfg()?.takeIf { it.supported }
        var wab = screen?.wab ?: Np2Native.WAB_OFF
        var pci = screen?.pci ?: false
        // CL-GD5446 を選んでいる間は、保存した値 (pci) に関係なく PCI バスがオンになる
        fun pciOn(w: Int, p: Boolean) = p || w == Np2Native.WAB_GD5446
        if (screen != null) {
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                text = context.getString(R.string.screen_title)
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = (16 * dp).toInt() })
            val pending = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            val pciNote = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.screen_wab_pci_note)
            }
            val pciSwitch = Switch(context).apply {
                text = context.getString(R.string.screen_pci)
                gravity = Gravity.CENTER_VERTICAL
            }
            val choices = listOf(
                Np2Native.WAB_OFF to R.string.screen_wab_off,
                Np2Native.WAB_GD5430 to R.string.screen_wab_gd5430,
                Np2Native.WAB_GD5446 to R.string.screen_wab_gd5446,
            )
            fun updatePending() {
                val differs = wab != screen.runningWab || pciOn(wab, pci) != screen.runningPci
                pending.text = if (!differs) "" else context.getString(R.string.machine_pending, context.getString(
                    if (screen.runningPci) R.string.screen_running_pci_on else R.string.screen_running_pci_off,
                    context.getString(choices.first { it.first == screen.runningWab }.second)))
                pending.visibility = if (differs) View.VISIBLE else View.GONE
                pciNote.visibility = if (wab == Np2Native.WAB_GD5446) View.VISIBLE else View.GONE
            }
            fun showPci() {
                pciSwitch.isChecked = pciOn(wab, pci)
                pciSwitch.isEnabled = wab != Np2Native.WAB_GD5446
            }
            root.addView(TextView(context).apply {
                text = context.getString(R.string.screen_wab)
            })
            root.addView(WrapRadioGroup(context).apply {
                for ((value, label) in choices) {
                    addView(RadioButton(context).apply {
                        id = View.generateViewId()
                        text = context.getString(label)
                        isChecked = wab == value
                        setOnClickListener {
                            wab = value
                            Np2Native.setScreenCfg(wab, pci)
                            showPci()
                            updatePending()
                        }
                    })
                }
            })
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.screen_wab_note)
            })
            root.addView(pciNote)
            showPci()
            pciSwitch.setOnCheckedChangeListener { _, b ->
                // CL-GD5446 を選んで表示だけオンになったとき (と、そこから戻したとき) は、保存した値を変えない
                if (b != pciOn(wab, pci)) {
                    pci = b
                    Np2Native.setScreenCfg(wab, pci)
                    updatePending()
                }
            }
            root.addView(pciSwitch)
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.screen_pci_note)
            })
            updatePending()
            root.addView(pending)
        }

        // ---- CD-ROM の位置 (np2.cfg の CD_PSLAVE。リセットで反映される) ----- ANDROID-CDPOS
        val cdPos = Np2Native.cdPosCfg()
        var cdSlave = cdPos?.primarySlave ?: false
        // リセットした後の位置が、今と違うか (HDD2 を選んでいる間は移らない)
        fun cdDiffers(c: Np2Native.CdPosCfg) = (cdSlave && !c.hdd2) != c.runningPrimarySlave
        if (cdPos != null) {
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                text = context.getString(R.string.cdpos_title)
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = (16 * dp).toInt() })
            val pending = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            fun updatePending() {
                pending.text = when {
                    cdSlave && cdPos.hdd2 -> context.getString(R.string.cdpos_hdd2)
                    cdDiffers(cdPos) -> context.getString(R.string.machine_pending, context.getString(
                        if (cdPos.runningPrimarySlave) R.string.cdpos_primary else R.string.cdpos_secondary))
                    else -> ""
                }
                pending.visibility = if (pending.text.isEmpty()) View.GONE else View.VISIBLE
            }
            root.addView(Switch(context).apply {
                text = context.getString(R.string.cdpos_switch)
                isChecked = cdSlave
                gravity = Gravity.CENTER_VERTICAL
                setOnCheckedChangeListener { _, b ->
                    cdSlave = b
                    Np2Native.setCdPosCfg(b)
                    updatePending()
                }
            })
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.cdpos_note)
            })
            updatePending()
            root.addView(pending)
        }

        // ---- LAN (np2.cfg の USELGY98・LGY98IRQ。リセットで反映される) ----- ANDROID-LAN
        val lan = Np2Native.lanCfg()?.takeIf { it.supported }
        var lanOn = lan?.enabled ?: false
        var lanIrq = lan?.irq ?: 6
        // 今動いている値と違うか (オフにするなら IRQ は関係ない)
        fun lanDiffers(l: Np2Native.LanCfg) = lanOn != l.running || (lanOn && lanIrq != l.runningIrq)
        if (lan != null) {
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
                text = context.getString(R.string.lan_title)
            }, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = (16 * dp).toInt() })
            val pending = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            fun updatePending() {
                val differs = lanDiffers(lan)
                pending.text = if (!differs) "" else context.getString(R.string.machine_pending,
                    if (lan.running) context.getString(R.string.lan_on_irq, lan.runningIrq) else context.getString(R.string.lan_off))
                pending.visibility = if (differs) View.VISIBLE else View.GONE
            }
            root.addView(Switch(context).apply {
                text = context.getString(R.string.lan_enable)
                isChecked = lanOn
                gravity = Gravity.CENTER_VERTICAL
                setOnCheckedChangeListener { _, b ->
                    lanOn = b
                    Np2Native.setLanCfg(b, lanIrq)
                    updatePending()
                }
            })
            val note = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            fun updateNote() { note.text = context.getString(R.string.lan_note, lan.io, lanIrq) }
            updateNote()
            // IRQ (ボードで選べる 4 つ。np2.cfg の LGY98IRQ が 0 かほかの値なら 6 と出す)
            root.addView(TextView(context).apply { text = context.getString(R.string.lan_irq) })
            root.addView(android.widget.Spinner(context).apply {
                adapter = android.widget.ArrayAdapter(context, android.R.layout.simple_spinner_dropdown_item,
                    LAN_IRQS.map { (irq, int) ->
                        context.getString(if (irq == 6) R.string.lan_irq_default else R.string.lan_irq_value, irq, int)
                    })
                setSelection(LAN_IRQS.indexOfFirst { it.first == lanIrq }.coerceAtLeast(0))
                onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                    override fun onItemSelected(p: android.widget.AdapterView<*>?, v: View?, pos: Int, id: Long) {
                        val irq = LAN_IRQS[pos].first
                        if (irq == lanIrq) return
                        lanIrq = irq
                        Np2Native.setLanCfg(lanOn, irq)
                        updateNote()
                        updatePending()
                    }
                    override fun onNothingSelected(p: android.widget.AdapterView<*>?) {}
                }
            })
            root.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.lan_irq_note)
            })
            root.addView(note)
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
        // 削除・名前の変更 (Windows NT 用だけに効く)。書き込みを許可しているときだけ選べ、オンにするときは確認する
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
        fun updateStatus() { status.text = context.getString(R.string.keymap_status, keymap.keymapStatus()) }
        updateStatus()
        root.addView(status, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            .apply { topMargin = (16 * dp).toInt() })

        lateinit var dialog: AlertDialog
        root.addView(LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(android.widget.Button(context).apply {
                text = context.getString(R.string.keymap_import)
                isAllCaps = false
                setOnClickListener { dialog.dismiss(); keymap.importKeymap() }
            })
            addView(android.widget.Button(context).apply {
                text = context.getString(R.string.keymap_clear)
                isAllCaps = false
                setOnClickListener { keymap.clearKeymap(); updateStatus() }
            })
        })

        dialog = AlertDialog.Builder(context, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(R.string.settings)
            .setView(android.widget.ScrollView(context).apply { addView(root) })
            .setPositiveButton(R.string.close, null)
            .show()
        // 拡張メモリ・CPU 倍率・音のボードなどを変えて、今動いている値と違うなら、リセットするかを聞く (勝手にはリセットしない)
        dialog.setOnDismissListener {
            val parts = mutableListOf<String>()
            if (machine != null) {
                val changed = (extMem != machine.extMem) || (multiple != machine.multiple)
                val differs = (extMem != machine.runningExtMem) || (multiple != machine.runningMultiple)
                if (changed && differs) parts += context.getString(R.string.settings_reset_machine)
            }
            if (cpu != null && i586 != cpu.i586 && i586 != cpu.running586) {
                parts += context.getString(R.string.settings_reset_cpu)
            }
            if (sound != null && soundEdit != null && soundEdit.changedFrom(sound)) {
                parts += context.getString(R.string.settings_reset_sound)
            }
            if (screen != null) {
                val pciNow = pciOn(wab, pci)
                val changed = wab != screen.wab || pciNow != pciOn(screen.wab, screen.pci)
                val differs = wab != screen.runningWab || pciNow != screen.runningPci
                if (changed && differs) parts += context.getString(R.string.settings_reset_screen)
            }
            if (cdPos != null && cdSlave != cdPos.primarySlave && cdDiffers(cdPos)) {
                parts += context.getString(R.string.settings_reset_cdpos)
            }
            if (lan != null && (lanOn != lan.enabled || lanIrq != lan.irq) && lanDiffers(lan)) {
                parts += context.getString(R.string.settings_reset_lan)
            }
            if (parts.isEmpty()) return@setOnDismissListener
            val message = if (parts.size == 1 && machine != null && parts[0] == context.getString(R.string.settings_reset_machine)) {
                context.getString(R.string.machine_reset_ask)
            } else {
                context.getString(R.string.settings_reset_ask, parts.joinToString(context.getString(R.string.list_separator)))
            }
            AlertDialog.Builder(context, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(R.string.settings)
                .setMessage(message)
                .setPositiveButton(R.string.machine_reset_now) { _, _ -> Np2Native.reset() }
                .setNegativeButton(R.string.machine_reset_later, null)
                .show()
        }
    }

    /** 「音」の節で変えている値 (リセットで反映されるもの) */
    private class SoundEdit(var board: Int, var opt86: Int, var opt26: Int, var delayMs: Int) {
        fun save() = Np2Native.setSoundCfg(board, opt86, opt26, delayMs)
        /** 開いたときから変えていて、リセットが要るか (86・26K の設定は、そのボードのときだけ数える) */
        fun changedFrom(s: Np2Native.SoundCfg): Boolean =
            board != s.board || delayMs != s.delayMs ||
                (opt86 != s.opt86 && board in BOARDS_86) || (opt26 != s.opt26 && board in BOARDS_26)
    }

    /** 「設定」の「音」の節 */
    private class SoundSection(
        val context: Context, val root: LinearLayout, val dp: Float,
        val cfg: Np2Native.SoundCfg, val edit: SoundEdit,
    ) {
        private fun lp(top: Int = 0, bottom: Int = 0) =
            LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                .apply { topMargin = (top * dp).toInt(); bottomMargin = (bottom * dp).toInt() }

        private fun heading(text: String, top: Int) = root.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Medium)
            this.text = text
        }, lp(top = top))

        private fun note(text: String, parent: LinearLayout = root, bottom: Int = 8) = parent.addView(TextView(context).apply {
            setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            this.text = text
        }, lp(bottom = bottom))

        /** 横に並べたラジオボタン。[labels] の i 番目を押すと [onPick] (i) */
        private fun radios(parent: LinearLayout, title: String?, labels: List<String>, checked: Int, onPick: (Int) -> Unit) {
            if (title != null) {
                parent.addView(TextView(context).apply { text = title })
            }
            parent.addView(WrapRadioGroup(context).apply {
                labels.forEachIndexed { i, label ->
                    addView(RadioButton(context).apply {
                        id = View.generateViewId()
                        text = label
                        isChecked = i == checked
                        setOnClickListener { onPick(i) }
                    })
                }
            }, lp(bottom = 4))
        }

        fun build() {
            heading(context.getString(R.string.sound_title), 16)

            // ボード (内蔵メニューの「Sound」と同じ並び)
            val boards = boardList()
            val pending = TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
            }
            val box86 = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            val box26 = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            fun updateBoard() {
                box86.visibility = if (edit.board in BOARDS_86) View.VISIBLE else View.GONE
                box26.visibility = if (edit.board in BOARDS_26) View.VISIBLE else View.GONE
                val running = boards.firstOrNull { it.first == cfg.runningBoard }?.second
                pending.visibility = if (edit.board != cfg.runningBoard && running != null) View.VISIBLE else View.GONE
                if (running != null) pending.text = context.getString(R.string.sound_pending, running)
            }
            root.addView(TextView(context).apply { text = context.getString(R.string.sound_board) })
            val names = boards.map { it.second }.toMutableList()
            var sel = boards.indexOfFirst { it.first == edit.board }
            if (sel < 0) {      // np2.cfg に一覧に無い値があるときは、そのまま残せるように出す
                names += "SNDboard=%02X".format(edit.board)
                sel = names.size - 1
            }
            root.addView(android.widget.Spinner(context).apply {
                adapter = android.widget.ArrayAdapter(context, android.R.layout.simple_spinner_dropdown_item, names)
                setSelection(sel)
                onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                    override fun onItemSelected(p: android.widget.AdapterView<*>?, v: View?, pos: Int, id: Long) {
                        val b = boards.getOrNull(pos)?.first ?: return
                        if (b == edit.board) return
                        edit.board = b
                        edit.save()
                        updateBoard()
                    }
                    override fun onNothingSelected(p: android.widget.AdapterView<*>?) {}
                }
            }, lp(bottom = 4))
            root.addView(pending)

            // 86 の設定 (opt86BRD: bit0 I/O 188h、bit1 ROM、bit2・3 INT、bit4 INT を使う。board86.c)
            box86.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.sound_86_title)
            }, lp(top = 8))
            radios(box86, context.getString(R.string.sound_io), listOf("188h", "288h"),
                if (edit.opt86 and 0x01 != 0) 0 else 1) { i ->
                edit.opt86 = if (i == 0) edit.opt86 or 0x01 else edit.opt86 and 0x01.inv()
                edit.save()
            }
            val int86 = listOf(context.getString(R.string.sound_int_off), "INT0", "INT41", "INT5", "INT6")
            radios(box86, context.getString(R.string.sound_int), int86, int86Index(edit.opt86)) { i ->
                edit.opt86 = setInt86(edit.opt86, i)
                edit.save()
            }
            box86.addView(Switch(context).apply {
                text = context.getString(R.string.sound_86_rom)
                isChecked = edit.opt86 and 0x02 != 0
                gravity = Gravity.CENTER_VERTICAL
                setOnCheckedChangeListener { _, b ->
                    edit.opt86 = if (b) edit.opt86 or 0x02 else edit.opt86 and 0x02.inv()
                    edit.save()
                }
            })
            root.addView(box86)

            // 26K の設定 (opt26BRD: bit0-2 ROM、bit4 I/O 188h、bit6・7 INT。board26k.c)
            box26.addView(TextView(context).apply {
                setTextAppearance(android.R.style.TextAppearance_DeviceDefault_Small)
                text = context.getString(R.string.sound_26_title)
            }, lp(top = 8))
            radios(box26, context.getString(R.string.sound_io), listOf("188h", "088h"),
                if (edit.opt26 and 0x10 != 0) 0 else 1) { i ->
                edit.opt26 = if (i == 0) edit.opt26 or 0x10 else edit.opt26 and 0x10.inv()
                edit.save()
            }
            // bit6・7 の値 0〜3 は INT0・INT6・INT41・INT5 (opntimer.c)。画面は 86 と同じ順に並べる
            val int26 = listOf("INT0", "INT41", "INT5", "INT6")
            val int26Bits = listOf(0, 2, 3, 1)
            radios(box26, context.getString(R.string.sound_int), int26,
                int26Bits.indexOf((edit.opt26 shr 6) and 3)) { i ->
                edit.opt26 = (edit.opt26 and 0xc0.inv()) or (int26Bits[i] shl 6)
                edit.save()
            }
            val rom26 = listOf(context.getString(R.string.sound_rom_none), "C8000h", "CC000h", "D0000h", "D4000h")
            // 5 つは横に入りきらないので、ドロップダウンにする
            box26.addView(TextView(context).apply { text = context.getString(R.string.sound_26_rom) })
            box26.addView(android.widget.Spinner(context).apply {
                adapter = android.widget.ArrayAdapter(context, android.R.layout.simple_spinner_dropdown_item, rom26)
                setSelection((edit.opt26 and 7).let { if (it < 4) it + 1 else 0 })
                onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                    override fun onItemSelected(p: android.widget.AdapterView<*>?, v: View?, pos: Int, id: Long) {
                        val rom = if (pos == 0) 4 else pos - 1
                        if (rom == (edit.opt26 and 7) || (pos == 0 && (edit.opt26 and 7) >= 4)) return
                        edit.opt26 = (edit.opt26 and 7.inv()) or rom
                        edit.save()
                    }
                    override fun onNothingSelected(p: android.widget.AdapterView<*>?) {}
                }
            }, lp(bottom = 4))
            root.addView(box26)
            note(context.getString(R.string.sound_board_note), bottom = 12)
            updateBoard()

            // 音量 (すぐ効く)
            val vols = intArrayOf(cfg.volFm, cfg.volSsg, cfg.volAdpcm, cfg.volPcm, cfg.volRhythm)
            var beep = cfg.beep
            fun saveVol() = Np2Native.setSoundVol(vols[0], vols[1], vols[2], vols[3], vols[4], beep)
            val volNames = listOf(R.string.sound_vol_fm, R.string.sound_vol_ssg, R.string.sound_vol_adpcm,
                R.string.sound_vol_pcm, R.string.sound_vol_rhythm)
            volNames.forEachIndexed { n, res ->
                val title = context.getString(res)
                val label = TextView(context)
                fun update(v: Int) { label.text = "$title: $v" }
                update(vols[n])
                root.addView(label)
                root.addView(SeekBar(context).apply {
                    max = SOUND_VOL_MAX
                    progress = vols[n].coerceIn(0, SOUND_VOL_MAX)
                    setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                        var tracking = false
                        override fun onProgressChanged(s: SeekBar, p: Int, fromUser: Boolean) {
                            update(p)
                            // 指で動かしている間は送らず、離したときに送る (np2.cfg を何度も書かないため)
                            if (fromUser && !tracking) { vols[n] = p; saveVol() }
                        }
                        override fun onStartTrackingTouch(s: SeekBar) { tracking = true }
                        override fun onStopTrackingTouch(s: SeekBar) { tracking = false; vols[n] = s.progress; saveVol() }
                    })
                }, lp(bottom = 2))
            }
            note(context.getString(R.string.sound_vol_note))
            radios(root, context.getString(R.string.sound_beep),
                listOf(R.string.sound_beep_off, R.string.sound_beep_low, R.string.sound_beep_mid, R.string.sound_beep_high)
                    .map { context.getString(it) }, beep.coerceIn(0, 3)) { i ->
                beep = i
                saveVol()
            }

            // 遅れ (Latencys。リセットで反映される)
            val delays = mutableListOf(SOUND_DELAY_SHORT, SOUND_DELAY_DEFAULT)
            if (edit.delayMs !in delays) delays += edit.delayMs      // 内蔵メニューで決めた値は、そのまま選べるように残す
            radios(root, context.getString(R.string.sound_delay), delays.map {
                if (it == SOUND_DELAY_DEFAULT) context.getString(R.string.sound_delay_default, it)
                else context.getString(R.string.sound_delay_value, it)
            }, delays.indexOf(edit.delayMs)) { i ->
                edit.delayMs = delays[i]
                edit.save()
            }
            note(context.getString(R.string.sound_delay_note))
        }

        /** (SNDboard の値, 表示名)。並びは内蔵メニューと同じ */
        private fun boardList(): List<Pair<Int, String>> = listOf(
            0x00 to context.getString(R.string.sound_board_none),
            0x01 to "PC-9801-14",
            0x02 to "PC-9801-26K",
            0x04 to "PC-9801-86",
            0x06 to context.getString(R.string.sound_board_26_86),
            0x14 to context.getString(R.string.sound_board_86cb),
            0x08 to "PC-9801-118",
            0x60 to "Mate-X PCM",
            0x64 to "PC-9801-86 + Mate-X PCM",
            0x20 to context.getString(R.string.sound_board_speak),
            0x40 to context.getString(R.string.sound_board_spark),
            0x32 to context.getString(R.string.sound_board_so),
            0x82 to context.getString(R.string.sound_board_sov),
            0x80 to "AMD-98",
        )

        /** 86 の INT の画面の番号 (0 なし、1 INT0、2 INT41、3 INT5、4 INT6)。bit2・3 の組は opntimer.c・pcm86io.c */
        private fun int86Index(opt: Int): Int {
            if (opt and 0x10 == 0) return 0
            return when (opt and 0x0c) {
                0x00 -> 1
                0x04 -> 2
                0x0c -> 3
                else -> 4
            }
        }

        private fun setInt86(opt: Int, index: Int): Int {
            val bits = when (index) {
                1 -> 0x10
                2 -> 0x14
                3 -> 0x1c
                4 -> 0x18
                else -> 0x00 or (opt and 0x0c)      // なし: INT の番号は残し、使うビットだけ落とす
            }
            return (opt and 0x1c.inv()) or bits
        }
    }

    /** CPU 倍率のときのクロック (MHz、小数 1 桁) */
    private fun mhz(baseClock: Int, multiple: Int): String = "%.1f".format(baseClock.toLong() * multiple / 1_000_000.0)
}

/** 86 の設定 (opt86BRD) が効くボード: 86、86 + 26K、86 + ADPCM、86 + Mate-X PCM (fmboard.c) */
private val BOARDS_86 = setOf(0x04, 0x06, 0x14, 0x64)
/** 26K の設定 (opt26BRD) の I/O・INT・ROM が効くボード: 26K、サウンドオーケストラ、サウンドオーケストラ V */
private val BOARDS_26 = setOf(0x02, 0x32, 0x82)
/** 拡張メモリのスライダーで選べる値 (MB)。今の値が刻みに無いとき (前の版で選んだ値など) は、それも足す */
private fun extMemSteps(max: Int, now: Int): List<Int> =
    ((0..16) + (23..max step 8) + max + now).filter { it in 0..max || it == now }.distinct().sorted()

/** CPU 倍率のスライダーで選べる値。今の値が刻みに無いときは、それも足す */
private fun multipleSteps(max: Int, now: Int): List<Int> =
    ((1..32) + (36..64 step 4) + (72..128 step 8) + (144..max step 16) + max + now)
        .filter { it in 1..max || it == now }.distinct().sorted()

private const val SOUND_VOL_MAX = 128
/** LGY-98 で選べる IRQ と、PC-98 の INT の番号 */
private val LAN_IRQS = listOf(3 to 0, 5 to 1, 6 to 2, 12 to 5)
/** 音の遅れ (Latencys、ms)。標準は今までの np2.cfg の値。短い方は SDL のバッファが 1 段小さくなる値 */
private const val SOUND_DELAY_DEFAULT = 100
private const val SOUND_DELAY_SHORT = 50
