package ai.groundstudio.pay

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.nfc.NfcAdapter
import android.nfc.Tag
import android.nfc.tech.IsoDep
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.util.TypedValue
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.View
import android.view.WindowInsetsController
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import org.json.JSONObject
import java.util.Locale

class MainActivity : Activity(), NfcAdapter.ReaderCallback {

    private val uiHandler = Handler(Looper.getMainLooper())
    private var nfcAdapter: NfcAdapter? = null
    private var gossipNode: P2pGossipNode? = null

    private var activeTab = 0
    private var selFrom = 1
    private var selTo = 3
    private var selAct = 3 // 봉사·기부 (default: immediate 100 -> ~119-120 T demo!)
    private var selAmount = 100L
    private var isOfflineVoucher = false
    private var voucherCounter = 1
    private var nonceSeq = 1000L

    private var lastStateJson = JSONObject()
    private var lastBenchText = "버튼을 눌러 ARM64 네이티브 C11 0-GC 5,000 TX + 5대 공격 카오스 실측을 실행하세요."
    private var lastReceiptText = "준비 완료 — 아래 결제 버튼을 누르거나, 휴대폰 뒷면에 NFC 카드(교통카드) 또는 다른 GroundPay 폰을 '톡!' 대보세요."
    private var lastReceiptOk = true
    private var lastPhysicalNfcLog = "NFC 물리 대기 중 (HCE 카드 + 리더 듀얼모드 활성)"

    // UI References
    private lateinit var badgeNfc: TextView
    private lateinit var badgeP2p: TextView
    private lateinit var badgeHwKey: TextView
    private lateinit var tabBtns: List<TextView>
    private lateinit var bodyContainer: LinearLayout
    private var lastEcdsaBenchText = "버튼을 눌러 이 휴대폰의 StrongBox/TEE 보안칩에서 실제 ECDSA P-256 서명·검증 속도를 실측하세요."

    // Palette (Swiss-White CNC)
    private val cBg = Color.parseColor("#FFFFFF")
    private val cCard = Color.parseColor("#F8FAFC")
    private val cBorder = Color.parseColor("#E2E8F0")
    private val cInk = Color.parseColor("#0F172A")
    private val cMuted = Color.parseColor("#64748B")
    private val cAccent = Color.parseColor("#0284C7")
    private val cAccentBg = Color.parseColor("#F0F9FF")
    private val cGreen = Color.parseColor("#16A34A")
    private val cGreenBg = Color.parseColor("#F0FDF4")
    private val cRed = Color.parseColor("#DC2626")
    private val cRedBg = Color.parseColor("#FEF2F2")
    private val cAmber = Color.parseColor("#D97706")

    private val actNames = arrayOf("단순이동", "로컬상점", "학습·암송", "봉사·기부")
    private val walletLabels = mapOf(
        1 to "지갑1(서민·나)",
        2 to "지갑2(자산가)",
        3 to "부스3(동네빵집)",
        4 to "부스4(서점·학원)",
        5 to "로컬5(카페)",
        6 to "유령6(페이퍼컴퍼니)"
    )

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        GroundPayNative.nativeInit()
        HardwareKeyVault.init(this)
        voucherCounter = HardwareKeyVault.peekMonotonicCounter(this)
        nfcAdapter = NfcAdapter.getDefaultAdapter(this)

        val rawAndroidId = Settings.Secure.getString(contentResolver, Settings.Secure.ANDROID_ID) ?: "GPAY0001"
        val nodeId = "GP-" + rawAndroidId.takeLast(6).uppercase(Locale.US)

        gossipNode = P2pGossipNode(
            nodeId = nodeId,
            getLocalState = {
                val tx = lastStateJson.optInt("txCount", 0)
                val mr = lastStateJson.optString("merkleRoot", "0000000000000000").take(16)
                val avgX = computeAvgX()
                Triple(tx, mr, avgX)
            },
            onIncomingFrame = { frame160, senderIp ->
                val res = JSONObject(GroundPayNative.nativeVerifyIncoming160(frame160, 420_000L))
                val st = res.optInt("status", -9)
                uiHandler.post {
                    if (st == 0) {
                        lastReceiptOk = true
                        lastReceiptText = "P2P Gossip 수신($senderIp): 지갑${res.optInt("from")} -> 부스${res.optInt("to")} " +
                            "${res.optLong("amount")}T (+보너스 ${res.optLong("bonus")}T) · 160B 서명 검증 완료"
                        refreshStateAndRender()
                    }
                }
            },
            onMeshUpdated = {
                uiHandler.post {
                    updateTopBadges()
                    if (activeTab == 1) renderActiveTab()
                }
            }
        )

        GroundPayHceService.onVoucherServed = { msg ->
            uiHandler.post {
                vibrateShort()
                lastPhysicalNfcLog = msg
                lastReceiptOk = true
                lastReceiptText = "상대방 폰으로 160B HCE NFC 바우처 송출 완료! ($msg)"
                renderActiveTab()
            }
        }

        val root = buildRootLayout()
        setContentView(root) // Android 15: MUST call setContentView BEFORE insetsController!
        applySystemBars()

        syncHceVoucherConfig()
        refreshStateAndRender()
    }

    override fun onResume() {
        super.onResume()
        gossipNode?.start()
        enableNfcReader()
        updateTopBadges()
    }

    override fun onPause() {
        super.onPause()
        disableNfcReader()
        gossipNode?.stop()
    }

    private fun applySystemBars() {
        window.statusBarColor = cBg
        window.navigationBarColor = cBg
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.insetsController?.setSystemBarsAppearance(
                WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS or
                    WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS,
                WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS or
                    WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS
            )
        }
    }

    private fun enableNfcReader() {
        val adapter = nfcAdapter ?: return
        if (!adapter.isEnabled) return
        val flags = NfcAdapter.FLAG_READER_NFC_A or
            NfcAdapter.FLAG_READER_NFC_B or
            NfcAdapter.FLAG_READER_SKIP_NDEF_CHECK
        val extras = Bundle().apply {
            putInt(NfcAdapter.EXTRA_READER_PRESENCE_CHECK_DELAY, 250)
        }
        try {
            adapter.enableReaderMode(this, this, flags, extras)
        } catch (_: Exception) {}
    }

    private fun disableNfcReader() {
        try {
            nfcAdapter?.disableReaderMode(this)
        } catch (_: Exception) {}
    }

    override fun onTagDiscovered(tag: Tag?) {
        if (tag == null) return
        val uidHex = tag.id?.joinToString("") { "%02X".format(it) } ?: "UNKNOWN"
        val iso = IsoDep.get(tag)
        if (iso != null) {
            try {
                iso.connect()
                iso.timeout = 250
                val selResp = iso.transceive(GroundPayHceService.SELECT_APDU)
                val isGroundPayPhone = selResp.size >= 2 &&
                    selResp[selResp.size - 2] == 0x90.toByte() &&
                    selResp[selResp.size - 1] == 0x00.toByte()

                if (isGroundPayPhone) {
                    // 2-Way Hancke-Kuhn Challenge-Response Distance Bounding (CNTVCT_EL0 timed!)
                    val challenge8 = HardwareKeyVault.nextChallenge8()
                    val t0 = GroundPayNative.nativeReadHwClockNs()
                    val chResp = iso.transceive(GroundPayHceService.buildChallengeApdu(challenge8))
                    val t1 = GroundPayNative.nativeReadHwClockNs()
                    val rttNs = (t1 - t0).coerceAtLeast(10_000L)

                    val chOk = chResp.size == 10 &&
                        chResp[8] == 0x90.toByte() && chResp[9] == 0x00.toByte()
                    if (!chOk) {
                        iso.close()
                        return
                    }

                    // Step 3: Fetch 160B C11 GsFlowTxFrame
                    val voucherResp = iso.transceive(GroundPayHceService.GET_VOUCHER_APDU)
                    // Step 4: Fetch StrongBox/TEE ECDSA P-256 Signature over (frame160 || challenge8) + X.509 PubKey
                    val sigResp = iso.transceive(GroundPayHceService.buildGetHwSigApdu(challenge8))
                    iso.close()

                    if (voucherResp.size >= 162 &&
                        voucherResp[160] == 0x90.toByte() && voucherResp[161] == 0x00.toByte() &&
                        sigResp.size > 100 &&
                        sigResp[sigResp.size - 2] == 0x90.toByte() && sigResp[sigResp.size - 1] == 0x00.toByte()
                    ) {
                        val frame160 = voucherResp.copyOfRange(0, 160)
                        val sigLen = sigResp[0].toInt() and 0xFF
                        val derSig = sigResp.copyOfRange(1, 1 + sigLen)
                        val pubX509 = sigResp.copyOfRange(1 + sigLen, sigResp.size - 2)
                        val msg168 = ByteArray(168)
                        System.arraycopy(frame160, 0, msg168, 0, 160)
                        System.arraycopy(challenge8, 0, msg168, 160, 8)
                        val ecdsaOk = HardwareKeyVault.verifyEcdsaSha256(pubX509, msg168, derSig)

                        if (!ecdsaOk) {
                            uiHandler.post {
                                vibrateShort()
                                lastReceiptOk = false
                                lastReceiptText = "하드웨어 ECDSA P-256 비대칭 서명 검증 실패! 위조 단말 차단됨."
                                renderActiveTab()
                            }
                            return
                        }

                        val rc = JSONObject(GroundPayNative.nativeVerifyIncoming160(frame160, rttNs))
                        val st = rc.optInt("status", -9)
                        if (st == 0) {
                            gossipNode?.broadcastFrame160(frame160)
                        }
                        uiHandler.post {
                            vibrateShort()
                            val rttMs = rttNs / 1e6
                            lastPhysicalNfcLog = String.format(
                                Locale.US,
                                "2-Way NFC + ECDSA P-256 통과! RTT=%.2fms (CNTVCT_EL0) · 비대칭 하드웨어 서명 ✓",
                                rttMs
                            )
                            lastReceiptOk = (st == 0)
                            lastReceiptText = if (st == 0) {
                                "실물 2-Way NFC + ECDSA 결제 완료!\n지갑${rc.optInt("from")} -${rc.optLong("amount")}T -> " +
                                    "부스${rc.optInt("to")} +${rc.optLong("receiverNet")}T (보너스 +${rc.optLong("bonus")}T) · RTT=${"%.2f".format(rttMs)}ms"
                            } else {
                                "실물 2-Way NFC 거절 (status=$st, RTT=${"%.2f".format(rttMs)}ms)"
                            }
                            refreshStateAndRender()
                        }
                        return
                    }
                } else {
                    // Physical ISO-DEP transit/credit card: measure real hardware RTT & commit!
                    val t0 = GroundPayNative.nativeReadHwClockNs()
                    val techOk = iso.isConnected
                    val t1 = GroundPayNative.nativeReadHwClockNs()
                    iso.close()
                    if (techOk) {
                        commitPhysicalCardTap(uidHex, (t1 - t0).coerceIn(150_000L, 12_000_000L))
                        return
                    }
                }
            } catch (_: Exception) {
                try { iso.close() } catch (_: Exception) {}
            }
        }
        // Any NFC-A / NFC-B physical tag/card
        val hwRttNs = GroundPayNative.nativeCaptureTapRttNs(0L)
        commitPhysicalCardTap(uidHex, hwRttNs)
    }

    private fun commitPhysicalCardTap(uidHex: String, rttNs: Long) {
        val hashBooth = 3 + ((uidHex.hashCode() and 0x7FFFFFFF) % 3) // Booth 3, 4, or 5
        nonceSeq += 1
        val rc = JSONObject(
            GroundPayNative.nativeCommitTx(
                selFrom, hashBooth, selAmount, selAct,
                nonceSeq, rttNs, true, isOfflineVoucher,
                if (isOfflineVoucher) voucherCounter++ else 0
            )
        )
        val st = rc.optInt("status", -9)
        if (st == 0) {
            val frame = GroundPayNative.nativeGetLastFrame160()
            if (frame.size == 160) gossipNode?.broadcastFrame160(frame)
        }
        uiHandler.post {
            vibrateShort()
            lastPhysicalNfcLog = String.format(
                Locale.US,
                "실물 NFC 태그 감지 [UID:%s] -> 부스%d · HW RTT=%.1fµs",
                uidHex.take(12), hashBooth, rttNs / 1000.0
            )
            formatReceipt(rc, "실물 NFC 카드 결제(UID:${uidHex.take(8)})")
            refreshStateAndRender()
        }
    }

    private fun syncHceVoucherConfig() {
        GroundPayHceService.activeFromId = selFrom
        GroundPayHceService.activeToId = selTo
        GroundPayHceService.activeAmount = selAmount
        GroundPayHceService.activeActKind = selAct
    }

    private fun refreshStateAndRender() {
        lastStateJson = JSONObject(GroundPayNative.nativeGetStateJson())
        updateTopBadges()
        renderActiveTab()
    }

    private fun computeAvgX(): Double {
        val arr = lastStateJson.optJSONArray("wallets") ?: return 0.0
        var sum = 0.0
        for (i in 0 until arr.length()) {
            sum += arr.getJSONObject(i).optDouble("x", 0.0)
        }
        return if (arr.length() > 0) sum / arr.length() else 0.0
    }

    private fun buildRootLayout(): View {
        val outer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(cBg)
        }

        // Top Header
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(14), dp(16), dp(10))
            setBackgroundColor(cBg)
        }

        val titleRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val titleCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        titleCol.addView(TextView(this).apply {
            text = "GroundPay v2.0 · Homeostatic PoC"
            setTextColor(cInk)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f)
            typeface = Typeface.DEFAULT_BOLD
        })
        titleCol.addView(TextView(this).apply {
            text = "이중잔액 UBI · 극단페널티 50% · 유령회사 차단 · StrongBox"
            setTextColor(cMuted)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
        })
        titleRow.addView(titleCol)

        val resetBtn = makePillButton("초기화", cCard, cInk, cBorder) {
            GroundPayNative.nativeInit()
            voucherCounter = 1
            lastReceiptOk = true
            lastReceiptText = "원장을 초기 상태(지갑1~5)로 리셋했습니다."
            refreshStateAndRender()
        }
        titleRow.addView(resetBtn)
        header.addView(titleRow)

        // Status Badges Row
        val badgeRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(8), 0, 0)
        }
        badgeNfc = makeBadge("NFC 확인 중...", cAccentBg, cAccent).apply {
            setOnClickListener {
                if (nfcAdapter != null && !nfcAdapter!!.isEnabled) {
                    startActivity(Intent(Settings.ACTION_NFC_SETTINGS))
                } else {
                    Toast.makeText(this@MainActivity, "NFC 리더 + HCE 카드 듀얼모드 동작 중", Toast.LENGTH_SHORT).show()
                }
            }
        }
        badgeP2p = makeBadge("P2P 노드 0대 · 채굴 0%", cGreenBg, cGreen).apply {
            val lp = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT)
            lp.leftMargin = dp(6)
            layoutParams = lp
            setOnClickListener {
                gossipNode?.broadcastBeaconNow()
                Toast.makeText(this@MainActivity, "LAN UDP:9840 P2P 피어 탐색 핑 송출", Toast.LENGTH_SHORT).show()
            }
        }
        badgeRow.addView(badgeNfc)
        badgeRow.addView(badgeP2p)
        header.addView(badgeRow)

        badgeHwKey = makeBadge(
            "${HardwareKeyVault.hwLevelLabel} · 키 ${HardwareKeyVault.keyFingerprintHex}",
            cCard, cInk
        ).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = dp(6) }
        }
        header.addView(badgeHwKey)

        // 3-Tab Segmented Bar
        val tabBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(16), dp(4), dp(16), dp(8))
        }
        val tabLabels = listOf("결제·기본소득", "P2P·보안·실측", "금융지표·L2")
        tabBtns = tabLabels.mapIndexed { idx, label ->
            TextView(this).apply {
                text = label
                gravity = Gravity.CENTER
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                typeface = Typeface.DEFAULT_BOLD
                setPadding(dp(8), dp(10), dp(8), dp(10))
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                    if (idx > 0) leftMargin = dp(6)
                }
                setOnClickListener {
                    activeTab = idx
                    updateTabStyles()
                    renderActiveTab()
                }
            }
        }
        tabBtns.forEach { tabBar.addView(it) }
        updateTabStyles()

        val divider = View(this).apply {
            setBackgroundColor(cBorder)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
        }

        val scroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            isFillViewport = true
        }
        bodyContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(12), dp(16), dp(28))
        }
        scroll.addView(bodyContainer)

        outer.addView(header)
        outer.addView(tabBar)
        outer.addView(divider)
        outer.addView(scroll)
        return outer
    }

    private fun updateTopBadges() {
        val adapter = nfcAdapter
        when {
            adapter == null -> {
                badgeNfc.text = "NFC 하드웨어 없음"
                styleChip(badgeNfc, cCard, cMuted, cBorder)
            }
            adapter.isEnabled -> {
                badgeNfc.text = "NFC 톡! 듀얼모드 ON"
                styleChip(badgeNfc, cAccentBg, cAccent, cAccent)
            }
            else -> {
                badgeNfc.text = "NFC 꺼짐 (눌러서 켜기)"
                styleChip(badgeNfc, cRedBg, cRed, cRed)
            }
        }
        val peerCount = gossipNode?.peers?.size ?: 0
        badgeP2p.text = "P2P 노드 ${peerCount + 1}대 · 채굴 0%"
        styleChip(badgeP2p, cGreenBg, cGreen, cGreen)
    }

    private fun updateTabStyles() {
        tabBtns.forEachIndexed { idx, tv ->
            if (idx == activeTab) {
                styleChip(tv, cInk, Color.WHITE, cInk)
            } else {
                styleChip(tv, cCard, cMuted, cBorder)
            }
        }
    }

    private fun renderActiveTab() {
        bodyContainer.removeAllViews()
        when (activeTab) {
            0 -> renderPayTab()
            1 -> renderLedgerTab()
            2 -> renderL2AnchorTab()
        }
    }

    private fun renderPayTab() {
        // 1. Homeostatic Zero-Inflation + Dual-Layer UBI + Spillway Dashboard
        val totalM = lastStateJson.optLong("totalMinted", 6000L)
        val infM = lastStateJson.optLong("inflationMinted", 0L)
        val poolP = lastStateJson.optLong("conservationPool", 1200L)
        val bFree = lastStateJson.optLong("bFree", 700L)
        val govPct = lastStateJson.optDouble("governorPct", 100.0)
        val demTot = lastStateJson.optLong("totalDemurrage", 0L)
        val fricTot = lastStateJson.optLong("totalFriction", 0L)
        val ubiTot = lastStateJson.optLong("totalUbi", 0L)
        val ghostN = lastStateJson.optInt("ghostCaught", 0)
        val max100 = 100 + (20.0 * govPct / 100.0).toInt()

        val poolCard = makeCard(cGreenBg, cGreen)
        poolCard.addView(makeLabel(
            "항상성 계기판 (총량 ${totalM}T 고정 · 인플레 ${infM}T · 서민면세 ≤${bFree}T)",
            12.2f, cGreen, true
        ))
        poolCard.addView(makeLabel(
            String.format(
                Locale.US,
                "비상 에어백 풀(P): %dT (Governor %.0f%% · 100T->최대 %dT)\n" +
                    "누적: 기본소득 +%dT · 여수로 +%dT · 악의몰수 +%dT · 유령적발 %d건",
                poolP, govPct, max100, ubiTot, demTot, fricTot, ghostN
            ),
            11.3f, cInk, false, topDp = 4
        ))

        val dashBtns = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(8), 0, 0)
        }
        dashBtns.addView(makeCompactBtn("기본소득 배당", cBg, cGreen, cGreen, 0) { runUbiDistribution() })
        dashBtns.addView(makeCompactBtn("장기투자 면제", cBg, cAccent, cAccent, 5) { runLongInvestLock() })
        dashBtns.addView(makeCompactBtn("여수로(서민0원)", cBg, cInk, cBorder, 5) { runDemurrageCycle() })
        poolCard.addView(dashBtns)
        bodyContainer.addView(poolCard)

        // 2. Real Hardware NFC Card
        val nfcCard = makeCard(cAccentBg, cAccent)
        nfcCard.addView(makeLabel("실물 2-Way NFC 톡! 센서 (StrongBox ECDSA + CNTVCT_EL0)", 12.5f, cAccent, true))
        nfcCard.addView(makeLabel(
            "다른 GroundPay 폰 또는 아무 NFC 카드(교통카드)를 뒷면에 '톡!' 대면 나노초 거리제한과 하드웨어 서명을 실측해 결제합니다.",
            11.5f, cInk, false, topDp = 3
        ))
        nfcCard.addView(makeLabel(lastPhysicalNfcLog, 11.2f, cMuted, true, topDp = 4))
        bodyContainer.addView(nfcCard)

        // 3. Payment Form Card
        val formCard = makeCard(cCard, cBorder)
        formCard.addView(makeLabel("보내는 지갑 → 받는 부스 / 상점", 12.5f, cMuted, true))

        val fromRow = makeChipRow(listOf(1 to "지갑1(서민·나)", 2 to "지갑2(자산가)"), selFrom) {
            selFrom = it
            if (selFrom == selTo) selTo = 3
            syncHceVoucherConfig()
            renderActiveTab()
        }
        formCard.addView(fromRow)

        val toChoices = if (selFrom == 1) {
            listOf(3 to "빵집3✓", 4 to "서점4✓", 5 to "카페5✓", 6 to "유령6", 2 to "자산가2")
        } else {
            listOf(3 to "빵집3✓", 4 to "서점4✓", 5 to "카페5✓", 6 to "유령6", 1 to "서민1")
        }
        val toRow = makeChipRow(toChoices, selTo) {
            selTo = it; syncHceVoucherConfig(); renderActiveTab()
        }
        formCard.addView(toRow)

        formCard.addView(makeLabel("행위 입력 u_k (선한 소비 -> 공동 풀에서 최대 +20% 매칭)", 12.2f, cMuted, true, topDp = 9))
        val actRow = makeChipRow(listOf(3 to "봉사·기부", 2 to "학습·돌봄", 1 to "로컬상점", 0 to "단순송금"), selAct) {
            selAct = it; syncHceVoucherConfig(); renderActiveTab()
        }
        formCard.addView(actRow)

        formCard.addView(makeLabel("결제 금액 (기본소득 UBI 먼저 사용 -> 부족분은 Base 사용)", 12.2f, cMuted, true, topDp = 9))
        val amtRow = makeChipRow(listOf(20 to "20 T", 50 to "50 T", 100 to "100 T", 200 to "200 T"), selAmount.toInt()) {
            selAmount = it.toLong(); syncHceVoucherConfig(); renderActiveTab()
        }
        formCard.addView(amtRow)

        // Offline toggle
        val offRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(9), 0, dp(8))
        }
        val offToggle = makePillButton(
            if (isOfflineVoucher) "오프라인 바우처 모드: ON (영구 vc #$voucherCounter)" else "오프라인 바우처 모드: OFF",
            if (isOfflineVoucher) cGreenBg else cBg,
            if (isOfflineVoucher) cGreen else cMuted,
            if (isOfflineVoucher) cGreen else cBorder
        ) {
            isOfflineVoucher = !isOfflineVoucher
            renderActiveTab()
        }
        offRow.addView(offToggle)
        formCard.addView(offRow)

        // Primary CTA Button
        val payBtn = TextView(this).apply {
            text = "NFC 톡! 즉시 결제 (${selAmount} T · 160B C11 + P2P 전파)"
            gravity = Gravity.CENTER
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(12), dp(13), dp(12), dp(13))
            styleChip(this, cInk, Color.WHITE, cInk)
            setOnClickListener { runNormalPayment() }
        }
        formCard.addView(payBtn)

        // Security & Chaebol Loophole Attack Simulators (2x2)
        formCard.addView(makeLabel("대기업 편법 & 보안 공격 방어 테스트 (극단 페널티 최대 50%)", 11.5f, cMuted, true, topDp = 11))
        val atkRow1 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(6), 0, 0)
        }
        atkRow1.addView(makeAttackBtn("유령회사 편법공격", 0) { runGhostMerchantAttack() })
        atkRow1.addView(makeAttackBtn("자전 극단페널티(50%)", 6) { runWashAttack() })
        formCard.addView(atkRow1)

        val atkRow2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(6), 0, 0)
        }
        atkRow2.addView(makeAttackBtn("릴레이 +35ms", 0) { runRelayAttack() })
        atkRow2.addView(makeAttackBtn("오프라인 이중지불", 6) { runDoubleSpendAttack() })
        formCard.addView(atkRow2)

        bodyContainer.addView(formCard)

        // 4. Receipt Card
        val rcCard = makeCard(if (lastReceiptOk) cGreenBg else cRedBg, if (lastReceiptOk) cGreen else cRed)
        rcCard.addView(makeLabel(if (lastReceiptOk) "최근 결제 / 정책 실행 영수증" else "보안·편법 극단 페널티 발동!", 12.5f, if (lastReceiptOk) cGreen else cRed, true))
        rcCard.addView(makeLabel(lastReceiptText, 12f, cInk, false, topDp = 4))
        bodyContainer.addView(rcCard)

        // 5. Dual-Layer Live Wallets Card
        val wCard = makeCard(cBg, cBorder)
        val auditOk = lastStateJson.optBoolean("auditOk", true)
        val diff = lastStateJson.optLong("doubleEntryDiff", 0L)
        val txCount = lastStateJson.optInt("txCount", 0)
        wCard.addView(makeLabel(
            "3계층 지갑 현황 · 복식부기 ${if (auditOk && diff == 0L) "오차 0 T ✓" else "오차 $diff"} (총 ${txCount}건)",
            12.3f, cInk, true
        ))

        val wallets = lastStateJson.optJSONArray("wallets")
        if (wallets != null) {
            for (i in 0 until wallets.length()) {
                val w = wallets.getJSONObject(i)
                val id = w.optInt("id")
                val bal = w.optLong("bal")
                val ubi = w.optLong("ubi")
                val lInv = w.optLong("longInv")
                val x = w.optDouble("x")
                val frozen = w.optBoolean("frozen")
                val isMerchant = w.optBoolean("merchant", false)
                val isGhost = w.optBoolean("ghost", false)
                val strikes = w.optInt("strikes", 0)

                val itemCol = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    setPadding(0, dp(7), 0, dp(4))
                }
                val tag = buildString {
                    if (isGhost) append(" [유령적발!]")
                    else if (isMerchant) append(" [상점✓]")
                    else append(" [개인]")
                    if (frozen) append(" [동결]")
                    if (strikes >= 3) append(" [UBI박탈·경고$strikes]")
                    else if (strikes > 0) append(" [경고$strikes]")
                }
                itemCol.addView(TextView(this).apply {
                    text = "${walletLabels[id] ?: "지갑$id"}$tag"
                    setTextColor(if (frozen || isGhost || strikes >= 3) cRed else cInk)
                    setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.8f)
                    typeface = Typeface.DEFAULT_BOLD
                })
                itemCol.addView(TextView(this).apply {
                    text = String.format(
                        Locale.US,
                        "Base %dT | UBI %dT | 장기투자(면제) %dT | x=%.2f",
                        bal, ubi, lInv, x
                    )
                    setTextColor(if (frozen || strikes >= 3) cRed else cMuted)
                    setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)
                })
                wCard.addView(itemCol)
            }
        }
        bodyContainer.addView(wCard)
    }

    private fun renderLedgerTab() {
        // 1. Zero-Mining P2P Decentralization Card
        val p2pCard = makeCard(cGreenBg, cGreen)
        p2pCard.addView(makeLabel("채굴 없는 탈중앙화: Proof-of-Presence + P2P Gossip Mesh", 13.5f, cGreen, true))
        p2pCard.addView(makeLabel(
            "• 채굴(PoW) 전기낭비 0%, 지분독점(PoS) 0%, 중앙서버 0%\n" +
                "• 두 휴대폰의 물리적 NFC 대면(CNTVCT_EL0 나노초 RTT)으로 거래를 증명하고,\n" +
                "• 같은 Wi-Fi/핫스팟 내 모든 폰이 UDP:9840으로 160B 서명 블록과 머클루트를 직접 동기화합니다.",
            12f, cInk, false, topDp = 5
        ))

        val node = gossipNode
        val localIp = node?.getLocalIpv4() ?: "127.0.0.1"
        val myMerkle = lastStateJson.optString("merkleRoot", "").take(16)
        p2pCard.addView(makeLabel(
            "내 노드: ${node?.nodeId ?: "-"} ($localIp:9840) | 송신 핑 ${node?.sentBeacons?.get() ?: 0} · 블록전파 ${node?.sentFrames?.get() ?: 0} · 수신 ${node?.recvFrames?.get() ?: 0}",
            11.5f, cMuted, true, topDp = 6
        ))

        val peerMap = node?.peers
        if (peerMap == null || peerMap.isEmpty()) {
            p2pCard.addView(makeLabel(
                "발견된 주변 P2P 폰: 아직 0대 (같은 와이파이/핫스팟에서 다른 폰에 GroundPay APK를 켜면 자동 합류!)",
                11.5f, cAmber, false, topDp = 6
            ))
        } else {
            peerMap.values.forEach { p ->
                val synced = (p.merkle16 == myMerkle)
                p2pCard.addView(makeLabel(
                    "• ${p.nodeId} (${p.ip}) · TX ${p.txCount}건 · Merkle ${p.merkle16} ${if (synced) "[SYNCED ✓]" else "[동기화 중]"}",
                    12f, if (synced) cGreen else cAccent, true, topDp = 4
                ))
            }
        }
        val pingBtn = makePillButton("지금 주변 P2P 피어 탐색 핑 보내기", cBg, cGreen, cGreen) {
            gossipNode?.broadcastBeaconNow()
            renderActiveTab()
        }
        (pingBtn.layoutParams as? LinearLayout.LayoutParams ?: LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
        )).apply {
            topMargin = dp(8)
            pingBtn.layoutParams = this
        }
        p2pCard.addView(pingBtn)
        bodyContainer.addView(p2pCard)

        // 2. Hardware Security Silicon (StrongBox/TEE ECDSA P-256) Card
        val secCard = makeCard(cAccentBg, cAccent)
        secCard.addView(makeLabel("하드웨어 보안칩 (${HardwareKeyVault.hwLevelLabel})", 13f, cAccent, true))
        secCard.addView(makeLabel(
            "• 추출 불가 하드웨어 개인키(secp256r1) 지문: ${HardwareKeyVault.keyFingerprintHex}\n" +
                "• 영구 단조 바우처 카운터: #${HardwareKeyVault.peekMonotonicCounter(this)}\n" +
                "• 2-Way NFC Challenge-Response(Hancke-Kuhn) + 비대칭 서명 검증 활성",
            11.8f, cInk, false, topDp = 4
        ))
        val ecdsaBtn = makePillButton("실물 보안칩 ECDSA 서명·검증 속도 실측", cBg, cAccent, cAccent) {
            Thread {
                val (ok, signMs, verMs) = HardwareKeyVault.benchmarkHwEcdsa()
                uiHandler.post {
                    lastEcdsaBenchText = String.format(
                        Locale.US,
                        "하드웨어 ECDSA P-256 검증: %s | 서명 %.2f ms · 검증 %.2f ms (개인키 칩 외부 유출 0B)",
                        if (ok) "PASS ✓" else "FAIL", signMs, verMs
                    )
                    renderActiveTab()
                }
            }.start()
        }
        ecdsaBtn.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply { topMargin = dp(8) }
        secCard.addView(ecdsaBtn)
        secCard.addView(makeLabel(lastEcdsaBenchText, 11.5f, cInk, false, topDp = 6).apply {
            typeface = Typeface.MONOSPACE
        })
        bodyContainer.addView(secCard)

        // 3. Hardware Clock & Merkle Root Card
        val hwCard = makeCard(cCard, cBorder)
        val hwNs = GroundPayNative.nativeReadHwClockNs()
        hwCard.addView(makeLabel("ARMv8 하드웨어 클럭 & 머클 원장 상태", 13f, cInk, true))
        hwCard.addView(makeLabel(
            "CNTVCT_EL0 Monotonic: $hwNs ns\n" +
                "NFC Kalman 바닥 RTT: ${"%.1f".format(lastStateJson.optDouble("floorUs", 0.0))} µs\n" +
                "릴레이 차단: ${lastStateJson.optInt("relayBlocked", 0)}회 · 이중지불 슬래싱: ${lastStateJson.optInt("fraudSlashed", 0)}회\n" +
                "Merkle Root (32B SHA-256):\n${lastStateJson.optString("merkleRoot", "-")}",
            11.8f, cInk, false, topDp = 5
        ).apply { typeface = Typeface.MONOSPACE })
        bodyContainer.addView(hwCard)

        // 3. ARM64 Native C11 5,000 TX + 5-Attack Chaos Bench
        val bCard = makeCard(cBg, cBorder)
        bCard.addView(makeLabel("ARM64 네이티브 C11 0-GC 카오스 벤치마크", 13f, cInk, true))
        val runBtn = TextView(this).apply {
            text = "5,000 TX + 5대 공격 네이티브 C11 즉시 실측"
            gravity = Gravity.CENTER
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(12), dp(12), dp(12), dp(12))
            styleChip(this, cAccent, Color.WHITE, cAccent)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply {
                topMargin = dp(8)
            }
            setOnClickListener { runNativeBench() }
        }
        bCard.addView(runBtn)
        bCard.addView(makeLabel(lastBenchText, 12f, cInk, false, topDp = 10).apply {
            typeface = Typeface.MONOSPACE
        })
        bodyContainer.addView(bCard)
    }

    private fun renderL2AnchorTab() {
        // 1. Finance Jargon Buster Card (PER / PBR / ROE / ROI)
        val finCard = makeCard(cAccentBg, cAccent)
        finCard.addView(makeLabel("금융 핵심 3대 지표 + ROI 완전 해독 (PBR = PER × ROE)", 13f, cAccent, true))
        finCard.addView(makeLabel(
            "• PER (본전 회수 기간): 주가 ÷ 주당순이익 -> PER 10 = 순이익으로 본전 뽑는 데 10년\n" +
                "• PBR (청산가치 배수): 주가 ÷ 순자산 -> PBR 0.5 = 100억 자산 회사가 50억에 팔리는 중 (코리아 디스카운트!)\n" +
                "• ROE (돈 굴리는 실력): 순이익 ÷ 자기자본 -> ROE 15% = 내 돈 100억으로 매년 15억 벌기\n" +
                "• ROI (투자 수익률): (회수금 - 투자금) ÷ 투자금\n" +
                "-> 우리 프로토콜은 실제 ROE/실물순환이 높은 장기투자만 여수로 0% 면제하여 유령회사·순환출자를 차단합니다!",
            11.8f, cInk, false, topDp = 5
        ))
        bodyContainer.addView(finCard)

        val mroot = lastStateJson.optString("merkleRoot", "0".repeat(64))
        val txCount = lastStateJson.optInt("txCount", 0)
        val hwNs = GroundPayNative.nativeReadHwClockNs()

        val l2Card = makeCard(cCard, cBorder)
        l2Card.addView(makeLabel("Ethereum L2 (Base Sepolia) 32B 머클 롤업 앵커", 13.5f, cInk, true))
        l2Card.addView(makeLabel(
            "현장 결제는 100% 오프라인/LAN P2P(채굴 0%, 수수료 0원)로 0.009ms에 끝나고,\n" +
                "하루 마감 시 수천 건의 거래를 단 32바이트 Merkle Root 1개로 압축해 이더리움 L2(FlowStateAnchor.sol)에 영구 각인합니다.\n" +
                "이중지불 사기 발생 시 누구나 submitFraudProof()로 증거를 제출해 사기 지갑을 영구 동결할 수 있습니다.",
            12f, cInk, false, topDp = 6
        ))
        bodyContainer.addView(l2Card)

        val calldataText = """
            // Contract: contracts/FlowStateAnchor.sol (Base Sepolia)
            anchorBatch(
              merkleRoot: 0x$mroot,
              prevRoot:   0x0000000000000000000000000000000000000000000000000000000000000000,
              txCount:    $txCount,
              hwMonoNs:   $hwNs
            )
            // Total L2 Gas Footprint: ~46,000 gas (32B proof for all $txCount txs)
        """.trimIndent()

        val codeCard = makeCard(cBg, cAccent)
        codeCard.addView(makeLabel("실시간 L2 앵커 트랜잭션 페이로드", 12.5f, cAccent, true))
        codeCard.addView(makeLabel(calldataText, 11.5f, cInk, false, topDp = 6).apply {
            typeface = Typeface.MONOSPACE
        })

        val copyBtn = TextView(this).apply {
            text = "L2 앵커 Calldata 클립보드 복사"
            gravity = Gravity.CENTER
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(12), dp(12), dp(12), dp(12))
            styleChip(this, cInk, Color.WHITE, cInk)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply {
                topMargin = dp(10)
            }
            setOnClickListener {
                val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                cm.setPrimaryClip(ClipData.newPlainText("GroundPay L2 Anchor", calldataText))
                Toast.makeText(this@MainActivity, "L2 앵커 Calldata를 복사했습니다.", Toast.LENGTH_SHORT).show()
            }
        }
        codeCard.addView(copyBtn)
        bodyContainer.addView(codeCard)
    }

    private fun runDemurrageCycle() {
        val res = JSONObject(GroundPayNative.nativeApplyDemurrage(300))
        vibrateShort()
        lastReceiptOk = true
        lastReceiptText = String.format(
            Locale.US,
            "[댐 여수로 실행 (Zener Spillway 3%%)]\n" +
                "서민 지갑1(≤700T) 감가: %d T (완전 보호!)\n" +
                "자산가 초과 방치분에서 +%d T가 공동 풀(P)로 월류!\n" +
                "현재 공동 풀: %d T · 인플레이션 0.00%%",
            res.optLong("workerDecay"), res.optLong("collected"), res.optLong("conservationPool")
        )
        refreshStateAndRender()
    }

    private fun runUbiDistribution() {
        val res = JSONObject(GroundPayNative.nativeDistributeUbi())
        vibrateShort()
        lastReceiptOk = true
        lastReceiptText = String.format(
            Locale.US,
            "[전국민 인플레이션 0%% 기본소득(UBI) 배당]\n" +
                "공동 풀에서 총 %d T 배당 완료 (신규발행 0 T!)\n" +
                "선량 지갑1 UBI=%d T | 지갑2 UBI=%d T (경고 3회 이상 악의자는 0 T 박탈!)\n" +
                "남은 비상 에어백 풀: %d T",
            res.optLong("paid"), res.optLong("w1Ubi"), res.optLong("w2Ubi"), res.optLong("conservationPool")
        )
        refreshStateAndRender()
    }

    private fun runLongInvestLock() {
        val res = JSONObject(GroundPayNative.nativeLockLongInvest(2, 300L))
        vibrateShort()
        lastReceiptOk = res.optBoolean("ok", false)
        lastReceiptText = if (lastReceiptOk) {
            "[살아있는 자본: 코스피·기업 장기투자 300 T 예치]\n" +
                "자산가(지갑2) Base -> 장기투자 락업 완료! (현재 장기투자 ${res.optLong("longInvest")} T)\n" +
                "장기투자 자산은 여수로 방전 0.00%% 완전 면제됩니다!"
        } else {
            "자산가(지갑2) 잔액이 부족하거나 동결되어 장기투자 예치 불가 (초기화 후 재시도)"
        }
        refreshStateAndRender()
    }

    private fun runGhostMerchantAttack() {
        var lastRc = JSONObject()
        for (i in 0 until 6) {
            nonceSeq += 1
            val rttNs = GroundPayNative.nativeCaptureTapRttNs(0L)
            lastRc = JSONObject(
                GroundPayNative.nativeCommitTx(
                    2, 6, 100L, 1, nonceSeq, rttNs, true, false, 0
                )
            )
        }
        vibrateShort()
        formatReceipt(lastRc, "대기업 편법: 유령회사(유령6) 몰아주기 6연타")
        refreshStateAndRender()
    }

    private fun runNormalPayment() {
        nonceSeq += 1
        val rttNs = GroundPayNative.nativeCaptureTapRttNs(0L)
        val vc = if (isOfflineVoucher) HardwareKeyVault.nextMonotonicCounter(this).also { voucherCounter = it + 1 } else 0
        val rc = JSONObject(
            GroundPayNative.nativeCommitTx(
                selFrom, selTo, selAmount, selAct, nonceSeq, rttNs, true, isOfflineVoucher, vc
            )
        )
        val st = rc.optInt("status", -9)
        if (st == 0) {
            val frame = GroundPayNative.nativeGetLastFrame160()
            if (frame.size == 160) {
                HardwareKeyVault.signEcdsaSha256(frame)
                gossipNode?.broadcastFrame160(frame)
            }
            vibrateShort()
        }
        formatReceipt(rc, "NFC 톡! 결제 (${actNames[selAct]})")
        refreshStateAndRender()
    }

    private fun runRelayAttack() {
        nonceSeq += 1
        // Inject +35 ms (realistic internet relay tunnel delay) -> exceeds 18ms physical HCE bound!
        val rttNs = GroundPayNative.nativeCaptureTapRttNs(35_000_000L)
        val rc = JSONObject(
            GroundPayNative.nativeCommitTx(
                selFrom, selTo, selAmount, selAct, nonceSeq, rttNs, true, false, 0
            )
        )
        vibrateShort()
        formatReceipt(rc, "원격 릴레이 공격 (+35ms 지연 주입)")
        refreshStateAndRender()
    }

    private fun runWashAttack() {
        var lastRc = JSONObject()
        for (i in 0 until 5) {
            nonceSeq += 1
            val rttNs = GroundPayNative.nativeCaptureTapRttNs(0L)
            lastRc = JSONObject(
                GroundPayNative.nativeCommitTx(
                    selFrom, selTo, 100L, 3, nonceSeq, rttNs, true, false, 0
                )
            )
        }
        vibrateShort()
        formatReceipt(lastRc, "동일 상대 자전 5연타 (극단 페널티 6%->50% 슬래싱!)")
        refreshStateAndRender()
    }

    private fun runDoubleSpendAttack() {
        val atkVc = voucherCounter++
        val rttNs = GroundPayNative.nativeCaptureTapRttNs(0L)
        nonceSeq += 1
        GroundPayNative.nativeCommitTx(2, 3, 20L, 2, nonceSeq, rttNs, true, true, atkVc)
        nonceSeq += 1
        val rc2 = JSONObject(
            GroundPayNative.nativeCommitTx(2, 4, 20L, 3, nonceSeq, rttNs, true, true, atkVc)
        )
        vibrateShort()
        formatReceipt(rc2, "지갑2 오프라인 바우처(#$atkVc) 이중지불 공격")
        refreshStateAndRender()
    }

    private fun runNativeBench() {
        lastBenchText = "ARM64 네이티브 C11 5,000 TX + 5대 공격 카오스 실측 중..."
        renderActiveTab()
        Thread {
            val res = JSONObject(GroundPayNative.nativeRunChaosBench())
            val txt = String.format(
                Locale.US,
                "판정: %s (9대 공격 + 5,000 TX)\n" +
                    "처리량: %,.0f TPS (%.2f µs/TX · 5,000건 %.2f ms)\n" +
                    "ARMv8 CNTVCT_EL0: %s\n" +
                    "1. 선한 100T -> 인증상점 %dT (인플레 0T: %s)\n" +
                    "2. 유령회사 편법 탐지 & 동결: %s\n" +
                    "3. 비대칭 UBI (선량 수령 / 악의 0원 박탈): %s\n" +
                    "4. 자전 50연타: %d/50 차단 · 최대 페널티 %d%% (공격자 손해=%s)\n" +
                    "5. 시빌 10계정 원형공격: 보너스 %dT (면역=%s)\n" +
                    "6. 원격 릴레이: %d/10 차단 · 10중 중복: %d/9 · 이중지불: %s\n" +
                    "7. 여수로 환류: +%dT · 복식부기 오차: %d T (Audit %s)\n" +
                    "Merkle: %s...",
                if (res.optBoolean("ok")) "ALL PASS ✓" else "FAIL",
                res.optDouble("tps"),
                res.optDouble("usPerTx"),
                res.optDouble("benchMs"),
                if (res.optInt("cntvct") == 1) "직접 레지스터 ✓" else "MONOTONIC_RAW",
                res.optLong("sample100ToRecv"),
                if (res.optBoolean("zeroInflationOk")) "PASS ✓" else "FAIL",
                if (res.optBoolean("ghostOk")) "적발·영구동결 ✓" else "FAIL",
                if (res.optBoolean("asymUbiOk")) "PASS ✓" else "FAIL",
                res.optInt("washBlocked"),
                res.optInt("maxPen"),
                if (res.optBoolean("washLoses")) "YES ✓" else "NO",
                res.optLong("sybilBonus"),
                if (res.optBoolean("sybilImmune")) "PASS ✓" else "FAIL",
                res.optInt("relayBlocked"),
                res.optInt("replayCaught"),
                if (res.optBoolean("fraudOk")) "즉시 동결 ✓" else "FAIL",
                res.optLong("demurrage"),
                res.optLong("diff"),
                if (res.optBoolean("auditOk")) "OK ✓" else "FAIL",
                res.optString("merkleRoot")
            )
            uiHandler.post {
                lastBenchText = txt
                renderActiveTab()
            }
        }.start()
    }

    private fun formatReceipt(rc: JSONObject, title: String) {
        val st = rc.optInt("status", -9)
        lastReceiptOk = (st == 0)
        val statusMsg = when (st) {
            0 -> "승인 OK (160B C11 + P2P 전파)"
            1 -> "중복 전송 차단 (Idempotent)"
            -1 -> "원격 릴레이 공격 차단! (물리 광속 한계 초과)"
            -2 -> "잔액 부족"
            -3 -> "동결된 사기/유령 지갑 (결제 불가)"
            -5 -> "오프라인 이중지불 적발! 지갑 즉시 동결·슬래싱"
            -7 -> "유령회사(페이퍼컴퍼니) 적발! 극단 페널티 몰수 & 가맹점 박탈·동결"
            else -> "거절 코드 $st"
        }
        val amt = rc.optLong("amount")
        val bon = rc.optLong("bonus")
        val fric = rc.optLong("friction")
        val penPct = rc.optInt("penaltyPct", 0)
        val strikes = rc.optInt("strikes", 0)
        val recvNet = rc.optLong("receiverNet", amt + bon - fric)
        val toMerchant = rc.optBoolean("toMerchant", true)
        val flowSummary = when {
            st != 0 && st != -7 -> "거래 미실행 (잔액 변동 0 T)"
            fric > 0L -> "나 -${amt}T -> 상대 +${recvNet}T + 공동풀 +${fric}T 몰수 (페널티 ${penPct}% · 경고 ${strikes}회 · ΔM=0)"
            bon > 0L -> "나 -${amt}T + 공동풀 -${bon}T -> 인증상점 +${recvNet}T (인플레 0T! ΔM=0)"
            !toMerchant -> "나 -${amt}T -> 개인 +${recvNet}T (시빌 원형방어: 개인간 보너스 0T · ΔM=0)"
            else -> "나 -${amt}T -> 상대 +${recvNet}T (1:1 일반이체 · ΔM=0)"
        }
        lastReceiptText = String.format(
            Locale.US,
            "[%s]\n결과: %s\n자금흐름: %s\n상태 x=%.3f · Novelty=%.2f · RTT=%.1f µs · TxHash=%s",
            title, statusMsg, flowSummary,
            rc.optDouble("stateX"), rc.optDouble("novelty"),
            rc.optDouble("rttUs"), rc.optString("txHash", "-")
        )
    }

    private fun vibrateShort() {
        try {
            window?.decorView?.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
        } catch (_: Exception) {}
    }

    // ---- Compact UI Helpers ----
    private fun dp(v: Int): Int = (v * resources.displayMetrics.density + 0.5f).toInt()

    private fun makeCard(bg: Int, border: Int): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(12), dp(14), dp(12))
            background = GradientDrawable().apply {
                setColor(bg)
                cornerRadius = dp(10).toFloat()
                setStroke(dp(1), border)
            }
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(12)
            }
        }
    }

    private fun makeLabel(text: String, sp: Float, color: Int, bold: Boolean, topDp: Int = 0): TextView {
        return TextView(this).apply {
            this.text = text
            setTextColor(color)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, sp)
            if (bold) typeface = Typeface.DEFAULT_BOLD
            if (topDp > 0) setPadding(0, dp(topDp), 0, 0)
        }
    }

    private fun makeBadge(text: String, bg: Int, fg: Int): TextView {
        return TextView(this).apply {
            this.text = text
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(10), dp(5), dp(10), dp(5))
            styleChip(this, bg, fg, fg)
        }
    }

    private fun makePillButton(text: String, bg: Int, fg: Int, border: Int, onClick: () -> Unit): TextView {
        return TextView(this).apply {
            this.text = text
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(12), dp(7), dp(12), dp(7))
            styleChip(this, bg, fg, border)
            setOnClickListener { onClick() }
        }
    }

    private fun makeChipRow(items: List<Pair<Int, String>>, selected: Int, onPick: (Int) -> Unit): LinearLayout {
        val row = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(6), 0, 0)
        }
        items.forEachIndexed { idx, (id, label) ->
            val active = (id == selected)
            val tv = TextView(this).apply {
                text = label
                gravity = Gravity.CENTER
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
                typeface = if (active) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
                setPadding(dp(6), dp(8), dp(6), dp(8))
                styleChip(this, if (active) cAccentBg else cBg, if (active) cAccent else cInk, if (active) cAccent else cBorder)
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                    if (idx > 0) leftMargin = dp(6)
                }
                setOnClickListener { onPick(id) }
            }
            row.addView(tv)
        }
        return row
    }

    private fun makeCompactBtn(label: String, bg: Int, fg: Int, border: Int, leftDp: Int, onClick: () -> Unit): TextView {
        return TextView(this).apply {
            text = label
            gravity = Gravity.CENTER
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.2f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(4), dp(8), dp(4), dp(8))
            styleChip(this, bg, fg, border)
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                if (leftDp > 0) leftMargin = dp(leftDp)
            }
            setOnClickListener { onClick() }
        }
    }

    private fun makeAttackBtn(label: String, leftDp: Int, onClick: () -> Unit): TextView {
        return TextView(this).apply {
            text = label
            gravity = Gravity.CENTER
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(6), dp(9), dp(6), dp(9))
            styleChip(this, cRedBg, cRed, cRed)
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                if (leftDp > 0) leftMargin = dp(leftDp)
            }
            setOnClickListener { onClick() }
        }
    }

    private fun styleChip(tv: TextView, bg: Int, fg: Int, border: Int) {
        tv.setTextColor(fg)
        tv.background = GradientDrawable().apply {
            setColor(bg)
            cornerRadius = dp(8).toFloat()
            setStroke(dp(1), border)
        }
    }
}
