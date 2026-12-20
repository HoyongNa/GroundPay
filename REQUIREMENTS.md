# GroundPay (`FlowState Protocol v1.0`) 영구 요구사항 명세서 (`REQUIREMENTS.md`)

이 문서는 **GroundPay (`FlowState Protocol v1.0`: 상태공간 이력 화폐 + ARMv8-A `CNTVCT_EL0` 나노초 거리제한 릴레이 방어 + 0-GC C11 `160 B` 오프라인 NFC 바우처 + 복식부기 머클 롤업 + 다중접속 5원칙)**의 단일 요구사항 정본이다. 빌드 직후 `packages/pkg_release_gate/verify_requirements.mjs`가 `GP-01 ~ GP-12`를 자동 검증한다.

| ID | 요구사항 | 검증 기준 |
|---|---|---|
| **GP-01** | **Flat 1-Depth ROS2 패키지 구조 (8 pkgs, 100% SUB/PUB, `verb_object`)** | `packages/` 중첩 디렉터리 0개, 8개 패키지 모두 `package.toml`(`sub_*` + `pub_*`) 구비 |
| **GP-02** | **Julia 수식 정본 (`.jl`) 무손실 보존** | `step_distance_bound.jl` + `step_flowstate_coin.jl` 0-GC 순수 수식 정본 (`while`/`push!` 0건) |
| **GP-03** | **0-GC C11 AOT 커널 (`-O3 -Werror -Wshadow`) & 고정 `160 B` 프레임** | `gs_flowstate_core.h/.c`, `gs_flowstate_ledger.h/.c`, `gs_flowstate_cli.c` 컴파일·실행, `sizeof(GsFlowTxFrame) == 160` 정적 검증 |
| **GP-04** | **ARMv8-A `CNTVCT_EL0` / `CLOCK_MONOTONIC_RAW` 나노초 거리제한 릴레이 방어** | 정상 NFC 탭 통과 + `+4.5 ms` 무선 릴레이 공격 100% 차단 실측 |
| **GP-05** | **상태공간 이력 화폐 $x_{k+1}=e^{-\lambda \Delta t}x_k + \beta\cdot\text{Novelty}\cdot u_k$ & 자전거래 방어** | 선순환 거래 보너스 상승 + A↔B 50회 자전거래 `Novelty=0` 차단 + `tanh` 상한 포화 실측 |
| **GP-06** | **코어뱅킹 복식부기 불변식 + 이중결제/오프라인 사기증명(Fraud Proof)** | `Sum(Mint) == Sum(Balances) + Sum(Burned)` 오차 `0`, 10회 중복 `tx_nonce` 1회만 차감, 오프라인 이중지불 감지 시 `state_x -> 0` 슬래싱 및 지갑 동결 |
| **GP-07** | **5,000 TX 고속 커널 벤치마크 & 머클 롤업 루트** | C11 커널 5,000 TX 처리량·스텝 지연(µs) + `SHA-256` 해시체인 전체 감사 100% 무결성 |
| **GP-08** | **다중접속 5원칙 서버 (`:8840`, `AGENTS.md §3-1`)** | SSE 단일 채널 + `6s 19B event: hb` (폴링 0), `350ms` 모니터 코얼레싱, RAM 사전 `gzip` + `ETag 304`, 100명 동시 요청 100% `200 OK` |
| **GP-09** | **Svelte 5 (Runes, Zero-VDOM) + Tailwind CSS v4 + Swiss-White 커스텀 UI** | `react`/`.tsx`/원시 `<select>`/`{#key}` 0개, `SegmentedSwitch` + `overscroll-behavior: none` |
| **GP-10** | **정적 스케줄러 (`.work/schedule.toml`) 구비** | `clock_policy = "monotonic_raw_cntvct"` + 5개 `[[function_slot]]` 정의 |
| **GP-11** | **빌드 산출물 완결 (`dist_ui/index.html`, `assets/*.js`, `assets/*.css`)** | Vite 프로덕션 빌드 및 C11 ARM64 바이너리 `.work/aot/` 격리 확인 |
| **GP-12** | **요구사항 정본 동기화** | `GroundPay/REQUIREMENTS.md`에 `GP-01..GP-12` 최신화 |
