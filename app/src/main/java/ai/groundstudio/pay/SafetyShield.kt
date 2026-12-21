package ai.groundstudio.pay

import android.content.Context
import android.hardware.display.DisplayManager
import android.media.AudioManager
import android.view.Display

/**
 * Zero-Human-Trust, Zero-Permission On-Device Anti-Voice-Phishing Sensor Shield.
 * - Detects active voice call / VoIP (AudioManager.mode) with ZERO phone/call permissions.
 * - Detects active remote-control / screen-share virtual displays (DisplayManager) with ZERO extra permissions.
 * - NEVER reads call logs, phone numbers, SMS, contacts, or audio content.
 */
object SafetyShield {
    const val HAZARD_NONE = 0
    const val HAZARD_IN_CALL = 1
    const val HAZARD_SCREEN_SHARE = 2

    fun detectHazards(context: Context): Int {
        var flags = HAZARD_NONE
        try {
            val am = context.getSystemService(Context.AUDIO_SERVICE) as? AudioManager
            if (am != null) {
                val m = am.mode
                if (m == AudioManager.MODE_IN_CALL ||
                    m == AudioManager.MODE_IN_COMMUNICATION ||
                    m == AudioManager.MODE_RINGTONE
                ) {
                    flags = flags or HAZARD_IN_CALL
                }
            }
        } catch (_: Exception) {}

        try {
            val dm = context.getSystemService(Context.DISPLAY_SERVICE) as? DisplayManager
            if (dm != null) {
                for (d in dm.displays) {
                    if (d.displayId != Display.DEFAULT_DISPLAY && d.state != Display.STATE_OFF) {
                        flags = flags or HAZARD_SCREEN_SHARE
                        break
                    }
                }
            }
        } catch (_: Exception) {}

        return flags
    }

    fun describeKo(flags: Int): String = when {
        (flags and HAZARD_IN_CALL) != 0 && (flags and HAZARD_SCREEN_SHARE) != 0 ->
            "통화 + 화면공유 감지됨 — 보이스피싱 보호 잠금"
        (flags and HAZARD_IN_CALL) != 0 ->
            "통화/보이스톡 중 — 송금·한도해제 자동 잠금"
        (flags and HAZARD_SCREEN_SHARE) != 0 ->
            "원격제어/화면공유 감지됨 — 송금 자동 잠금"
        else -> "정상 (통화·원격제어 미감지)"
    }
}
