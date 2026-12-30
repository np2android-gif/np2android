package jp.sawada.np2android

import android.content.Context

/**
 * ステートのディスクの確認結果 (port/np2bridge.c の checkdisks) を、確認ダイアログの文にする。
 * 1 行に 1 台、"名前\t種類\tセーブ時のファイル名\t今のファイル名\tセーブ時の ID\t今の ID"。
 * 名前は np2 の statsave.c の名前 (FDD1〜 / SASI1〜 / SCSI0〜)。種類は
 * updated (セーブ後に書き換えられた) / notfound (見つからない) / change (ロードで切り替わる) / gone (ロードで外れる)。
 * ID は仮想パス (saf:/<id>/…) の <id> で、仮想パスでなければ空。ID の列が無い行 (4 列) も読む。
 */
class StateDiskCheck(
    info: String,
    /** (ID か null, 表示名) のイメージが今は開けない (SD カードなど。[DiskImageSource.isDiskUnavailable]) */
    private val isUnavailable: (String?, String) -> Boolean = { _, _ -> false },
    /** (ID か null, 表示名) のイメージが直接オープンの履歴にある (外れても履歴から入れ直せる) */
    private val inHistory: (String?, String) -> Boolean = { _, _ -> false },
) {

    private class Line(val label: String, val kind: String, val saved: String, val now: String,
                       val savedId: String?, val nowId: String?)

    private val lines = info.lineSequence().mapNotNull { s ->
        val f = s.split('\t')
        if (f.size < 4) null
        else Line(label(f[0]), f[1], f[2], f[3], f.getOrNull(4)?.ifEmpty { null }, f.getOrNull(5)?.ifEmpty { null })
    }.toList()

    private fun Line.savedUnavailable() = isUnavailable(savedId, saved)

    /** セーブ後に書き換えられたディスクがある (ロードするとゲストのファイルシステムが壊れるおそれ) */
    val hasUpdated = lines.any { it.kind == "updated" }

    /** 確認の本文。[resume] はレジュームの確認 (false はステートのロード) */
    fun message(ctx: Context, resume: Boolean): String {
        val word = ctx.getString(if (resume) R.string.check_word_resume else R.string.check_word_load)
        val sb = StringBuilder()
        for (l in lines) {
            sb.append(ctx.getString(R.string.bullet)).append(l.label).append(": ").append(
                when (l.kind) {
                    "updated" -> ctx.getString(R.string.check_updated, l.saved)
                    "notfound" -> ctx.getString(
                        if (l.savedUnavailable()) R.string.check_unavailable else R.string.check_not_found, word, l.saved)
                    "gone" -> ctx.getString(
                        if (inHistory(l.nowId, l.now)) R.string.check_gone_history else R.string.check_gone, word, l.now)
                    else -> ctx.getString(R.string.check_change, word,
                        l.now.ifEmpty { ctx.getString(R.string.none) }, l.saved)
                }
            ).append('\n')
        }
        sb.append('\n').append(
            ctx.getString(if (hasUpdated) R.string.check_updated_warning else R.string.check_hdd_changes, word))
        val notFound = lines.filter { it.kind == "notfound" }
        if (notFound.any { it.savedUnavailable() }) {
            sb.append("\n\n")
                .append(ctx.getString(if (resume) R.string.check_reconnect_resume else R.string.check_reconnect_load))
        }
        if (notFound.any { !it.savedUnavailable() }) {
            sb.append("\n\n").append(ctx.getString(R.string.check_reselect, word))
        }
        return sb.toString()
    }

    private companion object {
        fun label(dv: String): String = when {
            dv == "SASI1" -> "HDD1"
            dv == "SASI2" -> "HDD2"
            dv == "SASI3" -> "CD-ROM"
            dv.startsWith("SASI") -> "IDE${dv.removePrefix("SASI")}"
            dv.startsWith("SCSI") -> "SCSI #${dv.removePrefix("SCSI")}"
            else -> dv   // FDD1〜
        }
    }
}
