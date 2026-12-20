#!/usr/bin/env node
// GroundPay (FlowState Protocol v1.0) Automated Requirements & Chaos Gate (GP-01 .. GP-12)
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../..');
const PKGS = path.join(ROOT, 'packages');
const DIST = path.join(ROOT, 'dist_ui');
const AOT_BIN = path.join(ROOT, '.work', 'aot', 'gs_flowstate_cli_arm64');
const read = (rel) => fs.readFileSync(path.join(ROOT, rel), 'utf8');
const exists = (rel) => fs.existsSync(path.join(ROOT, rel));

const checks = [];
const check = (id, desc, ok, detail = '') => checks.push({ id, desc, ok: Boolean(ok), detail });

// GP-01: Flat 1-Depth ROS2 packages (8 pkgs, 100% SUB/PUB)
{
  const dirs = fs.readdirSync(PKGS, { withFileTypes: true }).filter((d) => d.isDirectory());
  const nested = [], missing = [];
  for (const d of dirs) {
    const p = path.join(PKGS, d.name);
    if (fs.readdirSync(p, { withFileTypes: true }).some((x) => x.isDirectory())) nested.push(d.name);
    const tp = path.join(p, 'package.toml');
    if (!fs.existsSync(tp)) { missing.push(d.name); continue; }
    const t = fs.readFileSync(tp, 'utf8');
    if (!/name\s*=\s*"sub_/.test(t) || !/name\s*=\s*"pub_/.test(t)) missing.push(d.name);
  }
  check('GP-01', `Flat 1-Depth ROS2 packages (${dirs.length} pkgs, 100% SUB/PUB)`,
    dirs.length >= 8 && nested.length === 0 && missing.length === 0, nested.join(',') || missing.join(','));
}

// GP-02: Julia SSOT 0-GC (zero while / push!)
{
  const j1 = read('packages/pkg_hw_distance_bound/step_distance_bound.jl');
  const j2 = read('packages/pkg_flowstate_coin/step_flowstate_coin.jl');
  const clean = !/\bwhile\b|push!/.test(j1 + j2);
  check('GP-02', 'Julia SSOT 0-GC (step_distance_bound.jl + step_flowstate_coin.jl)',
    j1.includes('step_distance_bound') && j2.includes('step_flowstate_coin') && clean);
}

// GP-03..GP-07: Run real compiled ARM64 C11 Chaos & 5,000 TX Benchmark
let bench = null;
try {
  if (fs.existsSync(AOT_BIN)) {
    bench = JSON.parse(execFileSync(AOT_BIN, ['--chaos-bench'], { encoding: 'utf8' }).trim());
  }
} catch (e) {
  bench = { error: e.message };
}

check('GP-03', '0-GC C11 AOT kernel & fixed 160B GsFlowTxFrame',
  Boolean(bench && bench.frameBytes === 160 && read('packages/pkg_crypto_ledger/gs_flowstate_ledger.h').includes('sizeof(GsFlowTxFrame) == 160')));
check('GP-04', `ARMv8 CNTVCT_EL0 Distance Bounding (${bench?.relayBlocked}/${bench?.relayTotal} relay blocked)`,
  Boolean(bench && bench.relayBlocked === 10 && bench.cleanNfcRttUs > 0));
check('GP-05', `State-Space Provenance & Wash-Trading Guard (${bench?.washBlocked}/50 wash blocked)`,
  Boolean(bench && bench.washBlocked >= 45 && bench.washEndX <= 1.0));
check('GP-06', 'Double-Entry 0-error + Idempotency + Offline Voucher Fraud-Proof Slashing',
  Boolean(bench && bench.doubleEntryDiff === 0 && bench.idempotentOk && bench.fraudSlashedOk));
check('GP-07', `5,000 TX C11 Bench & SHA-256 Chain Audit (${bench?.tps || 0} TPS, ${bench?.usPerTx || 0} us/tx)`,
  Boolean(bench && bench.benchTxOk === 5000 && bench.auditOk && bench.merkleRoot?.length === 64));

// GP-08: Multi-User 5 Principles server
{
  const srv = read('packages/snk_rollup_server/serve_groundpay.mjs');
  check('GP-08', 'Multi-User 5 Principles server (event:hb, 350ms coalescing, RAM gzip + 304)',
    srv.includes('event: hb') && srv.includes('scheduleCoalescedBoardBroadcast') && srv.includes('gzipSync') && srv.includes('if-none-match'));
}

// GP-09: Svelte 5 + Tailwind v4 + Zero React / <select> / {#key}
{
  const pkg = read('frontend/package.json');
  const app = read('packages/pkg_ui_pay_shell/App.svelte');
  const tap = read('packages/pkg_ui_wallet_tap/WalletTapPanel.svelte');
  const css = read('packages/pkg_ui_pay_shell/index.css');
  check('GP-09', 'Svelte 5 + Tailwind v4 Swiss-White Custom UI (zero <select>, zero {#key})',
    pkg.includes('"svelte"') && pkg.includes('@tailwindcss/vite') && !pkg.includes('"react"') &&
    !/<select[\s>]|{#key/.test(app + tap) && css.includes('overscroll-behavior: none'));
}

check('GP-10', 'Static schedule (.work/schedule.toml with monotonic_raw_cntvct)',
  exists('.work/schedule.toml') && read('.work/schedule.toml').includes('monotonic_raw_cntvct'));
check('GP-11', 'Built dist_ui/index.html + assets + .work/aot binary',
  exists('dist_ui/index.html') && exists('.work/aot/gs_flowstate_cli_arm64'));
check('GP-12', 'REQUIREMENTS.md synced (GP-01..GP-12)',
  exists('REQUIREMENTS.md') && read('REQUIREMENTS.md').includes('GP-12'));

let passed = 0;
for (const c of checks) {
  if (c.ok) { passed++; console.log(`  [PASS] ${c.id}: ${c.desc}`); }
  else console.error(`  [FAIL] ${c.id}: ${c.desc} ${c.detail}`);
}
console.log(`\nGroundPay Requirements & Chaos Gate: ${passed}/${checks.length} PASSED`);
if (passed !== checks.length) process.exit(1);
