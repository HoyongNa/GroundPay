package ai.groundstudio.pay

import android.nfc.cardemulation.HostApduService
import android.os.Bundle

/**
 * GroundPay v1.2 HCE (Host Card Emulation) Service
 * AID: F047524F554E44504159 ("GROUNDPAY")
 * Implements full 3-Step 2-Way Challenge-Response NFC Distance Bounding + StrongBox/TEE ECDSA P-256:
 *   1) SELECT AID     (00 A4 04 00 0A F047524F554E44504159) -> 90 00
 *   2) CHALLENGE_FAST (80 CB 00 00 08 <8B N_r>)             -> 8B rapid reply + 90 00  [TIMED CNTVCT_EL0!]
 *   3) GET_VOUCHER    (80 CA 00 00)                         -> 160B GsFlowTxFrame + 90 00
 *   4) GET_HW_SIG     (80 CD 00 00 08 <8B N_r>)             -> 1B sigLen + ECDSA DER + 91B PubKey + 90 00
 */
class GroundPayHceService : HostApduService() {

    companion object {
        val SELECT_APDU = byteArrayOf(
            0x00, 0xA4.toByte(), 0x04, 0x00, 0x0A,
            0xF0.toByte(), 0x47, 0x52, 0x4F, 0x55, 0x4E, 0x44, 0x50, 0x41, 0x59
        )
        val GET_VOUCHER_APDU = byteArrayOf(0x80.toByte(), 0xCA.toByte(), 0x00, 0x00)

        fun buildChallengeApdu(nonce8: ByteArray): ByteArray {
            val out = ByteArray(5 + 8)
            out[0] = 0x80.toByte()
            out[1] = 0xCB.toByte()
            out[2] = 0x00
            out[3] = 0x00
            out[4] = 0x08
            System.arraycopy(nonce8, 0, out, 5, 8)
            return out
        }

        fun buildGetHwSigApdu(nonce8: ByteArray): ByteArray {
            val out = ByteArray(5 + 8)
            out[0] = 0x80.toByte()
            out[1] = 0xCD.toByte()
            out[2] = 0x00
            out[3] = 0x00
            out[4] = 0x08
            System.arraycopy(nonce8, 0, out, 5, 8)
            return out
        }

        private val SW_OK = byteArrayOf(0x90.toByte(), 0x00)
        private val SW_NOT_ARMED = byteArrayOf(0x69.toByte(), 0x85.toByte())
        private val SW_UNKNOWN = byteArrayOf(0x6D.toByte(), 0x00)

        @Volatile var isArmed: Boolean = false
        @Volatile var activeFromId: Int = 1
        @Volatile var activeToId: Int = 3
        @Volatile var activeAmount: Long = 50L
        @Volatile var activeActKind: Int = 1
        @Volatile var hceServedCount: Int = 0
        @Volatile var lastServedFrame160: ByteArray = ByteArray(0)
        @Volatile var onVoucherServed: ((Long) -> Unit)? = null
    }

    override fun processCommandApdu(commandApdu: ByteArray?, extras: Bundle?): ByteArray {
        if (commandApdu == null || commandApdu.size < 4) return SW_UNKNOWN
        HardwareKeyVault.init(applicationContext)

        // 1. SELECT AID
        if (commandApdu[0] == 0x00.toByte() &&
            commandApdu[1] == 0xA4.toByte() &&
            commandApdu[2] == 0x04.toByte() &&
            commandApdu[3] == 0x00.toByte()
        ) {
            return SW_OK
        }

        // 2. CHALLENGE_FAST (80 CB 00 00 08 <8B N_r>) -> Instant Hancke-Kuhn Fast-Phase Reply!
        if (commandApdu[0] == 0x80.toByte() && commandApdu[1] == 0xCB.toByte() && commandApdu.size >= 13) {
            val nonce8 = commandApdu.copyOfRange(5, 13)
            val reply8 = HardwareKeyVault.fastChallengeReply(nonce8)
            val out = ByteArray(10)
            System.arraycopy(reply8, 0, out, 0, 8)
            out[8] = 0x90.toByte()
            out[9] = 0x00
            return out
        }

        // 3. GET_VOUCHER (80 CA 00 00) -> ONLY served when user explicitly armed Pay mode!
        if (commandApdu[0] == 0x80.toByte() && commandApdu[1] == 0xCA.toByte()) {
            if (!isArmed) return SW_NOT_ARMED
            val frame160 = GroundPayNative.nativeBuildHceVoucher160(
                activeFromId, activeToId, activeAmount, activeActKind
            )
            lastServedFrame160 = frame160
            hceServedCount += 1
            val out = ByteArray(frame160.size + 2)
            System.arraycopy(frame160, 0, out, 0, frame160.size)
            out[frame160.size] = 0x90.toByte()
            out[frame160.size + 1] = 0x00
            return out
        }

        // 4. GET_HW_SIG (80 CD 00 00 08 <8B N_r>) -> StrongBox/TEE ECDSA P-256 Sig + Atomic Single-Shot Disarm!
        if (commandApdu[0] == 0x80.toByte() && commandApdu[1] == 0xCD.toByte() && commandApdu.size >= 13) {
            if (!isArmed) return SW_NOT_ARMED
            val nonce8 = commandApdu.copyOfRange(5, 13)
            val frame = lastServedFrame160
            if (frame.size != 160) return SW_UNKNOWN
            val msg = ByteArray(168)
            System.arraycopy(frame, 0, msg, 0, 160)
            System.arraycopy(nonce8, 0, msg, 160, 8)
            val sig = HardwareKeyVault.signEcdsaSha256(msg)
            val pub = HardwareKeyVault.getPublicKeyX509()
            if (sig.isEmpty() || pub.isEmpty() || (1 + sig.size + pub.size) > 253) return SW_UNKNOWN

            // Single-shot disarm BEFORE returning signature so accidental double-tap is impossible
            isArmed = false
            val paidAmt = activeAmount

            val out = ByteArray(1 + sig.size + pub.size + 2)
            out[0] = (sig.size and 0xFF).toByte()
            System.arraycopy(sig, 0, out, 1, sig.size)
            System.arraycopy(pub, 0, out, 1 + sig.size, pub.size)
            out[out.size - 2] = 0x90.toByte()
            out[out.size - 1] = 0x00
            onVoucherServed?.invoke(paidAmt)
            return out
        }

        return SW_UNKNOWN
    }

    override fun onDeactivated(reason: Int) {
        // Stateless HCE deactivation
    }
}
