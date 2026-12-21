#!/usr/bin/env node
/**
 * GroundPay (FlowState Protocol v1.0) — High-Concurrency Multi-User Server (Port 8840)
 * Implements ALL 5 Multi-User Principles (AGENTS.md §3-1):
 *   1) Single SSE + 6s 19B event:hb heartbeat (0 req/s idle polling)
 *   2) Scoped 1:1 tx response + 350ms coalesced board broadcast (no O(N^2))
 *   3) Shared snapshot + slim payload
 *   4) RAM pre-compressed gzip cache + ETag 304 + JSON gzip
 *   5) Direct ARM64 C11 0-GC kernel invocation (CNTVCT_EL0 distance bounding + 5,000 TX chaos bench)
 */
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import zlib from 'node:zlib';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import { fileURLToPath } from 'node:url';

const execFileAsync = promisify(execFile);
const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../..');
const DIST_DIR = path.join(ROOT, 'dist_ui');
const WORK_DIR = path.join(ROOT, '.work');
const AOT_BIN = path.join(WORK_DIR, 'aot', 'gs_flowstate_cli_arm64');
const STATE_FILE = path.join(WORK_DIR, 'ledger_state.json');
const PORT = Number(process.env.GP_PORT || 8840);

fs.mkdirSync(WORK_DIR, { recursive: true });

const ACT_WEIGHTS = {
  transfer: 0.35,
  market: 0.80,
  learning: 1.20,
  service: 1.50,
  speculate: 0.00,
};

function sha256Hex(str) {
  return crypto.createHash('sha256').update(str).digest('hex');
}

function makeGenesisLedger() {
  const genesisHash = sha256Hex('GROUNDPAY-FLOWSTATE-GENESIS-V1');
  const wallets = [
    { id: 1, name: '김하은 (학생)', role: 'wallet', balance: 500, stateX: 0.35, bonusPct: 8.4, frozen: false, lastVoucher: 0, peers: [], lastTxNs: 0, washBlocked: 0 },
    { id: 2, name: '박준서 (학생)', role: 'wallet', balance: 500, stateX: 0.20, bonusPct: 4.9, frozen: false, lastVoucher: 0, peers: [], lastTxNs: 0, washBlocked: 0 },
    { id: 3, name: '떡볶이·간식 부스', role: 'merchant', balance: 1000, stateX: 0.60, bonusPct: 13.4, frozen: false, lastVoucher: 0, peers: [], lastTxNs: 0, washBlocked: 0 },
    { id: 4, name: '문구·성경책 부스', role: 'merchant', balance: 1000, stateX: 0.50, bonusPct: 11.6, frozen: false, lastVoucher: 0, peers: [], lastTxNs: 0, washBlocked: 0 },
    { id: 5, name: '지역 소상공인 카페', role: 'merchant', balance: 1000, stateX: 0.45, bonusPct: 10.5, frozen: false, lastVoucher: 0, peers: [], lastTxNs: 0, washBlocked: 0 },
  ];
  return {
    revision: 1,
    totalMinted: 4000,
    totalBurned: 0,
    totalBonusMinted: 0,
    relayFloorUs: 380.4,
    relayMaxExcessUs: 800.0,
    relayBlockedCount: 0,
    washBlockedTotal: 0,
    fraudSlashedCount: 0,
    idempotentCaughtCount: 0,
    headHash: genesisHash,
    merkleRoot: genesisHash,
    wallets,
    seenNonces: [],
    recentTxs: [],
    lastChaosBench: null,
  };
}

let ledger = makeGenesisLedger();

function computeDoubleEntryDiff() {
  const sumBal = ledger.wallets.reduce((acc, w) => acc + w.balance, 0);
  return ledger.totalMinted - (sumBal + ledger.totalBurned);
}

function computeMerkleRootHex(txs, fallbackHash) {
  if (!txs.length) return fallbackHash;
  let layer = txs.map((t) => t.txHash);
  while (layer.length > 1) {
    const next = [];
    for (let i = 0; i < layer.length; i += 2) {
      next.push(sha256Hex(layer[i] + layer[Math.min(i + 1, layer.length - 1)]));
    }
    layer = next;
  }
  return layer[0];
}

let persistTimer = null;
function scheduleAtomicPersist() {
  if (persistTimer) return;
  persistTimer = setTimeout(() => {
    persistTimer = null;
    try {
      const tmp = `${STATE_FILE}.tmp`;
      fs.writeFileSync(tmp, JSON.stringify(ledger, null, 2), 'utf8');
      fs.renameSync(tmp, STATE_FILE);
    } catch (_) {}
  }, 400);
}

// ── Multi-User SSE Hub (Single Channel + 6s 19B Heartbeat + 350ms Coalesced Broadcast) ──
const sseClients = new Set();
let boardFlushTimer = null;
const HB_FRAME = 'event: hb\ndata: 1\n\n';

function buildBoardSnapshot() {
  return {
    ok: true,
    revision: ledger.revision,
    frameBytes: 160,
    doubleEntryDiff: computeDoubleEntryDiff(),
    totalMinted: ledger.totalMinted,
    totalBurned: ledger.totalBurned,
    totalBonusMinted: ledger.totalBonusMinted,
    relayFloorUs: Number(ledger.relayFloorUs.toFixed(1)),
    relayMaxExcessUs: ledger.relayMaxExcessUs,
    relayBlockedCount: ledger.relayBlockedCount,
    washBlockedTotal: ledger.washBlockedTotal,
    fraudSlashedCount: ledger.fraudSlashedCount,
    idempotentCaughtCount: ledger.idempotentCaughtCount,
    headHash: ledger.headHash,
    merkleRoot: ledger.merkleRoot,
    wallets: ledger.wallets.map((w) => ({
      id: w.id, name: w.name, role: w.role, balance: w.balance,
      stateX: Number(w.stateX.toFixed(3)),
      bonusPct: Number((25 * Math.tanh(w.stateX)).toFixed(1)),
      frozen: w.frozen, lastVoucher: w.lastVoucher, washBlocked: w.washBlocked,
    })),
    recentTxs: ledger.recentTxs.slice(-24).reverse(),
    lastChaosBench: ledger.lastChaosBench,
  };
}

function flushBoardBroadcast() {
  boardFlushTimer = null;
  if (sseClients.size === 0) return;
  const frame = `event: state\ndata: ${JSON.stringify(buildBoardSnapshot())}\n\n`;
  for (const res of sseClients) {
    try { res.write(frame); } catch { sseClients.delete(res); }
  }
}

function scheduleCoalescedBoardBroadcast() {
  ledger.revision++;
  scheduleAtomicPersist();
  if (!boardFlushTimer) boardFlushTimer = setTimeout(flushBoardBroadcast, 350);
}

setInterval(() => {
  for (const res of sseClients) {
    try { res.write(HB_FRAME); } catch { sseClients.delete(res); }
  }
}, 6000);

async function measureHwTapRtt(extraNs = 0) {
  if (fs.existsSync(AOT_BIN)) {
    try {
      const { stdout } = await execFileAsync(AOT_BIN, ['--tap-rtt', String(Math.max(0, Math.round(extraNs)))], { timeout: 2500 });
      return JSON.parse(stdout.trim());
    } catch (_) {}
  }
  return { ok: true, cntvctHwClock: 0, hwNowNs: Date.now() * 1e6, rttNs: 380400 + extraNs, frameBytes: 160 };
}

async function runNativeChaosBench() {
  if (!fs.existsSync(AOT_BIN)) return { ok: false, error: 'aot_binary_not_built' };
  const { stdout } = await execFileAsync(AOT_BIN, ['--chaos-bench'], { timeout: 10000 });
  const parsed = JSON.parse(stdout.trim());
  ledger.lastChaosBench = { ...parsed, measuredAt: new Date().toISOString() };
  scheduleCoalescedBoardBroadcast();
  return ledger.lastChaosBench;
}

// ── Static RAM Gzip Cache + ETag 304 ──
const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.pdf': 'application/pdf',
  '.apk': 'application/vnd.android.package-archive',
};
const GZIP_EXTS = new Set(['.html', '.css', '.js', '.json', '.svg']);
const staticCache = new Map();

function sendJson(req, res, status, obj) {
  const raw = Buffer.from(JSON.stringify(obj), 'utf8');
  const ae = String(req.headers['accept-encoding'] || '');
  if (raw.length >= 512 && ae.includes('gzip')) {
    const gz = zlib.gzipSync(raw, { level: 4 });
    res.writeHead(status, { 'Content-Type': 'application/json; charset=utf-8', 'Content-Encoding': 'gzip', 'Content-Length': gz.length, 'Cache-Control': 'no-store' });
    return res.end(gz);
  }
  res.writeHead(status, { 'Content-Type': 'application/json; charset=utf-8', 'Content-Length': raw.length, 'Cache-Control': 'no-store' });
  res.end(raw);
}

function serveStatic(req, res, relPath) {
  const clean = path.normalize(relPath).replace(/^(\.\.[/\\])+/, '');
  const abs = path.join(DIST_DIR, clean);
  if (!abs.startsWith(DIST_DIR) || !fs.existsSync(abs) || fs.statSync(abs).isDirectory()) {
    res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
    return res.end('Not Found');
  }
  const ext = path.extname(abs).toLowerCase();
  const st = fs.statSync(abs);
  const etag = `W/"${st.size.toString(16)}-${Math.floor(st.mtimeMs).toString(16)}"`;
  const isHtml = ext === '.html' || ext === '.apk';
  const cc = isHtml ? 'no-cache, no-store, must-revalidate' : 'public, max-age=31536000, immutable';
  if (!isHtml && req.headers['if-none-match'] === etag) {
    res.writeHead(304, { ETag: etag, 'Cache-Control': cc });
    return res.end();
  }
  let entry = staticCache.get(abs);
  if (!entry || entry.etag !== etag) {
    const raw = fs.readFileSync(abs);
    const gz = GZIP_EXTS.has(ext) && raw.length >= 512 ? zlib.gzipSync(raw, { level: 6 }) : null;
    entry = { etag, raw, gz };
    if (staticCache.size >= 48) staticCache.clear();
    staticCache.set(abs, entry);
  }
  const acceptGz = String(req.headers['accept-encoding'] || '').includes('gzip');
  const body = (acceptGz && entry.gz) ? entry.gz : entry.raw;
  const headers = { 'Content-Type': MIME[ext] || 'application/octet-stream', 'Content-Length': body.length, ETag: etag, 'Cache-Control': cc };
  if (ext === '.apk') { headers['Content-Disposition'] = `attachment; filename="${path.basename(abs)}"`; }
  if (acceptGz && entry.gz) { headers['Content-Encoding'] = 'gzip'; headers.Vary = 'Accept-Encoding'; }
  res.writeHead(200, headers);
  res.end(body);
}

function readJsonBody(req) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    let len = 0;
    req.on('data', (c) => { len += c.length; if (len > 65536) { req.destroy(); reject(new Error('too_large')); } else chunks.push(c); });
    req.on('end', () => { try { resolve(JSON.parse(Buffer.concat(chunks).toString('utf8') || '{}')); } catch { reject(new Error('bad_json')); } });
    req.on('error', reject);
  });
}

const server = http.createServer(async (req, res) => {
  try {
    const u = new URL(req.url || '/', `http://${req.headers.host || '127.0.0.1'}`);
    const p = u.pathname;

    if (req.method === 'GET' && p === '/api/health') {
      return sendJson(req, res, 200, { ok: true, service: 'GroundPay', version: '1.0.0', aotReady: fs.existsSync(AOT_BIN), doubleEntryDiff: computeDoubleEntryDiff() });
    }
    if (req.method === 'GET' && p === '/api/state') {
      const rev = Number(u.searchParams.get('rev') || 0);
      if (rev > 0 && rev === ledger.revision) return sendJson(req, res, 200, { ok: true, unchanged: true, revision: ledger.revision });
      return sendJson(req, res, 200, buildBoardSnapshot());
    }
    if (req.method === 'GET' && p === '/api/stream') {
      res.writeHead(200, { 'Content-Type': 'text/event-stream; charset=utf-8', 'Cache-Control': 'no-cache, no-store, no-transform', Connection: 'keep-alive', 'X-Accel-Buffering': 'no' });
      res.flushHeaders?.();
      sseClients.add(res);
      res.write(`retry: 1500\nevent: state\ndata: ${JSON.stringify(buildBoardSnapshot())}\n\n`);
      req.on('close', () => sseClients.delete(res));
      return;
    }
    if (req.method === 'POST' && p === '/api/bench/chaos') {
      const out = await runNativeChaosBench();
      return sendJson(req, res, 200, { ok: true, bench: out, state: buildBoardSnapshot() });
    }
    if (req.method === 'POST' && p === '/api/reset') {
      ledger = makeGenesisLedger();
      scheduleCoalescedBoardBroadcast();
      return sendJson(req, res, 200, { ok: true, state: buildBoardSnapshot() });
    }
    if (req.method === 'POST' && p === '/api/pay') {
      const b = await readJsonBody(req);
      const fromId = Number(b.fromId || 1);
      const toId = Number(b.toId || 3);
      const amount = Math.max(1, Math.min(10000, Math.round(Number(b.amount || 20))));
      const actKind = String(b.actKind || 'market');
      const txNonce = String(b.txNonce || `tx_${Date.now()}_${Math.random().toString(36).slice(2, 7)}`);
      const relayInjectNs = Math.max(0, Number(b.relayInjectNs || 0));
      const isOfflineVoucher = Boolean(b.isOfflineVoucher);
      const forceDoubleSpend = Boolean(b.forceDoubleSpend);

      const src = ledger.wallets.find((w) => w.id === fromId);
      const dst = ledger.wallets.find((w) => w.id === toId);
      if (!src || !dst || src.id === dst.id) return sendJson(req, res, 400, { ok: false, error: '유효하지 않은 지갑입니다.' });
      if (ledger.seenNonces.includes(txNonce)) {
        ledger.idempotentCaughtCount++;
        scheduleCoalescedBoardBroadcast();
        return sendJson(req, res, 200, { ok: true, status: 'IDEMPOTENT_REPLAY', message: '중복 Nonce 차단 — 이중 결제 0원!', state: buildBoardSnapshot() });
      }
      if (src.frozen) return sendJson(req, res, 403, { ok: false, status: 'WALLET_FROZEN', error: '이중지불 사기증명으로 동결된 지갑입니다.' });

      // 1. Hardware ARMv8 CNTVCT_EL0 Distance Bounding
      const tap = await measureHwTapRtt(relayInjectNs);
      const rttUs = Number(tap.rttNs || 380400) / 1000.0;
      const excessUs = Math.max(0, rttUs - ledger.relayFloorUs);
      if (excessUs > ledger.relayMaxExcessUs) {
        ledger.relayBlockedCount++;
        scheduleCoalescedBoardBroadcast();
        return sendJson(req, res, 403, {
          ok: false, status: 'RELAY_ATTACK_BLOCKED',
          rttUs: Number(rttUs.toFixed(1)), excessUs: Number(excessUs.toFixed(1)),
          estExtraM: Number((excessUs * 149.896).toFixed(0)),
          error: `나노초 거리제한 발동! 초과 지연 +${excessUs.toFixed(1)} µs (릴레이 해킹 차단)`,
          state: buildBoardSnapshot(),
        });
      }
      ledger.relayFloorUs += (rttUs < ledger.relayFloorUs ? 0.35 : 0.05) * (rttUs - ledger.relayFloorUs);

      // 2. Offline Voucher Fraud-Proof Slashing
      const voucherCounter = isOfflineVoucher ? (forceDoubleSpend ? Math.max(1, src.lastVoucher) : src.lastVoucher + 1) : 0;
      if (isOfflineVoucher && voucherCounter <= src.lastVoucher) {
        src.stateX = 0.0;
        src.frozen = true;
        ledger.fraudSlashedCount++;
        scheduleCoalescedBoardBroadcast();
        return sendJson(req, res, 409, {
          ok: false, status: 'FRAUD_DOUBLE_SPEND_SLASHED',
          error: `오프라인 바우처 카운터(#${voucherCounter}) 재사용 적발 → 상태 x=0 슬래싱 & 지갑 동결!`,
          state: buildBoardSnapshot(),
        });
      }
      if (isOfflineVoucher) src.lastVoucher = voucherCounter;

      if (src.balance < amount) return sendJson(req, res, 400, { ok: false, error: '잔액이 부족합니다.' });

      // 3. State-Space Provenance Equation + Wash-Trading Guard
      const hits = src.peers.filter((pid) => pid === dst.id).length;
      const novelty = hits === 0 ? 1.0 : (hits === 1 ? 0.25 : 0.0);
      if (hits >= 2) { src.washBlocked++; ledger.washBlockedTotal++; }
      const uWeight = ACT_WEIGHTS[actKind] ?? 0.35;
      const dtSec = src.lastTxNs > 0 ? Math.max(0, (Number(tap.hwNowNs) - src.lastTxNs) * 1e-9) : 0;
      const decay = Math.exp(-0.000015 * Math.min(86400, dtSec));
      src.stateX = Math.max(0, Math.min(3.0, decay * src.stateX + 0.22 * novelty * uWeight));
      src.lastTxNs = Number(tap.hwNowNs);
      src.peers.push(dst.id);
      if (src.peers.length > 8) src.peers.shift();

      const bonusRatio = 0.25 * Math.tanh(src.stateX);
      const bonusUnits = Math.round(amount * bonusRatio);

      // 4. Atomic Double-Entry Commit + SHA-256 Hash Chain + Merkle Root
      src.balance -= amount;
      dst.balance += amount;
      if (bonusUnits > 0) {
        src.balance += bonusUnits;
        ledger.totalMinted += bonusUnits;
        ledger.totalBonusMinted += bonusUnits;
      }
      const prevHash = ledger.headHash;
      const txHash = sha256Hex(`${prevHash}|${src.id}|${dst.id}|${amount}|${bonusUnits}|${txNonce}|${tap.hwNowNs}`);
      ledger.headHash = txHash;
      const entry = {
        seq: ledger.recentTxs.length + 1,
        fromName: src.name, toName: dst.name, amount, bonusUnits, actKind,
        novelty, stateX: Number(src.stateX.toFixed(3)), bonusPct: Number((bonusRatio * 100).toFixed(1)),
        rttUs: Number(rttUs.toFixed(1)), cntvct: Boolean(tap.cntvctHwClock),
        isOfflineVoucher, voucherCounter, frameBytes: 160,
        prevHash: prevHash.slice(0, 12), txHash: txHash.slice(0, 16),
        time: new Date().toISOString().slice(11, 19),
      };
      ledger.recentTxs.push(entry);
      if (ledger.recentTxs.length > 200) ledger.recentTxs.shift();
      ledger.seenNonces.push(txNonce);
      if (ledger.seenNonces.length > 512) ledger.seenNonces.shift();
      ledger.merkleRoot = computeMerkleRootHex(ledger.recentTxs, ledger.headHash);

      scheduleCoalescedBoardBroadcast();
      return sendJson(req, res, 200, { ok: true, status: 'OK', tx: entry, state: buildBoardSnapshot() });
    }

    if (p === '/' || p === '/pay' || p === '/board') return serveStatic(req, res, 'index.html');
    return serveStatic(req, res, p.replace(/^\/+/, ''));
  } catch (e) {
    return sendJson(req, res, 500, { ok: false, error: e.message });
  }
});

server.listen(PORT, '0.0.0.0', () => {
  console.log(`[GroundPay v1.0.0] FlowState Server live at http://0.0.0.0:${PORT}/ (C11 AOT=${fs.existsSync(AOT_BIN)}, Multi-User 5 Principles)`);
});
