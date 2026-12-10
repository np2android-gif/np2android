package jp.sawada.np2android

import android.content.Context
import android.net.ConnectivityManager
import android.net.LinkProperties
import android.net.Network
import java.net.Inet4Address

/**
 * ANDROID-LAN: 端末の DNS サーバーを、LAN (LGY-98) の NAT に渡す。
 *
 * Android には /etc/resolv.conf が無いので、NAT (libslirp) は端末の DNS サーバーを自分では知れない。
 * ConnectivityManager で今の (既定の) ネットワークを見て、DNS サーバー (IPv4) が変わるたびに渡し直す
 * (Wi-Fi とモバイルの切り替えなど)。ゲストには 10.0.2.3 が DNS として見え、NAT がここで渡した 1 つ目へ転送する。
 */
object LanDns {

    private var callback: ConnectivityManager.NetworkCallback? = null
    private var current: Network? = null

    fun start(ctx: Context) {
        if (callback != null) return
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onLinkPropertiesChanged(network: Network, lp: LinkProperties) {
                current = network
                send(lp)
            }

            override fun onLost(network: Network) {
                if (network == current) {
                    current = null
                    Np2Native.setDnsServers(null)
                }
            }
        }
        runCatching { cm.registerDefaultNetworkCallback(cb) }.onSuccess { callback = cb }
        runCatching {
            cm.activeNetwork?.let { n -> cm.getLinkProperties(n)?.let { current = n; send(it) } }
        }
    }

    fun stop(ctx: Context) {
        val cb = callback ?: return
        callback = null
        current = null
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return
        runCatching { cm.unregisterNetworkCallback(cb) }
    }

    private fun send(lp: LinkProperties) {
        val v4 = lp.dnsServers.filterIsInstance<Inet4Address>().take(4)
        val buf = ByteArray(v4.size * 4)
        v4.forEachIndexed { i, a -> a.address.copyInto(buf, i * 4) }
        Np2Native.setDnsServers(buf)
    }
}
