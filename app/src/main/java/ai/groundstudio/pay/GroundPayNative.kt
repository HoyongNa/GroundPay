package ai.groundstudio.pay

object GroundPayNative {
    init {
        System.loadLibrary("groundpay_core")
    }

    @JvmStatic external fun nativeInit()
    @JvmStatic external fun nativeReadHwClockNs(): Long
    @JvmStatic external fun nativeCaptureTapRttNs(extraNs: Long): Long
    @JvmStatic external fun nativeApplyDemurrage(rateBps: Int): String
    @JvmStatic external fun nativeDistributeUbi(): String
    @JvmStatic external fun nativeLockLongInvest(walletId: Int, amount: Long): String
    @JvmStatic external fun nativeCommitTx(
        fromId: Int,
        toId: Int,
        amount: Long,
        actKind: Int,
        nonce: Long,
        rttNs: Long,
        isNfc: Boolean,
        isOffline: Boolean,
        voucherCounter: Int
    ): String
    @JvmStatic external fun nativeGetLastFrame160(): ByteArray
    @JvmStatic external fun nativeBuildHceVoucher160(
        fromId: Int,
        toId: Int,
        amount: Long,
        actKind: Int
    ): ByteArray
    @JvmStatic external fun nativeVerifyIncoming160(frameBytes: ByteArray, measuredRttNs: Long): String
    @JvmStatic external fun nativeGetStateJson(): String
    @JvmStatic external fun nativeRunChaosBench(): String
}
