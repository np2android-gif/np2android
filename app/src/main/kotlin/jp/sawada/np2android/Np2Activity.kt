package jp.sawada.np2android

import android.app.AlertDialog
import android.content.ActivityNotFoundException
import android.content.Intent
import android.provider.DocumentsContract
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.media.AudioManager
import android.util.SparseIntArray
import jp.sawada.np2android.keyboard.CustomKeymap
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.util.Log
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.RoundedCorner
import android.view.SurfaceHolder
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.RelativeLayout
import android.widget.TextView
import android.window.OnBackInvokedCallback
import android.window.OnBackInvokedDispatcher
import jp.sawada.np2android.keyboard.KeyLayout
import jp.sawada.np2android.keyboard.KeyMapper
import jp.sawada.np2android.keyboard.KeyboardController
import jp.sawada.np2android.keyboard.SoftKeyboardView
import org.libsdl.app.SDLActivity
import java.io.File
import kotlin.concurrent.thread

/**
 * Neko Project II のメイン Activity。
 *
 * SDL2 の [SDLActivity]（ベンダーコード、Java のまま）を継承し、
 * アプリ固有の処理 (メニュー・ソフトキー・物理キー・ディスク取り込み) をここで行う。
 */
class Np2Activity : SDLActivity(), KeyboardController.Actions, Np2Menu.Host, SettingsDialog.KeymapHost {

    private var backCallback: OnBackInvokedCallback? = null
    private var lastBackTime = 0L

    private val settings by lazy { Settings(this) }
    private val menu by lazy { Np2Menu(this, this) }

    private lateinit var controller: KeyboardController
    private var leftPanel: SoftKeyboardView? = null
    private var sidePanel: SoftKeyboardView? = null
    private var mainKeyboard: SoftKeyboardView? = null
    private var portraitKeyboard: SoftKeyboardView? = null
    private var overlaySize = 0 to 0
    private val allPanels get() = listOfNotNull(leftPanel, sidePanel, mainKeyboard, portraitKeyboard)

    /**
     * ファイル選択 (SAF) の目的。[cue] は、本体 (.bin・.img・.mdf) を選んでもらっている間の目次ファイル
     * (.cue・.ccd・.cdm・.mds) と、それを選んだときの Intent の flags
     */
    private class Pick(val request: Int, val target: Np2Menu.DiskTarget, val cue: Uri? = null, val cueFlags: Int = 0)
    /** 選ばれたファイル */
    private class Picked(val pick: Pick, val uris: List<Uri>, val flags: Int)

    /** 結果を待っているファイル選択 */
    private var pending: Pick? = null
    /** 選ばれたが、まだ使っていないファイル ([deliverPicked]) */
    private var picked: Picked? = null

    /** libSDL2.so → libmain.so の順にロードする。 */
    override fun getLibraries(): Array<String> = arrayOf("SDL2", "main")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (mBrokenLibraries) return
        Np2Native.loaded = true
        restorePick(savedInstanceState)
        // 直接オープンの履歴のうち、np2.cfg・レジューム・ステートが参照しているものを
        // エミュレータスレッドが動き出す前に登録する (起動直後のレジュームやロードで開けるように)。
        // 見つからなかったものは、この後に出る np2 のレジュームの確認 (英語) より先にダイアログで知らせる
        val startup = DiskImageSource.registerReferenced(this)
        // 前回の CD-ROM を起動時に入れ直す (レジュームがあれば、そちらに保存された状態が優先される)
        Np2Native.setStartupCd(DiskImageSource.startupCdPath(this))
        // ホストドライブの設定 (np2.cfg には保存しない)。np2 が設定を読んだ直後に反映される
        settings.applyHostDrv()
        // I/O ポートの見分け方 (np2.cfg には保存しない)。最初のリセットより前に反映される
        settings.applySysIoMask()
        // ANDROID-LAN: 端末の DNS サーバーを LAN の NAT に渡す (ネットワークが変わるたびに渡し直す)
        LanDns.start(applicationContext)
        // a22 までの「?」の font.tmp は消して、端末の日本語フォントで作り直させる
        FontGlyphs.prepare(this, DiskImages.dataDir(this), settings)
        FontGlyphs.progress = { show -> runOnUiThread { showFontProgress(show) } }
        if (startup.lost.isNotEmpty()) {
            dialog()
                .setTitle(R.string.disk_lost_title)
                .setMessage(getString(R.string.disk_lost, startup.lost.joinToString("\n")))
                .setPositiveButton(R.string.ok, null)
                .show()
        }
        if (startup.unavailable.isNotEmpty() && mSDLThread == null) holdForUnavailable(startup.unavailable)

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            // 予測型「戻る」(targetSdk 36+ で既定) では onBackPressed が呼ばれないため、こちらで受ける
            val cb = OnBackInvokedCallback { onBackAction() }
            onBackInvokedDispatcher.registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT, cb
            )
            backCallback = cb
        }
        Np2Native.listener = menu.listener
        // レジュームの確認の答えをエミュレータが待っている (Activity が作り直された) なら出し直す
        Np2Native.pendingResume?.let { menu.listener.onResumeConflict(it, Np2Native.pendingResumeStale) }
        // ゲストが止まったことの確認に、まだ答えていない (Activity が作り直された) なら出し直す
        if (Np2Native.pendingHalt) menu.listener.onGuestHalted(true)
        KeyMapper.custom = CustomKeymap.load(this)
        mLayout?.let { setupOverlay(it) }
        if (BuildConfig.DEBUG) registerDebugKeyReceiver()
        applySettings()
    }

    /** font.tmp を作っている間の表示 ([FontGlyphs.progress])。すぐ終わるときは出さない */
    private var fontProgress: AlertDialog? = null
    private val showFontProgressLater = Runnable { fontProgress?.show() }

    private fun showFontProgress(show: Boolean) {
        if (show) {
            if (fontProgress != null || isFinishing) return
            val pad = (20 * resources.displayMetrics.density).toInt()
            val box = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(pad, pad, pad, pad)
                addView(ProgressBar(this@Np2Activity))
                addView(TextView(this@Np2Activity).apply { setText(R.string.font_preparing) },
                    LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f).apply { marginStart = pad })
            }
            fontProgress = dialog().setView(box).setCancelable(false).create()
            mLayout?.postDelayed(showFontProgressLater, 300)
        } else {
            mLayout?.removeCallbacks(showFontProgressLater)
            fontProgress?.let { if (it.isShowing) it.dismiss() }
            fontProgress = null
        }
    }

    /** システムの都合で画面が作り直される (終了ではない)。エミュレータのスレッドからも読む */
    @Volatile
    private var recreating = false

    /**
     * エミュレータのスレッドは、終わると [finish] を呼ぶ (SDLMain)。画面が作り直されるとき (壁紙の変更など、configChanges で
     * 受けられないもの) は、[onDestroy] の中でスレッドを止めるので、そのまま通すとアプリが閉じてしまう。
     * 閉じなければ、新しい画面がレジュームから続ける
     */
    override fun finish() {
        if (recreating) {
            Log.i(TAG, "finish ignored: activity is being recreated")
            return
        }
        super.finish()
    }

    /** 画面が無くなった後か。ワーカースレッドの結果をダイアログに出す前に見る (出すと落ちる) */
    private val gone get() = isFinishing || isDestroyed

    override fun onDestroy() {
        recreating = !isFinishing
        FontGlyphs.progress = null
        mLayout?.removeCallbacks(showFontProgressLater)
        fontProgress?.let { if (it.isShowing) it.dismiss() }
        fontProgress = null
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            backCallback?.let { onBackInvokedDispatcher.unregisterOnBackInvokedCallback(it) }
        }
        Np2Native.listener = null
        val finishing = isFinishing
        if (finishing) LanDns.stop(applicationContext)
        super.onDestroy()
        Np2Native.started = false   // エミュレータのスレッドは super.onDestroy() の中で止まった
        // np2 のコアは C の静的変数で状態を持ち、同じプロセスでの再起動を想定していない。
        // ユーザーがメニューから終了したときだけプロセスごと終わらせ、次回はまっさらな状態から起動する。
        // (FLAG_ACTIVITY_CLEAR_TASK による作り直しなど、別インスタンスが続く場合は終わらせない)
        if (finishing && Np2Native.userExited) System.exit(0)
    }

    override fun onPause() {
        // 押しっぱなしのまま裏に回らないよう、ソフトキーをすべて離す
        if (::controller.isInitialized) {
            allPanels.forEach { it.releaseAll() }
            controller.releaseAll()
        }
        super.onPause()
    }

    /** 文字の大きさ・表示サイズなどが変わった。画素の数が変わらないことがあるので、ここでも置き直す */
    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        allPanels.forEach { it.updateDensity() }
        placePanels(overlaySize.first, overlaySize.second)
    }

    // ---- メニュー・設定 -----------------------------------------------------

    override fun openMenu() {
        // np2 内蔵メニューが開いていたら、まずそれを閉じる
        if (Np2Native.isMenuOpen()) Np2Native.toggleMenu() else menu.show()
    }

    override fun openSettings() = SettingsDialog.show(this, settings, this) { applySettings() }

    private fun applySettings() {
        Np2Native.setMouseSpeed(settings.mouseSpeed)
        Np2Native.setTapDrag(settings.tapDrag)
        for (v in allPanels) {
            v.alpha = settings.keyOpacity
            v.haptics = settings.haptics
            v.legends = settings.keyLegends
        }
        applyOrientation()
        placePanels(overlaySize.first, overlaySize.second)
    }

    // ---- 画面の向き ---------------------------------------------------------

    /**
     * SDL はウィンドウ (640x400) が横長なので横向きに固定しようとする。設定に従った向きに置き換える。
     * (SDL の native スレッドから呼ばれることがある)
     */
    override fun setOrientationBis(w: Int, h: Int, resizable: Boolean, hint: String?) {
        runOnUiThread { applyOrientation() }
    }

    private fun applyOrientation() {
        // 縦画面でも描画面は横長 (画面上部) になる。SDLSurface は要求が PORTRAIT / SENSOR_PORTRAIT のとき
        // 横長の描画面を「準備できていない」として描画を止めるため、USER_PORTRAIT / FULL_USER を使う。
        val req = when (settings.orientation) {
            Settings.ORIENTATION_LANDSCAPE -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            Settings.ORIENTATION_PORTRAIT -> ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT
            else -> ActivityInfo.SCREEN_ORIENTATION_FULL_USER
        }
        if (requestedOrientation != req) requestedOrientation = req
    }

    // ---- ディスクの取り込み (SAF) -------------------------------------------

    override fun importDisk(target: Np2Menu.DiskTarget) {
        pending = Pick(REQUEST_IMPORT, target)
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")
        @Suppress("DEPRECATION")
        startActivityForResult(intent, REQUEST_IMPORT)
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQUEST_KEYMAP) {
            data?.data?.takeIf { resultCode == RESULT_OK }?.let { onKeymapPicked(it) }
            return
        }
        // 選んでいる間に画面が作り直されていれば、pending は onCreate で戻してある
        val p = pending?.takeIf { it.request == requestCode } ?: return
        pending = null
        if (resultCode != RESULT_OK || data == null) return
        // CD-ROM は目次ファイル (.cue など) と本体 (.bin など) を一緒に選べる (複数選択)
        val clip = data.clipData
        val uris = if (requestCode == REQUEST_OPEN_DIRECT && clip != null) {
            (0 until clip.itemCount).map { clip.getItemAt(it).uri }
        } else listOfNotNull(data.data)
        if (uris.isEmpty()) return
        picked = Picked(p, uris, data.flags)
        deliverPicked()
    }

    override fun onEmulatorStarted() = deliverPicked()

    /**
     * 選ばれたファイル ([picked]) を使う。画面が作り直されたときは、エミュレータがまだ動き出していない。
     * そのまま渡すと捨てられるかレジュームで上書きされ、使用中のディスクも分からないので、起動処理が
     * 終わる ([onEmulatorStarted]) まで待つ
     */
    private fun deliverPicked() {
        val r = picked ?: return
        if (!Np2Native.started) {
            Log.i(TAG, "picked file waits for the emulator")
            return
        }
        picked = null
        val target = r.pick.target
        when (r.pick.request) {
            REQUEST_IMPORT -> importPicked(target, r.uris[0])
            REQUEST_OPEN_DIRECT ->
                if (target.kind == DiskImages.Kind.CD) onCdPicked(target, r.uris, r.flags)
                else onDirectPicked(target, r.uris[0], r.flags)
            REQUEST_PICK_BIN -> r.pick.cue?.let { onDirectPicked(target, it, r.pick.cueFlags, subUri = r.uris[0]) }
        }
    }

    /** ファイルを選んでいる間や、選んだ結果を渡す前に画面が作り直されても、続きができるようにする */
    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        val p = pending ?: picked?.pick ?: return
        outState.putBundle(STATE_PICK, Bundle().apply {
            putInt("request", p.request)
            putString("kind", p.target.kind.name)
            putInt("drive", p.target.drive)
            putString("cue", p.cue?.toString())
            putInt("cueFlags", p.cueFlags)
            if (pending == null) picked?.let { r ->
                putStringArray("uris", r.uris.map { it.toString() }.toTypedArray())
                putInt("flags", r.flags)
            }
        })
    }

    private fun restorePick(state: Bundle?) {
        val b = state?.getBundle(STATE_PICK) ?: return
        val target = menu.targetOf(b.getString("kind"), b.getInt("drive")) ?: return
        val p = Pick(b.getInt("request"), target, b.getString("cue")?.let { Uri.parse(it) }, b.getInt("cueFlags"))
        val uris = b.getStringArray("uris")
        if (uris.isNullOrEmpty()) pending = p
        else picked = Picked(p, uris.map { Uri.parse(it) }, b.getInt("flags"))
        Log.i(TAG, "restored pick: request=${p.request} ${target.label} picked=${picked != null}")
    }

    /** SAF で選ばれた [uri] を作業フォルダにコピーして [target] へ挿入する */
    private fun importPicked(target: Np2Menu.DiskTarget, uri: Uri) {
        val name = DiskImages.sanitize(DiskImages.nameOf(this, uri))
        if (!target.accepts(name)) {
            dialog()
                .setTitle(R.string.disk_unsupported_title)
                .setMessage(getString(R.string.disk_unsupported_message, name, target.label,
                    target.extensions.sorted().joinToString(" ")))
                .setPositiveButton(R.string.ok, null)
                .show()
            return
        }
        val dir = DiskImages.diskDir(this)
        val dest = File(dir, DiskImages.fitName(dir, name))
        if (dest.exists()) {
            dialog()
                .setTitle(R.string.import_exists_title)
                .setMessage(getString(R.string.import_exists_message, dest.name))
                .setPositiveButton(R.string.import_overwrite) { _, _ ->
                    if (DiskImages.isInUse(dest)) showOverwriteInUse(dest) else copyAndInsert(uri, dest, target)
                }
                .setNeutralButton(R.string.import_use_existing) { _, _ -> menu.insert(target, dest) }
                .setNegativeButton(R.string.cancel, null)
                .show()
        } else {
            copyAndInsert(uri, dest, target)
        }
    }

    /** 使用中のイメージは上書きできないことを知らせる (差し替えると、開いているドライブの書き込みで壊れる) */
    private fun showOverwriteInUse(dest: File) {
        dialog()
            .setTitle(R.string.disk_in_use_title)
            .setMessage(getString(R.string.disk_overwrite_in_use, dest.name))
            .setPositiveButton(R.string.ok, null)
            .show()
    }

    private fun copyAndInsert(uri: Uri, dest: File, target: Np2Menu.DiskTarget) {
        val dp = resources.displayMetrics.density
        val text = TextView(this).apply { text = getString(R.string.import_copying, dest.name) }
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            val pad = (20 * dp).toInt()
            setPadding(pad, pad, pad, pad)
            addView(ProgressBar(this@Np2Activity))
            addView(text, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
                .apply { marginStart = (16 * dp).toInt() })
        }
        val progress = dialog().setView(box).setCancelable(false).show()

        thread(name = "disk-import") {
            var lastUpdate = 0L
            val error = runCatching {
                DiskImages.copy(this, uri, dest) { bytes ->
                    val now = SystemClock.uptimeMillis()
                    if (now - lastUpdate > 200) {
                        lastUpdate = now
                        runOnUiThread { text.text = getString(R.string.import_copying_mb, dest.name, bytes / 1048576.0) }
                    }
                }
            }.exceptionOrNull()
            runOnUiThread {
                if (gone) {
                    // 画面が作り直された。ドライブには入れず、取り込めたかだけを知らせる (取り込んだものはメニューから選べる)
                    Log.i(TAG, "import finished without activity: ${dest.name} $error")
                    menu.toast(if (error == null) getString(R.string.disk_imported, dest.name)
                               else getString(R.string.import_failed, error.message))
                    return@runOnUiThread
                }
                progress.dismiss()
                if (error == null) {
                    menu.insert(target, dest)
                } else if (error is DiskImages.InUseException) {
                    showOverwriteInUse(dest)
                } else {
                    menu.toast(getString(R.string.import_failed, error.message))
                }
            }
        }
    }

    // ---- ディスクの直接オープン (SAF) ---------------------------------------

    override fun openDirect(target: Np2Menu.DiskTarget) {
        pending = Pick(REQUEST_OPEN_DIRECT, target)
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")   // PC-98 のイメージには標準の MIME が無い。拡張子で判定する
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION or
                    // CD-ROM は読み取りの権限だけを求める
                    if (target.kind == DiskImages.Kind.CD) 0 else Intent.FLAG_GRANT_WRITE_URI_PERMISSION)
        // CD-ROM は目次ファイル (.cue など) と本体 (.bin など) を一緒に選べるようにする
        if (target.kind == DiskImages.Kind.CD) intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
        @Suppress("DEPRECATION")
        startActivityForResult(intent, REQUEST_OPEN_DIRECT)
    }

    override fun insertRecent(target: Np2Menu.DiskTarget, entry: DiskImageSource.Entry) {
        pendingCopyUri = null
        openInBackground(entry.name, target) { DiskImageSource.reopen(this, entry) }
    }

    private fun onDirectPicked(target: Np2Menu.DiskTarget, uri: Uri, flags: Int, readOnlyIfNotLocal: Boolean = false,
                               subUri: Uri? = null) {
        val name = DiskImages.nameOf(this, uri)
        pendingCopyUri = uri
        pendingFlags = flags
        openInBackground(name, target) {
            DiskImageSource.openPicked(this, uri, flags, target, readOnlyIfNotLocal, subUri)
        }
    }

    /**
     * CD-ROM のファイル選択の結果。目次ファイル (.cue・.ccd・.cdm・.mds) が含まれていれば、それが使う本体を
     * 選ばれたものの中から探し、無ければ本体を選んでもらう。本体の名前は、.cue は FILE の行、
     * ほかは目次ファイルと同じ名前で拡張子が .img (.ccd・.cdm) か .mdf (.mds) (np2kai の決まり)。
     * .cue の読み取りはブロックすることがあるのでワーカースレッドで行う。
     */
    private fun onCdPicked(target: Np2Menu.DiskTarget, uris: List<Uri>, flags: Int) {
        thread(name = "cue-check") {
            val names = uris.map { DiskImages.nameOf(this, it) }
            val cueIndex = names.indexOfFirst { CD_BODY.containsKey(it.substringAfterLast('.', "").lowercase()) }
            val cueName = if (cueIndex >= 0) names[cueIndex] else ""
            val ext = cueName.substringAfterLast('.', "").lowercase()
            val files = when {
                cueIndex < 0 -> null
                ext == "cue" -> CueSheet.files(this, uris[cueIndex])
                else -> listOf(cueName.substringBeforeLast('.') + "." + CD_BODY.getValue(ext))
            }
            runOnUiThread {
                if (gone) return@runOnUiThread
                when {
                    cueIndex < 0 && uris.size == 1 -> onDirectPicked(target, uris[0], flags)
                    cueIndex < 0 -> message(getString(R.string.cd_pick_one))
                    files == null -> menu.toast(getString(R.string.disk_not_found, cueName))
                    files.isEmpty() -> message(getString(R.string.cd_cue_nofile, cueName))
                    files.size > 1 -> message(getString(R.string.cd_cue_multi, cueName))
                    else -> {
                        val want = files[0].substringAfterLast('/').substringAfterLast(BACKSLASH)
                        val others = uris.indices.filter { it != cueIndex }
                        val bin = others.firstOrNull { names[it].equals(want, ignoreCase = true) }
                            ?: others.singleOrNull()
                        if (bin != null) {
                            onDirectPicked(target, uris[cueIndex], flags, subUri = uris[bin])
                        } else {
                            askBin(Pick(REQUEST_PICK_BIN, target, uris[cueIndex], flags), cueName, want)
                        }
                    }
                }
            }
        }
    }

    /** 目次ファイルが使う本体を選んでもらう */
    private fun askBin(p: Pick, cueName: String, binName: String) {
        dialog()
            .setTitle(R.string.cd_pick_bin_title)
            .setMessage(getString(R.string.cd_pick_bin_message, cueName, binName))
            .setPositiveButton(R.string.cd_pick_bin_button) { _, _ ->
                pending = p
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQUEST_PICK_BIN)
            }
            .setNegativeButton(R.string.cancel, null)
            .show()
    }

    private fun message(text: String) {
        dialog().setMessage(text).setPositiveButton(R.string.ok, null).show()
    }

    /** [pendingCopyUri] を選んだときの Intent の flags (読み取り専用で開き直すとき用) */
    private var pendingFlags = 0

    /** 直接開けなかったときに、コピー方式に切り替えるための URI */
    private var pendingCopyUri: Uri? = null

    /**
     * URI を開く処理はプロバイダーによってはブロックするので、ワーカースレッドで行い、
     * 少し時間がかかる場合だけ進行表示を出す。
     */
    private fun openInBackground(name: String, target: Np2Menu.DiskTarget, open: () -> DiskImageSource.Result) {
        val text = TextView(this).apply { text = getString(R.string.disk_opening, name) }
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            val pad = (20 * resources.displayMetrics.density).toInt()
            setPadding(pad, pad, pad, pad)
            addView(ProgressBar(this@Np2Activity))
            addView(text, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
                .apply { marginStart = pad })
        }
        val progress = dialog().setView(box).setCancelable(false).create()
        val showProgress = Runnable { progress.show() }
        mLayout?.postDelayed(showProgress, 300)

        thread(name = "disk-open") {
            val result = runCatching(open).getOrElse {
                Log.e(TAG, "open failed: $name", it)
                DiskImageSource.Result.NotFound(name)
            }
            runOnUiThread {
                if (gone) {
                    // 画面が作り直された。開けたものは履歴に残る。聞けなくなった NotLocal は、取っておいた権限を解放する
                    Log.i(TAG, "open finished without activity: $name")
                    if (result is DiskImageSource.Result.NotLocal) pendingCopyUri?.let { DiskImageSource.discard(this, it) }
                    return@runOnUiThread
                }
                mLayout?.removeCallbacks(showProgress)
                if (progress.isShowing) progress.dismiss()
                onOpenResult(target, result)
            }
        }
    }

    private fun onOpenResult(target: Np2Menu.DiskTarget, result: DiskImageSource.Result) {
        val copyUri = pendingCopyUri
        pendingCopyUri = null
        when (result) {
            is DiskImageSource.Result.Ok -> menu.insertDirect(target, result.entry, result.path)
            is DiskImageSource.Result.Unsupported -> dialog()
                .setTitle(R.string.disk_unsupported_title)
                .setMessage(getString(R.string.disk_unsupported_message, result.name, target.label,
                    target.extensions.sorted().joinToString(" ")))
                .setPositiveButton(R.string.ok, null)
                .show()
            is DiskImageSource.Result.NotSeekable -> {
                // CD-ROM にはコピー方式を用意していないので、開けないことだけを知らせる
                val isCd = target.kind == DiskImages.Kind.CD
                val b = dialog()
                    .setTitle(R.string.disk_not_seekable_title)
                    .setMessage(getString(if (isCd) R.string.cd_not_seekable_message
                                          else R.string.disk_not_seekable_message, result.name))
                    .setNegativeButton(if (isCd) R.string.ok else R.string.cancel, null)
                if (copyUri != null && !isCd) {
                    b.setPositiveButton(R.string.disk_copy) { _, _ -> importPicked(target, copyUri) }
                }
                b.show()
            }
            is DiskImageSource.Result.NotLocal -> {
                // 「読み取り専用で開く」以外で閉じたら、取っておいた永続権限を解放する
                var keep = false
                val b = dialog()
                    .setTitle(R.string.disk_not_local_title)
                    .setMessage(getString(R.string.disk_not_local_message, result.name))
                    .setNeutralButton(R.string.cancel, null)
                    .setOnDismissListener { if (!keep && copyUri != null) DiskImageSource.discard(this, copyUri) }
                if (copyUri != null) {
                    val flags = pendingFlags
                    b.setPositiveButton(R.string.disk_open_readonly) { _, _ ->
                        keep = true
                        onDirectPicked(target, copyUri, flags, readOnlyIfNotLocal = true)
                    }
                    b.setNegativeButton(R.string.disk_copy) { _, _ -> importPicked(target, copyUri) }
                }
                b.show()
            }
            is DiskImageSource.Result.NotFound -> menu.toast(getString(R.string.disk_not_found, result.name))
            is DiskImageSource.Result.Unavailable -> menu.showUnavailable(result.name, result.id)
        }
    }

    private fun dialog() = AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)

    // ---- ファイル管理 (ドキュメントプロバイダー) -----------------------------

    /**
     * 作業フォルダをシステムのファイル画面 (DocumentsUI) で開く。
     * Android 11 以降はファイル画面がランチャーに出ていない端末があるので、メニューから開けるようにする。
     * 開き方は端末・バージョンで受け付けるものが違うため、順に試す。
     */
    override fun onStateRestored() {
        if (::controller.isInitialized) controller.syncLocks()
    }

    override fun onKeyState(state: Int) {
        if (::controller.isInitialized) controller.onKeyState(state)
    }

    override fun openFileManager() {
        // ファイル画面は各ファイルの説明欄を表示しないので、注意点は初回だけここで案内する
        if (!settings.fileManagerNoticeShown) {
            dialog()
                .setTitle(R.string.menu_files)
                .setMessage(R.string.files_notice)
                .setPositiveButton(R.string.files_open) { _, _ ->
                    settings.fileManagerNoticeShown = true
                    startFileManager()
                }
                .setNegativeButton(R.string.cancel, null)
                .show()
            return
        }
        startFileManager()
    }

    private fun startFileManager() {
        val auth = Np2DocumentsProvider.AUTHORITY
        val root = Np2DocumentsProvider.ROOT_ID
        val intents = listOf(
            Intent(Intent.ACTION_VIEW)
                .setDataAndType(DocumentsContract.buildRootUri(auth, root), DocumentsContract.Root.MIME_TYPE_ITEM),
            Intent(Intent.ACTION_VIEW)
                .setDataAndType(DocumentsContract.buildDocumentUri(auth, root), DocumentsContract.Document.MIME_TYPE_DIR),
        )
        for (intent in intents) {
            try {
                startActivity(intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION))
                return
            } catch (e: ActivityNotFoundException) {
                Log.i(TAG, "file manager: not handled: ${intent.data} ${intent.type}")
            }
        }
        dialog()
            .setTitle(R.string.files_failed_title)
            .setMessage(getString(R.string.files_failed_message, getString(R.string.app_name)))
            .setPositiveButton(R.string.ok, null)
            .show()
    }

    // ---- ソフトキーボード ---------------------------------------------------

    private fun setupOverlay(root: ViewGroup) {
        controller = KeyboardController(this)
        // ANDROID-KBD: 今のロック状態に表示を合わせる (Activity が作り直されたとき用)。アプリの起動時は
        // エミュレータの起動処理 (レジュームの読み込みを含む) が終わったときに知らせが来るので、そこで
        // 合わせ直す (Np2Native の onLockSync)。それまでは getLockState() が 0 を返す
        controller.syncLocks()
        // ANDROID-KBD: パネルは SDL の描画面と同じ root (mLayout) に直接置く。前は画面全体を覆う
        // FrameLayout に入れていたので、L を押した指がその FrameLayout をタッチの相手にすると、2 本目の指を
        // PC-98 画面に置いても root はその指も同じ FrameLayout に渡し、さらに L のパネルに回されて捨てられた
        // (L を押したまま画面をなぞるドラッグができなかった)。root に直接置けば、root が 2 本目の指の下にある
        // 子 (SDL の描画面) を探して渡す
        leftPanel = SoftKeyboardView(this, listOf(KeyLayout.load(resources, R.xml.kbd_left)), controller)
        sidePanel = SoftKeyboardView(this, listOf(KeyLayout.load(resources, R.xml.kbd_side)), controller)
        // ANDROID-KBD: 横画面のフルキーボードは 14 列の 1 枚 (前は kbd_ext とのページ切り替えだった)
        mainKeyboard = SoftKeyboardView(this, listOf(KeyLayout.load(resources, R.xml.kbd_main)), controller)
        portraitKeyboard = SoftKeyboardView(this, listOf(KeyLayout.load(resources, R.xml.kbd_portrait)), controller)
        for (panel in allPanels) root.addView(panel)

        root.addOnLayoutChangeListener { _, l, t, r, b, ol, ot, or_, ob ->
            if (r - l != or_ - ol || b - t != ob - ot) {
                overlaySize = (r - l) to (b - t)
                root.post { placePanels(r - l, b - t) }
            }
        }
        // 切り欠き・角の情報が届いた/変わったら置き直す (insets は消費せず、子にもそのまま渡る)
        root.setOnApplyWindowInsetsListener { v, insets ->
            v.post { placePanels(overlaySize.first, overlaySize.second) }
            insets
        }
        // SDL の surfaceChanged の後に呼ばれる (コールバックは登録順)。描画面が作り直されたら再描画させる
        mSurface?.holder?.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(holder: SurfaceHolder) {}
            override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                Np2Native.requestRedraw()
            }
            override fun surfaceDestroyed(holder: SurfaceHolder) {}
        })
    }

    /** 画面の縦横に合わせて PC-98 画面とソフトキーを配置する */
    private fun placePanels(w: Int, h: Int) {
        if (w <= 0 || h <= 0) return
        if (BuildConfig.DEBUG) Log.d(TAG, "placePanels ${w}x$h safe=${safeArea()}")
        if (h > w) placePortrait(w, h) else placeLandscape(w, h)
    }

    /** 画面の切り欠き (カメラ穴) と角の丸みを避けるための余白 */
    private data class SafeArea(val left: Int, val top: Int, val right: Int, val bottom: Int)

    private fun safeArea(): SafeArea {
        val insets = window.decorView.rootWindowInsets ?: return SafeArea(0, 0, 0, 0)
        // 切り欠きの情報は Android 9 から。それより前で読むと NoSuchMethodError で落ちる
        val cutout = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) insets.displayCutout else null
        fun radius(pos: Int): Int =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) insets.getRoundedCorner(pos)?.radius ?: 0 else 0
        val tl = radius(RoundedCorner.POSITION_TOP_LEFT)
        val tr = radius(RoundedCorner.POSITION_TOP_RIGHT)
        val bl = radius(RoundedCorner.POSITION_BOTTOM_LEFT)
        val br = radius(RoundedCorner.POSITION_BOTTOM_RIGHT)
        return SafeArea(
            left = maxOf(cutout?.safeInsetLeft ?: 0, (maxOf(tl, bl) * CORNER_FACTOR).toInt()),
            top = maxOf(cutout?.safeInsetTop ?: 0, maxOf(tl, tr)),
            right = maxOf(cutout?.safeInsetRight ?: 0, (maxOf(tr, br) * CORNER_FACTOR).toInt()),
            bottom = maxOf(cutout?.safeInsetBottom ?: 0, (maxOf(bl, br) * CORNER_FACTOR).toInt()),
        )
    }

    /**
     * 横画面: PC-98 画面 (640x400 をアスペクト維持) の左右にパネルを置き、
     * フルキーボードは PC-98 画面の下部に重ねる。
     */
    private fun placeLandscape(w: Int, h: Int) {
        val dp = resources.displayMetrics.density
        val safe = safeArea()
        // 角の丸み・切り欠きの分だけ内側に寄せる (縦方向は角の丸みの分)
        val vInset = minOf(safe.bottom, (16 * dp).toInt())
        val panelH = h - vInset * 2
        val kbH = (h * settings.keyboardHeight).toInt()

        // ANDROID-KBD: 左右のパネルは必ず PC-98 画面の外に置き、同じ幅にする。
        // - 余白が足りない (正方形に近い) 画面では、パネルに最小の幅 (MIN_PANEL_DP) を取り、PC-98 画面はその間に
        //   収まるよう縮める (SDL が 16:10 を保って上下に黒い帯を出す)。前はパネルを画面に重ねていたので、
        //   画面と同じ幅のフルキーボードの左右の端が、パネルの下半分と重なっていた。
        // - カメラ穴 (切り欠き) が片側にだけある端末では、PC-98 画面をその反対側へずらす。
        // フルキーボードは PC-98 画面と同じ位置・幅なので、パネルとは重ならない。
        val avail = w - safe.left - safe.right
        val minPanel = (MIN_PANEL_DP * dp).toInt()
        val screenW = minOf(h * 16 / 10, avail - minPanel * 2).coerceAtLeast(1)
        val panelW = (avail - screenW) / 2
        val screenX = safe.left + panelW
        if (BuildConfig.DEBUG) Log.d(TAG, "placeLandscape screenW=$screenW panelW=$panelW screenX=$screenX dp=$dp")
        setSurfaceArea(0, ViewGroup.LayoutParams.MATCH_PARENT, screenX, screenW)
        leftPanel?.layoutParams = panelParams(panelW, panelH, safe.left, vInset)
        sidePanel?.layoutParams = panelParams(panelW, panelH, screenX + screenW, vInset)
        mainKeyboard?.layoutParams = RelativeLayout.LayoutParams(screenW, kbH).apply {
            addRule(RelativeLayout.ALIGN_PARENT_BOTTOM)
            addRule(RelativeLayout.ALIGN_PARENT_LEFT)
            leftMargin = screenX
        }

        show(portraitKeyboard, false)
        show(leftPanel, true)
        show(sidePanel, settings.showSide)
        show(mainKeyboard, settings.showKeyboard)
    }

    /**
     * 縦画面: SDL の描画面を画面上部 (幅いっぱい × 4:3) に縮め、
     * 残りの領域に縦画面用キーボード (旧版のフルキーボード + 操作行) を置く。
     * ANDROID-SCRN: 枠は常に 640x480 の比にする。ゲストが 640x400 のときは絵を上に寄せて下に黒い帯を出し
     * (sdl2/scrnmng.c)、640x480 (Windows 2000 のセットアップなど) のときは枠いっぱいに出す。
     * 切り替わってもソフトキーボードと絵の上端は動かない。
     */
    private fun placePortrait(w: Int, h: Int) {
        // 上端の角の丸み・カメラ穴で PC-98 画面が欠けないよう、その分だけ下げる
        val safe = safeArea()
        val screenTop = safe.top
        val screenH = w * 3 / 4
        setSurfaceArea(screenTop, screenH)
        val kbTop = screenTop + screenH
        portraitKeyboard?.layoutParams = panelParams(w, h - kbTop - safe.bottom, 0, kbTop)

        show(leftPanel, false)
        show(sidePanel, false)
        show(mainKeyboard, false)
        show(portraitKeyboard, true)
    }

    /**
     * SDL の描画面の位置と大きさを変える (SDL は surfaceChanged でウィンドウサイズを更新し、640x400 を合わせ直す)。
     * width を省くと幅いっぱい。ANDROID-KBD: 横画面では PC-98 画面の幅にして横にずらす (画面のタッチによるマウス
     * 操作は描画面の中の動きの量なので、ずらしても変わらない)
     */
    private fun setSurfaceArea(top: Int, height: Int, left: Int = 0, width: Int = ViewGroup.LayoutParams.MATCH_PARENT) {
        val surface = mSurface ?: return
        val current = surface.layoutParams as? RelativeLayout.LayoutParams
        if (current != null && current.width == width && current.height == height &&
            current.topMargin == top && current.leftMargin == left) return
        surface.layoutParams = RelativeLayout.LayoutParams(width, height).apply {
            addRule(RelativeLayout.ALIGN_PARENT_TOP)
            addRule(RelativeLayout.ALIGN_PARENT_LEFT)
            topMargin = top
            leftMargin = left
        }
    }

    /** root (RelativeLayout) の左上から left・top の位置に置く */
    private fun panelParams(width: Int, height: Int, left: Int, top: Int) =
        RelativeLayout.LayoutParams(width, height).apply {
            addRule(RelativeLayout.ALIGN_PARENT_TOP)
            addRule(RelativeLayout.ALIGN_PARENT_LEFT)
            leftMargin = left
            topMargin = top
        }

    private fun show(view: SoftKeyboardView?, visible: Boolean) {
        view ?: return
        val v = if (visible) View.VISIBLE else View.GONE
        if (view.visibility == v) return
        if (!visible) view.releaseAll()
        view.visibility = v
    }

    override fun toggleKeyboard() {
        settings.showKeyboard = toggle(mainKeyboard)
    }

    override fun toggleSide() {
        settings.showSide = toggle(sidePanel)
    }

    /** 表示を切り替え、切り替え後に表示中なら true */
    private fun toggle(view: SoftKeyboardView?): Boolean {
        view ?: return false
        val show = view.visibility != View.VISIBLE
        if (!show) view.releaseAll()
        view.visibility = if (show) View.VISIBLE else View.GONE
        return show
    }

    override fun onLockStateChanged() {
        allPanels.forEach { it.invalidate() }
    }

    // ---- 物理キー -----------------------------------------------------------

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (mBrokenLibraries) return super.dispatchKeyEvent(event)
        val down = event.action == KeyEvent.ACTION_DOWN
        val up = event.action == KeyEvent.ACTION_UP
        val first = down && event.repeatCount == 0

        // keymap ファイルの割り当ては、戻るキー (ハードウェアキーの場合) を含めて最優先
        val custom = KeyMapper.mapCustom(event)

        // 戻るキーは SDL に渡さずメニューに使う (外部マウスの右ボタン由来のものは SDL 側の処理に任せる)
        if (custom == KeyMapper.NONE && event.keyCode == KeyEvent.KEYCODE_BACK) {
            if (event.isFromSource(InputDevice.SOURCE_MOUSE)) return super.dispatchKeyEvent(event)
            if (up && !event.isCanceled) onBackAction()
            return true
        }

        when (val action = if (custom != KeyMapper.NONE) custom else KeyMapper.map(event)) {
            KeyMapper.NONE ->
                // 音量などシステムのキーは Android に任せる。それ以外 (未対応のキー) は
                // SDL の既定処理に渡すと別のキーとして解釈されうるので捨てる
                return if (event.isSystem) super.dispatchKeyEvent(event) else true
            KeyMapper.ACTION_IGNORE -> {}
            KeyMapper.ACTION_MENU -> if (up) openMenu()
            KeyMapper.ACTION_MOUSE_LEFT, KeyMapper.ACTION_MOUSE_RIGHT -> {
                val button = if (action == KeyMapper.ACTION_MOUSE_LEFT) Np2Native.MOUSE_LEFT else Np2Native.MOUSE_RIGHT
                if (first) Np2Native.mouseButton(button, true) else if (up) Np2Native.mouseButton(button, false)
            }
            KeyMapper.ACTION_STATE_SAVE -> if (up) Np2Native.saveState(Np2Menu.QUICK_SLOT)
            KeyMapper.ACTION_STATE_LOAD -> if (up) Np2Native.loadState(Np2Menu.QUICK_SLOT, false)
            KeyMapper.ACTION_VOLUME_DOWN, KeyMapper.ACTION_VOLUME_UP -> if (down) {
                val dir = if (action == KeyMapper.ACTION_VOLUME_UP) AudioManager.ADJUST_RAISE else AudioManager.ADJUST_LOWER
                (getSystemService(AUDIO_SERVICE) as AudioManager)
                    .adjustStreamVolume(AudioManager.STREAM_MUSIC, dir, AudioManager.FLAG_SHOW_UI)
            }
            else -> {
                // CAPS・カナはロック式。押すたびにソフトキーと同じロック状態を切り替え、離したときは何もしない
                if (KeyboardController.isLockKey(action)) {
                    if (first && ::controller.isInitialized) controller.toggleLock(action)
                    return true
                }
                // PC-98 キー。0x70 未満は Android のキーリピートをそのまま PC-98 のリピートとして送る
                if (down && (event.repeatCount == 0 || action < 0x70)) Np2Native.keyDown(action)
                else if (up) Np2Native.keyUp(action)
            }
        }
        return true
    }

    /**
     * デバッグ版のみ: scancode 付きの物理キー入力を adb から再現する (adb の input keyevent は scancode 0 になるため)。
     *   adb shell am broadcast -a jp.sawada.np2android.DEBUG_KEY -p jp.sawada.np2android --ei scancode 30 --ei keycode 29
     */
    private fun registerDebugKeyReceiver() {
        val receiver = object : android.content.BroadcastReceiver() {
            override fun onReceive(c: android.content.Context, i: Intent) {
                val scan = i.getIntExtra("scancode", 0)
                val code = i.getIntExtra("keycode", KeyEvent.KEYCODE_UNKNOWN)
                val t = SystemClock.uptimeMillis()
                for (action in intArrayOf(KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP)) {
                    dispatchKeyEvent(KeyEvent(t, t, action, code, 0, 0, -1, scan, 0, InputDevice.SOURCE_KEYBOARD))
                }
            }
        }
        val filter = android.content.IntentFilter("jp.sawada.np2android.DEBUG_KEY")
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            registerReceiver(receiver, filter, RECEIVER_EXPORTED)
        } else {
            @Suppress("UnspecifiedRegisterReceiverFlag")
            registerReceiver(receiver, filter)
        }
    }

    // ---- keymap ファイル (.key) ---------------------------------------------

    override fun keymapStatus(): String {
        val name = CustomKeymap.name(this) ?: return getString(R.string.keymap_default)
        return getString(R.string.keymap_name_count, name, KeyMapper.custom.size())
    }

    override fun importKeymap() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")
        @Suppress("DEPRECATION")
        startActivityForResult(intent, REQUEST_KEYMAP)
    }

    override fun clearKeymap() {
        CustomKeymap.clear(this)
        KeyMapper.custom = SparseIntArray()
        menu.toast(getString(R.string.keymap_cleared))
    }

    private fun onKeymapPicked(uri: Uri) {
        val name = DiskImages.displayName(this, uri) ?: "keymap"
        val text = runCatching {
            contentResolver.openInputStream(uri)?.use { it.readBytes().take(MAX_KEYMAP_BYTES).toByteArray() }
                ?.toString(Charsets.ISO_8859_1)   // 数字とカンマだけなので文字コードは問わない
        }.getOrNull()
        if (text == null) {
            menu.toast(getString(R.string.keymap_read_failed, name))
            return
        }
        val parsed = CustomKeymap.parse(text)
        if (parsed.entries.size() == 0) {
            menu.toast(getString(R.string.keymap_no_entries, name))
            return
        }
        CustomKeymap.save(this, name, parsed.entries)
        KeyMapper.custom = parsed.entries
        menu.toast(if (parsed.skipped > 0)
                getString(R.string.keymap_assigned_skipped, name, parsed.entries.size(), parsed.skipped)
            else getString(R.string.keymap_assigned, name, parsed.entries.size()))
    }

    // ---- 戻る操作 -----------------------------------------------------------

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        onBackAction()
    }

    /** 戻る操作: メニューを開く (np2 内蔵メニューが開いていれば閉じる) */
    private fun onBackAction() {
        // 戻るキーと OnBackInvokedCallback の両方が届く環境で二重に処理しないようにする
        val now = SystemClock.uptimeMillis()
        if (now - lastBackTime < 300) return
        lastBackTime = now
        openMenu()
    }

    // ---- 全画面 -------------------------------------------------------------

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        // 起動時の「今は開けない」の確認の答えを待つ間は SDL に知らせない (エミュレータのスレッドを始めない)
        if (!holdStart) super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }

    /** 起動時の「今は開けない」の確認の答えを待っている ([holdForUnavailable]) */
    private var holdStart = false

    /**
     * 起動時に今は開けなかったイメージを知らせ、答えが出るまでエミュレータのスレッドを始めない。
     * スレッドは SDL が「フォーカスがある」と知ったときに始まるので ([SDLActivity.handleNativeState])、
     * その印を下ろしておく。「終了」なら C のコードを一度も動かさずに閉じるので、レジューム (np2sdl2.sav)
     * も np2.cfg も書かれない (空のドライブで良いレジュームを上書きしない)。
     * SDL の Java 側の中身に頼っているので、SDL を更新したら確認し直すこと (fdd/README-ANDROID.txt)。
     */
    private fun holdForUnavailable(unavailable: List<DiskImageSource.Entry>) {
        holdStart = true
        mHasFocus = false
        menu.startupUnavailableIds = unavailable.map { it.id }.toSet()
        Log.i(TAG, "startup held: unavailable ${unavailable.map { it.name }}")
        dialog()
            .setTitle(R.string.disk_unavailable_title)
            .setMessage(getString(R.string.disk_unavailable, unavailable.joinToString("\n") { it.name }))
            .setCancelable(false)
            .setNegativeButton(R.string.disk_unavailable_continue) { _, _ ->
                Log.i(TAG, "startup: continue without unavailable disks")
                holdStart = false
                // ダイアログが閉じてフォーカスが戻ると SDL がスレッドを始める。もう戻っていたらここで知らせる
                mLayout?.post { if (!holdStart && mSDLThread == null && hasWindowFocus()) onWindowFocusChanged(true) }
            }
            .setPositiveButton(R.string.disk_unavailable_exit) { _, _ ->
                Log.i(TAG, "startup: exit without saving")
                finish()
            }
            .show()
    }

    /** ステータスバー/ナビゲーションバーを隠す（スワイプで一時表示）。 */
    private fun hideSystemBars() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.insetsController?.let {
                it.hide(WindowInsets.Type.systemBars())
                it.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    or View.SYSTEM_UI_FLAG_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN)
        }
    }

    companion object {
        private const val TAG = "np2ui"
        private const val STATE_PICK = "pick"
        private const val REQUEST_IMPORT = 1001
        private const val REQUEST_KEYMAP = 1002
        private const val REQUEST_OPEN_DIRECT = 1003
        private const val REQUEST_PICK_BIN = 1004
        /** CD-ROM の目次ファイルの拡張子と、本体の拡張子 (.cue は FILE の行に書かれた名前を使う) */
        private val CD_BODY = mapOf("cue" to "bin", "ccd" to "img", "cdm" to "img", "mds" to "mdf")
        private const val BACKSLASH = '\\'
        /** keymap ファイルの読み込み上限 (旧版の表は数 KB) */
        private const val MAX_KEYMAP_BYTES = 64 * 1024
        /**
         * 角の丸みのうち、横方向・下方向で避ける割合。半径 r の角で 45° の位置は端から r×(1-1/√2) ≒ 0.3r。
         * キーは角が丸いので、これだけ離せば欠けは目立たない。上端 (PC-98 画面) は半径いっぱい避ける。
         */
        private const val CORNER_FACTOR = 0.3f

        /** 横画面の左右のパネルの最小の幅 (dp)。右のパネルの 4 列が指で押せる幅 (a19 までの重ねていたパネルと同じ) */
        private const val MIN_PANEL_DP = 120
    }
}
