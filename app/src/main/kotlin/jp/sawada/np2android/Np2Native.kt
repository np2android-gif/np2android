package jp.sawada.np2android

import android.os.Handler
import android.os.Looper

/**
 * エミュレータ (libmain.so) への入口。
 *
 * 操作系はどのスレッドから呼んでもよい。ネイティブ側はコマンドを SDL のイベントキューに
 * 積むだけで、実際の処理はエミュレータスレッドで行われる (旧版のスレッド競合対策)。
 * libmain.so は [Np2Activity] (SDLActivity) がロードするので、それ以降に呼ぶこと。
 */
object Np2Native {

    // ---- キーボード (code = PC-98 キーコード 0x00-0x7F) ----
    @JvmStatic external fun keyDown(code: Int)
    @JvmStatic external fun keyUp(code: Int)
    @JvmStatic external fun releaseAllKeys()
    /**
     * CAPS (bit0)・カナ (bit1) がロックされているか (エミュレータ側の状態)。
     * ほかの呼び出しと違いキューを通さず、UI スレッドからエミュレータの変数を直接読む。読むのは
     * 1 バイトずつ 2 つだけで、途中の値になることはない。エミュレータのスレッドと重なってずれても、
     * 次の syncLocks() で合う。
     */
    @JvmStatic external fun getLockState(): Int

    // ---- マウス ----
    const val MOUSE_LEFT = 0
    const val MOUSE_RIGHT = 1

    @JvmStatic external fun mouseButton(button: Int, down: Boolean)
    /** 相対移動 (PC-98 画素単位) */
    @JvmStatic external fun mouseMove(dx: Int, dy: Int)
    /** タッチパッド操作の移動倍率 (1.0 = 指の移動量どおり) */
    @JvmStatic external fun setMouseSpeed(speed: Float)
    /**
     * 「ダブルタップ＆ドラッグ」を使うか。true (既定) なら 1 回のタップのクリックを 300ms 待ってから送る。
     * false なら待たずに送る (タップして押し直すと、ダブルクリックになる)
     */
    @JvmStatic external fun setTapDrag(enabled: Boolean)

    // ---- ディスク (path = null で取り出し) ----
    @JvmStatic external fun setFdd(drive: Int, path: String?)
    /** drive: 0x00/0x01 = SASI・IDE, 0x20-0x23 = SCSI。変更はリセットで反映される (設定は np2.cfg に保存される) */
    @JvmStatic external fun setHdd(drive: Int, path: String?)
    /** CD-ROM (IDE セカンダリ・マスター) の入れ替え。すぐに反映され、結果は [Listener.onCdResult] で通知される */
    @JvmStatic external fun setCd(path: String?)
    /**
     * 起動時に入れておく CD-ROM のパス (CD のパスは np2.cfg に保存されないため)。
     * エミュレータスレッドが動き出す前 (onCreate) に呼ぶこと。失敗したときだけ [Listener.onCdResult] が来る
     */
    @JvmStatic external fun setStartupCd(path: String?)
    /**
     * ホストドライブ (作業フォルダの HOSTDRV/ を DOS から \\HOSTDRV\ で見せる) の設定。
     * 起動時の値はエミュレータスレッドが動き出す前 (onCreate) に渡し、変更のたびにも呼ぶ。
     * 無効にするとマウント中でも外れる (ゲストで使い直すには再起動が要る)。write / delete は enabled のときだけ効く
     */
    @JvmStatic external fun setHostDrv(enabled: Boolean, write: Boolean, delete: Boolean, nt: Boolean)
    /**
     * I/O ポートを 16 ビットで見分けるか (true = PC-9821 / NP21/W の既定、false = 古い PC-98)。
     * 起動時はエミュレータスレッドが動き出す前 (onCreate) に渡す。次のリセットまたはステートロードで反映される
     */
    @JvmStatic external fun setSysIoMask(port16: Boolean)
    /** sxsi のドライブ番号。[getHdd] に渡すと、入っている CD-ROM のパスが返る */
    const val CD_DRIVE = 0x02
    /** 現在のディスクのパス (表示用。未挿入なら null) */
    @JvmStatic external fun getFdd(drive: Int): String?
    @JvmStatic external fun getHdd(drive: Int): String?
    /**
     * SAF で開いた fd を仮想パス "saf:/<id>/<name>" として登録する。fd はネイティブ側で dup するので、
     * 呼び出し後に ParcelFileDescriptor を閉じてよい。戻り値を [setFdd] / [setHdd] に渡す。
     * id は履歴が持つ固定の ID (英数字・'-'・'_')。シークできない fd などで失敗したら null。
     */
    @JvmStatic external fun safRegister(id: String, name: String, fd: Int, readOnly: Boolean): String?
    /**
     * [safRegister] で登録した [id] に、目次ファイル (.cue など) が名前で開く本体 (.bin など) を読み取り専用で付ける。
     * その ID の仮想パスのうち登録した名前以外を開くと、この fd が開く。
     * [safRegister] で登録し直すと外れるので、そのたびに付け直す。失敗したら false
     */
    @JvmStatic external fun safRegisterSub(id: String, fd: Int): Boolean
    /** 登録を解除する。使用中のドライブがあると、その後の読み書きは失敗する */
    @JvmStatic external fun safUnregister(id: String)
    /**
     * 空のディスクイメージを作る (np2 の newdisk.c)。時間がかかるのでワーカースレッドから呼ぶ。
     * [type] は NEWDISK_*、[param] は FDD なら D88 の fd_type、hdi なら SASI の型番、nhd・hdd なら MB。
     * 作れたら true。
     */
    @JvmStatic external fun createDisk(path: String, type: Int, param: Int): Boolean
    const val NEWDISK_FDD = 0
    const val NEWDISK_HDI = 1
    const val NEWDISK_NHD = 2
    const val NEWDISK_VHD = 3

    /**
     * np2 本体の拡張メモリと CPU 倍率 (np2.cfg の ExMemory・clk_mult。内蔵メニューと同じ値)。
     * [MachineCfg] の順の配列を返す。UI スレッドから呼んでよい
     */
    @JvmStatic external fun getMachineCfg(): IntArray?
    /**
     * 拡張メモリ (MB) と CPU 倍率を np2.cfg に保存する。次のリセットで反映される (勝手にはリセットしない)。
     * 範囲の外の値は無視される
     */
    @JvmStatic external fun setMachineCfg(extMem: Int, multiple: Int)

    /** [getMachineCfg] の中身 */
    class MachineCfg(a: IntArray) {
        /** np2.cfg の値 (次のリセットで反映される) */
        val extMem = a[0]
        val multiple = a[1]
        /** ベースクロック (Hz。2457600 か 1996800) */
        val baseClock = a[2]
        /** 今動いている値 (リセットかステートロードのときに決まる) */
        val runningExtMem = a[3]
        val runningMultiple = a[4]
        val maxExtMem = a[5]
        val maxMultiple = a[6]
    }

    fun machineCfg(): MachineCfg? = getMachineCfg()?.takeIf { it.size >= 7 }?.let { MachineCfg(it) }

    /**
     * 音の設定 (np2.cfg の SNDboard・opt86BRD・opt26BRD・volume_*・BEEP_vol・Latencys。内蔵メニューと同じ値)。
     * [SoundCfg] の順の配列を返す。UI スレッドから呼んでよい
     */
    @JvmStatic external fun getSoundCfg(): IntArray?
    /** ボード・86 と 26K の設定・遅れ (ms) を np2.cfg に保存する。次のリセットで反映される */
    @JvmStatic external fun setSoundCfg(board: Int, opt86: Int, opt26: Int, delayMs: Int)
    /** 音量 (FM・SSG・ADPCM・PCM・リズムは 0〜128、BEEP は 0〜3) を np2.cfg に保存し、すぐ効かせる */
    @JvmStatic external fun setSoundVol(fm: Int, ssg: Int, adpcm: Int, pcm: Int, rhythm: Int, beep: Int)

    /** [getSoundCfg] の中身 */
    class SoundCfg(a: IntArray) {
        val board = a[0]
        val opt86 = a[1]
        val opt26 = a[2]
        val volFm = a[3]
        val volSsg = a[4]
        val volAdpcm = a[5]
        val volPcm = a[6]
        val volRhythm = a[7]
        val beep = a[8]
        val delayMs = a[9]
        /** 今動いているボード (リセットかステートロードのときに決まる) */
        val runningBoard = a[10]
        val sampleHz = a[11]
    }

    fun soundCfg(): SoundCfg? = getSoundCfg()?.takeIf { it.size >= 12 }?.let { SoundCfg(it) }

    /** CPU の設定 (np2.cfg の USE_I586)。[CpuCfg] の順の配列を返す。UI スレッドから呼んでよい */
    @JvmStatic external fun getCpuCfg(): IntArray?
    /** 586 (Pentium) と名乗るかを np2.cfg に保存する。次のリセットで反映される */
    @JvmStatic external fun setCpuCfg(i586: Boolean)

    /** [getCpuCfg] の中身 */
    class CpuCfg(a: IntArray) {
        /** np2.cfg の値 (次のリセットで反映される) */
        val i586 = a[0] != 0
        /** 今動いている CPU (リセットかステートロードのときに決まる) */
        val running586 = a[1] != 0
        /** このビルドで使えるか (IA-32 版だけ) */
        val supported = a[2] != 0
    }

    fun cpuCfg(): CpuCfg? = getCpuCfg()?.takeIf { it.size >= 3 }?.let { CpuCfg(it) }

    /** CD-ROM の IDE の位置の設定 (np2.cfg の CD_PSLAVE)。[CdPosCfg] の順の配列を返す。UI スレッドから呼んでよい */
    @JvmStatic external fun getCdPosCfg(): IntArray?
    /** CD-ROM をプライマリ・スレーブ (HDD2 の場所) に置くかを np2.cfg に保存する。次のリセットで反映される */
    @JvmStatic external fun setCdPosCfg(primarySlave: Boolean)

    /** [getCdPosCfg] の中身 */
    class CdPosCfg(a: IntArray) {
        /** np2.cfg の値 (次のリセットで反映される) */
        val primarySlave = a[0] != 0
        /** 今、プライマリ・スレーブにあるか (リセットかステートロードのときに決まる) */
        val runningPrimarySlave = a[1] != 0
        /** HDD2 を選んでいるか (選んでいると、CD-ROM はセカンダリ・マスターのまま) */
        val hdd2 = a[2] != 0
    }

    fun cdPosCfg(): CdPosCfg? = getCdPosCfg()?.takeIf { it.size >= 3 }?.let { CdPosCfg(it) }

    /**
     * 画面の設定 (np2.cfg の USEGD5430・GD5430TYPE・USE98PCI。NP21/W・NP2kai と同じ名前)。[ScreenCfg] の順の配列を返す。UI スレッドから呼んでよい
     */
    @JvmStatic external fun getScreenCfg(): IntArray?
    /** ウィンドウアクセラレータ ([WAB_OFF] など) と PCI バスを np2.cfg に保存する。次のリセットで反映される */
    @JvmStatic external fun setScreenCfg(wab: Int, pci: Boolean)

    /** ウィンドウアクセラレータを使わない */
    const val WAB_OFF = 0
    /** PC-9821Xe10 内蔵の CL-GD5430 */
    const val WAB_GD5430 = 1
    /** PCI の CL-GD5446 (選んでいる間は、PCI バスもいつもオンになる) */
    const val WAB_GD5446 = 2

    /** [getScreenCfg] の中身 */
    class ScreenCfg(a: IntArray) {
        /** np2.cfg の値 ([WAB_OFF] など。次のリセットで反映される) */
        val wab = a[0]
        /** 今動いているもの ([WAB_OFF] など。リセットかステートロードのときに決まる) */
        val runningWab = a[1]
        /** このビルドで使えるか (IA-32 版だけ) */
        val supported = a[2] != 0
        /** np2.cfg の PCI バスの値。[WAB_GD5446] のときは、この値に関係なくオンになる */
        val pci = a[3] != 0
        /** 今 PCI バスがオンか (リセットかステートロードのときに決まる) */
        val runningPci = a[4] != 0
    }

    fun screenCfg(): ScreenCfg? = getScreenCfg()?.takeIf { it.size >= 5 }?.let { ScreenCfg(it) }

    /**
     * ANDROID-LAN: LAN (MELCO LGY-98) の設定 (np2.cfg の USELGY98・LGY98IRQ。NP21/W と同じ名前)。[LanCfg] の順の配列を返す。
     * UI スレッドから呼んでよい
     */
    @JvmStatic external fun getLanCfg(): IntArray?
    /** LAN を使うかと IRQ (3・5・6・12) を np2.cfg に保存する。次のリセットで反映される */
    @JvmStatic external fun setLanCfg(enabled: Boolean, irq: Int)
    /**
     * 端末の DNS サーバー (IPv4。4 バイトずつ、ネットワークのバイト順) を NAT に渡す。null か空なら「無い」。
     * どのスレッドから呼んでもよい
     */
    @JvmStatic external fun setDnsServers(addrs: ByteArray?)

    /** [getLanCfg] の中身 */
    class LanCfg(a: IntArray) {
        /** np2.cfg の値 (次のリセットで反映される) */
        val enabled = a[0] != 0
        /** 今動いているか (リセットかステートロードのときに決まる) */
        val running = a[1] != 0
        /** このビルドで使えるか (IA-32 版だけ) */
        val supported = a[2] != 0
        /** I/O ポート (10D0h など) と IRQ (np2.cfg の値) */
        val io = a[3]
        val irq = a[4]
        /** 今動いている IRQ (ステートをロードした後は、保存したときの値) */
        val runningIrq = a[5]
    }

    fun lanCfg(): LanCfg? = getLanCfg()?.takeIf { it.size >= 6 }?.let { LanCfg(it) }

    /** 使用中 (またはリセット後に使う) ディスクイメージのパス。要素は null のことがある */
    @JvmStatic external fun getDisksInUse(): Array<String?>?

    /**
     * libmain.so がロード済みか。ドキュメントプロバイダーは Activity なしでプロセスが起動することがあり、
     * そのときに external 関数を呼ぶと落ちるため、これを見てから呼ぶ。
     */
    @Volatile var loaded = false

    /**
     * エミュレータの起動処理 (レジュームの読み込みを含む) が終わり、ディスクの操作を受け付けられる。
     * それより前に送った [setFdd] などは捨てられるか、レジュームで上書きされる。
     * エミュレータのスレッドが立て、スレッドを止めた後 (Activity の onDestroy) に下ろす
     */
    @Volatile var started = false

    // ---- 本体操作 ----
    @JvmStatic external fun toggleMenu()
    /** 画面全体を描き直させる (描画面が作り直されたとき用) */
    @JvmStatic external fun requestRedraw()
    @JvmStatic external fun isMenuOpen(): Boolean
    @JvmStatic external fun reset()
    /** 結果は [Listener.onStateSaved] で通知される */
    @JvmStatic external fun saveState(slot: Int)
    /**
     * 結果は [Listener.onStateLoaded] で通知される。
     * セーブ時とディスクが違う場合は読み込まずに [Listener.onStateConflict] が来るので、
     * ユーザーが了承したら force = true で呼び直す。
     */
    @JvmStatic external fun loadState(slot: Int, force: Boolean)
    /**
     * 起動時のレジュームの確認 ([Listener.onResumeConflict]) への答え。エミュレータは答えが来るまで待っている。
     * [RESUME_LOAD] / [RESUME_SKIP] (レジュームせずに起動) / [RESUME_EXIT] (終了)
     */
    fun answerResume(answer: Int) {
        pendingResume = null
        nativeAnswerResume(answer)
    }
    @JvmStatic private external fun nativeAnswerResume(answer: Int)
    const val RESUME_LOAD = 0
    const val RESUME_SKIP = 1
    const val RESUME_EXIT = 2

    /** 答えを待っているレジュームの確認 (差分情報)。Activity が作り直されたときに出し直す */
    @Volatile
    var pendingResume: String? = null
        private set

    /** [pendingResume] が、レジュームを書いた後にゲストが HDD に書いた (読めない) 確認か */
    @Volatile
    var pendingResumeStale = false
        private set

    /**
     * ゲストが止まった (Windows のシャットダウンの後など) と知らせが来て、まだ確認の画面で答えていない。
     * Activity が作り直されたときに出し直す
     */
    @Volatile
    var pendingHalt = false

    /** エミュレータを終了する (終了後 SDLActivity が Activity を閉じる) */
    @JvmStatic external fun exit()

    // ---- ネイティブからの通知 ----

    const val LOAD_OK = 0
    const val LOAD_INCOMPATIBLE = 1
    const val LOAD_NOT_FOUND = 2
    /** 読めなかった。動いている状態はそのまま */
    const val LOAD_FAILED = 3
    /** 途中で読めなくなったので、リセットした */
    const val LOAD_FAILED_RESET = 4

    interface Listener {
        fun onStateSaved(slot: Int, success: Boolean)
        fun onStateLoaded(slot: Int, result: Int)
        /** [info] は 1 行に 1 台、"名前	種類	セーブ時	今" ([StateDiskCheck] で読む) */
        fun onStateConflict(slot: Int, info: String)
        /**
         * 起動時のレジュームでディスクが違う。[answerResume] で答えるまでエミュレータは待つ。
         * [stale] は、レジュームを書いた後にゲストが HDD に書いている (前にあるままアプリが止められた)。
         * このときエミュレータは [RESUME_LOAD] でもレジュームを読まない
         */
        fun onResumeConflict(info: String, stale: Boolean)
        /** 起動時のレジュームのステートが、今の構成では読めなかった (レジュームせずに起動した) */
        fun onResumeFailed()
        /** SAF で開いたイメージ ([path] は仮想パス) への書き込みが失敗した */
        fun onDiskError(path: String)
        /** FDD の挿入結果。[result] は FDD_MOUNTED / FDD_MOUNTED_PROTECTED / FDD_REJECTED */
        fun onFddResult(drive: Int, result: Int, path: String)
        /** リセット時に、設定されている HDD ([drive] は sxsi のドライブ番号) を開けなかった */
        fun onHddFailed(drive: Int, path: String)
        /** CD-ROM の入れ替え結果。[result] は CD_INSERTED / CD_REJECTED / CD_NO_DRIVE / CD_EJECTED */
        fun onCdResult(result: Int, path: String)
        /** ゲストの CPU が止まる例外 (トリプルフォルトなど) で、エミュレータがリセットした */
        fun onCpuReset()
        /** 起動処理 (レジュームの読み込みを含む) が終わった。CAPS・カナの表示をエミュレータに合わせる */
        fun onLockSync()
        /**
         * SHIFT・CTRL・GRPH (メカニカルの有効・無効と押されているか) が変わった。[state] は [getLockState] と
         * 同じ形 (bit2〜4 = メカニカルが有効、bit5〜7 = 押されている。並びは SHIFT・CTRL・GRPH)
         */
        fun onKeyState(state: Int)
        /**
         * ゲストが止まった ([halted] = true。確認の画面を出す)、または動き出した (false。画面を閉じる)。
         * 止まっている間、エミュレータはレジュームを書かない
         */
        fun onGuestHalted(halted: Boolean)
    }

    const val CD_INSERTED = 0
    const val CD_REJECTED = 1
    const val CD_NO_DRIVE = 2
    const val CD_EJECTED = 3

    const val FDD_MOUNTED = 0
    const val FDD_MOUNTED_PROTECTED = 1
    const val FDD_REJECTED = 2

    /** UI スレッドで呼ばれる */
    @Volatile
    var listener: Listener? = null

    /** メニューの「終了」でエミュレータが止まった (Activity 破棄による停止ではない) */
    @Volatile
    var userExited = false
        private set

    private val mainHandler = Handler(Looper.getMainLooper())

    /**
     * ANDROID-FONT: font.tmp を作るときに、エミュレータスレッドから JNI で呼ばれる。
     * 全部の字の形を返す ([FontGlyphs.render]。DotGothic16 の字。無い字は端末のフォント)。渡せなければ null
     */
    @JvmStatic
    fun renderFontGlyphs(): ByteArray? = FontGlyphs.render()

    /** エミュレータスレッドから JNI で呼ばれる。UI スレッドへ転送する */
    @JvmStatic
    fun onNativeEvent(type: Int, a: Int, b: Int, text: String?) {
        if (type == 4) {
            // SDLActivity の終了処理より前に確実に反映されるよう、post せずにここで立てる
            userExited = true
            return
        }
        if (type == 9 && b == 0) {
            pendingResumeStale = a == 1
            pendingResume = text ?: ""
        }
        if (type == 12) pendingHalt = a == 1
        // 前の画面のときに post した知らせが作り直した後に届いても間違えないよう、ここで立てる
        if (type == 11 && a == 0) started = true
        mainHandler.post {
            val l = listener ?: return@post
            when (type) {
                1 -> l.onStateSaved(a, b == 0)
                2 -> l.onStateLoaded(a, b)
                3 -> l.onStateConflict(a, text ?: "")
                5 -> l.onDiskError(text ?: "")
                6 -> l.onFddResult(a, b, text ?: "")
                7 -> l.onHddFailed(a, text ?: "")
                8 -> l.onCdResult(b, text ?: "")
                9 -> if (b == 0) l.onResumeConflict(text ?: "", a == 1) else l.onResumeFailed()
                10 -> l.onCpuReset()
                11 -> if (a == 1) l.onKeyState(b) else l.onLockSync()
                12 -> l.onGuestHalted(a == 1)
            }
        }
    }
}
