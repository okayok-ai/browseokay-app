// Copyright 2026 Okayok AI

interface SpaceEntry {
  id: number;
  name: string;
  status: number;  // 0=none, 1=running, 2=needAction, 3=done, 4=failed
  ownership: string;
  userInControl: boolean;
  agentTaskState: string;
  pinned: boolean;
  windowOpen: boolean;
  profileId: string;
  profileName: string;
  tabCount: number;
  activeTitle?: string;
  activeUrl: string;
  thumbnail?: string;
}

interface ProfileEntry {
  id: string;
  name: string;
  isDefault: boolean;
  colorIndex: number;
}

interface SpacesState {
  spaces: SpaceEntry[];
  profiles: ProfileEntry[];
  currentSpaceId: number;
}

declare global {
  interface Window {
    setSpacesState?: (state: SpacesState) => void;
    setSpaceThumbnail?: (spaceId: number, dataUrl: string) => void;
  }

  // 编译期已有 chrome_send.d.ts。这里再声明一份，IDE 打开本副本时也能解析
  // chrome.send；与 d.ts 的 any[] 重载合并，两边调用都合法。
  namespace chrome {
    function send(message: string, args?: unknown[]): void;
  }
}

const SVG_NS = 'http://www.w3.org/2000/svg';
const ACCOUNT_COLORS = [
  '#2f7df0',
  '#10b981',
  '#f59e0b',
  '#8b5cf6',
  '#ec4899',
  '#06b6d4',
];

const stageEl = document.getElementById('stage') as HTMLElement;
const backdropEl = document.getElementById('backdropLayer') as HTMLElement;
const gridEl = document.getElementById('grid') as HTMLElement;
const countEl = document.getElementById('spaceCount') as HTMLElement;
const cleanWrap = document.getElementById('cleanWrap') as HTMLElement;
const cleanBtn = document.getElementById('cleanBtn') as HTMLButtonElement;
const cleanLabel = document.getElementById('cleanLabel');
const accountPopover = document.getElementById('accountPopover') as HTMLElement;
const accountListEl = document.getElementById('accountList') as HTMLElement;
const accountCreateRow =
    document.getElementById('accountCreateRow') as HTMLElement;
const accountAddBtn =
    document.getElementById('accountAddBtn') as HTMLButtonElement;
const accountCreateForm =
    document.getElementById('accountCreateForm') as HTMLFormElement;
const accountNameInput =
    document.getElementById('accountNameInput') as HTMLInputElement;
const zoomLayer = document.getElementById('zoomLayer') as HTMLElement;

const thumbnails = new Map<number, string>();
const LEAVE_MS = 260;
let latestState: SpacesState = {spaces: [], profiles: [], currentSpaceId: 0};
let zooming = false;
let leaveTimer = 0;
let leaveStarted = 0;
let leaveFlip: Map<string, DOMRect> | null = null;
let popoverTargetSpaceId = 0;
let popoverCurrentProfileId = '';

function send(message: string, args?: unknown[]): void {
  // eslint-disable-next-line no-restricted-properties
  chrome.send(message, args);
}

function createIcon(symbolId: string): SVGSVGElement {
  const svg = document.createElementNS(SVG_NS, 'svg');
  svg.setAttribute('class', 'icon');
  svg.setAttribute('aria-hidden', 'true');
  const use = document.createElementNS(SVG_NS, 'use');
  use.setAttribute('href', `#${symbolId}`);
  svg.appendChild(use);
  return svg;
}

function closeAccountPopover(): void {
  accountPopover.classList.remove('open');
  accountPopover.setAttribute('aria-hidden', 'true');
  accountCreateRow.classList.remove('editing');
  accountNameInput.value = '';
}

function openAccountPopover(
    anchor: HTMLElement, spaceId: number, currentProfileId: string): void {
  popoverTargetSpaceId = spaceId;
  popoverCurrentProfileId = currentProfileId;
  accountCreateRow.classList.remove('editing');
  accountNameInput.value = '';

  accountListEl.textContent = '';
  const profiles = latestState.profiles || [];
  for (const profile of profiles) {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'account-item';

    const dot = document.createElement('span');
    dot.className = 'account-dot';
    dot.style.background =
        ACCOUNT_COLORS[profile.colorIndex % ACCOUNT_COLORS.length] || '#2f7df0';
    btn.appendChild(dot);

    const name = document.createElement('span');
    name.className = 'account-item-name';
    name.textContent = profile.name || profile.id;
    btn.appendChild(name);

    if (spaceId > 0 && profile.id === currentProfileId) {
      const check = createIcon('i-check');
      check.classList.add('account-check');
      btn.appendChild(check);
    }

    btn.addEventListener('click', (e) => {
      e.stopPropagation();
      closeAccountPopover();
      if (popoverTargetSpaceId > 0) {
        if (profile.id !== popoverCurrentProfileId) {
          send('switchSpaceProfile', [popoverTargetSpaceId, profile.id]);
        }
      } else {
        const newBtn = gridEl.querySelector<HTMLElement>('.new-space-btn');
        send('prepareNewSpace', [profile.id]);
        if (newBtn) {
          zoomCardAndRun(newBtn, () => send('commitNewSpace'), 240);
        } else {
          send('commitNewSpace');
        }
      }
    });
    accountListEl.appendChild(btn);
  }

  accountPopover.classList.add('open');
  accountPopover.setAttribute('aria-hidden', 'false');

  const rect = anchor.getBoundingClientRect();
  const popW = accountPopover.offsetWidth || 224;
  const popH = accountPopover.offsetHeight || 160;
  let left = rect.right - popW;
  let top = rect.bottom + 8;
  if (left < 12) {
    left = 12;
  }
  if (left + popW > window.innerWidth - 12) {
    left = window.innerWidth - popW - 12;
  }
  if (top + popH > window.innerHeight - 16) {
    top = Math.max(12, rect.top - popH - 8);
  }
  accountPopover.style.left = `${Math.round(left)}px`;
  accountPopover.style.top = `${Math.round(top)}px`;
}

function syncWindowAspect(): void {
  const vw = Math.max(320, window.innerWidth);
  const vh = Math.max(240, window.innerHeight);
  document.documentElement.style.setProperty('--win-aspect', `${vw} / ${vh}`);
}

syncWindowAspect();
window.addEventListener('resize', syncWindowAspect);

// Uniform iOS-style app-open zoom directly from a Space card's rect (whose
// aspect ratio matches the real window 1:1) to full screen — zero stretching,
// zero double-chrome, zero flash.
function zoomCardAndRun(
    cardThumb: HTMLElement, onDone: () => void, delayMs = 190): void {
  if (zooming) {
    return;
  }
  zooming = true;
  closeAccountPopover();

  const rect = cardThumb.getBoundingClientRect();
  const vw = Math.max(1, window.innerWidth);
  const s = rect.width / vw;
  const img = cardThumb.querySelector<HTMLImageElement>('.thumb-img');

  const clone = document.createElement('div');
  clone.className = 'zoom-clone';
  clone.style.transition = 'none';
  clone.style.transform =
      `translate3d(${rect.left}px, ${rect.top}px, 0) scale(${s})`;
  clone.style.borderRadius = `${Math.round(11 / Math.max(s, 0.1))}px`;

  if (img && img.src) {
    const cloneImg = document.createElement('img');
    cloneImg.src = img.src;
    cloneImg.alt = '';
    clone.appendChild(cloneImg);
  }

  zoomLayer.textContent = '';
  zoomLayer.appendChild(clone);
  clone.getBoundingClientRect();

  requestAnimationFrame(() => {
    stageEl.classList.add('zooming-out');
    clone.style.transition = '';
    clone.style.transform = 'translate3d(0, 0, 0) scale(1)';
    clone.style.borderRadius = '0px';
  });

  // Trigger native crossfade / atomic promotion once the target window has
  // composited behind us so the zoomed frame melts into the live browser.
  window.setTimeout(() => {
    onDone();
    window.setTimeout(() => {
      stageEl.classList.remove('zooming-out');
      zoomLayer.textContent = '';
      zooming = false;
      render(latestState);
    }, 240);
  }, delayMs);
}

function applyThumbnailToCard(card: HTMLElement, dataUrl: string): void {
  const thumb = card.querySelector('.thumb');
  if (!thumb) {
    return;
  }
  const existing = thumb.querySelector<HTMLImageElement>('.thumb-img');
  if (existing) {
    existing.src = dataUrl;
    return;
  }
  const placeholder = thumb.querySelector('.thumb-placeholder');
  if (placeholder) {
    placeholder.remove();
  }
  const img = document.createElement('img');
  img.className = 'thumb-img';
  img.alt = '';
  img.src = dataUrl;
  thumb.prepend(img);
}

function updateBackdrop(state: SpacesState): void {
  const thumb = thumbnails.get(state.currentSpaceId);
  if (thumb) {
    backdropEl.style.backgroundImage = `url(${thumb})`;
  }
}

function isTaskSpace(space: SpaceEntry): boolean {
  return space.ownership === 'agent' || space.status !== 0;
}

function isAgentRunning(space: SpaceEntry): boolean {
  return (space.status === 1 || space.ownership === 'agent') &&
      !space.userInControl && space.status !== 3 && space.status !== 4;
}

function startInlineRename(nameEl: HTMLElement, space: SpaceEntry): void {
  if (nameEl.isContentEditable) {
    return;
  }
  const orig = space.name || 'Space';
  nameEl.contentEditable = 'true';
  nameEl.focus();

  const range = document.createRange();
  range.selectNodeContents(nameEl);
  const sel = window.getSelection();
  sel?.removeAllRanges();
  sel?.addRange(range);

  let finished = false;
  const finish = (commit: boolean) => {
    if (finished) {
      return;
    }
    finished = true;
    nameEl.contentEditable = 'false';
    const next = (nameEl.textContent || '').trim();
    if (commit && next && next !== orig) {
      send('renameSpace', [space.id, next]);
    } else {
      nameEl.textContent = orig;
    }
  };
  nameEl.addEventListener('blur', () => finish(true), {once: true});
  nameEl.addEventListener('keydown', (ke) => {
    if (ke.key === 'Enter') {
      ke.preventDefault();
      nameEl.blur();
    } else if (ke.key === 'Escape') {
      ke.preventDefault();
      finish(false);
    }
  });
}

function buildSpaceCard(space: SpaceEntry, state: SpacesState): HTMLElement {
  const isCurrent = space.id === state.currentSpaceId;
  const task = isTaskSpace(space);
  const agentActive = isAgentRunning(space);
  // Eligible for "清理" (batch close): normal open spaces that are neither
  // current, pinned, nor agent task spaces.
  const cleanable = !isCurrent && !space.pinned && !task && space.windowOpen;
  const canCloseSingle =
      !space.pinned && space.windowOpen && state.spaces.length > 1;

  const card = document.createElement('div');
  card.className = 'card';
  card.dataset['id'] = String(space.id);
  if (isCurrent) {
    card.classList.add('current');
  }
  if (space.pinned) {
    card.classList.add('pinned');
  }
  if (agentActive) {
    card.classList.add('agent-running');
  }
  if (cleanable) {
    card.classList.add('cleanable');
  }

  const thumb = document.createElement('button');
  thumb.type = 'button';
  thumb.className = 'thumb';
  thumb.addEventListener('click', () => {
    // Pre-warm the target Space window directly behind the current window at
    // t = 0 so it finishes Retina compositing during the 190ms zoom animation!
    if (!isCurrent) {
      send('prepareSpace', [space.id]);
    }
    zoomCardAndRun(thumb, () => {
      if (isCurrent) {
        send('hideSpaces');
      } else {
        send('openSpace', [space.id]);
      }
    });
  });

  const cachedThumb = space.thumbnail || thumbnails.get(space.id);
  if (cachedThumb) {
    thumbnails.set(space.id, cachedThumb);
    const img = document.createElement('img');
    img.className = 'thumb-img';
    img.alt = '';
    img.src = cachedThumb;
    thumb.appendChild(img);
  } else {
    const ph = document.createElement('div');
    ph.className = 'thumb-placeholder';
    ph.textContent = (space.name || 'S').slice(0, 1).toUpperCase();
    thumb.appendChild(ph);
  }

  if (cleanable) {
    const cleanOverlay = document.createElement('div');
    cleanOverlay.className = 'clean-overlay';
    const closeBtn = document.createElement('button');
    closeBtn.type = 'button';
    closeBtn.className = 'clean-close-btn';
    closeBtn.title = '关闭此空间';
    closeBtn.appendChild(createIcon('i-x'));
    closeBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      requestCloseSpace(card, space.id);
    });
    cleanOverlay.appendChild(closeBtn);
    thumb.appendChild(cleanOverlay);
  }

  // Hover floating action buttons matching Ego Lite:
  // Top-left: Pin; Top-right: Duplicate + Close.
  const pinWrap = document.createElement('div');
  pinWrap.className = 'card-pin-wrap';
  const pinBtn = document.createElement('button');
  pinBtn.type = 'button';
  pinBtn.className =
      space.pinned ? 'card-circle-btn pinned' : 'card-circle-btn';
  pinBtn.setAttribute('aria-label', space.pinned ? '取消固定' : '固定空间');
  pinBtn.appendChild(createIcon(space.pinned ? 'i-pin-filled' : 'i-pin'));
  pinBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    send('pinSpace', [space.id, !space.pinned]);
  });
  const pinTip = document.createElement('div');
  pinTip.className = 'pin-tooltip';
  pinTip.textContent =
      space.pinned ? '取消固定后可随清理关闭' : '固定后，退出或清理时会保留此空间';
  pinWrap.appendChild(pinBtn);
  pinWrap.appendChild(pinTip);
  card.appendChild(pinWrap);

  const rightActions = document.createElement('div');
  rightActions.className = 'card-right-actions';

  const dupBtn = document.createElement('button');
  dupBtn.type = 'button';
  dupBtn.className = 'card-circle-btn';
  dupBtn.title = '复制此空间';
  dupBtn.appendChild(createIcon('i-duplicate'));
  dupBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    send('duplicateSpace', [space.id]);
  });
  rightActions.appendChild(dupBtn);

  if (canCloseSingle) {
    const closeSingleBtn = document.createElement('button');
    closeSingleBtn.type = 'button';
    closeSingleBtn.className = 'card-circle-btn close-btn';
    closeSingleBtn.title = '关闭空间';
    closeSingleBtn.appendChild(createIcon('i-x'));
    closeSingleBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      requestCloseSpace(card, space.id);
    });
    rightActions.appendChild(closeSingleBtn);
  }
  card.appendChild(rightActions);

  card.appendChild(thumb);

  const meta = document.createElement('div');
  meta.className = 'card-meta';

  const titleGroup = document.createElement('div');
  titleGroup.className = 'card-title-group';

  if (agentActive) {
    const tag = document.createElement('span');
    tag.className = 'status-tag status-running';
    tag.textContent = '运行中';
    titleGroup.appendChild(tag);
  } else if (
      space.status === 2 ||
      (space.ownership === 'agent' && space.userInControl)) {
    const tag = document.createElement('span');
    tag.className = 'status-tag status-need-action';
    tag.textContent = '待处理';
    titleGroup.appendChild(tag);
  } else if (space.status === 3) {
    const tag = document.createElement('span');
    tag.className = 'status-tag status-done';
    tag.textContent = '已完成';
    titleGroup.appendChild(tag);
  } else if (space.status === 4) {
    const tag = document.createElement('span');
    tag.className = 'status-tag status-failed';
    tag.textContent = '已终止';
    titleGroup.appendChild(tag);
  }

  const nameEl = document.createElement('span');
  nameEl.className = 'card-name';
  nameEl.textContent = space.name || 'Space';
  nameEl.title = '点击修改空间名称';
  nameEl.addEventListener('click', (e) => {
    e.stopPropagation();
    startInlineRename(nameEl, space);
  });
  titleGroup.appendChild(nameEl);

  const profileBtn = document.createElement('button');
  profileBtn.type = 'button';
  profileBtn.className = 'card-profile-btn';
  profileBtn.title = '切换此空间的账号（Profile）';
  const profileName = document.createElement('span');
  profileName.className = 'card-profile-name';
  profileName.textContent = space.profileName || 'Default';
  profileBtn.appendChild(profileName);
  profileBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    openAccountPopover(profileBtn, space.id, space.profileId);
  });

  meta.appendChild(titleGroup);
  meta.appendChild(profileBtn);
  card.appendChild(meta);
  return card;
}

function buildNewSpaceCard(): HTMLElement {
  const wrap = document.createElement('div');
  wrap.className = 'new-space-card';
  wrap.dataset['key'] = 'new';

  const btn = document.createElement('button');
  btn.type = 'button';
  btn.className = 'new-space-btn';
  btn.title = '新建空间';
  btn.appendChild(createIcon('i-plus'));
  btn.addEventListener('click', () => {
    // Two-phase zero-flash creation: create & pre-warm the new Space window
    // directly behind the current window at t = 0 while the "+" card zooms,
    // then promote it atomically on landing!
    send('prepareNewSpace', ['']);
    zoomCardAndRun(btn, () => {
      send('commitNewSpace');
    }, 240);
  });

  const pickAcct = document.createElement('button');
  pickAcct.type = 'button';
  pickAcct.className = 'new-space-account-btn';
  pickAcct.textContent = '切换账号新建';
  pickAcct.addEventListener('click', (e) => {
    e.stopPropagation();
    openAccountPopover(pickAcct, 0, '');
  });

  wrap.appendChild(btn);
  wrap.appendChild(pickAcct);
  return wrap;
}

function layoutKey(el: HTMLElement): string {
  return el.dataset['id'] || el.dataset['key'] || '';
}

/** 记下还留在格子里的卡片位置，删除后用这段位移把邻居滑到新位置。 */
function captureLayout(): Map<string, DOMRect> {
  const map = new Map<string, DOMRect>();
  const nodes =
      gridEl.querySelectorAll<HTMLElement>('.card, .new-space-card');
  for (const node of nodes) {
    if (node.classList.contains('leaving')) {
      continue;
    }
    const key = layoutKey(node);
    if (key) {
      map.set(key, node.getBoundingClientRect());
    }
  }
  return map;
}

function playFlip(prev: Map<string, DOMRect>): void {
  const nodes =
      gridEl.querySelectorAll<HTMLElement>('.card, .new-space-card');
  for (const node of nodes) {
    const before = prev.get(layoutKey(node));
    if (!before) {
      node.animate(
          [
            {opacity: 0, transform: 'translateY(8px)'},
            {opacity: 1, transform: 'translateY(0)'},
          ],
          {duration: 220, easing: 'cubic-bezier(.22, 1, .36, 1)'});
      continue;
    }
    const after = node.getBoundingClientRect();
    const dx = before.left - after.left;
    const dy = before.top - after.top;
    if (Math.abs(dx) < 0.5 && Math.abs(dy) < 0.5) {
      continue;
    }
    node.animate(
        [
          {transform: `translate(${dx}px, ${dy}px)`},
          {transform: 'translate(0, 0)'},
        ],
        {duration: 320, easing: 'cubic-bezier(.22, 1, .36, 1)'});
  }
}

function paintSpaces(
    state: SpacesState, flipFrom: Map<string, DOMRect> | null): void {
  const spaces = state.spaces || [];
  countEl.textContent =
      `${spaces.length} ${spaces.length === 1 ? 'Space' : 'Spaces'}`;

  let cleanableCount = 0;
  for (const s of spaces) {
    if (s.thumbnail) {
      thumbnails.set(s.id, s.thumbnail);
    }
    if (s.id !== state.currentSpaceId && !s.pinned && !isTaskSpace(s) &&
        s.windowOpen) {
      cleanableCount += 1;
    }
  }
  syncCleanButton(cleanableCount);
  updateBackdrop(state);

  gridEl.textContent = '';
  for (const space of spaces) {
    gridEl.appendChild(buildSpaceCard(space, state));
  }
  gridEl.appendChild(buildNewSpaceCard());
  if (flipFrom && flipFrom.size > 0) {
    playFlip(flipFrom);
  }
}

/** 按钮上只显示「清理」，数量留在旁边的空间计数里。没有可关的空间时禁用。 */
function syncCleanButton(count: number): void {
  cleanBtn.disabled = count === 0;
  if (cleanLabel) {
    cleanLabel.textContent = '清理';
  }
  cleanBtn.setAttribute(
      'aria-label',
      count === 0 ? '没有可清理的空间' : `清理 ${count} 个空间`);
  if (count === 0) {
    stageEl.classList.remove('clean-preview');
  }
}

/** 卡片先淡出缩小；等关闭结果回来后再重排，避免一点击就从格子里消失。 */
function scheduleLeave(cards: HTMLElement[]): void {
  const pending = cards.filter((card) => !card.classList.contains('leaving'));
  if (pending.length === 0) {
    return;
  }
  if (!leaveFlip) {
    leaveFlip = captureLayout();
  }
  for (const card of pending) {
    card.classList.add('leaving');
  }
  if (leaveTimer) {
    return;
  }
  leaveStarted = Date.now();
  leaveTimer = window.setTimeout(finishLeave, LEAVE_MS);
}

function finishLeave(): void {
  const leavingIds = new Set<string>();
  for (const card of gridEl.querySelectorAll<HTMLElement>('.card.leaving')) {
    const id = card.dataset['id'];
    if (id) {
      leavingIds.add(id);
    }
  }
  const stillPresent = (latestState.spaces || []).some(
      (space) => leavingIds.has(String(space.id)));
  if (zooming || (stillPresent && Date.now() - leaveStarted < 1200)) {
    leaveTimer = window.setTimeout(finishLeave, 40);
    return;
  }
  leaveTimer = 0;
  const flip = leaveFlip;
  leaveFlip = null;
  paintSpaces(latestState, flip);
}

function requestCloseSpace(card: HTMLElement, spaceId: number): void {
  scheduleLeave([card]);
  send('closeSpace', [spaceId]);
}

function render(state: SpacesState): void {
  latestState = state;
  if (zooming || leaveTimer) {
    return;
  }
  const nextIds = new Set((state.spaces || []).map((space) => String(space.id)));
  const removed: HTMLElement[] = [];
  for (const card of gridEl.querySelectorAll<HTMLElement>('.card')) {
    const id = card.dataset['id'];
    if (id && !nextIds.has(id)) {
      removed.push(card);
    }
  }
  if (removed.length > 0) {
    scheduleLeave(removed);
    return;
  }
  paintSpaces(state, null);
}

function updateThumbnail(spaceId: number, dataUrl: string): void {
  if (!dataUrl) {
    return;
  }
  thumbnails.set(spaceId, dataUrl);
  if (spaceId === latestState.currentSpaceId) {
    updateBackdrop(latestState);
  }
  const card =
      gridEl.querySelector<HTMLElement>(`.card[data-id="${spaceId}"]`);
  if (card) {
    applyThumbnailToCard(card, dataUrl);
  }
}

// 悬停「清理 N」时，可清理的普通空间去色并露出关闭钮。点击一次关掉它们。
// 当前空间、固定空间、Agent 任务空间不在此列。
cleanWrap.addEventListener('mouseenter', () => {
  if (!cleanBtn.disabled) {
    stageEl.classList.add('clean-preview');
  }
});
cleanWrap.addEventListener('mouseleave', () => {
  stageEl.classList.remove('clean-preview');
});
cleanBtn.addEventListener('click', () => {
  if (cleanBtn.disabled) {
    return;
  }
  const cards: HTMLElement[] = [];
  for (const card of gridEl.querySelectorAll<HTMLElement>('.card.cleanable')) {
    cards.push(card);
  }
  scheduleLeave(cards);
  send('closeSpaces', [false]);
});

accountAddBtn.addEventListener('click', (e) => {
  e.stopPropagation();
  accountCreateRow.classList.add('editing');
  accountNameInput.focus();
});

accountCreateForm.addEventListener('submit', (e) => {
  e.preventDefault();
  const name = accountNameInput.value.trim();
  if (!name) {
    return;
  }
  const targetId = popoverTargetSpaceId;
  closeAccountPopover();
  send('createAccount', [targetId, name]);
});

document.addEventListener('click', (e) => {
  const target = e.target as HTMLElement | null;
  if (!target?.closest('#accountPopover')) {
    closeAccountPopover();
  }
});

document.getElementById('closeOverview')?.addEventListener('click', () => {
  const currentThumb =
      gridEl.querySelector<HTMLElement>('.card.current .thumb');
  if (currentThumb) {
    zoomCardAndRun(currentThumb, () => send('hideSpaces'));
  } else {
    send('hideSpaces');
  }
});

document.getElementById('cycleSpaceBtn')?.addEventListener('click', () => {
  send('cycleSpace');
});

document.addEventListener('keydown', (event) => {
  const active = document.activeElement as HTMLElement | null;
  if (active?.isContentEditable || active?.tagName === 'INPUT') {
    return;
  }
  if (event.key === 'Escape') {
    if (accountPopover.classList.contains('open')) {
      closeAccountPopover();
      return;
    }
    const currentThumb =
        gridEl.querySelector<HTMLElement>('.card.current .thumb');
    if (currentThumb) {
      zoomCardAndRun(currentThumb, () => send('hideSpaces'));
    } else {
      send('hideSpaces');
    }
  } else if (event.altKey && event.code === 'KeyS') {
    event.preventDefault();
    send('cycleSpace');
  } else if ((event.metaKey || event.ctrlKey) &&
             event.key.toLowerCase() === 'n') {
    event.preventDefault();
    const newBtn = gridEl.querySelector<HTMLElement>('.new-space-btn');
    send('prepareNewSpace', ['']);
    if (newBtn) {
      zoomCardAndRun(newBtn, () => send('commitNewSpace'), 240);
    } else {
      send('commitNewSpace');
    }
  }
});

window.setSpacesState = render;
window.setSpaceThumbnail = updateThumbnail;

if (document.readyState === 'loading') {
  window.addEventListener('DOMContentLoaded', () => send('spacesReady'));
} else {
  send('spacesReady');
}

// 让本文件成为模块，declare global 才能扩大 Window 和 chrome。
export {};
