package ai.groundstudio.pay

import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.NetworkInterface
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger

/**
 * Zero-Mining, Zero-Central-Server P2P UDP Gossip Mesh (Port 9840).
 * Exchanges compact state beacons + raw 160-byte signed GsFlowTxFrame blocks
 * directly between phones on the same Wi-Fi/Hotspot LAN.
 */
class P2pGossipNode(
    val nodeId: String,
    private val getLocalState: () -> Triple<Int, String, Double>, // txCount, merkleRoot16, avgStateX
    private val onIncomingFrame: (ByteArray, String) -> Unit,
    private val onMeshUpdated: () -> Unit
) {
    data class PeerInfo(
        val nodeId: String,
        val ip: String,
        val txCount: Int,
        val merkle16: String,
        val avgX: Double,
        val lastSeenMs: Long
    )

    companion object {
        const val GOSSIP_PORT = 9840
        private val MAGIC_FRAME = "GPAYF".toByteArray(Charsets.US_ASCII) // 5B + 160B = 165B
    }

    val peers = ConcurrentHashMap<String, PeerInfo>()
    val sentBeacons = AtomicInteger(0)
    val sentFrames = AtomicInteger(0)
    val recvFrames = AtomicInteger(0)

    private val running = AtomicBoolean(false)
    @Volatile private var socket: DatagramSocket? = null
    private var rxThread: Thread? = null
    private var txThread: Thread? = null

    fun start() {
        if (!running.compareAndSet(false, true)) return
        rxThread = Thread({ runReceiver() }, "GroundPay-P2P-Rx").apply {
            isDaemon = true
            start()
        }
        txThread = Thread({ runBeaconLoop() }, "GroundPay-P2P-Tx").apply {
            isDaemon = true
            start()
        }
    }

    fun stop() {
        running.set(false)
        try { socket?.close() } catch (_: Exception) {}
        socket = null
    }

    fun getLocalIpv4(): String {
        return try {
            val ifaces = NetworkInterface.getNetworkInterfaces()
            while (ifaces != null && ifaces.hasMoreElements()) {
                val nif = ifaces.nextElement()
                if (!nif.isUp || nif.isLoopback) continue
                val addrs = nif.inetAddresses
                while (addrs.hasMoreElements()) {
                    val a = addrs.nextElement()
                    if (a is Inet4Address && !a.isLoopbackAddress) {
                        return a.hostAddress ?: "127.0.0.1"
                    }
                }
            }
            "127.0.0.1"
        } catch (_: Exception) {
            "127.0.0.1"
        }
    }

    private fun collectBroadcastTargets(): List<InetAddress> {
        val list = ArrayList<InetAddress>()
        try {
            val ifaces = NetworkInterface.getNetworkInterfaces()
            while (ifaces != null && ifaces.hasMoreElements()) {
                val nif = ifaces.nextElement()
                if (!nif.isUp || nif.isLoopback) continue
                for (ia in nif.interfaceAddresses) {
                    val bcast = ia.broadcast
                    if (bcast is Inet4Address && !list.contains(bcast)) {
                        list.add(bcast)
                    }
                }
            }
        } catch (_: Exception) {}
        try {
            val global = InetAddress.getByName("255.255.255.255")
            if (!list.contains(global)) list.add(global)
        } catch (_: Exception) {}
        return list
    }

    fun broadcastBeaconNow() {
        Thread({
            try {
                val (txCount, merkle16, avgX) = getLocalState()
                val msg = "GPAYB|$nodeId|$txCount|$merkle16|%.3f".format(avgX)
                sendUdpPayload(msg.toByteArray(Charsets.UTF_8))
                sentBeacons.incrementAndGet()
            } catch (_: Exception) {}
        }, "GroundPay-Ping").start()
    }

    fun broadcastFrame160(frame160: ByteArray) {
        if (frame160.size != 160) return
        Thread({
            try {
                val pkt = ByteArray(5 + 160)
                System.arraycopy(MAGIC_FRAME, 0, pkt, 0, 5)
                System.arraycopy(frame160, 0, pkt, 5, 160)
                sendUdpPayload(pkt)
                sentFrames.incrementAndGet()
                val (txCount, merkle16, avgX) = getLocalState()
                val msg = "GPAYB|$nodeId|$txCount|$merkle16|%.3f".format(avgX)
                sendUdpPayload(msg.toByteArray(Charsets.UTF_8))
            } catch (_: Exception) {}
        }, "GroundPay-GossipTx").start()
    }

    private fun sendUdpPayload(data: ByteArray) {
        val s = socket ?: return
        val targets = collectBroadcastTargets()
        for (addr in targets) {
            try {
                val dp = DatagramPacket(data, data.size, addr, GOSSIP_PORT)
                s.send(dp)
            } catch (_: Exception) {}
        }
    }

    private fun runBeaconLoop() {
        while (running.get()) {
            try {
                val (txCount, merkle16, avgX) = getLocalState()
                val msg = "GPAYB|$nodeId|$txCount|$merkle16|%.3f".format(avgX)
                sendUdpPayload(msg.toByteArray(Charsets.UTF_8))
                sentBeacons.incrementAndGet()
                val now = System.currentTimeMillis()
                val stale = peers.entries.filter { now - it.value.lastSeenMs > 20_000L }
                if (stale.isNotEmpty()) {
                    stale.forEach { peers.remove(it.key) }
                    onMeshUpdated()
                }
            } catch (_: Exception) {}
            try {
                Thread.sleep(4000L)
            } catch (_: InterruptedException) {
                break
            }
        }
    }

    private fun runReceiver() {
        try {
            val s = DatagramSocket(null).apply {
                reuseAddress = true
                broadcast = true
                bind(java.net.InetSocketAddress(GOSSIP_PORT))
            }
            socket = s
            val buf = ByteArray(512)
            while (running.get()) {
                val dp = DatagramPacket(buf, buf.size)
                s.receive(dp)
                val len = dp.length
                val senderIp = dp.address?.hostAddress ?: "unknown"
                if (len == 165 &&
                    buf[0] == 'G'.code.toByte() &&
                    buf[1] == 'P'.code.toByte() &&
                    buf[2] == 'A'.code.toByte() &&
                    buf[3] == 'Y'.code.toByte() &&
                    buf[4] == 'F'.code.toByte()
                ) {
                    val frame = ByteArray(160)
                    System.arraycopy(buf, 5, frame, 0, 160)
                    recvFrames.incrementAndGet()
                    onIncomingFrame(frame, senderIp)
                } else if (len > 6 && buf[0] == 'G'.code.toByte()) {
                    val str = String(buf, 0, len, Charsets.UTF_8)
                    if (str.startsWith("GPAYB|")) {
                        val parts = str.split('|')
                        if (parts.size >= 5) {
                            val pid = parts[1]
                            if (pid != nodeId) {
                                peers[pid] = PeerInfo(
                                    nodeId = pid,
                                    ip = senderIp,
                                    txCount = parts[2].toIntOrNull() ?: 0,
                                    merkle16 = parts[3],
                                    avgX = parts[4].toDoubleOrNull() ?: 0.0,
                                    lastSeenMs = System.currentTimeMillis()
                                )
                                onMeshUpdated()
                            }
                        }
                    }
                }
            }
        } catch (_: Exception) {
            // Socket closed on stop()
        }
    }
}
