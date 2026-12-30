package jp.sawada.np2android

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.widget.Toast
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Kotlin 版メニュー (旧版のオプションメニューの置き換え)。
 * エミュレータ本体の細かい設定 (CPU・サウンドボード等) は np2 内蔵メニューに任せる。
 */
class Np2Menu(private val ctx: Context, private val host: Host) {

    interface Host {
        /** SAF で端末内のファイルを選び、取り込み後に [target] へ挿入する */
        fun importDisk(target: DiskTarget)
        /** SAF で端末内のファイルを選び、コピーせずに [target] へ挿入する */
        fun openDirect(target: DiskTarget)
        /** 直接オープンの履歴から [target] へ挿入する */
        fun insertRecent(target: DiskTarget, entry: DiskImageSource.Entry)
        fun openSettings()
        /** 作業フォルダをシステムのファイル画面で開く */
        fun openFileManager()
        /** ステートをロードした (ソフトキーの CAPS・カナの表示を合わせる) */
        fun onStateRestored()
        /** エミュレータの起動処理が終わった ([Np2Native.started]) */
        fun onEmulatorStarted()
        /** SHIFT・CTRL・GRPH の状態が変わった (ソフトキーの色と刻印を合わせる。[Np2Native.Listener.onKeyState]) */
        fun onKeyState(state: Int)
    }

    /**
     * ディスクの挿入先。[extensions] はそのドライブで使える拡張子
     * (SASI/IDE は thd・nhd・hdi・slh・vhd・img・raw、SCSI は hdd・nhd・hdi・hdn・hds・vhd を受け付ける)。
     */
    data class DiskTarget(
        val kind: DiskImages.Kind,
        val drive: Int,
        val label: String,
        val extensions: Set<String> = kind.extensions,
    ) {
        fun accepts(name: String) = name.substringAfterLast('.', "").lowercase() in extensions
    }

    private fun builder() = AlertDialog.Builder(ctx, android.R.style.Theme_DeviceDefault_Dialog_Alert)

    /** 表示中のレジュームの確認 (二重に出さない) */
    private var resumeDialog: AlertDialog? = null

    /** 表示中の「ゲストが停止しました」(二重に出さない。ゲストが動き出したら閉じる) */
    private var haltDialog: AlertDialog? = null

    /** 起動時のダイアログで「今は開けない」と知らせた履歴の ID (同じことを HDD の失敗で重ねて出さない) */
    var startupUnavailableIds: Set<String> = emptySet()

    /** 履歴のイメージが今は開けなかった。[id] があれば「履歴から消す」を選べる */
    fun showUnavailable(name: String, id: String?) {
        val b = builder()
            .setTitle(R.string.disk_unavailable_now_title)
            .setMessage(ctx.getString(R.string.disk_unavailable_now, name))
            .setPositiveButton(R.string.ok, null)
        if (id != null) {
            b.setNegativeButton(R.string.disk_remove_history) { _, _ ->
                DiskImageSource.remove(ctx, id)
                toast(ctx.getString(R.string.disk_removed_history, name))
            }
        }
        b.show()
    }

    private val fdd1 = DiskTarget(DiskImages.Kind.FDD, 0, "FDD1")
    private val fdd2 = DiskTarget(DiskImages.Kind.FDD, 1, "FDD2")
    private val hdd1 = DiskTarget(DiskImages.Kind.HDD, 0x00, "HDD1", SASI_EXTENSIONS)
    private val hdd2 = DiskTarget(DiskImages.Kind.HDD, 0x01, "HDD2", SASI_EXTENSIONS)
    private val cd = DiskTarget(DiskImages.Kind.CD, Np2Native.CD_DRIVE, "CD-ROM")
    private val scsi = (0..3).map { DiskTarget(DiskImages.Kind.HDD, 0x20 + it, "SCSI #$it", SCSI_EXTENSIONS) }

    /** [kind] と [drive] の挿入先 (画面が作り直されたときに、ファイルを選んでいた挿入先を戻す) */
    fun targetOf(kind: String?, drive: Int): DiskTarget? =
        (listOf(fdd1, fdd2, hdd1, hdd2, cd) + scsi).firstOrNull { it.kind.name == kind && it.drive == drive }

    fun show() {
        // 次の起動で入れ直す CD-ROM を、実際に入っているものに合わせる (強制終了の後のレジュームなどで、
        // 保存してあるパスと食い違うことがある)。メニューを開けるのはエミュレータが動いているときだけ
        DiskImageSource.syncCdPath(ctx, Np2Native.getHdd(Np2Native.CD_DRIVE))
        val items = listOf<Pair<String, () -> Unit>>(
            "FDD1: ${current(fdd1)}" to { diskMenu(fdd1) },
            "FDD2: ${current(fdd2)}" to { diskMenu(fdd2) },
            "HDD1: ${current(hdd1)}" to { diskMenu(hdd1) },
            "HDD2: ${current(hdd2)}" to { diskMenu(hdd2) },
            "SCSI HDD…" to { scsiMenu() },
            "CD-ROM: ${current(cd)}" to { diskMenu(cd) },
            ctx.getString(R.string.newdisk_menu) to { newDiskMenu() },
            ctx.getString(R.string.menu_save_state) to { slotMenu(save = true) },
            ctx.getString(R.string.menu_load_state) to { slotMenu(save = false) },
            ctx.getString(R.string.menu_reset) to { confirm(ctx.getString(R.string.reset_ask)) { Np2Native.reset() } },
            ctx.getString(R.string.menu_builtin) to { Np2Native.toggleMenu() },
            ctx.getString(R.string.menu_files) to { host.openFileManager() },
            ctx.getString(R.string.settings) to { host.openSettings() },
            ctx.getString(R.string.about_menu) to { AboutDialog.show(ctx) },
            ctx.getString(R.string.menu_exit) to { confirm(ctx.getString(R.string.exit_ask)) { Np2Native.exit() } },
        )
        builder()
            .setTitle("Neko Project II")
            .setItems(items.map { it.first }.toTypedArray()) { _, i -> items[i].second() }
            .show()
    }

    private fun currentPath(t: DiskTarget): String? =
        if (t.kind == DiskImages.Kind.FDD) Np2Native.getFdd(t.drive) else Np2Native.getHdd(t.drive)

    private fun current(t: DiskTarget): String {
        return currentPath(t)?.let { File(it).name } ?: ctx.getString(R.string.none)
    }

    // ---- ディスク ----

    /** SCSI #0〜#3 (np2 内蔵メニューからディスク操作を外したので、こちらで設定する) */
    private fun scsiMenu() {
        builder()
            .setTitle("SCSI HDD")
            .setItems(scsi.map { "${it.label}: ${current(it)}" }.toTypedArray()) { _, i -> diskMenu(scsi[i]) }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    // ---- 空のディスクイメージ作成 ----

    /**
     * 作れるイメージの種類。[type] と [params] は Np2Native.createDisk にそのまま渡す。
     * FDD は D88 ヘッダーの fd_type (上位 4 ビットが種類)、hdi は np2 の SASI の型番、nhd・hdd は MB。
     */
    private class NewDiskType(val label: String, val ext: String, val type: Int,
                              val params: List<Pair<String, Int>>)

    private val newDiskTypes = listOf(
        NewDiskType("FDD 2HD (1.25MB, d88)", "d88", Np2Native.NEWDISK_FDD, listOf("" to 0x20)),
        NewDiskType("FDD 2DD (640KB, d88)", "d88", Np2Native.NEWDISK_FDD, listOf("" to 0x10)),
        NewDiskType("HDD SASI (hdi)", "hdi", Np2Native.NEWDISK_HDI,
            listOf("5MB" to 0, "10MB" to 1, "15MB" to 2, "20MB" to 3, "30MB" to 5, "40MB" to 6)),
        // 1GB・2GB・4GB は Windows 2000 用。newdisk.c が作れるのは 4096MB まで
        NewDiskType("HDD IDE (nhd)", "nhd", Np2Native.NEWDISK_NHD,
            listOf("20MB" to 20, "40MB" to 40, "80MB" to 80, "128MB" to 128, "256MB" to 256, "512MB" to 512,
                "1GB" to 1024, "2GB" to 2048, "4GB" to 4096)),
        NewDiskType("HDD SCSI (hdd)", "hdd", Np2Native.NEWDISK_VHD,
            listOf("20MB" to 20, "40MB" to 40, "80MB" to 80, "128MB" to 128, "256MB" to 256, "512MB" to 512)),
    )

    private fun newDiskMenu() {
        builder()
            .setTitle(R.string.newdisk_title)
            .setItems(newDiskTypes.map { it.label }.toTypedArray()) { _, i ->
                val t = newDiskTypes[i]
                if (t.params.size == 1) {
                    askNewDiskName(t, t.params[0])
                } else {
                    builder()
                        .setTitle(t.label)
                        .setItems(t.params.map { it.first }.toTypedArray()) { _, j -> askNewDiskName(t, t.params[j]) }
                        .setNegativeButton(R.string.cancel, null)
                        .show()
                }
            }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    private fun askNewDiskName(t: NewDiskType, param: Pair<String, Int>) {
        val edit = android.widget.EditText(ctx).apply {
            setText("newdisk")
            setSingleLine()
            selectAll()
        }
        val pad = (20 * ctx.resources.displayMetrics.density).toInt()
        val box = android.widget.FrameLayout(ctx).apply {
            setPadding(pad, pad / 2, pad, 0)
            addView(edit)
        }
        builder()
            .setTitle(ctx.getString(R.string.newdisk_name_title, t.ext))
            .setView(box)
            .setPositiveButton(R.string.newdisk_create) { _, _ ->
                val base = DiskImages.sanitize(edit.text.toString()).removeSuffix(".${t.ext}")
                val dir = DiskImages.diskDir(ctx)
                createNewDisk(t, param, File(dir, DiskImages.fitName(dir, "$base.${t.ext}")))
            }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    /** 作るファイルの大きさ (バイト、newdisk.c と同じ計算)。分からないものは 0 */
    private fun newDiskBytes(t: NewDiskType, param: Int): Long = when (t.type) {
        Np2Native.NEWDISK_NHD -> 512L + param.toLong() * 15 * 8 * 17 * 512   // ヘッダー + シリンダ (MB×15)×8×17×512
        Np2Native.NEWDISK_VHD -> 288L + 1024    // ヘッダー + IPL だけ (残りは書かない)
        else -> 0L
    }

    private fun createNewDisk(t: NewDiskType, param: Pair<String, Int>, dest: File) {
        if (dest.exists()) {
            builder()
                .setMessage(ctx.getString(R.string.newdisk_exists, dest.name))
                .setPositiveButton(R.string.ok, null)
                .show()
            return
        }
        // ANDROID-HDD: 大きなイメージは作る前に空きを確認する。足りなければ作らない。
        // 作り終えても少し空きが残るよう、64MB を余分に見る
        val bytes = newDiskBytes(t, param.second)
        val free = runCatching { android.os.StatFs(dest.parentFile!!.path).availableBytes }.getOrDefault(Long.MAX_VALUE)
        if (bytes > 0 && free < bytes + NEWDISK_MARGIN) {
            builder()
                .setMessage(ctx.getString(R.string.newdisk_no_space, dest.name, mb(bytes), mb(free)))
                .setPositiveButton(R.string.ok, null)
                .show()
            return
        }
        val creating = ctx.getString(R.string.newdisk_creating, dest.name)
        val progress = builder()
            .setMessage(creating)
            .setCancelable(false)
            .show()
        val main = android.os.Handler(android.os.Looper.getMainLooper())
        // 大きなイメージは時間がかかるので、書けた大きさを見て進みを出す (32MB より大きいとき)
        var done = false
        if (bytes > 32L * 1024 * 1024) {
            val tick = object : Runnable {
                override fun run() {
                    if (done) return
                    val pct = (dest.length() * 100 / bytes).coerceIn(0, 100)
                    progress.setMessage(ctx.getString(R.string.newdisk_creating_pct, dest.name, pct.toInt()))
                    main.postDelayed(this, 500)
                }
            }
            main.postDelayed(tick, 500)
        }
        kotlin.concurrent.thread(name = "newdisk") {
            val ok = runCatching { Np2Native.createDisk(dest.absolutePath, t.type, param.second) }
                .getOrDefault(false)
            main.post {
                done = true
                if ((ctx as? Activity)?.let { it.isFinishing || it.isDestroyed } == true) {
                    // 画面が作り直された。ダイアログは出せないので、短い知らせだけにする
                    if (!ok) dest.delete()
                    toast(ctx.getString(if (ok) R.string.newdisk_done else R.string.newdisk_failed, dest.name))
                    return@post
                }
                progress.dismiss()
                if (ok) {
                    builder()
                        .setMessage(ctx.getString(R.string.newdisk_done, dest.name))
                        .setPositiveButton(R.string.ok, null)
                        .show()
                } else {
                    dest.delete()
                    toast(ctx.getString(R.string.newdisk_failed, dest.name))
                }
            }
        }
    }

    private fun mb(bytes: Long): String = "%,d".format(bytes / (1024 * 1024))

    private fun diskMenu(t: DiskTarget) {
        val items = mutableListOf<Pair<String, () -> Unit>>()
        items += ctx.getString(R.string.disk_open_direct) to { host.openDirect(t) }
        // CD-ROM は大きく、書き込みもしないので、コピー方式は用意しない
        if (t.kind != DiskImages.Kind.CD) items += ctx.getString(R.string.disk_import_copy) to { host.importDisk(t) }
        // Windows NT/2000 用ホストドライブのドライバ (アプリに同梱した ISO)。a18 の時点では Windows 2000 から FD が読めなかったので CD で渡す (a19 から FD も読める)
        if (t.kind == DiskImages.Kind.CD) items += ctx.getString(R.string.hostdrvnt_driver_cd) to { insertHostDrvNtDriver() }
        for (e in DiskImageSource.recent(ctx, t.kind).filter { t.accepts(it.name) }) {
            items += if (DiskImageSource.isEntryUnavailable(ctx, e)) {
                // 今は開けないもの。タップすると開き直してみて、開けなければ「履歴から消す」を選べる
                ctx.getString(R.string.disk_unavailable_suffix, e.name) to { host.insertRecent(t, e) }
            } else {
                ctx.getString(R.string.disk_direct_suffix, e.name) to { host.insertRecent(t, e) }
            }
        }
        for (f in DiskImages.list(ctx, t.kind).filter { t.accepts(it.name) }) {
            items += f.name to { insert(t, f) }
        }
        if (currentPath(t) != null) items += ctx.getString(R.string.menu_eject) to { eject(t) }

        builder()
            .setTitle("${t.label}: ${current(t)}")
            .setItems(items.map { it.first }.toTypedArray()) { _, i -> items[i].second() }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    /**
     * [path] を [t] 以外のドライブが使っていれば、そのドライブ名を返す。
     * 同じイメージを2つのドライブに入れると、ドライブごとにメモリに持つ D88 のヘッダーや
     * HDD の FILE* のバッファが食い違ってイメージが壊れるため、二重マウントは禁止する。
     * HDD は np2.cfg の設定 (リセット後に開くもの) で調べる。
     * 同じファイルでも選ぶ入口で URI が違う (仮想パスが違う) ことがあるので、書き込むドライブ (FDD・HDD) の
     * 間では実体のパスでも比べる。CD-ROM は読むだけなので、仮想パスが同じときだけ止める (今までどおり)。
     */
    private fun usedByOtherDrive(t: DiskTarget, path: String): String? {
        val drives = (0..3).map { DiskTarget(DiskImages.Kind.FDD, it, "FDD${it + 1}") } +
                listOf(hdd1, hdd2, cd) + scsi
        val real = if (t.kind != DiskImages.Kind.CD) DiskImageSource.realPathOfDisk(path) else null
        for (d in drives) {
            if (d.kind == t.kind && d.drive == t.drive) continue
            val p = if (d.kind == DiskImages.Kind.FDD) Np2Native.getFdd(d.drive) else Np2Native.getHdd(d.drive)
            if (p.isNullOrEmpty()) continue
            if (p == path) return d.label
            if (real != null && d.kind != DiskImages.Kind.CD && DiskImageSource.realPathOfDisk(p) == real) return d.label
        }
        return null
    }

    /** 二重マウントなら知らせて true を返す */
    private fun refuseDoubleMount(t: DiskTarget, path: String, name: String): Boolean {
        val other = usedByOtherDrive(t, path) ?: return false
        builder()
            .setTitle(R.string.disk_in_use_title)
            .setMessage(ctx.getString(R.string.disk_in_use_message, name, other, t.label))
            .setPositiveButton(R.string.ok, null)
            .show()
        return true
    }

    /** SAF で登録した仮想パス [path] を挿入する */
    fun insertDirect(t: DiskTarget, entry: DiskImageSource.Entry, path: String) {
        if (refuseDoubleMount(t, path, entry.name)) return
        if (t.kind == DiskImages.Kind.FDD) {
            // 結果 (マウントできたか・書き込み禁止か) は np2 から onFddResult で届くので、そこで表示する
            Np2Native.setFdd(t.drive, path)
        } else if (t.kind == DiskImages.Kind.CD) {
            // 結果は onCdResult で届く
            Np2Native.setCd(path)
        } else {
            Np2Native.setHdd(t.drive, path)
            askReset(ctx.getString(R.string.hdd_changed, t.label, entry.name) +
                    if (entry.readOnly) "\n" + ctx.getString(R.string.disk_hdd_readonly) else "")
        }
    }

    fun insert(t: DiskTarget, file: File) {
        // 「ファイル」アプリなどで作業フォルダに置いたもの (取り込むときは縮めている)
        if (DiskImages.isPathTooLong(file)) {
            builder()
                .setTitle(R.string.disk_mount_failed_title)
                .setMessage(ctx.getString(R.string.disk_name_too_long, file.name))
                .setPositiveButton(R.string.ok, null)
                .show()
            return
        }
        if (refuseDoubleMount(t, file.absolutePath, file.name)) return
        if (t.kind == DiskImages.Kind.FDD) {
            // 結果は np2 から onFddResult で届く
            Np2Native.setFdd(t.drive, file.absolutePath)
        } else if (t.kind == DiskImages.Kind.CD) {
            Np2Native.setCd(file.absolutePath)
        } else {
            Np2Native.setHdd(t.drive, file.absolutePath)
            askReset(ctx.getString(R.string.hdd_changed, t.label, file.name))
        }
    }

    /**
     * 同梱の hstdrvnt.iso (assets/hostdrvnt/) を作業フォルダの hostdrvnt/ に写し、CD-ROM に入れる。
     * 写しが既にあれば作り直さない (CD は読むだけなので、写しが書き換わることはない)。
     * 別の CD が入っていても入れ替える (メニューで CD を入れ替えるときと同じ。元の CD は履歴や disks/ から選び直せる)
     */
    private fun insertHostDrvNtDriver() {
        val dest = File(File(DiskImages.dataDir(ctx), "hostdrvnt"), "hstdrvnt.iso")
        if (!dest.isFile) {
            val ok = runCatching {
                dest.parentFile?.mkdirs()
                val tmp = File(dest.parentFile, "hstdrvnt.iso.tmp")
                ctx.assets.open("hostdrvnt/hstdrvnt.iso").use { input ->
                    tmp.outputStream().use { input.copyTo(it) }
                }
                tmp.renameTo(dest)
            }.getOrDefault(false)
            if (!ok) {
                toast(ctx.getString(R.string.hostdrvnt_driver_failed))
                return
            }
        }
        insert(cd, dest)
    }

    private fun eject(t: DiskTarget) {
        if (t.kind == DiskImages.Kind.FDD) {
            Np2Native.setFdd(t.drive, null)
            toast(ctx.getString(R.string.disk_ejected, t.label))
        } else if (t.kind == DiskImages.Kind.CD) {
            Np2Native.setCd(null)
        } else {
            Np2Native.setHdd(t.drive, null)
            askReset(ctx.getString(R.string.hdd_removed, t.label))
        }
    }

    /** HDD の変更はリセットで反映される */
    private fun askReset(message: String) {
        builder()
            .setMessage(ctx.getString(R.string.hdd_reset_ask, message))
            .setPositiveButton(R.string.menu_reset) { _, _ -> Np2Native.reset() }
            .setNegativeButton(R.string.hdd_reset_later, null)
            .show()
    }

    // ---- ステート ----

    /** [slot] は np2sdl2.sNN の番号。0 = クイックセーブ、1〜[SLOTS] = メニューのスロット 1〜 */
    private fun slotFile(slot: Int) = File(DiskImages.dataDir(ctx), "np2sdl2.s%02d".format(slot))

    private fun slotMenu(save: Boolean) {
        val fmt = SimpleDateFormat("yyyy/MM/dd HH:mm", Locale.JAPAN)
        // セーブはスロット 1〜4 だけ。ロードにはクイックセーブ (SAVE ボタン) も並べる
        val slots = (if (save) 1..SLOTS else 0..SLOTS).toList()
        val labels = slots.map { s ->
            val f = slotFile(s)
            "${slotName(s)}  " + if (f.exists()) fmt.format(Date(f.lastModified())) else ctx.getString(R.string.slot_empty_mark)
        }
        builder()
            .setTitle(if (save) R.string.menu_save_state else R.string.menu_load_state)
            .setItems(labels.toTypedArray()) { _, i ->
                val s = slots[i]
                when {
                    save && slotFile(s).exists() ->
                        confirm(ctx.getString(R.string.slot_overwrite_ask, slotName(s))) { Np2Native.saveState(s) }
                    save -> Np2Native.saveState(s)
                    !slotFile(s).exists() -> toast(ctx.getString(R.string.slot_empty, slotName(s)))
                    else -> confirm(ctx.getString(R.string.slot_load_ask, slotName(s))) {
                        Np2Native.loadState(s, false)
                    }
                }
            }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    private fun slotName(slot: Int): String =
        if (slot == QUICK_SLOT) ctx.getString(R.string.slot_quick) else ctx.getString(R.string.slot_number, slot)

    /** ネイティブからの結果通知 (UI スレッド) */
    val listener = object : Np2Native.Listener {
        override fun onStateSaved(slot: Int, success: Boolean) {
            toast(when {
                !success -> ctx.getString(R.string.state_save_failed)
                slot == QUICK_SLOT -> ctx.getString(R.string.state_saved_quick)
                else -> ctx.getString(R.string.state_saved, slot)
            })
        }

        override fun onStateLoaded(slot: Int, result: Int) {
            // ステートには CD-ROM のパスも入っている。次の起動で入れ直すパスを合わせる
            if (result == Np2Native.LOAD_OK) {
                DiskImageSource.syncCdPath(ctx, Np2Native.getHdd(Np2Native.CD_DRIVE))
                host.onStateRestored()
            }
            if (result == Np2Native.LOAD_FAILED_RESET) {
                // 動いていた状態は失われているので、見落とさないようダイアログで知らせる
                host.onStateRestored()
                builder()
                    .setTitle(R.string.state_load_failed)
                    .setMessage(ctx.getString(R.string.state_load_failed_reset, slotName(slot)))
                    .setPositiveButton(R.string.ok, null)
                    .show()
                return
            }
            toast(when (result) {
                Np2Native.LOAD_OK -> if (slot == QUICK_SLOT) ctx.getString(R.string.state_loaded_quick)
                                     else ctx.getString(R.string.state_loaded, slotName(slot))
                Np2Native.LOAD_NOT_FOUND -> if (slot == QUICK_SLOT) ctx.getString(R.string.state_quick_none)
                                            else ctx.getString(R.string.slot_empty, slotName(slot))
                Np2Native.LOAD_FAILED -> ctx.getString(R.string.state_load_failed)
                else -> ctx.getString(R.string.state_incompatible)
            })
        }

        override fun onFddResult(drive: Int, result: Int, path: String) {
            val label = "FDD${drive + 1}"
            val name = File(path).name
            when (result) {
                Np2Native.FDD_MOUNTED -> toast(ctx.getString(R.string.disk_inserted, label, name))
                Np2Native.FDD_MOUNTED_PROTECTED -> toast(ctx.getString(R.string.disk_inserted_readonly, label, name))
                else -> builder()
                    .setTitle(R.string.disk_mount_failed_title)
                    .setMessage(ctx.getString(R.string.disk_mount_failed, name, label))
                    .setPositiveButton(R.string.ok, null)
                    .show()
            }
        }

        override fun onHddFailed(drive: Int, path: String) {
            val label = when {
                drive < 0x20 -> "HDD${drive + 1}"
                else -> "SCSI #${drive - 0x20}"
            }
            // 今は開けないもの (SD カードなど) は、形式や壊れの話ではないので別の文にする。
            // 起動時のダイアログで知らせ、ユーザーが「このまま続ける」を選んだものは、重ねて出さない
            val unavailable = DiskImageSource.isPathUnavailable(path)
            if (unavailable && DiskImageSource.idOfPath(path) in startupUnavailableIds) return
            builder()
                .setTitle(if (unavailable) R.string.disk_unavailable_now_title else R.string.disk_mount_failed_title)
                .setMessage(ctx.getString(if (unavailable) R.string.disk_hdd_unavailable else R.string.disk_hdd_failed,
                    File(path).name, label))
                .setPositiveButton(R.string.ok, null)
                .show()
        }

        override fun onCdResult(result: Int, path: String) {
            val name = File(path).name
            when (result) {
                Np2Native.CD_INSERTED -> {
                    DiskImageSource.saveCdPath(ctx, path)
                    toast(ctx.getString(R.string.disk_inserted, cd.label, name))
                }
                Np2Native.CD_EJECTED -> {
                    DiskImageSource.saveCdPath(ctx, null)
                    toast(ctx.getString(R.string.cd_ejected))
                }
                else -> {
                    // 失敗したときは、前の CD-ROM も取り出されている。ドライブが無いときは何も変わっていない
                    // 今は開けない CD (SD カードなど) なら、つないで開き直せば戻るよう記録を残す
                    if (result == Np2Native.CD_REJECTED && !DiskImageSource.isPathUnavailable(path)) {
                        DiskImageSource.saveCdPath(ctx, null)
                    }
                    builder()
                        .setTitle(R.string.disk_mount_failed_title)
                        .setMessage(if (result == Np2Native.CD_NO_DRIVE) ctx.getString(R.string.cd_no_drive)
                                    else ctx.getString(R.string.cd_mount_failed, name))
                        .setPositiveButton(R.string.ok, null)
                        .show()
                }
            }
        }

        override fun onDiskError(path: String) {
            Toast.makeText(ctx, ctx.getString(R.string.disk_write_error, File(path).name), Toast.LENGTH_LONG).show()
        }

        override fun onCpuReset() {
            Toast.makeText(ctx, R.string.cpu_reset, Toast.LENGTH_LONG).show()
        }

        override fun onLockSync() {
            host.onStateRestored()
            host.onEmulatorStarted()
        }

        override fun onKeyState(state: Int) {
            host.onKeyState(state)
        }

        override fun onGuestHalted(halted: Boolean) {
            if (!halted) {
                haltDialog?.dismiss()
                haltDialog = null
                return
            }
            if (haltDialog?.isShowing == true) return
            // 答えたら (閉じるも含めて) もう出し直さない。閉じた後は、メニューの「リセット」「終了」で同じことができる
            val answer = { action: () -> Unit -> haltDialog = null; Np2Native.pendingHalt = false; action() }
            haltDialog = builder()
                .setTitle(R.string.halted_title)
                .setMessage(R.string.halted_message)
                .setPositiveButton(R.string.halted_exit) { _, _ -> answer { Np2Native.exit() } }
                .setNegativeButton(R.string.menu_reset) { _, _ -> answer { Np2Native.reset() } }
                .setNeutralButton(R.string.close) { _, _ -> answer {} }
                .setOnCancelListener { answer {} }
                .show()
        }

        override fun onStateConflict(slot: Int, info: String) {
            val check = StateDiskCheck(info, { id, name -> DiskImageSource.isDiskUnavailable(ctx, id, name) },
                { id, name -> DiskImageSource.isDiskInHistory(ctx, id, name) })
            val b = builder()
                .setTitle(ctx.getString(R.string.state_conflict_title, slotName(slot)))
                .setMessage(check.message(ctx, resume = false))
            if (check.hasUpdated) {
                // 壊れるおそれがあるときは、キャンセルを目立つ側に置く
                b.setPositiveButton(R.string.cancel, null)
                    .setNegativeButton(R.string.state_conflict_load_anyway) { _, _ -> Np2Native.loadState(slot, true) }
            } else {
                b.setPositiveButton(R.string.state_conflict_load) { _, _ -> Np2Native.loadState(slot, true) }
                    .setNegativeButton(R.string.cancel, null)
            }
            b.show()
        }

        override fun onResumeConflict(info: String, stale: Boolean) {
            if (resumeDialog?.isShowing == true) return
            val check = StateDiskCheck(info, { id, name -> DiskImageSource.isDiskUnavailable(ctx, id, name) },
                { id, name -> DiskImageSource.isDiskInHistory(ctx, id, name) })
            val answer = { a: Int -> resumeDialog = null; Np2Native.answerResume(a) }
            val b = builder()
                .setTitle(if (stale) R.string.resume_stale_title else R.string.resume_conflict_title)
                .setMessage(if (stale) ctx.getString(R.string.resume_stale_message) else check.message(ctx, resume = true))
                .setCancelable(false)
                .setNeutralButton(R.string.menu_exit) { _, _ -> answer(Np2Native.RESUME_EXIT) }
            if (stale) {
                // ANDROID-STALE: レジュームを書いた後にゲストが HDD に書いている (前にあるままアプリが止められた)。
                // 読むとゲストのファイルシステムが壊れ、その場では見えず次の起動で出るので、レジュームは選ばせない
                b.setPositiveButton(R.string.resume_skip) { _, _ -> answer(Np2Native.RESUME_SKIP) }
            } else if (check.hasUpdated) {
                b.setPositiveButton(R.string.resume_skip) { _, _ -> answer(Np2Native.RESUME_SKIP) }
                    .setNegativeButton(R.string.resume_anyway) { _, _ -> answer(Np2Native.RESUME_LOAD) }
            } else {
                b.setPositiveButton(R.string.resume_go) { _, _ -> answer(Np2Native.RESUME_LOAD) }
                    .setNegativeButton(R.string.resume_skip) { _, _ -> answer(Np2Native.RESUME_SKIP) }
            }
            resumeDialog = b.show()
        }

        override fun onResumeFailed() {
            builder()
                .setMessage(R.string.resume_failed)
                .setPositiveButton(R.string.ok, null)
                .show()
        }
    }

    // ---- 共通 ----

    private fun confirm(message: String, action: () -> Unit) {
        builder()
            .setMessage(message)
            .setPositiveButton(R.string.ok) { _, _ -> action() }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    fun toast(message: String) = Toast.makeText(ctx, message, Toast.LENGTH_SHORT).show()

    companion object {
        /** メニューのスロット数 (np2sdl2.s01〜s04) */
        const val SLOTS = 4

        /** ソフトキーの SAVE・LOAD が使うクイックセーブ (np2sdl2.s00)。メニューのスロットとは別 */
        const val QUICK_SLOT = 0
        val SASI_EXTENSIONS = setOf("thd", "nhd", "hdi", "slh", "vhd", "img", "raw")
        val SCSI_EXTENSIONS = setOf("hdd", "nhd", "hdi", "hdn", "hds", "vhd")
    }
}

/** 新しいディスクイメージを作った後にも残しておく空き */
private const val NEWDISK_MARGIN = 64L * 1024 * 1024
