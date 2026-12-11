// Copyright 2026 Okayok AI

interface SpaceEntry {
  id: number;
  name: string;
  status: number;  // 0=none, 1=running, 2=needAction, 3=done, 4=failed
  ownership: string;
  userInControl: boolean;
  agentTaskState: string;
  pinned: boolean;
  detached?: boolean;
  windowOpen: boolean;
  profileId: string;
  profileName: string;
  tabCount: number;
  activeTitle?: string;
  activeUrl: string;
  thumbnail?: string;
  tabs?: CurrentTabEntry[];
}

interface OtherProfileRunningEntry {
  profileId: string;
  profileName: string;
  runningCount: number;
}

interface CurrentTabEntry {
  index: number;
  title: string;
  url: string;
  active: boolean;
}

interface SpacesState {
  spaces: SpaceEntry[];
  currentSpaceId: number;
  currentProfileId?: string;
  currentProfileName?: string;
  currentProfileColorIndex?: number;
  profileCount?: number;
  otherProfilesRunning?: OtherProfileRunningEntry[];
  currentTabs?: CurrentTabEntry[];
  undoCount?: number;
  undoLabel?: string;
  undoToken?: number;
}

declare global {
  interface Window {
    setSpacesState?: (state: SpacesState) => void;
    setSpaceThumbnail?: (spaceId: number, dataUrl: string) => void;
    onSpacesOverviewShown?: () => void;
    handleSpacesCommand?: (command: string, arg: number) => void;
    onSpacesThemeChanged?: () => void;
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
const canvasEl = document.querySelector<HTMLElement>('.canvas');
const gridEl = document.getElementById('grid') as HTMLElement;
const profilePill = document.getElementById('profilePill') as HTMLElement;
const profilePillDot =
    document.getElementById('profilePillDot') as HTMLElement;
const profilePillName =
    document.getElementById('profilePillName') as HTMLElement;
const otherRunningPill =
    document.getElementById('otherRunningPill') as HTMLButtonElement;
const countEl = document.getElementById('spaceCount') as HTMLElement;
const cleanWrap = document.getElementById('cleanWrap') as HTMLElement;
const cleanBtn = document.getElementById('cleanBtn') as HTMLButtonElement;
const cleanLabel = document.getElementById('cleanLabel');
const zoomLayer = document.getElementById('zoomLayer') as HTMLElement;
const spaceSearchInput =
    document.getElementById('spaceSearchInput') as HTMLInputElement;
const spaceSearchClear =
    document.getElementById('spaceSearchClear') as HTMLButtonElement;
const filterChipsEl = document.getElementById('filterChips') as HTMLElement;
const emptyFilterStateEl =
    document.getElementById('emptyFilterState') as HTMLElement;
const emptyResetBtn =
    document.getElementById('emptyResetBtn') as HTMLButtonElement;
const cardContextMenu =
    document.getElementById('cardContextMenu') as HTMLElement;
const tabsPopover =
    document.getElementById('tabsPopover') as HTMLElement;
const undoToastEl = document.getElementById('undoToast') as HTMLElement;
const undoToastText = document.getElementById('undoToastText') as HTMLElement;
const undoToastBtn =
    document.getElementById('undoToastBtn') as HTMLButtonElement;
const undoToastClose =
    document.getElementById('undoToastClose') as HTMLButtonElement;

const thumbnails = new Map<number, string>();
const liveSpaceById = new Map<number, SpaceEntry>();
const LEAVE_MS = 260;
const DRAG_THRESHOLD_PX = 7;
const TAB_DRAG_THRESHOLD_PX = 6;
const UNDO_TOAST_MS = 5000;
const activeFlipAnims = new WeakMap<HTMLElement, Animation>();
let latestState: SpacesState = {spaces: [], currentSpaceId: 0};
let pendingDragState: SpacesState | null = null;
let zooming = false;
let isDragging = false;
let isDraggingTab = false;
let suppressClickUntil = 0;
let leaveTimer = 0;
let leaveStarted = 0;
let leaveFlip: Map<string, DOMRect> | null = null;
let tabsPopoverSpaceId = 0;
let focusedSpaceId = 0;
let keyboardNavActive = false;
let searchQuery = '';
let activeFilter = 'all';
let filterChipsSignature = '';
let lastSeenUndoToken = -1;
let undoToastTimer = 0;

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

function syncWindowAspect(): void {
  const vw = Math.max(320, window.innerWidth);
  const vh = Math.max(240, window.innerHeight);
  const clamped = Math.min(1.85, Math.max(1.3, vw / vh));
  document.documentElement.style.setProperty(
      '--win-aspect', clamped.toFixed(4));
}

syncWindowAspect();
window.addEventListener('resize', syncWindowAspect);

// Uniform iOS-style app-open zoom directly from a Space card's rect to full
// screen — zero flash and smooth scaling even on short/wide windows.
function zoomCardAndRun(
    cardThumb: HTMLElement, onDone: () => void, delayMs = 190): void {
  if (zooming) {
    return;
  }
  zooming = true;
  closeTabsPopover();
  hideContextMenu();

  const rect = cardThumb.getBoundingClientRect();
  const vw = Math.max(1, window.innerWidth);
  const vh = Math.max(1, window.innerHeight);
  const sx = rect.width / vw;
  const sy = rect.height / vh;
  const img = cardThumb.querySelector<HTMLImageElement>('.thumb-img');

  const clone = document.createElement('div');
  clone.className = 'zoom-clone';
  clone.style.transition = 'none';
  clone.style.transform =
      `translate3d(${rect.left}px, ${rect.top}px, 0) scale(${sx}, ${sy})`;
  clone.style.borderRadius = `${Math.round(11 / Math.max(sx, sy, 0.1))}px`;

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
  const thumb = card.querySelector<HTMLElement>('.thumb');
  if (!thumb) {
    return;
  }
  if (thumb.dataset['thumbSrc'] === dataUrl) {
    return;
  }
  thumb.dataset['thumbSrc'] = dataUrl;

  const existingImgs = Array.from(
      thumb.querySelectorAll<HTMLImageElement>('.thumb-img'));
  if (existingImgs.length === 0) {
    const placeholder = thumb.querySelector('.thumb-placeholder');
    if (placeholder) {
      placeholder.remove();
    }
    const img = document.createElement('img');
    img.className = 'thumb-img';
    img.alt = '';
    img.draggable = false;
    img.src = dataUrl;
    thumb.prepend(img);
    return;
  }

  const nextImg = document.createElement('img');
  nextImg.className = 'thumb-img thumb-incoming';
  nextImg.alt = '';
  nextImg.draggable = false;
  nextImg.src = dataUrl;

  void nextImg.decode().catch(() => {}).then(() => {
    if (thumb.dataset['thumbSrc'] !== dataUrl || !thumb.isConnected) {
      return;
    }
    const lastExisting =
        thumb.querySelectorAll<HTMLImageElement>('.thumb-img:not(.thumb-incoming)');
    const anchor = lastExisting.length > 0 ?
        lastExisting[lastExisting.length - 1]! :
        null;
    if (anchor) {
      anchor.after(nextImg);
    } else {
      thumb.prepend(nextImg);
    }
    requestAnimationFrame(() => {
      nextImg.classList.add('visible');
    });
    window.setTimeout(() => {
      for (const oldImg of thumb.querySelectorAll<HTMLImageElement>('.thumb-img')) {
        if (oldImg !== nextImg) {
          oldImg.remove();
        }
      }
      nextImg.classList.remove('thumb-incoming', 'visible');
    }, 390);
  });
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
  const ac = new AbortController();
  const finish = (commit: boolean) => {
    if (finished) {
      return;
    }
    finished = true;
    ac.abort();
    window.getSelection()?.removeAllRanges();
    nameEl.contentEditable = 'false';
    const next = (nameEl.textContent || '').replace(/\s+/g, ' ').trim();
    if (commit && next && next !== orig) {
      nameEl.textContent = next;
      send('renameSpace', [space.id, next]);
    } else {
      nameEl.textContent = orig;
    }
    nameEl.scrollLeft = 0;
    requestAnimationFrame(() => {
      nameEl.scrollLeft = 0;
    });
  };
  nameEl.addEventListener('blur', () => finish(true), {signal: ac.signal});
  nameEl.addEventListener('keydown', (ke) => {
    ke.stopPropagation();
    if (ke.key === 'Enter') {
      ke.preventDefault();
      nameEl.blur();
    } else if (ke.key === 'Escape') {
      ke.preventDefault();
      finish(false);
    }
  }, {signal: ac.signal});
}

function isFiltered(): boolean {
  return searchQuery.trim().length > 0 || activeFilter !== 'all';
}

function matchesSpaceFilter(space: SpaceEntry): boolean {
  if (activeFilter === 'running') {
    if (!isAgentRunning(space) && space.status !== 2) {
      return false;
    }
  } else if (activeFilter === 'pinned') {
    if (!space.pinned) {
      return false;
    }
  }
  const q = searchQuery.trim().toLowerCase();
  if (!q) {
    return true;
  }
  const haystack = [
    space.name || '',
    space.activeTitle || '',
    space.activeUrl || '',
    space.profileName || '',
  ]
      .join(' ')
      .toLowerCase();
  return haystack.includes(q);
}

function formatSpaceSubtitle(space: SpaceEntry): string {
  const title = (space.activeTitle || '').trim();
  if (title && title !== 'about:blank') {
    return title;
  }
  const rawUrl = (space.activeUrl || '').trim();
  if (rawUrl && rawUrl !== 'about:blank') {
    try {
      const parsed = new URL(rawUrl);
      if (parsed.hostname) {
        return parsed.hostname;
      }
    } catch {
      // Fallback to raw URL text.
    }
    return rawUrl;
  }
  return space.windowOpen ? '空白页' : '已固定 · 未打开';
}

function hideContextMenu(): void {
  cardContextMenu.classList.remove('open');
  cardContextMenu.setAttribute('aria-hidden', 'true');
  cardContextMenu.textContent = '';
}

function closeTabsPopover(): void {
  tabsPopover.classList.remove('open');
  tabsPopover.setAttribute('aria-hidden', 'true');
  tabsPopover.textContent = '';
  tabsPopoverSpaceId = 0;
}

function hideUndoToast(): void {
  if (undoToastTimer) {
    window.clearTimeout(undoToastTimer);
    undoToastTimer = 0;
  }
  undoToastEl.classList.remove('open');
  undoToastEl.setAttribute('aria-hidden', 'true');
}

function showUndoToast(label: string): void {
  if (undoToastTimer) {
    window.clearTimeout(undoToastTimer);
  }
  undoToastText.textContent = label;
  undoToastEl.classList.add('open');
  undoToastEl.setAttribute('aria-hidden', 'false');
  undoToastTimer = window.setTimeout(() => {
    hideUndoToast();
  }, UNDO_TOAST_MS);
}

function openSpaceWithZoom(thumb: HTMLElement, spaceId: number): void {
  if (zooming) {
    return;
  }
  const curIsCurrent = spaceId === latestState.currentSpaceId;
  if (!curIsCurrent) {
    send('prepareSpace', [spaceId]);
  }
  zoomCardAndRun(thumb, () => {
    if (curIsCurrent) {
      send('hideSpaces');
    } else {
      send('openSpace', [spaceId]);
    }
  });
}

function moveSpaceToFront(spaceId: number): void {
  const ids = (latestState.spaces || []).map((s) => s.id);
  const idx = ids.indexOf(spaceId);
  if (idx <= 0) {
    return;
  }
  const before = captureLayout();
  const nextIds = [spaceId, ...ids.slice(0, idx), ...ids.slice(idx + 1)];
  commitLocalAndRemoteOrder(nextIds);
  paintSpaces(latestState, before);
}

function openCardContextMenu(
    card: HTMLElement, space: SpaceEntry, x: number, y: number): void {
  closeTabsPopover();
  hideContextMenu();

  const items: Array<{
    label: string,
    danger?: boolean,
    divider?: boolean,
    action: () => void,
  }> = [];

  items.push({
    label: '打开空间',
    action: () => {
      const thumb = card.querySelector<HTMLElement>('.thumb');
      if (thumb) {
        openSpaceWithZoom(thumb, space.id);
      } else {
        send('openSpace', [space.id]);
      }
    },
  });

  const tabs = latestState.currentTabs || [];
  if (space.id !== latestState.currentSpaceId && tabs.length > 0) {
    const activeTab = tabs.find((t) => t.active) || tabs[0]!;
    items.push({
      label: '将当前标签页移入此空间',
      action: () => {
        send('moveTabToSpace',
             [latestState.currentSpaceId, activeTab.index, space.id]);
      },
    });
  }

  items.push({
    label: '重命名',
    action: () => {
      const nameEl = card.querySelector<HTMLElement>('.card-name');
      if (nameEl) {
        startInlineRename(nameEl, space);
      }
    },
  });

  items.push({
    label: space.pinned ? '取消固定' : '固定空间',
    action: () => send('pinSpace', [space.id, !space.pinned]),
  });

  items.push({
    label: '复制空间',
    action: () => send('duplicateSpace', [space.id]),
  });

  items.push({
    label: space.detached ? '收回主舞台' : '在独立窗口并排打开',
    action: () => send('toggleDetachedSpace', [space.id]),
  });

  const allSpaces = latestState.spaces || [];
  const posIdx = allSpaces.findIndex((s) => s.id === space.id);
  if (posIdx > 0) {
    items.push({
      label: '移到最前',
      action: () => moveSpaceToFront(space.id),
    });
  }

  const otherCleanable = allSpaces.some(
      (s) => s.id !== space.id && s.id !== latestState.currentSpaceId &&
          !s.pinned && !isTaskSpace(s) && s.windowOpen);
  const canCloseSingle =
      !space.pinned && space.windowOpen && allSpaces.length > 1;
  if (otherCleanable || canCloseSingle) {
    items.push({label: '', divider: true, action: () => {}});
  }
  if (otherCleanable) {
    items.push({
      label: '关闭其他空间',
      action: () => send('closeOtherSpaces', [space.id]),
    });
  }
  if (canCloseSingle) {
    items.push({
      label: '关闭空间',
      danger: true,
      action: () => requestCloseSpace(card, space.id),
    });
  }

  for (const entry of items) {
    if (entry.divider) {
      const div = document.createElement('div');
      div.className = 'context-menu-divider';
      cardContextMenu.appendChild(div);
      continue;
    }
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.role = 'menuitem';
    btn.className =
        entry.danger ? 'context-menu-item danger' : 'context-menu-item';
    btn.textContent = entry.label;
    btn.addEventListener('click', (e) => {
      e.stopPropagation();
      hideContextMenu();
      entry.action();
    });
    cardContextMenu.appendChild(btn);
  }

  cardContextMenu.classList.add('open');
  cardContextMenu.setAttribute('aria-hidden', 'false');
  const menuRect = cardContextMenu.getBoundingClientRect();
  const clampedLeft =
      Math.max(8, Math.min(x, window.innerWidth - menuRect.width - 8));
  const clampedTop =
      Math.max(8, Math.min(y, window.innerHeight - menuRect.height - 8));
  cardContextMenu.style.left = `${Math.round(clampedLeft)}px`;
  cardContextMenu.style.top = `${Math.round(clampedTop)}px`;
}

function syncFilterBar(spaces: SpaceEntry[]): void {
  spaceSearchClear.hidden = searchQuery.length === 0;
  const sig = `${spaces.length}|${activeFilter}`;
  if (sig === filterChipsSignature) {
    return;
  }
  filterChipsSignature = sig;

  const defs: Array<{id: string, label: string}> = [
    {id: 'all', label: '全部'},
    {id: 'running', label: '运行中'},
    {id: 'pinned', label: '已固定'},
  ];
  if (!defs.some((d) => d.id === activeFilter)) {
    activeFilter = 'all';
  }

  filterChipsEl.textContent = '';
  for (const def of defs) {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className =
        def.id === activeFilter ? 'filter-chip active' : 'filter-chip';
    btn.dataset['filter'] = def.id;
    btn.setAttribute('role', 'tab');
    btn.setAttribute('aria-selected', String(def.id === activeFilter));
    const text = document.createElement('span');
    text.textContent = def.label;
    btn.appendChild(text);
    btn.addEventListener('click', () => {
      activeFilter = def.id;
      filterChipsSignature = '';
      paintSpaces(latestState, captureLayout());
    });
    filterChipsEl.appendChild(btn);
  }
}

function openTabsPopover(anchor: HTMLElement, space: SpaceEntry): void {
  if (tabsPopover.classList.contains('open') &&
      tabsPopoverSpaceId === space.id) {
    closeTabsPopover();
    return;
  }
  hideContextMenu();
  closeTabsPopover();

  const tabs = space.tabs || [];
  if (tabs.length === 0) {
    return;
  }
  tabsPopoverSpaceId = space.id;
  const otherSpaces = (latestState.spaces || []).filter((s) => s.id !== space.id);

  const header = document.createElement('div');
  header.className = 'tabs-popover-header';
  const titleEl = document.createElement('span');
  titleEl.className = 'tabs-popover-title';
  titleEl.textContent = `${space.name || 'Space'} · ${tabs.length} 个标签页`;
  header.appendChild(titleEl);
  if (otherSpaces.length > 0) {
    const hintEl = document.createElement('span');
    hintEl.className = 'tabs-popover-hint';
    hintEl.textContent = '拖拽到卡片或点击移至';
    header.appendChild(hintEl);
  }
  tabsPopover.appendChild(header);

  const list = document.createElement('div');
  list.className = 'tabs-popover-list';
  for (const tab of tabs) {
    const row = document.createElement('div');
    row.className = 'tabs-popover-row';
    row.dataset['sourceSpaceId'] = String(space.id);
    row.dataset['tabIndex'] = String(tab.index);

    const mainRow = document.createElement('div');
    mainRow.className = 'tabs-popover-main';

    const grip = document.createElement('span');
    grip.className = 'tabs-popover-grip';
    grip.textContent = '⋮⋮';
    grip.setAttribute('aria-hidden', 'true');
    mainRow.appendChild(grip);

    const itemTitle = document.createElement('span');
    itemTitle.className = tab.active ? 'tabs-popover-item-title active'
                                     : 'tabs-popover-item-title';
    itemTitle.textContent = tab.title || tab.url || `Tab ${tab.index + 1}`;
    itemTitle.title = tab.url || itemTitle.textContent;
    mainRow.appendChild(itemTitle);

    let targetsWrap: HTMLElement | null = null;
    if (otherSpaces.length === 1) {
      const target = otherSpaces[0]!;
      const moveBtn = document.createElement('button');
      moveBtn.type = 'button';
      moveBtn.className = 'tabs-popover-move-btn';
      moveBtn.textContent = `移至 ${target.name || 'Space'}`;
      moveBtn.addEventListener('click', (e) => {
        e.stopPropagation();
        closeTabsPopover();
        send('moveTabToSpace', [space.id, tab.index, target.id]);
      });
      mainRow.appendChild(moveBtn);
    } else if (otherSpaces.length > 1) {
      targetsWrap = document.createElement('div');
      targetsWrap.className = 'tabs-popover-targets';
      targetsWrap.hidden = true;
      for (const target of otherSpaces) {
        const pill = document.createElement('button');
        pill.type = 'button';
        pill.className = 'tabs-target-pill';
        pill.textContent = target.name || `Space ${target.id}`;
        pill.addEventListener('click', (e) => {
          e.stopPropagation();
          closeTabsPopover();
          send('moveTabToSpace', [space.id, tab.index, target.id]);
        });
        targetsWrap.appendChild(pill);
      }

      const moveBtn = document.createElement('button');
      moveBtn.type = 'button';
      moveBtn.className = 'tabs-popover-move-btn';
      moveBtn.textContent = '移至';
      moveBtn.addEventListener('click', (e) => {
        e.stopPropagation();
        if (targetsWrap) {
          targetsWrap.hidden = !targetsWrap.hidden;
        }
      });
      mainRow.appendChild(moveBtn);
    }

    row.appendChild(mainRow);
    if (targetsWrap) {
      row.appendChild(targetsWrap);
    }
    list.appendChild(row);
  }
  tabsPopover.appendChild(list);

  tabsPopover.classList.add('open');
  tabsPopover.setAttribute('aria-hidden', 'false');

  const anchorRect = anchor.getBoundingClientRect();
  const popRect = tabsPopover.getBoundingClientRect();
  const left = Math.max(
      8,
      Math.min(anchorRect.right - popRect.width,
               window.innerWidth - popRect.width - 8));
  let top = anchorRect.bottom + 8;
  if (top + popRect.height > window.innerHeight - 12) {
    top = Math.max(8, anchorRect.top - popRect.height - 8);
  }
  tabsPopover.style.left = `${Math.round(left)}px`;
  tabsPopover.style.top = `${Math.round(top)}px`;
}

function spaceStatusTagInfo(space: SpaceEntry):
    {cls: string, label: string} | null {
  if (isAgentRunning(space)) {
    return {cls: 'thumb-badge status-running', label: '运行中'};
  }
  if (space.status === 2 ||
      (space.ownership === 'agent' && space.userInControl)) {
    return {cls: 'thumb-badge status-need-action', label: '待处理'};
  }
  return null;
}

function syncSpaceCard(
    card: HTMLElement, space: SpaceEntry, state: SpacesState,
    sectionCount = (state.spaces || []).length): void {
  const isCurrent = space.id === state.currentSpaceId;
  const task = isTaskSpace(space);
  const agentActive = isAgentRunning(space);
  const cleanable = !isCurrent && !space.pinned && !task && space.windowOpen;
  const canCloseSingle =
      !space.pinned && space.windowOpen && state.spaces.length > 1;

  card.classList.toggle('reorderable', sectionCount > 1);
  card.classList.toggle('current', isCurrent);
  card.classList.toggle(
      'kbd-focused', keyboardNavActive && space.id === focusedSpaceId);
  card.classList.toggle('pinned', space.pinned);
  card.classList.toggle('detached', Boolean(space.detached));
  card.classList.toggle('agent-running', agentActive);
  card.classList.toggle('cleanable', cleanable);

  const cachedThumb = space.thumbnail || thumbnails.get(space.id);
  if (cachedThumb) {
    thumbnails.set(space.id, cachedThumb);
    applyThumbnailToCard(card, cachedThumb);
  }

  const tabBadge = card.querySelector<HTMLElement>('.tab-count-badge');
  if (tabBadge) {
    const tabsCount = Math.max(0, space.tabCount || 0);
    tabBadge.hidden = tabsCount <= 0;
    const nextBadge = `${tabsCount} 个标签页`;
    if (tabsCount > 0 && tabBadge.textContent !== nextBadge) {
      tabBadge.textContent = nextBadge;
    }
  }

  const pinBtn = card.querySelector<HTMLButtonElement>('.card-pin-wrap .card-circle-btn');
  if (pinBtn) {
    pinBtn.classList.toggle('pinned', space.pinned);
    pinBtn.setAttribute('aria-label', space.pinned ? '取消固定' : '固定空间');
    const pinUse = pinBtn.querySelector('use');
    const nextHref = space.pinned ? '#i-pin-filled' : '#i-pin';
    if (pinUse && pinUse.getAttribute('href') !== nextHref) {
      pinUse.setAttribute('href', nextHref);
    }
  }
  const pinTip = card.querySelector<HTMLElement>('.pin-tooltip');
  if (pinTip) {
    pinTip.textContent =
        space.pinned ? '取消固定后可随清理关闭' : '固定后，退出或清理时会保留此空间';
  }

  const closeSingleBtn =
      card.querySelector<HTMLButtonElement>('.card-right-actions .close-btn');
  if (closeSingleBtn) {
    closeSingleBtn.hidden = !canCloseSingle;
  }

  const tagInfo = spaceStatusTagInfo(space);
  const statusBadge = card.querySelector<HTMLElement>('.status-badge');
  if (statusBadge) {
    if (tagInfo) {
      statusBadge.hidden = false;
      const nextCls = `${tagInfo.cls} status-badge`;
      if (statusBadge.className !== nextCls) {
        statusBadge.className = nextCls;
      }
      if (statusBadge.textContent !== tagInfo.label) {
        statusBadge.textContent = tagInfo.label;
      }
    } else {
      statusBadge.hidden = true;
    }
  }

  const detachedBadge = card.querySelector<HTMLElement>('.detached-badge');
  if (detachedBadge) {
    detachedBadge.hidden = !space.detached;
  }

  const thumbBadges = card.querySelector<HTMLElement>('.thumb-left-badges');
  if (thumbBadges) {
    thumbBadges.hidden = !tagInfo && !space.detached;
  }

  const nameEl = card.querySelector<HTMLElement>('.card-name');
  if (nameEl) {
    const nextTitle = space.name || 'Space';
    if (!nameEl.isContentEditable) {
      if (nameEl.textContent !== nextTitle) {
        nameEl.textContent = nextTitle;
      }
      if (nameEl.scrollLeft !== 0) {
        nameEl.scrollLeft = 0;
      }
      nameEl.title = `${nextTitle}（点击修改空间名称）`;
    }
  }

  const subtitleEl = card.querySelector<HTMLElement>('.card-subtitle');
  if (subtitleEl) {
    const nextSubtitle = formatSpaceSubtitle(space);
    if (subtitleEl.textContent !== nextSubtitle) {
      subtitleEl.textContent = nextSubtitle;
    }
    subtitleEl.title = space.activeUrl || nextSubtitle;
  }
}

function buildSpaceCard(space: SpaceEntry, state: SpacesState): HTMLElement {
  const spaceId = space.id;
  const currentSpace = () => liveSpaceById.get(spaceId) || space;
  const isCurrent = spaceId === state.currentSpaceId;

  const card = document.createElement('div');
  card.className = 'card';
  card.dataset['id'] = String(spaceId);

  const thumb = document.createElement('button');
  thumb.type = 'button';
  thumb.className = 'thumb';
  thumb.addEventListener('click', () => {
    if (isDragging || Date.now() < suppressClickUntil) {
      return;
    }
    const cur = currentSpace();
    openSpaceWithZoom(thumb, cur.id);
  });
  card.addEventListener('contextmenu', (e: MouseEvent) => {
    e.preventDefault();
    e.stopPropagation();
    openCardContextMenu(card, currentSpace(), e.clientX, e.clientY);
  });

  const cachedThumb = space.thumbnail || thumbnails.get(spaceId);
  if (cachedThumb) {
    thumbnails.set(spaceId, cachedThumb);
    thumb.dataset['thumbSrc'] = cachedThumb;
    const img = document.createElement('img');
    img.className = 'thumb-img';
    img.alt = '';
    img.draggable = false;
    img.src = cachedThumb;
    thumb.appendChild(img);
  } else {
    const ph = document.createElement('div');
    ph.className = 'thumb-placeholder';
    ph.textContent = (space.name || 'S').slice(0, 1).toUpperCase();
    thumb.appendChild(ph);
  }

  // Always mount clean-overlay so CSS toggles visibility with opacity fade
  // whenever `.card.cleanable` and `.stage.clean-preview` are active.
  const cleanOverlay = document.createElement('div');
  cleanOverlay.className = 'clean-overlay';
  const closeBtn = document.createElement('button');
  closeBtn.type = 'button';
  closeBtn.className = 'clean-close-btn';
  closeBtn.title = '关闭此空间';
  closeBtn.appendChild(createIcon('i-x'));
  closeBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    requestCloseSpace(card, currentSpace().id);
  });
  cleanOverlay.appendChild(closeBtn);
  thumb.appendChild(cleanOverlay);

  const thumbShell = document.createElement('div');
  thumbShell.className = 'thumb-shell';
  thumbShell.appendChild(thumb);

  const thumbBadges = document.createElement('div');
  thumbBadges.className = 'thumb-left-badges';
  const statusBadge = document.createElement('span');
  statusBadge.className = 'thumb-badge status-badge';
  statusBadge.hidden = true;
  const detachedBadge = document.createElement('span');
  detachedBadge.className = 'thumb-badge detached-badge';
  detachedBadge.textContent = '独立窗口';
  detachedBadge.title = '独立并排窗口（右键可收回主舞台）';
  detachedBadge.hidden = !space.detached;
  thumbBadges.appendChild(statusBadge);
  thumbBadges.appendChild(detachedBadge);
  thumbShell.appendChild(thumbBadges);

  const tabBadge = document.createElement('button');
  tabBadge.type = 'button';
  tabBadge.className = 'tab-count-badge';
  tabBadge.title = '查看或移动此空间的标签页';
  tabBadge.addEventListener('click', (e) => {
    e.stopPropagation();
    openTabsPopover(tabBadge, currentSpace());
  });
  thumbShell.appendChild(tabBadge);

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
    const cur = currentSpace();
    send('pinSpace', [cur.id, !cur.pinned]);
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
    send('duplicateSpace', [currentSpace().id]);
  });
  rightActions.appendChild(dupBtn);

  const closeSingleBtn = document.createElement('button');
  closeSingleBtn.type = 'button';
  closeSingleBtn.className = 'card-circle-btn close-btn';
  closeSingleBtn.title = '关闭空间';
  closeSingleBtn.appendChild(createIcon('i-x'));
  closeSingleBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    requestCloseSpace(card, currentSpace().id);
  });
  rightActions.appendChild(closeSingleBtn);
  card.appendChild(rightActions);

  card.appendChild(thumbShell);

  const meta = document.createElement('div');
  meta.className = 'card-meta';

  const titleGroup = document.createElement('div');
  titleGroup.className = 'card-title-group';

  const nameEl = document.createElement('span');
  nameEl.className = 'card-name';
  nameEl.textContent = space.name || 'Space';
  nameEl.title = '点击修改空间名称';
  nameEl.addEventListener('click', (e) => {
    e.stopPropagation();
    startInlineRename(nameEl, currentSpace());
  });
  titleGroup.appendChild(nameEl);

  meta.appendChild(titleGroup);
  card.appendChild(meta);

  const subtitleEl = document.createElement('div');
  subtitleEl.className = 'card-subtitle';
  card.appendChild(subtitleEl);

  if (isCurrent) {
    card.classList.add('current');
  }
  syncSpaceCard(card, space, state);
  return card;
}

function buildNewSpaceCard(): HTMLElement {
  const wrap = document.createElement('div');
  wrap.className = 'new-space-card';
  wrap.dataset['key'] = 'new';

  const btn = document.createElement('button');
  btn.type = 'button';
  btn.className = 'new-space-btn';
  btn.title = '在当前资料新建空间';
  btn.appendChild(createIcon('i-plus'));
  btn.addEventListener('click', () => {
    if (zooming) {
      return;
    }
    // Two-phase zero-flash creation: create & pre-warm the new Space window
    // directly behind the current window at t = 0 while the "+" card zooms,
    // then promote it atomically on landing!
    send('prepareNewSpace', ['']);
    zoomCardAndRun(btn, () => {
      send('commitNewSpace');
    }, 240);
  });

  wrap.appendChild(btn);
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
    activeFlipAnims.get(node)?.cancel();
    const anim = node.animate(
        [
          {transform: `translate(${dx}px, ${dy}px)`},
          {transform: 'translate(0, 0)'},
        ],
        {duration: 220, easing: 'cubic-bezier(.22, 1, .36, 1)'});
    activeFlipAnims.set(node, anim);
  }
}

function currentCardOrderIds(scope: ParentNode = gridEl): number[] {
  const ids: number[] = [];
  for (const card of scope.querySelectorAll<HTMLElement>('.card')) {
    const id = Number(card.dataset['id'] || 0);
    if (id > 0) {
      ids.push(id);
    }
  }
  return ids;
}

function commitSubsetOrder(newSubsetIds: number[]): void {
  const allIds = (latestState.spaces || []).map((s) => s.id);
  const subsetSet = new Set(newSubsetIds);
  let cursor = 0;
  const mergedIds = allIds.map((id) => {
    if (!subsetSet.has(id) || cursor >= newSubsetIds.length) {
      return id;
    }
    const nextId = newSubsetIds[cursor]!;
    cursor += 1;
    return nextId;
  });
  commitLocalAndRemoteOrder(mergedIds);
}

function sameIdOrder(a: number[], b: number[]): boolean {
  if (a.length !== b.length) {
    return false;
  }
  for (let i = 0; i < a.length; i += 1) {
    if (a[i] !== b[i]) {
      return false;
    }
  }
  return true;
}

function commitLocalAndRemoteOrder(newIds: number[]): void {
  const byId = new Map<number, SpaceEntry>();
  for (const s of latestState.spaces || []) {
    byId.set(s.id, s);
  }
  const reordered: SpaceEntry[] = [];
  for (const id of newIds) {
    const s = byId.get(id);
    if (s) {
      reordered.push(s);
      byId.delete(id);
    }
  }
  for (const s of byId.values()) {
    reordered.push(s);
  }
  latestState = {...latestState, spaces: reordered};
  send('reorderSpaces', [newIds]);
}

function installDragToReorder(): void {
  interface DragSession {
    pointerId: number;
    card: HTMLElement;
    hostGrid: HTMLElement;
    startX: number;
    startY: number;
    lastX: number;
    lastClientY: number;
    active: boolean;
    ghost: HTMLElement | null;
    grabOffsetX: number;
    grabOffsetY: number;
    ghostWidth: number;
    ghostHeight: number;
    ghostX: number;
    ghostY: number;
    tiltDeg: number;
    originalIds: number[];
    autoScrollRaf: number;
    finishing: boolean;
  }

  let session: DragSession | null = null;

  const stopAutoScroll = (s: DragSession) => {
    if (s.autoScrollRaf) {
      cancelAnimationFrame(s.autoScrollRaf);
      s.autoScrollRaf = 0;
    }
  };

  const renderGhostTransform = (s: DragSession, x: number, y: number, tilt: number) => {
    if (!s.ghost) {
      return;
    }
    s.ghostX = x;
    s.ghostY = y;
    s.tiltDeg = tilt;
    s.ghost.style.transform =
        `translate3d(${x}px, ${y}px, 0) scale(1.045) rotate(${tilt.toFixed(2)}deg)`;
  };

  const restoreOriginalOrderWithFlip =
      (hostGrid: HTMLElement, originalIds: number[]) => {
        const cards = Array.from(hostGrid.querySelectorAll<HTMLElement>('.card'));
        const byId = new Map<number, HTMLElement>();
        const before = new Map<string, DOMRect>();
        for (const c of cards) {
          const id = Number(c.dataset['id'] || 0);
          if (id > 0) {
            byId.set(id, c);
            if (!c.classList.contains('drag-placeholder')) {
              before.set(String(id), c.getBoundingClientRect());
            }
          }
        }
        const newSpaceCard =
            hostGrid.querySelector<HTMLElement>('.new-space-card');
        for (const id of originalIds) {
          const node = byId.get(id);
          if (node) {
            if (newSpaceCard) {
              hostGrid.insertBefore(node, newSpaceCard);
            } else {
              hostGrid.appendChild(node);
            }
          }
        }
        playFlip(before);
      };

  const trySwapAtPoint = (s: DragSession) => {
    const ghostCx = s.ghostX + s.ghostWidth * 0.5;
    const ghostCy = s.ghostY + s.ghostHeight * 0.5;
    const gridRect = s.hostGrid.getBoundingClientRect();
    const gx = ghostCx - gridRect.left;
    const gy = ghostCy - gridRect.top;

    const siblings = Array.from(
        s.hostGrid.querySelectorAll<HTMLElement>('.card:not(.drag-placeholder)'));
    let hitTarget: HTMLElement | null = null;
    for (const cand of siblings) {
      const left = cand.offsetLeft;
      const top = cand.offsetTop;
      const w = cand.offsetWidth;
      const h = cand.offsetHeight;
      if (gx >= left + w * 0.1 && gx <= left + w * 0.9 &&
          gy >= top + h * 0.1 && gy <= top + h * 0.9) {
        hitTarget = cand;
        break;
      }
    }
    if (!hitTarget) {
      return;
    }

    const before = new Map<string, DOMRect>();
    for (const node of siblings) {
      const key = layoutKey(node);
      if (key) {
        before.set(key, node.getBoundingClientRect());
      }
    }
    const phBefore = s.card.getBoundingClientRect();
    before.set(layoutKey(s.card), phBefore);

    const isPlaceholderBeforeTarget =
        (s.card.compareDocumentPosition(hitTarget) &
         Node.DOCUMENT_POSITION_FOLLOWING) !== 0;
    if (isPlaceholderBeforeTarget) {
      hitTarget.after(s.card);
    } else {
      hitTarget.before(s.card);
    }

    for (const node of siblings) {
      const key = layoutKey(node);
      const prevRect = before.get(key);
      if (!prevRect) {
        continue;
      }
      const nextRect = node.getBoundingClientRect();
      const dx = prevRect.left - nextRect.left;
      const dy = prevRect.top - nextRect.top;
      if (Math.abs(dx) < 0.5 && Math.abs(dy) < 0.5) {
        continue;
      }
      activeFlipAnims.get(node)?.cancel();
      const anim = node.animate(
          [
            {transform: `translate(${dx}px, ${dy}px)`},
            {transform: 'translate(0, 0)'},
          ],
          {duration: 220, easing: 'cubic-bezier(.22, 1, .36, 1)'});
      activeFlipAnims.set(node, anim);
    }
  };

  const pumpAutoScroll = () => {
    const s = session;
    if (!s || !s.active || s.finishing || !canvasEl) {
      if (s) {
        s.autoScrollRaf = 0;
      }
      return;
    }
    const cRect = canvasEl.getBoundingClientRect();
    let dy = 0;
    const edge = 56;
    if (s.lastClientY < cRect.top + edge) {
      dy = -Math.ceil(((cRect.top + edge - s.lastClientY) / edge) * 14);
    } else if (s.lastClientY > cRect.bottom - edge) {
      dy = Math.ceil(((s.lastClientY - (cRect.bottom - edge)) / edge) * 14);
    }
    if (dy !== 0) {
      const prevScroll = canvasEl.scrollTop;
      canvasEl.scrollTop += dy;
      if (canvasEl.scrollTop !== prevScroll) {
        trySwapAtPoint(s);
      }
    }
    s.autoScrollRaf = requestAnimationFrame(pumpAutoScroll);
  };

  const cleanupListeners = () => {
    window.removeEventListener('pointermove', onPointerMove, true);
    window.removeEventListener('pointerup', onPointerUp, true);
    window.removeEventListener('pointercancel', onPointerCancel, true);
    window.removeEventListener('keydown', onDragKeyDown, true);
  };

  const endDrag = (commit: boolean) => {
    const s = session;
    if (!s || s.finishing) {
      return;
    }
    cleanupListeners();
    stopAutoScroll(s);

    if (!s.active) {
      session = null;
      return;
    }

    s.finishing = true;
    suppressClickUntil = Date.now() + 280;

    if (!commit) {
      restoreOriginalOrderWithFlip(s.hostGrid, s.originalIds);
    }

    const destRect = s.card.getBoundingClientRect();
    const newIds = currentCardOrderIds(s.hostGrid);
    const orderChanged = commit && !sameIdOrder(newIds, s.originalIds);

    let finalized = false;
    const finalize = () => {
      if (finalized) {
        return;
      }
      finalized = true;
      s.ghost?.remove();
      s.card.classList.remove('drag-placeholder');
      document.body.classList.remove('dragging-space');
      try {
        if (s.card.hasPointerCapture(s.pointerId)) {
          s.card.releasePointerCapture(s.pointerId);
        }
      } catch {
        // Ignore if capture already lost.
      }
      isDragging = false;
      session = null;

      if (orderChanged) {
        commitSubsetOrder(newIds);
      }
      if (pendingDragState) {
        const nextState = pendingDragState;
        pendingDragState = null;
        if (!orderChanged) {
          render(nextState);
        } else {
          latestState = nextState;
          paintSpaces(nextState, null);
        }
      }
    };

    if (s.ghost) {
      const anim = s.ghost.animate(
          [
            {
              transform: `translate3d(${s.ghostX}px, ${s.ghostY}px, 0) scale(1.045) rotate(${s.tiltDeg.toFixed(2)}deg)`,
            },
            {
              transform: `translate3d(${destRect.left}px, ${destRect.top}px, 0) scale(1) rotate(0deg)`,
            },
          ],
          {
            duration: 180,
            easing: 'cubic-bezier(.22, 1, .36, 1)',
            fill: 'forwards',
          });
      anim.addEventListener('finish', finalize, {once: true});
      window.setTimeout(finalize, 210);
    } else {
      finalize();
    }
  };

  const onPointerMove = (e: PointerEvent) => {
    const s = session;
    if (!s || e.pointerId !== s.pointerId || s.finishing) {
      return;
    }
    const dxStart = e.clientX - s.startX;
    const dyStart = e.clientY - s.startY;
    if (!s.active) {
      if (Math.hypot(dxStart, dyStart) < DRAG_THRESHOLD_PX) {
        return;
      }
      s.active = true;
      isDragging = true;
      closeTabsPopover();
      hideContextMenu();
      const startRect = s.card.getBoundingClientRect();
      s.grabOffsetX = s.startX - startRect.left;
      s.grabOffsetY = s.startY - startRect.top;
      s.ghostWidth = startRect.width;
      s.ghostHeight = startRect.height;

      const ghost = s.card.cloneNode(true) as HTMLElement;
      ghost.classList.remove('current', 'reorderable', 'leaving', 'kbd-focused');
      ghost.classList.add('drag-ghost');
      ghost.style.width = `${startRect.width}px`;
      ghost.style.height = `${startRect.height}px`;
      document.body.appendChild(ghost);
      s.ghost = ghost;

      s.card.classList.add('drag-placeholder');
      document.body.classList.add('dragging-space');
      try {
        s.card.setPointerCapture(s.pointerId);
      } catch {
        // Synthetic test events may omit active pointer capture.
      }
      if (!s.autoScrollRaf) {
        s.autoScrollRaf = requestAnimationFrame(pumpAutoScroll);
      }
    }

    e.preventDefault();
    const vx = e.clientX - s.lastX;
    s.lastX = e.clientX;
    s.lastClientY = e.clientY;
    const targetTilt = Math.max(-2.2, Math.min(2.2, vx * 0.22));
    const nextTilt = s.tiltDeg * 0.65 + targetTilt * 0.35;
    renderGhostTransform(
        s, e.clientX - s.grabOffsetX, e.clientY - s.grabOffsetY, nextTilt);
    trySwapAtPoint(s);
  };

  const onPointerUp = (e: PointerEvent) => {
    if (!session || e.pointerId !== session.pointerId) {
      return;
    }
    endDrag(true);
  };

  const onPointerCancel = (e: PointerEvent) => {
    if (!session || e.pointerId !== session.pointerId) {
      return;
    }
    endDrag(false);
  };

  const onDragKeyDown = (e: KeyboardEvent) => {
    if (e.key === 'Escape' && session) {
      e.preventDefault();
      e.stopPropagation();
      endDrag(false);
    }
  };

  gridEl.addEventListener('pointerdown', (e: PointerEvent) => {
    if (e.button !== 0 || zooming || leaveTimer || isDragging ||
        isDraggingTab || session ||
        stageEl.classList.contains('clean-preview')) {
      return;
    }
    const target = e.target as HTMLElement | null;
    if (!target) {
      return;
    }
    const card = target.closest<HTMLElement>('.card');
    if (!card || card.classList.contains('leaving')) {
      return;
    }
    const hostGrid = card.closest<HTMLElement>('.grid');
    if (!hostGrid || hostGrid.querySelectorAll('.card').length <= 1) {
      return;
    }
    if (target.closest(
            '.card-circle-btn, .clean-close-btn, .tab-count-badge, .card-name, [contenteditable="true"]')) {
      return;
    }

    session = {
      pointerId: e.pointerId,
      card,
      hostGrid,
      startX: e.clientX,
      startY: e.clientY,
      lastX: e.clientX,
      lastClientY: e.clientY,
      active: false,
      ghost: null,
      grabOffsetX: 0,
      grabOffsetY: 0,
      ghostWidth: 0,
      ghostHeight: 0,
      ghostX: 0,
      ghostY: 0,
      tiltDeg: 0,
      originalIds: currentCardOrderIds(hostGrid),
      autoScrollRaf: 0,
      finishing: false,
    };

    window.addEventListener('pointermove', onPointerMove, true);
    window.addEventListener('pointerup', onPointerUp, true);
    window.addEventListener('pointercancel', onPointerCancel, true);
    window.addEventListener('keydown', onDragKeyDown, true);
  });

  // Keyboard Alt+ArrowLeft / Alt+ArrowRight reordering when a Space card is focused.
  gridEl.addEventListener('keydown', (e: KeyboardEvent) => {
    if (!e.altKey || (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') ||
        isDragging || zooming || leaveTimer) {
      return;
    }
    const active = document.activeElement as HTMLElement | null;
    if (active?.isContentEditable || active?.tagName === 'INPUT') {
      return;
    }
    const card = active?.closest<HTMLElement>('.card');
    if (!card) {
      return;
    }
    const hostGrid = card.closest<HTMLElement>('.grid');
    if (!hostGrid) {
      return;
    }
    const cards = Array.from(hostGrid.querySelectorAll<HTMLElement>('.card'));
    const idx = cards.indexOf(card);
    const nextIdx = e.key === 'ArrowLeft' ? idx - 1 : idx + 1;
    if (idx < 0 || nextIdx < 0 || nextIdx >= cards.length) {
      return;
    }
    e.preventDefault();
    const before = captureLayout();
    const partner = cards[nextIdx]!;
    if (e.key === 'ArrowLeft') {
      partner.before(card);
    } else {
      partner.after(card);
    }
    playFlip(before);
    const focusThumb = card.querySelector<HTMLElement>('.thumb');
    focusThumb?.focus();
    commitSubsetOrder(currentCardOrderIds(hostGrid));
  });
}

installDragToReorder();

function installPopoverTabDrag(): void {
  interface TabDragSession {
    pointerId: number;
    row: HTMLElement;
    sourceSpaceId: number;
    tabIndex: number;
    label: string;
    startX: number;
    startY: number;
    active: boolean;
    ghost: HTMLElement | null;
    hoverCard: HTMLElement | null;
  }

  let session: TabDragSession | null = null;

  const clearHover = (s: TabDragSession) => {
    if (s.hoverCard) {
      s.hoverCard.classList.remove('tab-drop-target');
      s.hoverCard = null;
    }
  };

  const findTargetCard = (x: number, y: number, sourceId: number):
      HTMLElement | null => {
    for (const el of document.elementsFromPoint(x, y)) {
      if (!(el instanceof HTMLElement)) {
        continue;
      }
      const card = el.closest<HTMLElement>('.card');
      if (card) {
        const sid = Number(card.dataset['id'] || 0);
        if (sid > 0 && sid !== sourceId) {
          return card;
        }
      }
    }
    return null;
  };

  const cleanup = () => {
    window.removeEventListener('pointermove', onMove, true);
    window.removeEventListener('pointerup', onUp, true);
    window.removeEventListener('pointercancel', onCancel, true);
  };

  const finish = (commit: boolean, clientX: number, clientY: number) => {
    const s = session;
    if (!s) {
      return;
    }
    cleanup();
    const targetCard = commit && s.active ?
        findTargetCard(clientX, clientY, s.sourceSpaceId) :
        null;
    clearHover(s);
    s.ghost?.remove();
    s.row.classList.remove('dragging');
    isDraggingTab = false;
    session = null;
    if (targetCard) {
      pendingDragState = null;
      const targetId = Number(targetCard.dataset['id'] || 0);
      if (targetId > 0 && s.sourceSpaceId > 0) {
        send('moveTabToSpace', [s.sourceSpaceId, s.tabIndex, targetId]);
      }
    } else if (pendingDragState) {
      const next = pendingDragState;
      pendingDragState = null;
      render(next);
    }
  };

  const onMove = (e: PointerEvent) => {
    const s = session;
    if (!s || e.pointerId !== s.pointerId) {
      return;
    }
    if (!s.active) {
      if (Math.hypot(e.clientX - s.startX, e.clientY - s.startY) <
          TAB_DRAG_THRESHOLD_PX) {
        return;
      }
      s.active = true;
      isDraggingTab = true;
      closeTabsPopover();
      const ghost = document.createElement('div');
      ghost.className = 'tab-drag-ghost';
      ghost.textContent = s.label;
      document.body.appendChild(ghost);
      s.ghost = ghost;
    }
    e.preventDefault();
    if (s.ghost) {
      s.ghost.style.transform =
          `translate3d(${Math.round(e.clientX + 10)}px, ${Math.round(e.clientY + 10)}px, 0)`;
    }
    const nextHover = findTargetCard(e.clientX, e.clientY, s.sourceSpaceId);
    if (nextHover !== s.hoverCard) {
      clearHover(s);
      if (nextHover) {
        nextHover.classList.add('tab-drop-target');
        s.hoverCard = nextHover;
      }
    }
  };

  const onUp = (e: PointerEvent) => {
    if (!session || e.pointerId !== session.pointerId) {
      return;
    }
    finish(true, e.clientX, e.clientY);
  };

  const onCancel = (e: PointerEvent) => {
    if (!session || e.pointerId !== session.pointerId) {
      return;
    }
    finish(false, e.clientX, e.clientY);
  };

  tabsPopover.addEventListener('pointerdown', (e: PointerEvent) => {
    if (e.button !== 0 || isDragging || isDraggingTab || session) {
      return;
    }
    const target = e.target as HTMLElement | null;
    if (target?.closest('.tabs-popover-move-btn, .tabs-target-pill')) {
      return;
    }
    const row = target?.closest<HTMLElement>('.tabs-popover-row');
    if (!row) {
      return;
    }
    const sourceSpaceId = Number(row.dataset['sourceSpaceId'] ?? 0);
    const tabIndex = Number(row.dataset['tabIndex'] ?? -1);
    if (sourceSpaceId <= 0 || tabIndex < 0) {
      return;
    }
    const titleEl = row.querySelector<HTMLElement>('.tabs-popover-item-title');
    session = {
      pointerId: e.pointerId,
      row,
      sourceSpaceId,
      tabIndex,
      label: titleEl?.textContent || '标签页',
      startX: e.clientX,
      startY: e.clientY,
      active: false,
      ghost: null,
      hoverCard: null,
    };
    window.addEventListener('pointermove', onMove, true);
    window.addEventListener('pointerup', onUp, true);
    window.addEventListener('pointercancel', onCancel, true);
  });
}

installPopoverTabDrag();

function syncHeaderProfileInfo(state: SpacesState): void {
  const name = (state.currentProfileName || '').trim();
  const profileCount = state.profileCount ?? 1;
  if (profileCount > 1 && name) {
    profilePill.hidden = false;
    profilePillName.textContent = name;
    const cIdx = state.currentProfileColorIndex || 0;
    profilePillDot.style.background =
        ACCOUNT_COLORS[cIdx % ACCOUNT_COLORS.length] || '#2f7df0';
  } else {
    profilePill.hidden = true;
  }

  const others = state.otherProfilesRunning || [];
  if (others.length === 0) {
    otherRunningPill.hidden = true;
    otherRunningPill.dataset['profileId'] = '';
    return;
  }
  const totalRunning = others.reduce((sum, o) => sum + (o.runningCount || 0), 0);
  const target = others[0]!;
  otherRunningPill.hidden = false;
  otherRunningPill.dataset['profileId'] = target.profileId;
  otherRunningPill.textContent = others.length === 1
      ? `${target.profileName} · ${totalRunning} 运行中 ↗`
      : `其他资料 · ${totalRunning} 运行中 ↗`;
  otherRunningPill.title = '点击切换到正在运行任务的资料窗口';
}

function paintSpaces(
    state: SpacesState, flipFrom: Map<string, DOMRect> | null): void {
  const spaces = state.spaces || [];
  const validIds = new Set(spaces.map((s) => s.id));
  for (const key of thumbnails.keys()) {
    if (!validIds.has(key)) {
      thumbnails.delete(key);
    }
  }
  liveSpaceById.clear();
  for (const s of spaces) {
    liveSpaceById.set(s.id, s);
  }
  syncHeaderProfileInfo(state);
  syncFilterBar(spaces);
  const visibleSpaces = spaces.filter(matchesSpaceFilter);
  countEl.textContent = isFiltered()
      ? `${visibleSpaces.length} / ${spaces.length} ${spaces.length === 1 ? 'Space' : 'Spaces'}`
      : `${spaces.length} ${spaces.length === 1 ? 'Space' : 'Spaces'}`;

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

  const tok = state.undoToken || 0;
  const undoCnt = state.undoCount || 0;
  if (lastSeenUndoToken < 0) {
    lastSeenUndoToken = tok;
  } else if (tok > lastSeenUndoToken) {
    lastSeenUndoToken = tok;
    if (undoCnt > 0) {
      const msg = undoCnt === 1 && state.undoLabel
          ? `已关闭「${state.undoLabel}」`
          : `已关闭 ${undoCnt} 个空间`;
      showUndoToast(msg);
    } else {
      hideUndoToast();
    }
  }

  const existingCards = new Map<string, HTMLElement>();
  for (const card of gridEl.querySelectorAll<HTMLElement>('.card')) {
    const id = card.dataset['id'];
    if (id) {
      existingCards.set(id, card);
    }
  }
  const existingNewCard =
      gridEl.querySelector<HTMLElement>('.new-space-card[data-key="new"]');

  const keepCardIds = new Set<string>();
  const desiredChildren: HTMLElement[] = [];
  for (const space of visibleSpaces) {
    const idKey = String(space.id);
    keepCardIds.add(idKey);
    let card = existingCards.get(idKey);
    if (card) {
      card.classList.remove('leaving');
      syncSpaceCard(card, space, state, visibleSpaces.length);
    } else {
      card = buildSpaceCard(space, state);
      if (visibleSpaces.length <= 1) {
        card.classList.remove('reorderable');
      }
    }
    desiredChildren.push(card);
  }
  if (!isFiltered()) {
    const newCard = existingNewCard || buildNewSpaceCard();
    desiredChildren.push(newCard);
  } else if (existingNewCard) {
    existingNewCard.remove();
  }

  for (const [idKey, card] of existingCards) {
    if (!keepCardIds.has(idKey)) {
      card.remove();
    }
  }

  emptyFilterStateEl.hidden =
      !(isFiltered() && visibleSpaces.length === 0 && spaces.length > 0);
  gridEl.hidden = visibleSpaces.length === 0 && isFiltered();

  const totalCards = desiredChildren.length;
  gridEl.dataset['density'] = totalCards <= 1 ? '1' :
      totalCards === 2                       ? '2' :
      totalCards === 3                       ? '3' :
                                               'many';

  // Reconcile DOM order without detaching already-in-place nodes so CSS
  // animations (agent-running aurora, crossfade) never reset or flicker.
  for (let i = 0; i < desiredChildren.length; i += 1) {
    const desired = desiredChildren[i]!;
    const currentAtIndex = gridEl.children[i] as HTMLElement | undefined;
    if (currentAtIndex !== desired) {
      gridEl.insertBefore(desired, currentAtIndex || null);
    }
  }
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
  if (isDragging || isDraggingTab) {
    pendingDragState = state;
    return;
  }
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

document.addEventListener('pointerdown', () => {
  if (keyboardNavActive) {
    keyboardNavActive = false;
    for (const c of gridEl.querySelectorAll<HTMLElement>('.card.kbd-focused')) {
      c.classList.remove('kbd-focused');
    }
  }
});

otherRunningPill.addEventListener('click', (e) => {
  e.stopPropagation();
  const pid = otherRunningPill.dataset['profileId'] || '';
  if (pid) {
    send('focusProfileWindow', [pid]);
  }
});

document.addEventListener('click', (e) => {
  const target = e.target as HTMLElement | null;
  if (!target?.closest('#cardContextMenu')) {
    hideContextMenu();
  }
  if (!target?.closest('#tabsPopover') &&
      !target?.closest('.tab-count-badge')) {
    closeTabsPopover();
  }
});

spaceSearchInput.addEventListener('input', () => {
  searchQuery = spaceSearchInput.value;
  paintSpaces(latestState, null);
});

spaceSearchInput.addEventListener('keydown', (e) => {
  if (e.key === 'Escape') {
    e.preventDefault();
    e.stopPropagation();
    if (spaceSearchInput.value) {
      searchQuery = '';
      spaceSearchInput.value = '';
      paintSpaces(latestState, null);
    } else {
      spaceSearchInput.blur();
    }
  } else if (e.key === 'ArrowDown' || e.key === 'Enter') {
    e.stopPropagation();
    const firstThumb = gridEl.querySelector<HTMLElement>('.card .thumb');
    if (firstThumb) {
      e.preventDefault();
      if (e.key === 'Enter') {
        firstThumb.click();
      } else {
        setKeyboardFocusThumb(firstThumb, true);
      }
    }
  }
});

spaceSearchClear.addEventListener('click', () => {
  searchQuery = '';
  spaceSearchInput.value = '';
  spaceSearchInput.focus();
  paintSpaces(latestState, null);
});

emptyResetBtn.addEventListener('click', () => {
  searchQuery = '';
  spaceSearchInput.value = '';
  activeFilter = 'all';
  filterChipsSignature = '';
  paintSpaces(latestState, null);
});

undoToastBtn.addEventListener('click', () => {
  hideUndoToast();
  send('undoCloseSpaces');
});

undoToastClose.addEventListener('click', () => {
  hideUndoToast();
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

function setKeyboardFocusThumb(thumb: HTMLElement, showRing: boolean): void {
  const card = thumb.closest<HTMLElement>('.card');
  const nextId = Number(card?.dataset['id'] || 0);
  focusedSpaceId = nextId;
  keyboardNavActive = showRing;
  for (const prev of gridEl.querySelectorAll<HTMLElement>('.card.kbd-focused')) {
    if (prev !== card) {
      prev.classList.remove('kbd-focused');
    }
  }
  if (card) {
    card.classList.toggle('kbd-focused', showRing);
  }
  thumb.focus({preventScroll: false});
  thumb.scrollIntoView({block: 'nearest'});
}

function triggerCreateNewSpace(): void {
  if (zooming) {
    return;
  }
  const newBtn = gridEl.querySelector<HTMLElement>('.new-space-btn');
  send('prepareNewSpace', ['']);
  if (newBtn) {
    zoomCardAndRun(newBtn, () => send('commitNewSpace'), 240);
  } else {
    send('commitNewSpace');
  }
}

function selectSpaceAtIndex(index: number): void {
  if (index < 0) {
    return;
  }
  const thumbs =
      Array.from(gridEl.querySelectorAll<HTMLElement>('.card .thumb'));
  const targetThumb = thumbs[index];
  if (targetThumb) {
    const curId = Number(
        targetThumb.closest<HTMLElement>('.card')?.dataset['id'] || 0);
    if (curId > 0) {
      openSpaceWithZoom(targetThumb, curId);
    }
  }
}

function moveThumbFocus(key: string): void {
  const thumbs = Array.from(gridEl.querySelectorAll<HTMLElement>('.card .thumb'));
  if (thumbs.length === 0) {
    return;
  }
  const active = document.activeElement as HTMLElement | null;
  let idx = active ? thumbs.indexOf(active) : -1;
  if (idx < 0 && focusedSpaceId > 0) {
    const byFocused = gridEl.querySelector<HTMLElement>(
        `.card[data-id="${focusedSpaceId}"] .thumb`);
    idx = byFocused ? thumbs.indexOf(byFocused) : -1;
  }
  if (idx < 0) {
    const currentThumb =
        gridEl.querySelector<HTMLElement>('.card.current .thumb');
    idx = currentThumb ? thumbs.indexOf(currentThumb) : -1;
  }
  if (idx < 0) {
    setKeyboardFocusThumb(thumbs[0]!, true);
    return;
  }
  if (key === 'ArrowLeft') {
    setKeyboardFocusThumb(thumbs[Math.max(0, idx - 1)]!, true);
    return;
  }
  if (key === 'ArrowRight') {
    setKeyboardFocusThumb(thumbs[Math.min(thumbs.length - 1, idx + 1)]!, true);
    return;
  }
  const curRect = thumbs[idx]!.getBoundingClientRect();
  const curCx = curRect.left + curRect.width / 2;
  const curCy = curRect.top + curRect.height / 2;
  const goingDown = key === 'ArrowDown';
  let best: HTMLElement | null = null;
  let bestScore = Number.POSITIVE_INFINITY;
  for (const cand of thumbs) {
    if (cand === thumbs[idx]) {
      continue;
    }
    const r = cand.getBoundingClientRect();
    const cy = r.top + r.height / 2;
    const dy = goingDown ? cy - curCy : curCy - cy;
    if (dy <= 16) {
      continue;
    }
    const cx = r.left + r.width / 2;
    const score = dy * 2 + Math.abs(cx - curCx);
    if (score < bestScore) {
      bestScore = score;
      best = cand;
    }
  }
  if (best) {
    setKeyboardFocusThumb(best, true);
  } else if (keyboardNavActive) {
    setKeyboardFocusThumb(thumbs[idx]!, true);
  }
}

function handleSpacesCommand(command: string, arg: number): void {
  if (command === 'selectIndex') {
    selectSpaceAtIndex(arg);
  } else if (command === 'focusSearch') {
    spaceSearchInput.focus();
    spaceSearchInput.select();
  } else if (command === 'newSpace') {
    triggerCreateNewSpace();
  }
}

function onSpacesOverviewShown(): void {
  closeTabsPopover();
  hideContextMenu();
  if (searchQuery || spaceSearchInput.value || activeFilter !== 'all') {
    searchQuery = '';
    spaceSearchInput.value = '';
    activeFilter = 'all';
    filterChipsSignature = '';
    paintSpaces(latestState, null);
  }
  keyboardNavActive = false;
  focusedSpaceId = latestState.currentSpaceId || 0;
  for (const prev of gridEl.querySelectorAll<HTMLElement>('.card.kbd-focused')) {
    prev.classList.remove('kbd-focused');
  }
  const startThumb =
      gridEl.querySelector<HTMLElement>('.card.current .thumb') ||
      gridEl.querySelector<HTMLElement>('.card .thumb');
  if (startThumb) {
    setKeyboardFocusThumb(startThumb, false);
  }
  send('requestThumbnails');
}

document.addEventListener('keydown', (event) => {
  if ((event.metaKey || event.ctrlKey) && event.key.toLowerCase() === 'f') {
    event.preventDefault();
    spaceSearchInput.focus();
    spaceSearchInput.select();
    return;
  }
  const active = document.activeElement as HTMLElement | null;
  if (active?.isContentEditable || active?.tagName === 'INPUT') {
    return;
  }
  if (event.key === '/' && !event.metaKey && !event.ctrlKey && !event.altKey) {
    event.preventDefault();
    spaceSearchInput.focus();
    spaceSearchInput.select();
    return;
  }
  const digitMatch = event.code.match(/^(?:Digit|Numpad)([1-9])$/);
  const digitNum = /^[1-9]$/.test(event.key)
      ? Number(event.key)
      : (digitMatch ? Number(digitMatch[1]) : 0);
  if (digitNum >= 1 && digitNum <= 9 && !event.shiftKey && !event.ctrlKey) {
    const index = digitNum - 1;
    const thumbs =
        Array.from(gridEl.querySelectorAll<HTMLElement>('.card .thumb'));
    if (thumbs[index]) {
      event.preventDefault();
      selectSpaceAtIndex(index);
    }
    return;
  }
  if (!event.altKey && !event.metaKey && !event.ctrlKey &&
      (event.key === 'ArrowLeft' || event.key === 'ArrowRight' ||
       event.key === 'ArrowUp' || event.key === 'ArrowDown')) {
    event.preventDefault();
    moveThumbFocus(event.key);
    return;
  }
  if (event.key === 'Enter' && !event.metaKey && !event.ctrlKey &&
      !event.altKey && !active?.closest('button, a')) {
    const targetThumb =
        gridEl.querySelector<HTMLElement>('.card.kbd-focused .thumb') ||
        (focusedSpaceId > 0
             ? gridEl.querySelector<HTMLElement>(
                   `.card[data-id="${focusedSpaceId}"] .thumb`)
             : null) ||
        gridEl.querySelector<HTMLElement>('.card.current .thumb');
    if (targetThumb) {
      event.preventDefault();
      targetThumb.click();
    }
    return;
  }
  if (event.key === 'Escape') {
    if (tabsPopover.classList.contains('open')) {
      closeTabsPopover();
      return;
    }
    if (cardContextMenu.classList.contains('open')) {
      hideContextMenu();
      return;
    }
    if (isFiltered()) {
      searchQuery = '';
      spaceSearchInput.value = '';
      activeFilter = 'all';
      filterChipsSignature = '';
      paintSpaces(latestState, null);
      return;
    }
    const currentThumb =
        gridEl.querySelector<HTMLElement>('.card.current .thumb');
    if (currentThumb) {
      zoomCardAndRun(currentThumb, () => send('hideSpaces'));
    } else {
      send('hideSpaces');
    }
  } else if (((event.metaKey || event.ctrlKey) &&
              event.key.toLowerCase() === 'n') ||
             (!event.metaKey && !event.ctrlKey && !event.altKey &&
              event.key.toLowerCase() === 'n')) {
    event.preventDefault();
    triggerCreateNewSpace();
  }
});

let themeRefreshSeq = 0;

function refreshThemeColorsCss(): void {
  const existing = document.getElementById('themeColorsLink') ||
      document.querySelector<HTMLLinkElement>('link[href*="chrome://theme/colors.css"]');
  const link = document.createElement('link');
  link.rel = 'stylesheet';
  link.type = 'text/css';
  const seq = ++themeRefreshSeq;
  link.href = `chrome://theme/colors.css?sets=ui,chrome&version=${Date.now()}_${seq}`;
  link.onload = () => {
    if (seq !== themeRefreshSeq) {
      link.remove();
      return;
    }
    for (const prev of Array.from(
        document.querySelectorAll<HTMLLinkElement>('link[href*="chrome://theme/colors.css"]'))) {
      if (prev !== link) {
        prev.remove();
      }
    }
    link.id = 'themeColorsLink';
  };
  link.onerror = () => {
    link.remove();
  };
  if (existing && existing.parentNode) {
    existing.parentNode.insertBefore(link, existing.nextSibling);
  } else {
    document.head.appendChild(link);
  }
}

window.setSpacesState = render;
window.setSpaceThumbnail = updateThumbnail;
window.onSpacesOverviewShown = onSpacesOverviewShown;
window.handleSpacesCommand = handleSpacesCommand;
window.onSpacesThemeChanged = refreshThemeColorsCss;

if (document.readyState === 'loading') {
  window.addEventListener('DOMContentLoaded', () => send('spacesReady'));
} else {
  send('spacesReady');
}

// 让本文件成为模块，declare global 才能扩大 Window 和 chrome。
export {};
