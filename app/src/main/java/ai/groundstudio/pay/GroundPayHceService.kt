package ai.groundstudio.pay

import android.nfc.cardemulation.HostApduService
import android.os.Bundle

/**
 * GroundPay HCE (Host Card Emulation) Service
 * AID: F047524F554E44504159 ("GROUNDPAY")
 * Enables zero-server physical Phone-to-Phone 160-byte signed FlowState NFC payment.
 */
class GroundPayHceService : HostApduService() {

    companion object {
        val AID_BYTES = byteArrayOf(
            0xF0.toByte(), 0x47, 0x52, 0x4F, 0x55, 0x4E, 0x44, 0x50, 0x41, 0x59
        )
        val SELECT_APDU = byteArrayOf(
            0x00, 0xA4.toByte(), 0x04, 0x00, 0x0A,
            0xF0.toByte(), 0x47, 0x52, 0x4F, 0x55, 0x4E, 0x44, 0x50, 0x41, 0x59
        )
        val GET_VOUCHER_APDU = byteArrayOf(0x80.toByte(), 0xCA.toByte(), 0x00, 0x00)

        private val SW_OK = byteArrayOf(0x90.toByte(), 0x00)
        private val SW_UNKNOWN = byteArrayOf(0x6D.toByte(), 0x00)

        @Volatile var activeFromId: Int = 1
        @Volatile var activeToId: Int = 3
        @Volatile var activeAmount: Long = 20L
        @Volatile var activeActKind: Int = 1
        @Volatile var hceServedCount: Int = 0
        @Volatile var onVoucherServed: ((String) -> Unit)? = null
    }

    override fun processCommandApdu(commandApdu: ByteArray?, extras: Bundle?): ByteArray {
        if (commandApdu == null || commandApdu.size < 4) return SW_UNKNOWN

        // 1. SELECT AID (00 A4 04 00 0A F047524F554E44504159)
        if (commandApdu[0] == 0x00.toByte() &&
            commandApdu[1] == 0xA4.toByte() &&
            commandApdu[2] == 0x04.toByte() &&
            commandApdu[3] == 0x00.toByte()
        ) {
            return SW_OK
        }

        // 2. GET_VOUCHER (80 CA 00 00) -> 160B signed C11 GsFlowTxFrame + 90 00
        if (commandApdu[0] == 0x80.toByte() && commandApdu[1] == 0xCA.toByte()) {
            val frame160 = GroundPayNative.nativeBuildHceVoucher160(
                activeFromId, activeToId, activeAmount, activeActKind
            )
            hceServedCount += 1
            val out = ByteArray(frame160.size + 2)
            System.arraycopy(frame160, 0, out, 0, frame160.size)
            out[frame160.size] = 0x90.toByte()
            out[frame160.size + 1] = 0x00
            onVoucherServed?.invoke(
                "HCE 송출 #$hceServedCount: 지갑$activeFromId -> 부스$activeToId (${activeAmount}T, 160B)"
            )
            return out
        }

        return SW_UNKNOWN
    }

    override fun onDeactivated(reason: Int) {
        // Stateless HCE card deactivation
    }
}
