package jp.sawada.np2android

import android.app.AlertDialog
import android.content.Context
import android.graphics.Typeface
import android.widget.ScrollView
import android.widget.TextView

/**
 * 「このアプリについて」: バージョンと、アプリに含まれるソフトウェアのライセンス。
 * ライセンスの本文は assets/licenses/ にある (元のソースのライセンス文をそのまま抜き出したもの)。
 */
object AboutDialog {

    private class Component(val name: String, val license: String, val asset: String)

    private fun components(ctx: Context) = listOf(
        Component("Neko Project II / Xnp2", ctx.getString(R.string.license_bsd_modified), "np2.txt"),
        Component(ctx.getString(R.string.about_i386c), ctx.getString(R.string.license_bsd_nonaka), "i386c.txt"),
        Component(ctx.getString(R.string.about_fpu), ctx.getString(R.string.license_bsd_nonaka_simk), "fpu.txt"),
        Component("Berkeley SoftFloat 3e", ctx.getString(R.string.license_bsd_3), "softfloat3.txt"),
        Component(ctx.getString(R.string.about_np2kai), ctx.getString(R.string.license_mit_bsd), "np2kai.txt"),
        Component(ctx.getString(R.string.about_np21w), ctx.getString(R.string.license_bsd_modified_3), "np21w.txt"),
        Component(ctx.getString(R.string.about_gd54xx), ctx.getString(R.string.license_mit_bellard_suzuki), "gd54xx.txt"),
        Component(ctx.getString(R.string.about_lgy98), ctx.getString(R.string.license_mit_bellard), "lgy98.txt"),
        Component(ctx.getString(R.string.about_libslirp), ctx.getString(R.string.license_bsd_3_mit), "libslirp.txt"),
        Component("SDL2", ctx.getString(R.string.license_zlib), "sdl2.txt"),
        Component("zlib", ctx.getString(R.string.license_zlib), "zlib.txt"),
        Component(ctx.getString(R.string.about_font), "SIL Open Font License 1.1", "fonts.txt"),
    )

    private fun builder(ctx: Context) = AlertDialog.Builder(ctx, android.R.style.Theme_DeviceDefault_Dialog_Alert)

    fun show(ctx: Context) {
        val components = components(ctx)
        val labels = components.map { "${it.name}\n  ${it.license}" }.toTypedArray()
        builder(ctx)
            .setTitle(ctx.getString(R.string.about_title, BuildConfig.VERSION_NAME))
            .setItems(labels) { _, i -> showLicense(ctx, components[i]) }
            .setPositiveButton(R.string.ok, null)
            .show()
    }

    private fun showLicense(ctx: Context, c: Component) {
        val text = runCatching {
            ctx.assets.open("licenses/${c.asset}").use { it.readBytes().toString(Charsets.UTF_8) }
        }.getOrElse { ctx.getString(R.string.license_read_failed, c.asset) }
        val pad = (16 * ctx.resources.displayMetrics.density).toInt()
        val view = TextView(ctx).apply {
            setText(text)
            typeface = Typeface.MONOSPACE
            textSize = 12f
            setTextIsSelectable(true)
            setPadding(pad, pad, pad, pad)
        }
        builder(ctx)
            .setTitle(c.name)
            .setView(ScrollView(ctx).apply { addView(view) })
            .setPositiveButton(R.string.ok) { _, _ -> show(ctx) }
            .setOnCancelListener { show(ctx) }
            .show()
    }
}
