/**
 * Doodlebound Studio — Interactive Draw/Edit + Playable Canvas 2D Web App.
 * Pure ES modules, zero build step.
 */

import {
  DEFAULT_GRID_COLS,
  DEFAULT_GRID_ROWS,
  GameStatus,
  SAMPLE_LEVELS,
  TILE_SIZE,
  createDungeonGame,
  gridToLevelSpec,
  initWasm,
  levelSpecToGrid,
  photoRgbaToLevel,
  solveLevel,
} from './dungeon_sim.mjs';
import {
  decodeShare,
  encodeShare,
  formatShareHash,
  fromLevelJson,
  parseShareHash,
  shareCodeFor,
  toLevelJson,
} from './wire_codec.mjs';

const COLS = DEFAULT_GRID_COLS;
const ROWS = DEFAULT_GRID_ROWS;
const MAX_HISTORY = 60;
const FIXED_DT = 1 / 60;

// DOM references
const canvas = document.getElementById('studioCanvas');
const ctx = canvas.getContext('2d');
const engineBadge = document.getElementById('engineBadge');
const tabEdit = document.getElementById('tabEdit');
const tabPlay = document.getElementById('tabPlay');
const editPanel = document.getElementById('editPanel');
const playPanel = document.getElementById('playPanel');
const solvabilityBadge = document.getElementById('solvabilityBadge');
const solvabilityText = document.getElementById('solvabilityText');
const toolGrid = document.getElementById('toolGrid');
const btnUndo = document.getElementById('btnUndo');
const btnRedo = document.getElementById('btnRedo');
const btnClear = document.getElementById('btnClear');
const chkShowPath = document.getElementById('chkShowPath');
const sampleSelect = document.getElementById('sampleSelect');
const btnLoadSample = document.getElementById('btnLoadSample');
const photoInput = document.getElementById('photoInput');
const btnUploadPhoto = document.getElementById('btnUploadPhoto');

const hudCoins = document.getElementById('hudCoins');
const hudTime = document.getElementById('hudTime');
const hudSteps = document.getElementById('hudSteps');
const hudPar = document.getElementById('hudPar');
const btnResetRun = document.getElementById('btnResetRun');
const btnBackToEdit = document.getElementById('btnBackToEdit');
const touchDpad = document.getElementById('touchDpad');

const playOverlay = document.getElementById('playOverlay');
const overlayIcon = document.getElementById('overlayIcon');
const overlayTitle = document.getElementById('overlayTitle');
const overlaySubtitle = document.getElementById('overlaySubtitle');
const btnOverlayRetry = document.getElementById('btnOverlayRetry');
const btnOverlayEdit = document.getElementById('btnOverlayEdit');
const btnOverlayShare = document.getElementById('btnOverlayShare');

const stageHint = document.getElementById('stageHint');
const levelStats = document.getElementById('levelStats');
const shareCodePill = document.getElementById('shareCodePill');
const btnCopyCode = document.getElementById('btnCopyCode');
const btnCopyUrl = document.getElementById('btnCopyUrl');
const importForm = document.getElementById('importForm');
const importInput = document.getElementById('importInput');
const toastEl = document.getElementById('toast');

// Application State
const state = {
  mode: 'edit', // 'edit' | 'play'
  tool: 'wall',
  grid: cloneGrid(SAMPLE_LEVELS[0].grid),
  /** Preserves exact imported JSON/spec until the user edits the grid. */
  importedJson: null,
  importedSpec: null,
  undoStack: [],
  redoStack: [],
  painting: false,
  paintButton: 0,
  strokeDirty: false,
  hoverCell: null,
  showPath: true,
  solve: null,
  sim: null,
  keys: new Set(),
  dpadDir: { x: 0, z: 0 },
  animFrame: 0,
  lastFrameTs: 0,
  accumDt: 0,
  animClock: 0,
  toastTimer: 0,
};

function cloneGrid(grid) {
  return grid.map((row) => row.slice());
}

function getCurrentSpecAndJson() {
  if (state.importedSpec && state.importedJson) {
    return { spec: state.importedSpec, json: state.importedJson };
  }
  const spec = gridToLevelSpec(state.grid);
  const json = toLevelJson(spec);
  return { spec, json };
}

function showToast(message, isError = false) {
  toastEl.textContent = message;
  toastEl.classList.toggle('error', isError);
  toastEl.classList.add('visible');
  clearTimeout(state.toastTimer);
  state.toastTimer = setTimeout(() => {
    toastEl.classList.remove('visible');
  }, 2800);
}

function pushUndoSnapshot() {
  state.undoStack.push(cloneGrid(state.grid));
  if (state.undoStack.length > MAX_HISTORY) state.undoStack.shift();
  state.redoStack.length = 0;
  updateHistoryButtons();
}

function updateHistoryButtons() {
  btnUndo.disabled = state.undoStack.length === 0;
  btnRedo.disabled = state.redoStack.length === 0;
}

function refreshLevelDerived() {
  const { spec, json } = getCurrentSpecAndJson();
  state.solve = solveLevel(spec);

  // Update Share Code pill
  const code = shareCodeFor(json);
  shareCodePill.textContent = code;
  shareCodePill.title = `${code} (${json.length} bytes JSON)`;

  // Update Solvability badge
  const s = state.solve;
  solvabilityBadge.classList.toggle('solvable', s.solvable);
  solvabilityBadge.classList.toggle('unsolvable', !s.solvable);
  if (s.solvable) {
    solvabilityText.textContent = `Solvable · Par ${s.par}`;
  } else {
    const hasPlayer = spec.symbols.some((sym) => sym.type === 'player');
    const hasExit = spec.symbols.some((sym) => sym.type === 'exit' || sym.type === 'door');
    if (!hasPlayer) {
      solvabilityText.textContent = 'Unsolvable · Place Player';
    } else if (!hasExit) {
      solvabilityText.textContent = 'Unsolvable · Place Exit';
    } else if (!s.exitReachable) {
      solvabilityText.textContent = 'Unsolvable · Exit Blocked';
    } else {
      solvabilityText.textContent = `Unsolvable · ${s.unreachableObjectives} Unreachable`;
    }
  }

  // Level stats footer
  const coins = spec.symbols.filter((sym) => sym.type === 'coin' || sym.type === 'treasure').length;
  const foes = spec.symbols.filter(
    (sym) => sym.type.startsWith('enemy') || sym.type === 'hazard' || sym.type === 'spike'
  ).length;
  levelStats.textContent = `${spec.walls.length} walls · ${coins} coins · ${foes} threats`;

  hudPar.textContent = s.solvable ? String(s.par) : '—';
}

function setMode(nextMode) {
  state.mode = nextMode;
  const isPlay = nextMode === 'play';

  tabEdit.classList.toggle('active', !isPlay);
  tabEdit.setAttribute('aria-selected', String(!isPlay));
  tabPlay.classList.toggle('active', isPlay);
  tabPlay.setAttribute('aria-selected', String(isPlay));

  editPanel.classList.toggle('hidden', isPlay);
  playPanel.classList.toggle('hidden', !isPlay);
  canvas.style.cursor = isPlay ? 'default' : 'crosshair';

  if (isPlay) {
    startPlayRun();
    stageHint.textContent = 'WASD / Arrows or D-pad to move · Collect all coins to unlock the blue portal · Press R to reset.';
  } else {
    playOverlay.classList.add('hidden');
    state.sim = null;
    state.keys.clear();
    state.dpadDir = { x: 0, z: 0 };
    stageHint.textContent = 'Click or drag on the grid to paint walls & entities, then switch to Play.';
  }
}

function startPlayRun() {
  const { spec } = getCurrentSpecAndJson();
  state.sim = createDungeonGame(spec);
  state.accumDt = 0;
  state.lastFrameTs = performance.now();
  playOverlay.classList.add('hidden');
  updatePlayHud();
}

function updatePlayHud() {
  const sim = state.sim;
  if (!sim) return;
  hudCoins.textContent = `${sim.coinsCollected} / ${sim.totalCoins}`;
  hudTime.textContent = `${sim.elapsed.toFixed(2)}s`;
  hudSteps.textContent = String(sim.steps);
}

function showPlayOverlay(status) {
  const sim = state.sim;
  playOverlay.classList.remove('hidden');
  if (status === GameStatus.Won) {
    overlayIcon.textContent = '★';
    overlayIcon.className = 'overlay-icon win';
    overlayTitle.textContent = 'Dungeon Cleared!';
    const parNote =
      state.solve && state.solve.solvable ? ` · Solver Par ${state.solve.par}` : '';
    overlaySubtitle.textContent = `Time ${sim.elapsed.toFixed(2)}s · ${sim.coinsCollected}/${sim.totalCoins} coins${parNote}`;
  } else {
    overlayIcon.textContent = '✕';
    overlayIcon.className = 'overlay-icon lose';
    overlayTitle.textContent = 'Defeated!';
    overlaySubtitle.textContent = `Watch out for enemies and spikes. Survived ${sim.elapsed.toFixed(2)}s.`;
  }
}

function setTool(tool) {
  state.tool = tool;
  for (const btn of toolGrid.querySelectorAll('.tool-btn')) {
    btn.classList.toggle('active', btn.dataset.tool === tool);
  }
}

function applyToolAtCell(col, row, tool) {
  if (col < 0 || col >= COLS || row < 0 || row >= ROWS) return false;
  const target = tool === 'erase' ? '' : tool;
  if (state.grid[row][col] === target) return false;

  // Player and Exit are singletons on the grid
  if (target === 'player' || target === 'exit') {
    for (let r = 0; r < ROWS; r += 1) {
      for (let c = 0; c < COLS; c += 1) {
        if (state.grid[r][c] === target) state.grid[r][c] = '';
      }
    }
  }

  state.grid[row][col] = target;
  state.importedJson = null;
  state.importedSpec = null;
  return true;
}

function getCanvasCellFromEvent(evt) {
  const rect = canvas.getBoundingClientRect();
  const x = ((evt.clientX - rect.left) / rect.width) * COLS;
  const y = ((evt.clientY - rect.top) / rect.height) * ROWS;
  const col = Math.floor(x);
  const row = Math.floor(y);
  if (col < 0 || col >= COLS || row < 0 || row >= ROWS) return null;
  return { col, row };
}

function loadLevelSpecIntoStudio(spec, rawJson = null, switchToPlay = false) {
  pushUndoSnapshot();
  state.grid = levelSpecToGrid(spec, { cols: COLS, rows: ROWS });
  state.importedSpec = spec;
  state.importedJson = rawJson ?? toLevelJson(spec);
  refreshLevelDerived();
  if (switchToPlay) {
    setMode('play');
  } else if (state.mode === 'play') {
    startPlayRun();
  }
}

function loadSampleById(id) {
  const sample = SAMPLE_LEVELS.find((s) => s.id === id) ?? SAMPLE_LEVELS[0];
  pushUndoSnapshot();
  state.grid = cloneGrid(sample.grid);
  state.importedJson = null;
  state.importedSpec = null;
  refreshLevelDerived();
  if (state.mode === 'play') startPlayRun();
  showToast(`Loaded "${sample.name}"`);
}

function handleImportText(rawText) {
  const trimmed = rawText.trim();
  if (!trimmed) {
    showToast('Paste a DDL1: share code, URL, or JSON first.', true);
    return;
  }

  // 1. URL or #level=... hash
  if (trimmed.includes('#') || trimmed.startsWith('level=') || trimmed.startsWith('ghost=')) {
    const parsedHash = parseShareHash(trimmed);
    if (parsedHash.ok && parsedHash.level) {
      const parsedLevel = fromLevelJson(parsedHash.level.levelJson);
      if (parsedLevel.ok && parsedLevel.spec) {
        loadLevelSpecIntoStudio(parsedLevel.spec, parsedHash.level.levelJson, false);
        showToast(`Imported shared link ${parsedHash.level.code}`);
        return;
      }
    }
    showToast(parsedHash.error || 'Could not parse share URL.', true);
    return;
  }

  // 2. Direct DDL1: share token
  if (trimmed.startsWith('DDL1:')) {
    const decoded = decodeShare(trimmed);
    if (!decoded.ok) {
      showToast(`Invalid DDL1: code (${decoded.error})`, true);
      return;
    }
    const parsedLevel = fromLevelJson(decoded.levelJson);
    if (!parsedLevel.ok || !parsedLevel.spec) {
      showToast(`Invalid level JSON inside share (${parsedLevel.error})`, true);
      return;
    }
    loadLevelSpecIntoStudio(parsedLevel.spec, decoded.levelJson, false);
    showToast(`Imported level ${decoded.code}`);
    return;
  }

  // 3. Raw doodle-level v1 JSON
  const parsedLevel = fromLevelJson(trimmed);
  if (parsedLevel.ok && parsedLevel.spec) {
    loadLevelSpecIntoStudio(parsedLevel.spec, trimmed, false);
    showToast(`Imported JSON (${shareCodeFor(trimmed)})`);
    return;
  }

  showToast(parsedLevel.error || 'Unrecognized level format.', true);
}

async function copyText(text, successMsg) {
  try {
    if (navigator.clipboard && navigator.clipboard.writeText) {
      await navigator.clipboard.writeText(text);
    } else {
      const ta = document.createElement('textarea');
      ta.value = text;
      ta.style.position = 'fixed';
      ta.style.opacity = '0';
      document.body.appendChild(ta);
      ta.select();
      document.execCommand('copy');
      ta.remove();
    }
    showToast(successMsg);
  } catch {
    showToast('Clipboard copy blocked — copy from input instead.', true);
  }
}

function copyShareCode() {
  const { json } = getCurrentSpecAndJson();
  const wire = encodeShare(json);
  copyText(wire, `Copied DDL1: code (${shareCodeFor(json)})`);
}

function copyShareUrl() {
  const { json } = getCurrentSpecAndJson();
  const wire = encodeShare(json);
  const hash = formatShareHash({ level: wire });
  if (window.history && window.history.replaceState) {
    window.history.replaceState(null, '', hash);
  }
  const baseUrl = window.location.href.split('#')[0];
  copyText(`${baseUrl}${hash}`, `Copied share URL (${shareCodeFor(json)})`);
}

function tryLoadFromWindowHash() {
  const hash = window.location.hash;
  if (!hash || hash.length <= 1) return false;
  const parsed = parseShareHash(hash);
  if (!parsed.ok || !parsed.level) {
    showToast(`Ignored invalid URL hash: ${parsed.error}`, true);
    return false;
  }
  const level = fromLevelJson(parsed.level.levelJson);
  if (!level.ok || !level.spec) {
    showToast(`Invalid level in URL hash: ${level.error}`, true);
    return false;
  }
  state.grid = levelSpecToGrid(level.spec, { cols: COLS, rows: ROWS });
  state.importedSpec = level.spec;
  state.importedJson = parsed.level.levelJson;
  refreshLevelDerived();
  setMode('play');
  showToast(`Loaded shared level ${parsed.level.code}`);
  return true;
}

async function handlePhotoUpload(file) {
  if (!file) return;
  try {
    const imgUrl = URL.createObjectURL(file);
    const img = new Image();
    await new Promise((resolve, reject) => {
      img.onload = resolve;
      img.onerror = () => reject(new Error('Could not decode image file'));
      img.src = imgUrl;
    });
    URL.revokeObjectURL(imgUrl);

    const maxDim = 256;
    const scale = Math.min(1, maxDim / Math.max(img.width, img.height));
    const w = Math.max(16, Math.round(img.width * scale));
    const h = Math.max(12, Math.round(img.height * scale));
    const off = document.createElement('canvas');
    off.width = w;
    off.height = h;
    const octx = off.getContext('2d');
    octx.drawImage(img, 0, 0, w, h);
    const imageData = octx.getImageData(0, 0, w, h);

    const captured = photoRgbaToLevel(imageData.data, w, h, { cols: COLS, rows: ROWS });
    pushUndoSnapshot();
    state.grid = captured.grid;
    state.importedJson = null;
    state.importedSpec = null;
    refreshLevelDerived();
    showToast(`Captured level from photo (${captured.backend.toUpperCase()})`);
  } catch (err) {
    showToast(err.message || 'Photo import failed', true);
  } finally {
    photoInput.value = '';
  }
}

// =========================================================================
// Rendering (Canvas 2D top-down / 2.5D style)
// =========================================================================

function syncCanvasResolution() {
  const rect = canvas.getBoundingClientRect();
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const w = Math.max(320, Math.round(rect.width * dpr));
  const h = Math.max(240, Math.round(rect.height * dpr));
  if (canvas.width !== w || canvas.height !== h) {
    canvas.width = w;
    canvas.height = h;
  }
}

function drawWallBlock25D(x, y, w, h, depth) {
  // Drop shadow
  ctx.fillStyle = 'rgba(0, 0, 0, 0.35)';
  ctx.fillRect(x + 3, y + 5, w, h);
  // Front/side bevel face
  ctx.fillStyle = '#24304a';
  ctx.fillRect(x, y + depth, w, h - depth);
  // Extruded top face
  const grad = ctx.createLinearGradient(x, y, x, y + h - depth);
  grad.addColorStop(0, '#52658f');
  grad.addColorStop(1, '#39496b');
  ctx.fillStyle = grad;
  ctx.fillRect(x, y, w, h - depth);
  // Subtle top highlight
  ctx.strokeStyle = 'rgba(186, 206, 255, 0.25)';
  ctx.lineWidth = 1;
  ctx.strokeRect(x + 0.5, y + 0.5, w - 1, h - depth - 1);
}

function drawCoinIcon(cx, cy, r, t) {
  const bob = Math.sin(t * 4.5 + cx * 0.05) * (r * 0.14);
  const glow = ctx.createRadialGradient(cx, cy + bob, r * 0.1, cx, cy + bob, r * 1.45);
  glow.addColorStop(0, 'rgba(250, 204, 21, 0.5)');
  glow.addColorStop(1, 'rgba(250, 204, 21, 0)');
  ctx.fillStyle = glow;
  ctx.beginPath();
  ctx.arc(cx, cy + bob, r * 1.45, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#facc15';
  ctx.strokeStyle = '#fef08a';
  ctx.lineWidth = Math.max(1.5, r * 0.16);
  ctx.beginPath();
  ctx.arc(cx, cy + bob, r * 0.72, 0, Math.PI * 2);
  ctx.fill();
  ctx.stroke();

  ctx.fillStyle = '#a16207';
  ctx.fillRect(cx - r * 0.1, cy + bob - r * 0.28, r * 0.2, r * 0.56);
}

function drawExitPortal(cx, cy, r, unlocked, t) {
  const pulse = 1 + Math.sin(t * 4) * 0.08;
  const glow = ctx.createRadialGradient(cx, cy, r * 0.2, cx, cy, r * 1.65 * pulse);
  if (unlocked) {
    glow.addColorStop(0, 'rgba(56, 189, 248, 0.75)');
    glow.addColorStop(0.6, 'rgba(59, 130, 246, 0.28)');
    glow.addColorStop(1, 'rgba(56, 189, 248, 0)');
  } else {
    glow.addColorStop(0, 'rgba(100, 116, 139, 0.45)');
    glow.addColorStop(1, 'rgba(100, 116, 139, 0)');
  }
  ctx.fillStyle = glow;
  ctx.beginPath();
  ctx.arc(cx, cy, r * 1.65 * pulse, 0, Math.PI * 2);
  ctx.fill();

  ctx.strokeStyle = unlocked ? '#38bdf8' : '#64748b';
  ctx.lineWidth = Math.max(2, r * 0.22);
  ctx.beginPath();
  ctx.arc(cx, cy, r * 0.85, 0, Math.PI * 2);
  ctx.stroke();

  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(t * (unlocked ? 2.2 : 0.4));
  ctx.strokeStyle = unlocked ? '#bae6fd' : '#94a3b8';
  ctx.lineWidth = Math.max(1.5, r * 0.12);
  ctx.setLineDash([r * 0.45, r * 0.35]);
  ctx.beginPath();
  ctx.arc(0, 0, r * 0.52, 0, Math.PI * 2);
  ctx.stroke();
  ctx.restore();
}

function drawPlayerAvatar(cx, cy, r, facing) {
  // Ground shadow
  ctx.fillStyle = 'rgba(0, 0, 0, 0.4)';
  ctx.beginPath();
  ctx.ellipse(cx, cy + r * 0.55, r * 0.85, r * 0.4, 0, 0, Math.PI * 2);
  ctx.fill();

  const grad = ctx.createRadialGradient(cx - r * 0.25, cy - r * 0.25, r * 0.1, cx, cy, r);
  grad.addColorStop(0, '#4ade80');
  grad.addColorStop(1, '#15803d');
  ctx.fillStyle = grad;
  ctx.strokeStyle = '#bbf7d0';
  ctx.lineWidth = Math.max(1.5, r * 0.15);
  ctx.beginPath();
  ctx.arc(cx, cy, r * 0.9, 0, Math.PI * 2);
  ctx.fill();
  ctx.stroke();

  // Eyes facing direction
  const fx = facing?.x ?? 1;
  const fz = facing?.z ?? 0;
  const px = -fz;
  const pz = fx;
  ctx.fillStyle = '#052e16';
  for (const side of [-1, 1]) {
    const ex = cx + fx * r * 0.32 + px * side * r * 0.24;
    const ey = cy + fz * r * 0.32 + pz * side * r * 0.24;
    ctx.beginPath();
    ctx.arc(ex, ey, Math.max(1.5, r * 0.14), 0, Math.PI * 2);
    ctx.fill();
  }
}

function drawEnemyAvatar(cx, cy, r, t) {
  const pulse = 1 + Math.sin(t * 6) * 0.06;
  ctx.fillStyle = 'rgba(244, 63, 94, 0.28)';
  ctx.beginPath();
  ctx.arc(cx, cy, r * 1.3 * pulse, 0, Math.PI * 2);
  ctx.fill();

  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(Math.PI / 4);
  ctx.fillStyle = '#f43f5e';
  ctx.strokeStyle = '#fecdd3';
  ctx.lineWidth = Math.max(1.5, r * 0.14);
  const s = r * 1.25;
  ctx.fillRect(-s / 2, -s / 2, s, s);
  ctx.strokeRect(-s / 2, -s / 2, s, s);
  ctx.restore();

  ctx.fillStyle = '#fff1f2';
  ctx.beginPath();
  ctx.arc(cx - r * 0.24, cy - r * 0.1, r * 0.14, 0, Math.PI * 2);
  ctx.arc(cx + r * 0.24, cy - r * 0.1, r * 0.14, 0, Math.PI * 2);
  ctx.fill();
}

function drawHazardSpikes(cx, cy, r) {
  ctx.fillStyle = '#fb923c';
  ctx.strokeStyle = '#f43f5e';
  ctx.lineWidth = Math.max(1.5, r * 0.14);
  const spikes = 4;
  ctx.beginPath();
  for (let i = 0; i < spikes * 2; i += 1) {
    const ang = (i * Math.PI) / spikes - Math.PI / 2;
    const rad = i % 2 === 0 ? r * 0.95 : r * 0.38;
    const x = cx + Math.cos(ang) * rad;
    const y = cy + Math.sin(ang) * rad;
    if (i === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  }
  ctx.closePath();
  ctx.fill();
  ctx.stroke();
}

function renderEditMode(t) {
  const w = canvas.width;
  const h = canvas.height;
  const cellW = w / COLS;
  const cellH = h / ROWS;

  // Floor checker background
  ctx.fillStyle = '#0e1320';
  ctx.fillRect(0, 0, w, h);
  for (let r = 0; r < ROWS; r += 1) {
    for (let c = 0; c < COLS; c += 1) {
      if ((r + c) % 2 === 0) {
        ctx.fillStyle = '#121828';
        ctx.fillRect(c * cellW, r * cellH, cellW, cellH);
      }
    }
  }

  // Subtle grid lines
  ctx.strokeStyle = 'rgba(148, 163, 184, 0.08)';
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let c = 1; c < COLS; c += 1) {
    ctx.moveTo(c * cellW, 0);
    ctx.lineTo(c * cellW, h);
  }
  for (let r = 1; r < ROWS; r += 1) {
    ctx.moveTo(0, r * cellH);
    ctx.lineTo(w, r * cellH);
  }
  ctx.stroke();

  // Optional solver path preview
  if (state.showPath && state.solve && state.solve.solvable && state.solve.path.length > 1) {
    ctx.save();
    ctx.strokeStyle = 'rgba(56, 189, 248, 0.45)';
    ctx.lineWidth = Math.max(2, Math.min(cellW, cellH) * 0.11);
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.setLineDash([8, 8]);
    ctx.beginPath();
    for (let i = 0; i < state.solve.path.length; i += 1) {
      const pt = state.solve.path[i];
      const sx = (pt.x / (COLS * TILE_SIZE)) * w;
      const sy = (pt.z / (ROWS * TILE_SIZE)) * h;
      if (i === 0) ctx.moveTo(sx, sy);
      else ctx.lineTo(sx, sy);
    }
    ctx.stroke();
    ctx.restore();
  }

  // Draw tiles
  const radius = Math.min(cellW, cellH) * 0.34;
  for (let r = 0; r < ROWS; r += 1) {
    for (let c = 0; c < COLS; c += 1) {
      const cell = state.grid[r][c];
      if (!cell) continue;
      const x = c * cellW;
      const y = r * cellH;
      const cx = x + cellW * 0.5;
      const cy = y + cellH * 0.5;

      if (cell === 'wall') {
        drawWallBlock25D(x + 2, y + 2, cellW - 4, cellH - 4, Math.max(4, cellH * 0.14));
      } else if (cell === 'player') {
        drawPlayerAvatar(cx, cy, radius, { x: 1, z: 0 });
      } else if (cell === 'exit') {
        drawExitPortal(cx, cy, radius * 1.05, true, t);
      } else if (cell === 'coin') {
        drawCoinIcon(cx, cy, radius * 0.85, t);
      } else if (cell === 'enemy') {
        drawEnemyAvatar(cx, cy, radius * 0.9, t);
      } else if (cell === 'hazard') {
        drawHazardSpikes(cx, cy, radius * 0.95);
      }
    }
  }

  // Hover highlight
  if (state.hoverCell) {
    const { col, row } = state.hoverCell;
    ctx.strokeStyle = state.tool === 'erase' ? 'rgba(244, 63, 94, 0.8)' : 'rgba(129, 140, 248, 0.9)';
    ctx.lineWidth = 2;
    ctx.strokeRect(col * cellW + 1, row * cellH + 1, cellW - 2, cellH - 2);
  }
}

function renderPlayMode(t) {
  const sim = state.sim;
  if (!sim) return;

  const w = canvas.width;
  const h = canvas.height;
  ctx.fillStyle = '#0b0f1a';
  ctx.fillRect(0, 0, w, h);

  // Fit world bounds cleanly inside canvas with margin
  const b = sim.bounds();
  const pad = 1.0;
  const worldW = Math.max(4, b.maxX - b.minX + pad * 2);
  const worldH = Math.max(4, b.maxZ - b.minZ + pad * 2);
  const scale = Math.min((w - 28) / worldW, (h - 28) / worldH);
  const offX = (w - worldW * scale) * 0.5 - (b.minX - pad) * scale;
  const offY = (h - worldH * scale) * 0.5 - (b.minZ - pad) * scale;

  const toScreenX = (wx) => offX + wx * scale;
  const toScreenY = (wz) => offY + wz * scale;

  // Ambient arena floor tiles
  const tilePx = TILE_SIZE * scale;
  const gx0 = Math.floor((b.minX - pad) / TILE_SIZE);
  const gx1 = Math.ceil((b.maxX + pad) / TILE_SIZE);
  const gz0 = Math.floor((b.minZ - pad) / TILE_SIZE);
  const gz1 = Math.ceil((b.maxZ + pad) / TILE_SIZE);
  for (let gz = gz0; gz < gz1; gz += 1) {
    for (let gx = gx0; gx < gx1; gx += 1) {
      ctx.fillStyle = (gx + gz) % 2 === 0 ? '#12192b' : '#0f1524';
      ctx.fillRect(toScreenX(gx * TILE_SIZE), toScreenY(gz * TILE_SIZE), tilePx + 0.5, tilePx + 0.5);
    }
  }

  // Oriented wall boxes (2.5D extruded)
  const extrude = Math.max(4, scale * 0.28);
  for (const box of sim.walls) {
    const cx = toScreenX(box.center.x);
    const cy = toScreenY(box.center.z);
    const bw = Math.max(4, box.size.x * scale);
    const bh = Math.max(4, box.size.z * scale);

    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(box.yaw);
    // Shadow
    ctx.fillStyle = 'rgba(0, 0, 0, 0.42)';
    ctx.fillRect(-bw / 2 + 3, -bh / 2 + 5, bw, bh);
    // Base / side
    ctx.fillStyle = '#24304a';
    ctx.fillRect(-bw / 2, -bh / 2, bw, bh);
    // Extruded top shifted slightly up in screen space
    ctx.fillStyle = '#475a84';
    ctx.fillRect(-bw / 2, -bh / 2 - extrude * 0.35, bw, bh);
    ctx.strokeStyle = 'rgba(191, 219, 254, 0.26)';
    ctx.lineWidth = 1;
    ctx.strokeRect(-bw / 2 + 0.5, -bh / 2 - extrude * 0.35 + 0.5, bw - 1, bh - 1);
    ctx.restore();
  }

  // Locked doors & toggle walls
  for (const d of sim.lockedDoors) {
    if (d.open) continue;
    const cx = toScreenX(d.box.center.x);
    const cy = toScreenY(d.box.center.z);
    const s = d.box.size.x * scale;
    ctx.fillStyle = '#b45309';
    ctx.strokeStyle = '#fde68a';
    ctx.lineWidth = 2;
    ctx.fillRect(cx - s / 2, cy - s / 2, s, s);
    ctx.strokeRect(cx - s / 2, cy - s / 2, s, s);
  }

  for (const tw of sim.toggleWalls) {
    if (!tw.solid) continue;
    const cx = toScreenX(tw.box.center.x);
    const cy = toScreenY(tw.box.center.z);
    const s = tw.box.size.x * scale;
    ctx.fillStyle = '#6d28d9';
    ctx.strokeStyle = '#ddd6fe';
    ctx.lineWidth = 2;
    ctx.fillRect(cx - s / 2, cy - s / 2, s, s);
    ctx.strokeRect(cx - s / 2, cy - s / 2, s, s);
  }

  // Exit portal
  if (sim.hasExit) {
    const unlocked = sim.coinsCollected >= sim.totalCoins;
    drawExitPortal(
      toScreenX(sim.exitPosition.x),
      toScreenY(sim.exitPosition.z),
      sim.exitRadius * scale * 1.15,
      unlocked,
      t
    );
  }

  // Hazards
  for (const hz of sim.hazards) {
    drawHazardSpikes(
      toScreenX(hz.position.x),
      toScreenY(hz.position.z),
      sim.hazardRadius * scale * 1.25
    );
  }

  // Coins
  for (const c of sim.coins) {
    if (c.collected) continue;
    drawCoinIcon(toScreenX(c.position.x), toScreenY(c.position.z), sim.coinRadius * scale * 1.15, t);
  }

  // Enemies
  for (const e of sim.enemies) {
    drawEnemyAvatar(toScreenX(e.position.x), toScreenY(e.position.z), sim.enemyRadius * scale * 1.15, t);
  }

  // Projectiles
  for (const p of sim.projectiles) {
    ctx.fillStyle = '#fda4af';
    ctx.beginPath();
    ctx.arc(toScreenX(p.position.x), toScreenY(p.position.z), sim.projectileRadius * scale, 0, Math.PI * 2);
    ctx.fill();
  }

  // Player
  if (sim.hasPlayer) {
    drawPlayerAvatar(
      toScreenX(sim.playerPosition.x),
      toScreenY(sim.playerPosition.z),
      sim.playerRadius * scale * 1.2,
      sim.playerFacing
    );
  }
}

function readInputVector() {
  let x = state.dpadDir.x;
  let z = state.dpadDir.z;
  if (state.keys.has('ArrowLeft') || state.keys.has('KeyA')) x -= 1;
  if (state.keys.has('ArrowRight') || state.keys.has('KeyD')) x += 1;
  if (state.keys.has('ArrowUp') || state.keys.has('KeyW')) z -= 1;
  if (state.keys.has('ArrowDown') || state.keys.has('KeyS')) z += 1;
  return { moveX: x, moveZ: z };
}

function tickFrame(ts) {
  syncCanvasResolution();
  const dt = Math.min(0.05, Math.max(0, (ts - state.lastFrameTs) / 1000));
  state.lastFrameTs = ts;
  state.animClock += dt;

  if (state.mode === 'play' && state.sim) {
    if (state.sim.status === GameStatus.Playing) {
      state.accumDt += dt;
      const input = readInputVector();
      while (state.accumDt >= FIXED_DT && state.sim.status === GameStatus.Playing) {
        state.sim.update(input, FIXED_DT);
        state.accumDt -= FIXED_DT;
      }
      updatePlayHud();
      if (state.sim.status !== GameStatus.Playing) {
        showPlayOverlay(state.sim.status);
      }
    }
    renderPlayMode(state.animClock);
  } else {
    renderEditMode(state.animClock);
  }

  state.animFrame = requestAnimationFrame(tickFrame);
}

// =========================================================================
// Event Wiring
// =========================================================================

function populateSamples() {
  sampleSelect.innerHTML = '';
  for (const s of SAMPLE_LEVELS) {
    const opt = document.createElement('option');
    opt.value = s.id;
    opt.textContent = s.name;
    sampleSelect.appendChild(opt);
  }
}

function bindEvents() {
  tabEdit.addEventListener('click', () => setMode('edit'));
  tabPlay.addEventListener('click', () => setMode('play'));

  toolGrid.addEventListener('click', (evt) => {
    const btn = evt.target.closest('.tool-btn');
    if (btn && btn.dataset.tool) setTool(btn.dataset.tool);
  });

  // Canvas painting
  canvas.addEventListener('contextmenu', (evt) => evt.preventDefault());

  canvas.addEventListener('pointerdown', (evt) => {
    if (state.mode !== 'edit') return;
    canvas.setPointerCapture(evt.pointerId);
    const cell = getCanvasCellFromEvent(evt);
    if (!cell) return;
    pushUndoSnapshot();
    state.painting = true;
    state.paintButton = evt.button;
    const activeTool = evt.button === 2 ? 'erase' : state.tool;
    state.strokeDirty = applyToolAtCell(cell.col, cell.row, activeTool);
    if (state.strokeDirty) refreshLevelDerived();
  });

  canvas.addEventListener('pointermove', (evt) => {
    if (state.mode !== 'edit') return;
    const cell = getCanvasCellFromEvent(evt);
    state.hoverCell = cell;
    if (!state.painting || !cell) return;
    const activeTool = state.paintButton === 2 ? 'erase' : state.tool;
    if (applyToolAtCell(cell.col, cell.row, activeTool)) {
      state.strokeDirty = true;
      refreshLevelDerived();
    }
  });

  const endPaint = () => {
    if (!state.painting) return;
    state.painting = false;
    if (!state.strokeDirty && state.undoStack.length > 0) {
      state.undoStack.pop();
      updateHistoryButtons();
    }
    state.strokeDirty = false;
  };
  canvas.addEventListener('pointerup', endPaint);
  canvas.addEventListener('pointercancel', endPaint);
  canvas.addEventListener('pointerleave', () => {
    state.hoverCell = null;
  });

  // Undo / Redo / Clear
  btnUndo.addEventListener('click', () => {
    if (state.undoStack.length === 0) return;
    state.redoStack.push(cloneGrid(state.grid));
    state.grid = state.undoStack.pop();
    state.importedJson = null;
    state.importedSpec = null;
    updateHistoryButtons();
    refreshLevelDerived();
  });

  btnRedo.addEventListener('click', () => {
    if (state.redoStack.length === 0) return;
    state.undoStack.push(cloneGrid(state.grid));
    state.grid = state.redoStack.pop();
    state.importedJson = null;
    state.importedSpec = null;
    updateHistoryButtons();
    refreshLevelDerived();
  });

  btnClear.addEventListener('click', () => {
    pushUndoSnapshot();
    state.grid = Array.from({ length: ROWS }, (_, r) =>
      Array.from({ length: COLS }, (_, c) =>
        r === 0 || r === ROWS - 1 || c === 0 || c === COLS - 1 ? 'wall' : ''
      )
    );
    state.grid[Math.floor(ROWS / 2)][2] = 'player';
    state.grid[Math.floor(ROWS / 2)][COLS - 3] = 'exit';
    state.importedJson = null;
    state.importedSpec = null;
    refreshLevelDerived();
    showToast('Cleared arena');
  });

  chkShowPath.addEventListener('change', () => {
    state.showPath = chkShowPath.checked;
  });

  btnLoadSample.addEventListener('click', () => loadSampleById(sampleSelect.value));
  btnUploadPhoto.addEventListener('click', () => photoInput.click());
  photoInput.addEventListener('change', () => handlePhotoUpload(photoInput.files?.[0]));

  // Play mode buttons
  btnResetRun.addEventListener('click', startPlayRun);
  btnBackToEdit.addEventListener('click', () => setMode('edit'));
  btnOverlayRetry.addEventListener('click', startPlayRun);
  btnOverlayEdit.addEventListener('click', () => setMode('edit'));
  btnOverlayShare.addEventListener('click', copyShareUrl);

  // On-screen touch D-pad
  for (const btn of touchDpad.querySelectorAll('.dpad-btn')) {
    const dx = Number(btn.dataset.dx);
    const dz = Number(btn.dataset.dz);
    const press = (evt) => {
      evt.preventDefault();
      btn.classList.add('pressed');
      state.dpadDir = { x: dx, z: dz };
    };
    const release = (evt) => {
      evt.preventDefault();
      btn.classList.remove('pressed');
      if (state.dpadDir.x === dx && state.dpadDir.z === dz) {
        state.dpadDir = { x: 0, z: 0 };
      }
    };
    btn.addEventListener('pointerdown', press);
    btn.addEventListener('pointerup', release);
    btn.addEventListener('pointercancel', release);
    btn.addEventListener('pointerleave', release);
  }

  // Share bar
  btnCopyCode.addEventListener('click', copyShareCode);
  btnCopyUrl.addEventListener('click', copyShareUrl);
  importForm.addEventListener('submit', (evt) => {
    evt.preventDefault();
    handleImportText(importInput.value);
    importInput.value = '';
  });

  // Keyboard shortcuts & gameplay controls
  window.addEventListener('keydown', (evt) => {
    const tag = evt.target?.tagName;
    if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') return;

    if (state.mode === 'play') {
      if (['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Space'].includes(evt.code)) {
        evt.preventDefault();
      }
      state.keys.add(evt.code);
      if (evt.code === 'KeyR') startPlayRun();
      if (evt.code === 'KeyE' || evt.code === 'Escape') setMode('edit');
      return;
    }

    // Edit shortcuts
    if ((evt.ctrlKey || evt.metaKey) && evt.code === 'KeyZ') {
      evt.preventDefault();
      if (evt.shiftKey) btnRedo.click();
      else btnUndo.click();
      return;
    }
    if ((evt.ctrlKey || evt.metaKey) && evt.code === 'KeyY') {
      evt.preventDefault();
      btnRedo.click();
      return;
    }

    const toolShortcuts = {
      Digit1: 'wall',
      Digit2: 'player',
      Digit3: 'exit',
      Digit4: 'coin',
      Digit5: 'enemy',
      Digit6: 'hazard',
      Digit7: 'erase',
    };
    if (toolShortcuts[evt.code]) {
      setTool(toolShortcuts[evt.code]);
    }
  });

  window.addEventListener('keyup', (evt) => {
    state.keys.delete(evt.code);
  });

  window.addEventListener('hashchange', () => {
    tryLoadFromWindowHash();
  });
}

async function boot() {
  populateSamples();
  bindEvents();

  const loadedFromHash = tryLoadFromWindowHash();
  if (!loadedFromHash) {
    refreshLevelDerived();
  }

  // Attempt optional WASM initialization without blocking startup
  initWasm().then(({ backend }) => {
    if (backend === 'wasm') {
      engineBadge.textContent = 'WASM Engine';
      engineBadge.classList.remove('pill-muted');
      engineBadge.classList.add('pill-wasm');
      refreshLevelDerived();
    }
  });

  state.lastFrameTs = performance.now();
  state.animFrame = requestAnimationFrame(tickFrame);
}

boot();
