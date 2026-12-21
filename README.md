# GroundPay · FlowState Protocol v2.0

> **"일과 돈의 원초적 회복 — 악한 의도가 시스템적으로 불가능한 물리 상태량 화폐"**  
> *Model-Based Monetary Control Protocol · Zero-Mining Proof-of-Presence NFC · 0-GC C11 · StrongBox ECDSA · Zero-Inflation UBI*

[![Release](https://img.shields.io/badge/Release-v2.0.0--homeostatic--poc-0284C7)](https://github.com/HoyongNa/GroundPay/releases/latest)
[![APK Size](https://img.shields.io/badge/Signed%20R8%20APK-126.5%20KB-047857)](https://github.com/HoyongNa/GroundPay/releases/latest/download/GroundPay-v2.0.0-homeostatic-poc.apk)
[![ARM64 C11](https://img.shields.io/badge/ARM64%200--GC%20C11-129%2C402%20TPS-0F172A)](#real-device-benchmarks)
[![Inflation](https://img.shields.io/badge/Inflation-0.00%25%20(%CE%94M%3D0)-047857)](#whitepaper)

---

## 1. 공식 백서 (4-Page Whitepaper PDF) & 서명 APK

* **공식 백서 PDF (한국어 · 도표/수식/실측 총정리)**: [docs/FlowState_Work_and_Money_Whitepaper_2026.pdf](docs/FlowState_Work_and_Money_Whitepaper_2026.pdf)
* **Android 서명 R8 Release APK (`126.5 KB`, 권한 2개 `NFC`/`INTERNET`)**: [GroundPay-v2.0.0-homeostatic-poc.apk](https://github.com/HoyongNa/GroundPay/releases/latest/download/GroundPay-v2.0.0-homeostatic-poc.apk)

---

## 2. 왜 FlowState인가? (핵심 철학)

원래 **'일(Work)'**이 세상에 빵·집·교육·기술 같은 진짜 가치를 만들고, **'돈(Money)'**은 그 일을 연결하는 하위 **물리 상태량(State Variable)**입니다.  
그러나 현재 금융 시스템은 **일은 안 하고 '돈으로 돈 먹기 놀이'(부동산 갭투기 · 전세사기 · 작전주 · 유령회사 · 환투기)**를 해도 보상을 주어 돈을 숭배의 대상(우상)으로 변질시켰습니다.

FlowState는 도덕적 설교가 아니라 **수학(보존 법칙 · CBF)과 물리 법칙(빛의 속도 · 댐 여수로 · 유체 난류 마찰 · 하드웨어 보안칩)**으로 **'시스템적 악(Systemic Evil)'의 경우의 수를 원천 차단**합니다.

---

## 3. 3계층 보존 구조 (`ΔM = 0`) & 5대 투기 자동 응징 해머

$$\sum_{i=1}^{N}\left(B_i^{\text{base}} + B_i^{\text{ubi}} + B_i^{\text{long}}\right) + P_{\text{pool}} = M_{\text{fixed}} \qquad (\Delta M = 0,\; \text{인플레이션 } 0.00\%)$$

1. **계층 1 · `Base` (근로 월급 · 생활비 ≤1억 · 실거주 1주택)**: 감가 **`0.00%`** 절대 보호.
2. **계층 2 · `Living Capital` (장기 실물·코스피 투자 180일+)**: 실제 `ROE`·배당 환류가 검증된 생산 기업 장기투자 시 **여수로 방전 `0.00%` 면제**.
3. **계층 3 · `UBI Flow` (인플레이션 `0%` 기본소득)**: 공동 풀($P$)에서 전국민 1/N 배당, 미사용 45~60일 후 자동 환류(심사·행정비 0원).
4. **5대 돈 장난꾼 0.001초 자동 응징 해머**:
   * **부동산 다주택 갭투기**: 실거주 1주택 `0%`, 비거주 다주택 누진 지수 여수로(`3%→9%→22%/년`) → 국민 풀 환수
   * **깡통전세 사기 · 단기 전매**: 전세금 에스크로 CBF 물리 잠금(`피해 0원`) + 2년 미만 전매차익 `70%` 몰수
   * **주식 작전주 · 코인 핑퐁**: 8-상대 Novelty + $v^2$ 난류 항력 → 3회 적발 시 **`50%` 지수 슬래싱 + UBI 박탈**
   * **유령회사 · 페이퍼컴퍼니**: `Proof-of-Commerce` 구매자 분산도(HHI) 관측기 → 즉시 **`50%` 몰수 + 영구 동결**
   * **국가 위기 환투기**: 수출입·여행 `0%`, 환율 위험선(`1,385원+`) 패닉 쏠림에 무지연 **`FX-CBF` 댐퍼(최대 `50%`)**

---

## 4. 대한민국 5,170만 명 · 5년 디지털 트윈 실측 요약

| 핵심 지표 (5년 후) | 현재 한국 (`O0/A0`) | **FlowState 해머 (`O3/A1`)** |
| :--- | :---: | :---: |
| **원/달러 환율 피크 (연준 5.5% 쇼크)** | `2,060원` (외환보유고 `-$54B`) | **`1,481원`** (외환보유고 **`99.9%` 보존**) |
| **코스피 (시작 `2,600 pt`)** | `2,511 pt` (변동 `5.7%`) | **`3,508~3,779 pt`** (변동 **`1.0%`**) |
| **부동산 집값 지수 / 내 집 마련 PIR** | `174.0` / `23.8년` | **`87.6` / `10.0년` (`-13.8년` 단축)** |
| **전세사기 5년 피해액** | `7.41조 원` | **`0.00조 원` (물리적 소멸)** |
| **5대 투기꾼 5년 실질 수익률** | `+3% ~ +126%` | **`-41% ~ -83%` (99% 항복·전향)** |
| **성실 1주택 서민 감가 / 페널티** | `0원` / `0원` | **`0원` / `0원` (인플레이션 `0%` 기본소득)** |

---

## 5. 실물 공학 검증 (`Real Device Benchmarks` · ARM64)

* **9대 공격 + 5,000 TX 0-GC C11 커널**: **`129,402 TPS` (`7.73 µs/TX` · `38.64 ms`)**, 복식부기 오차 **`0 T`**
* **하드웨어 보안**: Android `StrongBox / TEE ECDSA P-256` 비대칭 키 + `2-Way Hancke-Kuhn NFC` + `ARMv8 CNTVCT_EL0` 나노초 광속 거리제한 (`10/10` 릴레이 차단)
* **서명 R8 Release APK**: **`126.5 KB`** (`arm64-v8a` `16 KB 0x4000` 정렬, `APK Sig Block 42` v2/v3, 최소 권한 `NFC` + `INTERNET`)

### 재현 실행 방법 (Reproduce Locally in 3 Seconds)

```bash
# 1. 0-GC C11 커널 9대 공격 + 5,000 TX 카오스 벤치마크
gcc -O3 -std=c11 -ffp-contract=off -Wall -Wextra -Werror -Wshadow \
  packages/src_nfc_tap/capture_nfc_tap.c \
  packages/pkg_hw_distance_bound/gs_distance_bound.c \
  packages/pkg_flowstate_coin/gs_flowstate_core.c \
  packages/pkg_crypto_ledger/gs_flowstate_ledger.c \
  packages/pkg_crypto_ledger/gs_flowstate_cli.c -lm -o gs_flowstate_cli
./gs_flowstate_cli --chaos-bench

# 2. 대한민국 5,170만 명 5년 개방경제(FX+연준+코스피) 디지털 트윈
gcc -O3 -std=c11 -ffp-contract=off -Wall -Wextra -Werror -Wshadow \
  packages/pkg_sim_twin/sim_korea_open_fx.c -lm -o sim_korea_open_fx
./sim_korea_open_fx

# 3. 5대 투기꾼 해머(부동산 갭투기·전세사기·작전주·유령회사·환투기) 5년 검증
gcc -O3 -std=c11 -ffp-contract=off -Wall -Wextra -Werror -Wshadow \
  packages/pkg_sim_twin/sim_korea_anti_spec.c -lm -o sim_korea_anti_spec
./sim_korea_anti_spec
```

---

## 6. 라이선스 & 법적 고지

본 저장소는 **무상 오픈소스 프로토콜 연구·레퍼런스 구현체**이며, 가상자산의 유상 판매(ICO)·원화 환전 보장·투자 수익 약속을 일절 수행하지 않습니다.
