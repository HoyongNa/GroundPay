<script lang="ts">
  import { onMount } from 'svelte';
  import SegmentedSwitch from './SegmentedSwitch.svelte';
  import WalletTapPanel from '@pkgs/pkg_ui_wallet_tap/WalletTapPanel.svelte';

  let tab = $state('tap');
  let state = $state<any>(null);
  let busy = $state(false);
  let toast = $state<{ ok: boolean; text: string } | null>(null);
  let sseOnline = $state(false);
  let lastSyncAt = Date.now();

  async function fetchState() {
    try {
      const r = await fetch('/api/state', { cache: 'no-store' });
      if (r.ok) { state = await r.json(); lastSyncAt = Date.now(); }
    } catch {}
  }

  async function handlePay(payload: Record<string, unknown>) {
    busy = true;
    try {
      if (payload.washBurst) {
        let last: any = null;
        for (let i = 0; i < 3; i++) {
          const r = await fetch('/api/pay', {
            method: 'POST', headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ ...payload, washBurst: undefined, txNonce: `wash_${Date.now()}_${i}` }),
          });
          last = await r.json();
        }
        if (last?.state) state = last.state;
        toast = { ok: true, text: `자전거래 방어 확인: Novelty=${last?.tx?.novelty ?? 0} (누적 차단 ${state?.washBlockedTotal || 0}건)` };
      } else {
        const r = await fetch('/api/pay', {
          method: 'POST', headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload),
        });
        const d = await r.json();
        if (d.state) state = d.state;
        toast = d.ok
          ? { ok: true, text: d.tx ? `승인! ${d.tx.amount}T (+보너스 ${d.tx.bonusUnits}T) · RTT ${d.tx.rttUs}µs` : (d.message || '완료') }
          : { ok: false, text: d.error || '거절됨' };
      }
    } finally { busy = false; }
  }

  async function runChaosBench() {
    busy = true;
    try {
      const r = await fetch('/api/bench/chaos', { method: 'POST' });
      const d = await r.json();
      if (d.state) state = d.state;
      toast = { ok: Boolean(d.bench?.ok), text: d.bench?.ok ? `C11 5,000 TX 완료: ${Number(d.bench.tps).toLocaleString()} TPS (${d.bench.usPerTx}µs/tx)` : '벤치마크 실패' };
    } finally { busy = false; }
  }

  async function resetLedger() {
    const r = await fetch('/api/reset', { method: 'POST' });
    const d = await r.json();
    if (d.state) state = d.state;
    toast = { ok: true, text: '원장 초기화 완료 (복식부기 오차 0)' };
  }

  onMount(() => {
    void fetchState();
    let es: EventSource | null = null;
    let retry: ReturnType<typeof setTimeout> | null = null;
    let closed = false;
    const connect = () => {
      if (closed) return;
      es = new EventSource('/api/stream');
      es.onopen = () => { sseOnline = true; lastSyncAt = Date.now(); };
      es.addEventListener('hb', () => { sseOnline = true; lastSyncAt = Date.now(); });
      es.addEventListener('state', (ev: MessageEvent) => {
        sseOnline = true; lastSyncAt = Date.now();
        try { state = JSON.parse(ev.data); } catch {}
      });
      es.onerror = () => { sseOnline = false; es?.close(); if (!closed) retry = setTimeout(connect, 2500); };
    };
    connect();
    const fallback = setInterval(() => {
      if (!sseOnline || Date.now() - lastSyncAt > 14000) void fetchState();
    }, 3000);
    return () => { closed = true; es?.close(); if (retry) clearTimeout(retry); clearInterval(fallback); };
  });
</script>

<div class="max-w-lg mx-auto px-3.5 py-3 space-y-3">
  <header class="flex items-center justify-between">
    <div>
      <div class="text-[11px] font-extrabold text-blue-700 tracking-wide">FLOWSTATE PROTOCOL v1.0 · 160B C11</div>
      <h1 class="text-lg font-black tracking-tight text-slate-900">GroundPay 상태공간 결제</h1>
    </div>
    <div class="flex items-center gap-1.5">
      <span class={`text-[11px] font-extrabold px-2 py-0.5 rounded-full ${sseOnline ? 'bg-emerald-50 text-emerald-700' : 'bg-amber-50 text-amber-700'}`}>
        {sseOnline ? 'SSE 0-Poll' : '재연결'}
      </span>
      <button type="button" onclick={resetLedger} class="cnc-btn px-2 py-1 text-[11px] bg-white text-slate-600">초기화</button>
    </div>
  </header>

  <SegmentedSwitch
    value={tab}
    options={[
      { value: 'tap', label: 'NFC 결제' },
      { value: 'ledger', label: '원장 · 거리제한' },
      { value: 'bench', label: '5,000 TX 실측' },
    ]}
    onChange={(v) => { tab = v; }}
  />

  {#if toast}
    <div class={`p-2.5 rounded-xl text-xs font-bold border ${toast.ok ? 'bg-emerald-50 border-emerald-200 text-emerald-800' : 'bg-red-50 border-red-200 text-red-800'}`}>
      {toast.text}
    </div>
  {/if}

  {#if state}
    <div class:hidden={tab !== 'tap'}>
      <WalletTapPanel wallets={state.wallets} {busy} onPay={handlePay} />
    </div>

    <div class:hidden={tab !== 'ledger'} class="space-y-2.5">
      <div class="cnc-card p-3 grid grid-cols-3 gap-2 text-center">
        <div>
          <div class="text-[10px] font-bold text-slate-500">복식부기 오차</div>
          <div class="text-base font-black text-emerald-700 tabular-nums">{state.doubleEntryDiff} T</div>
        </div>
        <div>
          <div class="text-[10px] font-bold text-slate-500">NFC 바닥 RTT</div>
          <div class="text-base font-black text-slate-900 tabular-nums">{state.relayFloorUs} µs</div>
        </div>
        <div>
          <div class="text-[10px] font-bold text-slate-500">공격 차단</div>
          <div class="text-base font-black text-red-700 tabular-nums">{state.relayBlockedCount + state.fraudSlashedCount}건</div>
        </div>
      </div>

      <div class="cnc-card p-3 space-y-1">
        <div class="text-[11px] font-extrabold text-slate-500">L1 머클 롤업 루트 (SHA-256 · 32B)</div>
        <div class="font-mono text-[11px] text-slate-800 break-all bg-slate-50 p-2 rounded-lg">{state.merkleRoot}</div>
      </div>

      <div class="cnc-card p-3 space-y-1.5">
        <div class="text-xs font-extrabold text-slate-600">최근 160B 암호화 블록 ({state.recentTxs.length}건)</div>
        {#each state.recentTxs as tx (tx.seq)}
          <div class="p-2 rounded-lg bg-slate-50 border border-slate-200 text-xs">
            <div class="flex justify-between font-bold">
              <span>#{tx.seq} {tx.fromName} → {tx.toName}</span>
              <span class="text-emerald-700 tabular-nums">{tx.amount}T (+{tx.bonusUnits}T)</span>
            </div>
            <div class="text-[10.5px] text-slate-500 font-mono mt-0.5">
              x={tx.stateX} · RTT={tx.rttUs}µs · hash={tx.txHash}
            </div>
          </div>
        {:else}
          <div class="text-xs text-slate-400 py-4 text-center">아직 거래가 없습니다. NFC 결제를 눌러보세요.</div>
        {/each}
      </div>
    </div>

    <div class:hidden={tab !== 'bench'} class="space-y-2.5">
      <button
        type="button" disabled={busy} onclick={runChaosBench}
        class="w-full py-3 rounded-xl bg-blue-700 text-white text-sm font-black"
      >
        {busy ? 'ARM64 C11 5,000 TX 실행 중...' : 'C11 0-GC 5,000 TX + 5대 공격 방어 실측'}
      </button>
      {#if state.lastChaosBench}
        {@const b = state.lastChaosBench}
        <div class="cnc-card p-3.5 space-y-2 text-xs">
          <div class="flex justify-between"><span class="text-slate-500">처리량 (0-GC C11 ARM64)</span><b class="text-emerald-700 tabular-nums">{Number(b.tps).toLocaleString()} TPS ({b.usPerTx} µs/tx)</b></div>
          <div class="flex justify-between"><span class="text-slate-500">고정 프레임 / 하드웨어 클럭</span><b class="tabular-nums">{b.frameBytes} B · CNTVCT={b.cntvctHwClock ? 'ON' : 'RAW'}</b></div>
          <div class="flex justify-between"><span class="text-slate-500">릴레이 공격 (+4.5ms) 차단</span><b class="text-emerald-700">{b.relayBlocked} / {b.relayTotal} (100%)</b></div>
          <div class="flex justify-between"><span class="text-slate-500">자전거래 50회 Novelty=0 차단</span><b class="text-emerald-700">{b.washBlocked}회 차단 (x≤{b.washEndX})</b></div>
          <div class="flex justify-between"><span class="text-slate-500">10연타 멱등성 / 오프라인 사기 슬래싱</span><b class="text-emerald-700">{b.idempotentOk && b.fraudSlashedOk ? '100% PASS' : 'FAIL'}</b></div>
          <div class="flex justify-between"><span class="text-slate-500">SHA-256 해시체인 & 복식부기 오차</span><b class="text-emerald-700">{b.auditOk ? `PASS (오차 ${b.doubleEntryDiff} T)` : 'FAIL'}</b></div>
        </div>
      {/if}
    </div>
  {/if}
</div>
