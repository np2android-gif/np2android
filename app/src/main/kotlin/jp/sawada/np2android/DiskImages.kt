package jp.sawada.np2android

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import android.util.Log
import java.io.File

/**
 * ディスクイメージの置き場所と取り込み。
 *
 * scoped storage ではエミュレータ (C の fopen) から任意の場所のファイルを開けないため、
 * SAF で選ばれたファイルはアプリ専用領域 (Android/data/<pkg>/files/disks) にコピーして使う。
 * HDD イメージへの書き込みもコピー側に行われる。
 */
object DiskImages {

    enum class Kind(val extensions: Set<String>) {
        /**
         * d88 系・fdi・dcp/dcu・nfd・fdd (Virtual98) は形式判定あり (np2kai の diskimage/)。
         * それ以外はサイズで判定されるベタイメージ (合わなければ BKDSK (hdb など) として判定)
         */
        FDD(setOf("d88", "88d", "d98", "98d", "fdi", "xdf", "hdm", "dup", "2hd", "tfd", "nfd", "fdd", "flp", "img",
            "dcp", "dcu", "hdb")),
        /**
         * SASI/IDE: thd・nhd・hdi・slh・vhd・img・raw、SCSI: hdd・nhd・hdi・hdn・hds・vhd
         * (slh・hdn・hds・vhd は np2kai の fdd/sxsihdd.c。img・raw はヘッダの無いベタで、FD と CD の img は開くときに断る)
         */
        HDD(setOf("thd", "nhd", "hdi", "hdd", "slh", "hdn", "hds", "vhd", "img", "raw")),
        /**
         * CD-ROM (np2kai の diskimage/cddfile.c・cd/ を xnp2 の fdd/sxsicd.c から使う)。
         * iso・生イメージ (2048・2352・2448 バイト/セクタ。ファイルの大きさで判定)、.bin が 1 つの .cue
         * (音楽トラックを含む)、.ccd・.cdm (+ 同じ名前の .img)、.mds (+ 同じ名前の .mdf)
         */
        CD(setOf("iso", "bin", "img", "cue", "ccd", "cdm", "mds")),
    }

    /** エミュレータの作業フォルダ (np2.cfg・ROM・ステートセーブの置き場所) */
    fun dataDir(context: Context): File =
        context.getExternalFilesDir(null) ?: context.filesDir

    /** 取り込んだディスクイメージの置き場所 */
    fun diskDir(context: Context): File = File(dataDir(context), "disks").apply { mkdirs() }

    fun matches(kind: Kind, name: String): Boolean =
        name.substringAfterLast('.', "").lowercase() in kind.extensions

    /** 取り込み済み (disks/ と作業フォルダ直下) のイメージ一覧 */
    fun list(context: Context, kind: Kind): List<File> {
        val dirs = listOf(diskDir(context), dataDir(context))
        return dirs.flatMap { dir -> dir.listFiles()?.filter { it.isFile && matches(kind, it.name) } ?: emptyList() }
            .sortedBy { it.name.lowercase() }
    }

    /** 提供元が答えた名前。答えないか、エラー (クラウドのアプリなど、提供元の例外がそのまま届く) なら null */
    fun displayName(context: Context, uri: Uri): String? = runCatching {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0) else null
        }
    }.onFailure { Log.w("NP2SAF", "display name failed: $uri", it) }.getOrNull()

    /** [displayName]。分からなければ URI の終わりから決める */
    fun nameOf(context: Context, uri: Uri): String =
        displayName(context, uri) ?: uri.lastPathSegment?.substringAfterLast('/')?.ifEmpty { null } ?: "disk"

    /** ファイル名として安全な形にする (パス区切りなどを除く) */
    fun sanitize(name: String): String =
        name.replace(Regex("""[/\\:*?"<>|\u0000-\u001f]"""), "_").trim().ifEmpty { "disk" }

    /** エミュレータに渡せるパスの長さ (UTF-8 のバイト数)。C 側の MAX_PATH (256、終わりの 0 を含む) に合わせる */
    private const val MAX_PATH_BYTES = 255

    /** [file] のパスが長すぎて、エミュレータで開けない */
    fun isPathTooLong(file: File): Boolean = file.absolutePath.toByteArray().size > MAX_PATH_BYTES

    /**
     * [dir] に置くとパスが長すぎる [name] を、拡張子を残して縮める。収まるならそのまま返す。
     * 前の部分が同じ別の名前と重ならないよう、元の名前から決まる印を付ける。拡張子を除いた名前で決めるので、
     * .ccd と .img のように拡張子だけが違う組は、縮めても組のまま
     */
    fun fitName(dir: File, name: String): String {
        if (!isPathTooLong(File(dir, name))) return name
        val dot = name.lastIndexOf('.')
        val base = if (dot > 0) name.substring(0, dot) else name
        val tail = "~%08x".format(base.hashCode()) + name.substring(base.length)
        val room = MAX_PATH_BYTES - File(dir, tail).absolutePath.toByteArray().size
        var end = 0
        var used = 0
        while (end < base.length) {
            // 「𠮷」や絵文字 (Java では 2 文字分) の途中で切らない
            val next = end + Character.charCount(base.codePointAt(end))
            used += base.substring(end, next).toByteArray().size
            if (used > room) break
            end = next
        }
        return base.substring(0, end) + tail
    }

    /**
     * [file] をエミュレータが使用中 (またはリセットの後に使う) か。直接開いたものは仮想パスなので、実体のパスでも比べる
     * (作業フォルダのファイルを「端末のファイルを直接開く」で入れることもできる)。
     * 共有ストレージは大文字と小文字を区別しない (「dos.nhd」と「DOS.NHD」は同じファイル) ので、区別せずに比べる。
     * 区別するストレージでは別のファイルでも断ることがあるが、壊れない側なのでよい
     */
    fun isInUse(file: File): Boolean {
        val real = DiskImageSource.realPathOfDisk(file.path)
        return Np2Native.getDisksInUse().orEmpty().filterNotNull()
            .any {
                it.equals(file.path, ignoreCase = true) ||
                        (real != null && DiskImageSource.realPathOfDisk(it).equals(real, ignoreCase = true))
            }
    }

    /** 上書きする先が使用中なので、差し替えなかった */
    class InUseException(file: File) : Exception("in use: ${file.name}")

    /**
     * [uri] の内容を [dest] にコピーする (呼び出し側でワーカースレッドから呼ぶこと)。
     * 途中で失敗したら中途半端なファイルを残さない。差し替える直前に [dest] が使用中なら、[InUseException] で止める。
     */
    fun copy(context: Context, uri: Uri, dest: File, onProgress: (Long) -> Unit) {
        val tmp = File(dest.parentFile, dest.name + ".part")
        try {
            context.contentResolver.openInputStream(uri).use { input ->
                requireNotNull(input) { "cannot open $uri" }
                tmp.outputStream().use { out ->
                    val buf = ByteArray(256 * 1024)
                    var total = 0L
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        out.write(buf, 0, n)
                        total += n
                        onProgress(total)
                    }
                }
            }
            if (dest.exists()) {
                if (isInUse(dest)) throw InUseException(dest)
                dest.delete()
            }
            if (!tmp.renameTo(dest)) error("rename failed: $dest")
        } finally {
            tmp.delete()
        }
    }
}
