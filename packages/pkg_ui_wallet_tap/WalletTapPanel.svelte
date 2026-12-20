<script lang="ts">
  import SegmentedSwitch from '@pkgs/pkg_ui_pay_shell/SegmentedSwitch.svelte';

  interface WalletInfo {
    id: number; name: string; role: string; balance: number;
    stateX: number; bonusPct: number; frozen: boolean; lastVoucher: number; washBlocked: number;
  }
  interface Props {
    wallets: WalletInfo[];
    busy: boolean;
    onPay: (payload: Record<string, unknown>) => void;
  }
  let { wallets, busy, onPay }: Props = $props();

  let fromId = $state('1');
  let toId = $state('3');
  let actKind = $state('market');
  let amount = $state(20);
  let offlineMode = $state(true);

  const sender = $derived(wallets.find((w) => String(w.id) === fromId) || wallets[0]);
  const ACT_OPTS = [
    { value: 'service', label: '봉사·기부' },
    { value: 'learning', label: '암송·학습' },
    { value: 'market', label: '로컬 상점' },
    { value: 'speculate', label: '단순 이동' },
  ];
</script>

<div class="space-y-3">
  <div class="cnc-card p-3.5">
    <div class="flex items-center justify-between mb-2">
      <span class="text-xs font-extrabold text-slate-500">보내는 지갑 (NFC 카드 · 폰)</span>
      {#if sender}
        <span class="text-xs font-extrabold px-2 py-0.5 rounded-full {sender.frozen ? 'bg-red-100 text-red-700' : 'bg-emerald-50 text-emerald-700'}">
          {sender.frozen ? '사기 동결됨' : `상태 x=${sender.stateX.toFixed(2)} · 보너스 +${sender.bonusPct}%`}
        </span>
      {/if}
    </div>
    <div class="grid grid-cols-2 gap-1.5">
      {#each wallets.filter((w) => w.role === 'wallet') as w (w.id)}
        <button
          type="button"
          onpointerdown={() => { fromId = String(w.id); }}
          class={`cnc-btn p-2.5 text-left ${fromId === String(w.id) ? 'bg-slate-900 text-white border-slate-900' : 'bg-white text-slate-800'}`}
        >
          <div class="text-xs font-bold truncate">{w.name}</div>
          <div class="text-base font-black tabular-nums">{w.balance.toLocaleString()} T</div>
        </button>
      {/each}
    </div>
  </div>

  <div class="cnc-card p-3.5 space-y-2.5">
    <div class="text-xs font-extrabold text-slate-500">받는 부스 / 가맹점</div>
    <div class="grid grid-cols-3 gap-1.5">
      {#each wallets.filter((w) => w.role === 'merchant') as m (m.id)}
        <button
          type="button"
          onpointerdown={() => { toId = String(m.id); }}
          class={`cnc-btn p-2 text-center ${toId === String(m.id) ? 'bg-blue-700 text-white border-blue-700' : 'bg-slate-50 text-slate-800'}`}
        >
          <div class="text-[11px] font-extrabold truncate">{m.name}</div>
          <div class="text-xs font-bold opacity-80 tabular-nums">{m.balance} T</div>
        </button>
      {/each}
    </div>

    <div class="text-xs font-extrabold text-slate-500 pt-1">행위 가중치 (상태공간 u_k)</div>
    <SegmentedSwitch value={actKind} options={ACT_OPTS} onChange={(v) => { actKind = v; }} />

    <div class="flex items-center justify-between gap-2 pt-1">
      <div class="flex items-center gap-1.5">
        {#each [10, 20, 50, 100] as amt (amt)}
          <button
            type="button"
            onpointerdown={() => { amount = amt; }}
            class={`cnc-btn px-2.5 py-1.5 text-xs tabular-nums ${amount === amt ? 'bg-slate-900 text-white' : 'bg-white text-slate-700'}`}
          >
            {amt}T
          </button>
        {/each}
      </div>
      <button
        type="button"
        onpointerdown={() => { offlineMode = !offlineMode; }}
        class={`cnc-btn px-2.5 py-1.5 text-[11px] ${offlineMode ? 'bg-emerald-700 text-white border-emerald-700' : 'bg-slate-100 text-slate-600'}`}
      >
        {offlineMode ? '오프라인 바우처 ON' : '온라인 모드'}
      </button>
    </div>

    <button
      type="button"
      disabled={busy}
      onclick={() => onPay({ fromId: Number(fromId), toId: Number(toId), amount, actKind, isOfflineVoucher: offlineMode })}
      class="w-full py-3.5 rounded-xl bg-slate-900 text-white text-sm font-black tracking-tight active:scale-[0.99] disabled:opacity-50"
    >
      {busy ? 'C11 나노초 검증 중...' : `NFC 톡! ${amount}T 즉시 결제 (160B 프레임)`}
    </button>
  </div>

  <div class="cnc-card p-3.5 bg-slate-50">
    <div class="text-xs font-extrabold text-slate-600 mb-2">실시간 보안 공격 시뮬레이션 (방어 검증)</div>
    <div class="grid grid-cols-3 gap-1.5">
      <button
        type="button" disabled={busy}
        onclick={() => onPay({ fromId: Number(fromId), toId: Number(toId), amount, actKind, relayInjectNs: 4500000 })}
        class="cnc-btn py-2 px-1.5 bg-red-50 border-red-200 text-red-700 text-[11px]"
      >
        릴레이 공격 (+4.5ms)
      </button>
      <button
        type="button" disabled={busy}
        onclick={() => onPay({ fromId: Number(fromId), toId: Number(toId), amount, actKind: 'service', washBurst: true })}
        class="cnc-btn py-2 px-1.5 bg-amber-50 border-amber-200 text-amber-800 text-[11px]"
      >
        자전거래 3연타
      </button>
      <button
        type="button" disabled={busy}
        onclick={() => onPay({ fromId: Number(fromId), toId: Number(toId), amount, actKind, isOfflineVoucher: true, forceDoubleSpend: true })}
        class="cnc-btn py-2 px-1.5 bg-purple-50 border-purple-200 text-purple-800 text-[11px]"
      >
        오프라인 이중지불
      </button>
    </div>
  </div>
</div>
