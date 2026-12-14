window.__ModuleLoader__.load({
  id: '@browseokay/dsh-browser-context',
  factory: function (require) {
    var module = { exports: {} };
    var exports = module.exports;
    Object.defineProperty(exports, Symbol.toStringTag, { value: 'Module' });

    const React = require('react');
    const {
      Menu,
      ReferenceChip,
      IconBrowseOutlineRegular,
      IconChevronDownOutlineRegular,
      IconCloseOutlineRegular,
    } = require('@deepseek-ai/dsh-client-ui-primitives');
    const { createSnapshotStore } = require('@deepseek-ai/dsh-client-store');

    const NS = 'browseokay.browserContext';
    const PLUGIN_ID = '@browseokay/dsh-browser-context';
    const STYLE_ID = 'browseokay-browser-context-css';
    const CONTEXT_URL = '/browseokay/browser-context';
    const EVENTS_URL = '/browseokay/browser-context/events';
    const SELECTION_URL = '/browseokay/browser-context/selection';
    const OPEN_URL_ENDPOINT = '/browseokay/browser-context/open-url';
    const SKILL_INSTALL_URL = '/browseokay/browser-context/skills/install';
    const SKILL_REFRESH_URL = '/browseokay/browser-context/skills/refresh';

    const zh = {
      'trigger.follow': '当前标签页',
      'trigger.off': '未附带网页',
      'trigger.pinnedPrefix': '已固定',
      'trigger.aria': '当前浏览器标签页：{label}',
      'trigger.titleFollow': '实时同步浏览中的标签页（点击可切换或关闭）',
      'trigger.titlePinned': '已固定附带此标签页（点击可切回实时跟随）',
      'trigger.titleOff': '当前对话不自动附带浏览器标签页（点击开启）',
      'trigger.skillHint': ' · 已匹配网站技能：{skills}',
      'menu.follow': '跟随当前标签页',
      'menu.followHint': '实时跟随',
      'menu.activeBadge': '当前',
      'menu.off': '暂不附带网页上下文',
      'section.tabs': '浏览器标签页',
      'section.siteSkills': '当前网站可用 Skill',
      'skill.autoBadge': '已自动生效',
      'skill.installBadge': '安装',
      'skill.installingBadge': '安装中…',
      'skill.updateBadge': '更新',
      'skill.updatingBadge': '更新中…',
      'skill.refreshCatalog': '刷新云端 Skill 目录',
      'skill.refreshingCatalog': '刷新中…',
      'skill.openMarket': '浏览 120+ Skill 市场 ↗',
      'skill.marketUrl': 'https://atlas.okayok.ai/zh/skills?runtime=browseokay',
      'skill.degradedBadge': '待修复',
      'skill.staleBadge': '需复验',
      'skill.readOnly': '只读',
      'skill.readWrite': '含写操作',
      'skill.authRequired': '需登录',
      'skill.antiBotStrict': '强风控',
      'command.label': '网页标签',
      'command.description': '选择或切换当前对话附带的浏览器标签页',
      'popup.search': '搜索已打开的标签页…',
      'popup.empty': '当前浏览器 Space 没有可用标签页',
      'popup.noResults': '未找到匹配的标签页',
      'popup.groupActions': '上下文模式',
      'popup.groupTabs': '当前 Space 标签页',
      'tab.untitled': '新标签页',
    };

    const en = {
      'trigger.follow': 'Active Tab',
      'trigger.off': 'No Tab',
      'trigger.pinnedPrefix': 'Pinned',
      'trigger.aria': 'Browser tab context: {label}',
      'trigger.titleFollow': 'Following your active Browseokay tab (click to switch or disable)',
      'trigger.titlePinned': 'Pinned to this tab (click to follow active tab)',
      'trigger.titleOff': 'Browser tab context disabled for this conversation (click to enable)',
      'trigger.skillHint': ' · Matched site skills: {skills}',
      'menu.follow': 'Follow active tab',
      'menu.followHint': 'Live',
      'menu.activeBadge': 'Active',
      'menu.off': 'Do not attach browser context',
      'section.tabs': 'Browser Tabs',
      'section.siteSkills': 'Site Skills for This Tab',
      'skill.autoBadge': 'Auto',
      'skill.installBadge': 'Install',
      'skill.installingBadge': 'Installing…',
      'skill.updateBadge': 'Update',
      'skill.updatingBadge': 'Updating…',
      'skill.refreshCatalog': 'Refresh Skill Catalog',
      'skill.refreshingCatalog': 'Refreshing…',
      'skill.openMarket': 'Browse 120+ Skill Market ↗',
      'skill.marketUrl': 'https://atlas.okayok.ai/skills?runtime=browseokay',
      'skill.degradedBadge': 'Needs fix',
      'skill.staleBadge': 'Stale',
      'skill.readOnly': 'Read',
      'skill.readWrite': 'Read/Write',
      'skill.authRequired': 'Login',
      'skill.antiBotStrict': 'Anti-bot',
      'command.label': 'Browser Tab',
      'command.description': 'Choose which Browseokay browser tab to attach',
      'popup.search': 'Search open tabs…',
      'popup.empty': 'No tabs available in the active Browseokay Space',
      'popup.noResults': 'No matching tabs',
      'popup.groupActions': 'Context Mode',
      'popup.groupTabs': 'Open Tabs',
      'tab.untitled': 'New Tab',
    };

    const CSS_TEXT = `
.bokbc_trigger {
  display: inline-flex;
  align-items: center;
  flex: 0 1 auto;
  gap: 4px;
  min-width: 0;
  max-width: 156px;
  height: 28px;
  padding: 0 4px 0 8px;
  border: none;
  border-radius: var(--dsw-radius-sm);
  outline: none;
  background: transparent;
  color: var(--dsw-alias-label-secondary);
  font-size: 13px;
  line-height: 20px;
  font-weight: 500;
  cursor: pointer;
}
@media (hover: hover) {
  .bokbc_trigger:hover:not(:disabled) {
    background: var(--dsw-alias-interactive-bg-hover);
  }
}
.bokbc_trigger:focus-visible {
  box-shadow: 0 0 0 2px var(--dsw-focus-ring-color, var(--dsw-alias-state-business-primary));
}
.bokbc_trigger:disabled {
  color: var(--dsw-alias-label-dimmed);
  cursor: default;
}
.bokbc_trigger[data-mode="pinned"] {
  background: var(--dsw-alias-state-business-tertiary);
  color: var(--dsw-alias-state-business-primary);
}
@media (hover: hover) {
  .bokbc_trigger[data-mode="pinned"]:hover:not(:disabled) {
    background: color-mix(in srgb, var(--dsw-alias-state-business-tertiary), var(--dsw-alias-state-business-primary) 6%);
  }
}
.bokbc_trigger[data-mode="off"] {
  color: var(--dsw-alias-label-tertiary);
}
.bokbc_trigger[data-mode="off"] .bokbc_label {
  display: none;
}
.bokbc_icon {
  display: inline-flex;
  flex: 0 0 auto;
}
.bokbc_icon svg {
  width: 14px;
  height: 14px;
}
.bokbc_label {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.bokbc_chevron {
  display: inline-flex;
  flex: 0 0 auto;
  color: var(--dsw-alias-label-caption);
  transition: transform 120ms ease;
}
.bokbc_chevronOpen {
  transform: rotate(180deg);
}
@container (max-width: 280px) {
  .bokbc_trigger .bokbc_label {
    display: none;
  }
}
.bokbc_row {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  min-width: 0;
  max-width: 240px;
}
.bokbc_rowTitle {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.bokbc_rowMeta {
  flex: none;
  color: var(--dsw-alias-label-tertiary);
  font-size: 11px;
  font-weight: 400;
}
.bokbc_skillDot {
  flex: none;
  width: 6px;
  height: 6px;
  border-radius: 999px;
  background: var(--dsw-alias-state-business-primary, #2563eb);
}
.bokbc_skillDot[data-kind="marketplace"] {
  background: transparent;
  border: 1.5px solid #d97706;
  box-sizing: border-box;
}
.bokbc_skillHeader {
  padding: 4px 10px 2px;
  font-size: 11px;
  font-weight: 500;
  color: var(--dsw-alias-label-tertiary);
}
.bokbc_skillBadge {
  flex: none;
  font-size: 11px;
  font-weight: 500;
  padding: 1px 6px;
  border-radius: 999px;
  background: var(--dsw-alias-state-business-tertiary, rgba(37, 99, 235, 0.1));
  color: var(--dsw-alias-state-business-primary, #2563eb);
}
.bokbc_skillBadge[data-kind="marketplace"],
.bokbc_skillBadge[data-kind="update"],
.bokbc_skillBadge[data-kind="degraded"],
.bokbc_skillBadge[data-kind="stale"] {
  background: rgba(217, 119, 6, 0.12);
  color: #b45309;
}
`;

    function injectStyles() {
      if (typeof document === 'undefined') return;
      if (document.querySelector('style[data-plugin-css="' + STYLE_ID + '"]') !== null) return;
      const tag = document.createElement('style');
      tag.dataset.plugin = PLUGIN_ID;
      tag.dataset.pluginCss = STYLE_ID;
      tag.textContent = CSS_TEXT;
      document.head.appendChild(tag);
    }

    function clip(text, maxLen) {
      const clean = typeof text === 'string' ? text.replace(/\s+/g, ' ').trim() : '';
      if (!clean) return '';
      return clean.length > maxLen ? clean.slice(0, maxLen - 1) + '…' : clean;
    }

    function hostOf(url) {
      if (typeof url !== 'string' || !url) return '';
      try {
        const parsed = new URL(url);
        if (parsed.protocol === 'chrome:' || parsed.protocol === 'chrome-extension:') {
          return parsed.host || parsed.protocol.replace(':', '');
        }
        return parsed.host || parsed.protocol.replace(':', '');
      } catch {
        return '';
      }
    }

    function sanitizeInlineTitle(title) {
      return clip(title, 80).replace(/["\r\n[\]]/g, '') || 'Tab';
    }

    function sanitizeInlineUrl(url) {
      return (typeof url === 'string' ? url.trim() : '').replace(/[()\s\r\n[\]]/g, '') || 'about:blank';
    }

    function tabStableId(tab, idx) {
      if (tab && typeof tab.targetId === 'string' && tab.targetId) {
        return tab.targetId;
      }
      if (tab && typeof tab.url === 'string' && tab.url) {
        return 'url:' + tab.url;
      }
      return 'idx:' + String(idx);
    }

    const TAB_MENTION_RE = /\[Browser Tab: "([^"\n]+)" \(([^)\s]+)\)(?: \| [^\]\n]+)?\]/gu;

    const browserTabUserTextRule = {
      id: 'browser-tab',
      order: 10,
      match: function (text, from) {
        TAB_MENTION_RE.lastIndex = from;
        const m = TAB_MENTION_RE.exec(text);
        if (!m) return undefined;
        return {
          id: 'browser-tab',
          start: m.index,
          end: m.index + m[0].length,
          data: {
            label: m[1],
            url: m[2],
          },
        };
      },
    };

    function BrowserTabUserNode(props) {
      const label = props?.node?.data?.label || 'Tab';
      const url = props?.node?.data?.url || '';
      return React.createElement(ReferenceChip, {
        appearance: 'session',
        label: label,
        title: url || props.raw,
      });
    }

    function BrowserTabSelector(props) {
      const state = props.useBrowserContext(function (s) {
        return s;
      });
      const sessionId = props.sessionId || '';
      const t = props.t;
      const [open, setOpen] = React.useState(false);
      const [installingSkill, setInstallingSkill] = React.useState('');
      const [refreshingCatalog, setRefreshingCatalog] = React.useState(false);

      React.useEffect(
        function () {
          if (sessionId) {
            props.ensureSessionLoaded(sessionId);
          }
        },
        [sessionId],
      );

      if (!state || !state.connected || !state.context) {
        return null;
      }

      const context = state.context;
      const tabs = Array.isArray(context.tabs) ? context.tabs : [];
      const matchedSkills = Array.isArray(state.matchedSkills) ? state.matchedSkills : [];
      const selection = (sessionId && state.selectionsBySession[sessionId]) || { mode: 'follow' };
      const activeTab = tabs.find(function (tab) { return tab.active; }) || null;
      const activeLabel = clip(activeTab?.title || context.title, 28) || hostOf(activeTab?.url || context.url) || t('tab.untitled');

      let mode = selection.mode || 'follow';
      let triggerLabel = activeLabel;
      let triggerTitle = t('trigger.titleFollow');
      let selectedId = 'follow';

      if (mode === 'off') {
        triggerLabel = t('trigger.off');
        triggerTitle = t('trigger.titleOff');
        selectedId = 'off';
      } else if (mode === 'pinned') {
        const matched = tabs.find(function (tab) {
          return (selection.targetId && tab.targetId === selection.targetId) || (selection.url && tab.url === selection.url);
        });
        triggerLabel = clip(matched?.title || selection.title, 28) || hostOf(matched?.url || selection.url) || t('tab.untitled');
        triggerTitle = t('trigger.titlePinned');
        selectedId = matched
          ? 'tab:' + tabStableId(matched, 0)
          : selection.targetId
            ? 'tab:' + selection.targetId
            : 'follow';
      }

      const showSkillDot = mode !== 'off' && matchedSkills.length > 0;
      const hasLocalSkill = matchedSkills.some(function (s) { return s.source === 'local'; });
      if (showSkillDot) {
        triggerTitle += t('trigger.skillHint', {
          skills: matchedSkills.map(function (s) { return s.name; }).join(', '),
        });
      }

      const items = [
        {
          id: 'follow',
          icon: React.createElement(IconBrowseOutlineRegular),
          label: React.createElement(
            'span',
            { className: 'bokbc_row' },
            React.createElement('span', { className: 'bokbc_rowTitle' }, t('menu.follow')),
            React.createElement('span', { className: 'bokbc_rowMeta' }, t('menu.followHint')),
          ),
        },
      ];

      if (tabs.length > 0) {
        items.push({ type: 'separator', id: 'sep-tabs' });
        for (let i = 0; i < tabs.length; i++) {
          const tab = tabs[i];
          const key = tabStableId(tab, i);
          const tabTitle = clip(tab.title, 36) || hostOf(tab.url) || t('tab.untitled');
          const host = hostOf(tab.url);
          const metaParts = [];
          if (tab.active) metaParts.push(t('menu.activeBadge'));
          if (host && host !== tabTitle) metaParts.push(clip(host, 24));
          items.push({
            id: 'tab:' + key,
            icon: React.createElement(IconBrowseOutlineRegular),
            label: React.createElement(
              'span',
              { className: 'bokbc_row' },
              React.createElement('span', { className: 'bokbc_rowTitle' }, tabTitle),
              metaParts.length > 0
                ? React.createElement('span', { className: 'bokbc_rowMeta' }, metaParts.join(' · '))
                : null,
            ),
          });
        }
      }

      if (mode !== 'off' && matchedSkills.length > 0) {
        items.push({ type: 'separator', id: 'sep-skills' });
        for (let i = 0; i < matchedSkills.length; i++) {
          const skill = matchedSkills[i];
          const isLocal = skill.source === 'local';
          const isInstalling = installingSkill === skill.name;
          const canUpdate = isLocal && Boolean(skill.updateAvailable);
          const healthStatus = skill.health?.status || 'unknown';
          let badgeText = t('skill.installBadge');
          let badgeKind = 'marketplace';
          if (isInstalling) {
            badgeText = canUpdate ? t('skill.updatingBadge') : t('skill.installingBadge');
            badgeKind = canUpdate ? 'update' : 'marketplace';
          } else if (canUpdate) {
            badgeText = t('skill.updateBadge');
            badgeKind = 'update';
          } else if (isLocal) {
            if (healthStatus === 'degraded') {
              badgeText = t('skill.degradedBadge');
              badgeKind = 'degraded';
            } else if (healthStatus === 'stale') {
              badgeText = t('skill.staleBadge');
              badgeKind = 'stale';
            } else {
              badgeText = t('skill.autoBadge');
              badgeKind = 'local';
            }
          }
          const permLabel = skill.hasWritePermission ? t('skill.readWrite') : t('skill.readOnly');
          const skillMetaParts = [permLabel];
          if (skill.auth === 'required') skillMetaParts.push(t('skill.authRequired'));
          if (skill.antiBot === 'strict') skillMetaParts.push(t('skill.antiBotStrict'));
          const skillMetaText = skillMetaParts.join(' · ');
          const tooltipParts = [];
          if (skill.description) tooltipParts.push(skill.description);
          if (healthStatus === 'degraded' && skill.health?.lastError) {
            tooltipParts.push('Error: ' + skill.health.lastError);
          }
          const itemId = canUpdate
            ? 'skill-update:' + skill.name
            : (isLocal ? 'skill-local:' : 'skill-install:') + skill.name;
          items.push({
            id: itemId,
            label: React.createElement(
              'span',
              { className: 'bokbc_row', title: tooltipParts.join(' · ') },
              React.createElement('span', { className: 'bokbc_rowTitle' }, skill.name),
              React.createElement('span', { className: 'bokbc_rowMeta' }, skillMetaText),
              React.createElement(
                'span',
                {
                  className: 'bokbc_skillBadge',
                  'data-kind': badgeKind,
                },
                badgeText,
              ),
            ),
          });
        }
      }

      if (mode !== 'off') {
        items.push({ type: 'separator', id: 'sep-skill-tools' });
        items.push({
          id: 'skill-catalog:refresh',
          label: React.createElement(
            'span',
            { className: 'bokbc_row' },
            React.createElement(
              'span',
              { className: 'bokbc_rowTitle' },
              refreshingCatalog ? t('skill.refreshingCatalog') : t('skill.refreshCatalog'),
            ),
          ),
        });
        items.push({
          id: 'skill-market:open',
          icon: React.createElement(IconBrowseOutlineRegular),
          label: React.createElement(
            'span',
            { className: 'bokbc_row' },
            React.createElement('span', { className: 'bokbc_rowTitle' }, t('skill.openMarket')),
          ),
        });
      }

      items.push({ type: 'separator', id: 'sep-off' });
      items.push({
        id: 'off',
        icon: React.createElement(IconCloseOutlineRegular),
        label: t('menu.off'),
      });

      const handleSelect = function (id) {
        if (typeof id === 'string' && id.startsWith('skill-local:')) {
          setOpen(false);
          return;
        }
        if (typeof id === 'string' && (id.startsWith('skill-install:') || id.startsWith('skill-update:'))) {
          const prefixLen = id.startsWith('skill-update:') ? 'skill-update:'.length : 'skill-install:'.length;
          const skillName = id.slice(prefixLen);
          setInstallingSkill(skillName);
          void props.installSkill(skillName, sessionId).finally(function () {
            setInstallingSkill('');
          });
          return;
        }
        if (id === 'skill-catalog:refresh') {
          if (refreshingCatalog || !props.refreshCatalog) return;
          setRefreshingCatalog(true);
          void props.refreshCatalog(sessionId).finally(function () {
            setRefreshingCatalog(false);
          });
          return;
        }
        if (id === 'skill-market:open') {
          setOpen(false);
          if (props.openUrl) {
            void props.openUrl(t('skill.marketUrl'));
          }
          return;
        }
        setOpen(false);
        if (!sessionId) return;
        if (id === 'follow') {
          props.setSelection(sessionId, { mode: 'follow' });
          return;
        }
        if (id === 'off') {
          props.setSelection(sessionId, { mode: 'off' });
          return;
        }
        if (id.startsWith('tab:')) {
          const pickedKey = id.slice(4);
          const pickedTab = tabs.find(function (tab, i) {
            return tabStableId(tab, i) === pickedKey;
          });
          if (!pickedTab) return;
          props.setSelection(sessionId, {
            mode: 'pinned',
            targetId: pickedTab.targetId || '',
            url: pickedTab.url || '',
            title: pickedTab.title || '',
            spaceId: context.spaceId,
          });
        }
      };

      const anchor = React.createElement(
        'button',
        {
          type: 'button',
          className: 'bokbc_trigger',
          'data-browseokay-tab-trigger': '',
          'data-mode': mode,
          'data-matched-skills': String(matchedSkills.length),
          'aria-label': t('trigger.aria', { label: triggerLabel }),
          title: triggerTitle,
          onClick: function () {
            setOpen(function (prev) { return !prev; });
          },
        },
        React.createElement(
          'span',
          { className: 'bokbc_icon', 'aria-hidden': true },
          React.createElement(IconBrowseOutlineRegular),
        ),
        React.createElement('span', { className: 'bokbc_label' }, triggerLabel),
        showSkillDot
          ? React.createElement('span', {
              className: 'bokbc_skillDot',
              'data-kind': hasLocalSkill ? 'local' : 'marketplace',
              'aria-hidden': true,
            })
          : null,
        React.createElement(
          'span',
          {
            className: 'bokbc_chevron' + (open ? ' bokbc_chevronOpen' : ''),
            'aria-hidden': true,
          },
          React.createElement(IconChevronDownOutlineRegular),
        ),
      );

      return React.createElement(Menu, {
        open: open,
        items: items,
        selectedId: selectedId,
        onSelect: handleSelect,
        onClose: function () { setOpen(false); },
        side: 'top',
        portal: true,
        autoFocus: true,
        anchor: anchor,
      });
    }

    function apply(ctx) {
      injectStyles();
      ctx.effect(
        function () {
          return ctx.locale.register(NS, { zh: zh, en: en });
        },
        'browseokay-browser-context: locales',
      );
      const t = ctx.locale.bind(NS);

      const store = createSnapshotStore({
        connected: false,
        context: null,
        matchedSkills: [],
        selectionsBySession: {},
      });

      const loadedSessions = new Set();
      let disposed = false;
      let eventSource = null;

      function applyServerSnapshot(data, sessionId) {
        if (disposed || !data || typeof data !== 'object') return;
        const prev = store.getSnapshot();
        const nextSelections = sessionId && data.selection
          ? Object.assign({}, prev.selectionsBySession, { [sessionId]: data.selection })
          : prev.selectionsBySession;
        const nextMatchedSkills = Array.isArray(data.matchedSkills)
          ? data.matchedSkills
          : prev.matchedSkills;
        store.set({
          connected: Boolean(data.connected),
          context: data.context || null,
          matchedSkills: nextMatchedSkills,
          selectionsBySession: nextSelections,
        });
      }

      async function fetchSnapshot(sessionId) {
        try {
          const url = sessionId
            ? CONTEXT_URL + '?sessionId=' + encodeURIComponent(sessionId)
            : CONTEXT_URL;
          const res = await fetch(url, { credentials: 'same-origin' });
          if (!res.ok || disposed) return;
          const data = await res.json();
          applyServerSnapshot(data, sessionId);
        } catch {
          // Ignore transient host reconnect errors.
        }
      }

      function ensureSessionLoaded(sessionId) {
        if (!sessionId || loadedSessions.has(sessionId)) return;
        loadedSessions.add(sessionId);
        void fetchSnapshot(sessionId);
      }

      async function setSelection(sessionId, selection) {
        if (!sessionId) return;
        const prev = store.getSnapshot();
        store.set({
          connected: prev.connected,
          context: prev.context,
          matchedSkills: prev.matchedSkills,
          selectionsBySession: Object.assign({}, prev.selectionsBySession, {
            [sessionId]: selection,
          }),
        });
        try {
          const res = await fetch(SELECTION_URL, {
            method: 'POST',
            credentials: 'same-origin',
            headers: { 'content-type': 'application/json' },
            body: JSON.stringify(Object.assign({ sessionId: sessionId }, selection)),
          });
          if (!res.ok || disposed) return;
          const payload = await res.json();
          if (payload && payload.ok && payload.selection) {
            const latest = store.getSnapshot();
            store.set({
              connected: latest.connected,
              context: latest.context,
              matchedSkills: latest.matchedSkills,
              selectionsBySession: Object.assign({}, latest.selectionsBySession, {
                [sessionId]: payload.selection,
              }),
            });
            void fetchSnapshot(sessionId);
          }
        } catch {
          // Best-effort update; next snapshot/refresh reconciles.
        }
      }

      async function installSkill(skillName, sessionId) {
        if (!skillName || disposed) return;
        try {
          const res = await fetch(SKILL_INSTALL_URL, {
            method: 'POST',
            credentials: 'same-origin',
            headers: { 'content-type': 'application/json' },
            body: JSON.stringify({ name: skillName }),
          });
          if (!res.ok || disposed) return;
          await fetchSnapshot(sessionId || '');
        } catch {
          // Ignore transient host errors.
        }
      }

      async function refreshCatalog(sessionId) {
        if (disposed) return;
        try {
          const res = await fetch(SKILL_REFRESH_URL, {
            method: 'POST',
            credentials: 'same-origin',
            headers: { 'content-type': 'application/json' },
            body: '{}',
          });
          if (!res.ok || disposed) return;
          await fetchSnapshot(sessionId || '');
        } catch {
          // Ignore transient host errors.
        }
      }

      async function openUrl(url) {
        if (!url || disposed) return;
        try {
          const res = await fetch(OPEN_URL_ENDPOINT, {
            method: 'POST',
            credentials: 'same-origin',
            headers: { 'content-type': 'application/json' },
            body: JSON.stringify({ url: url }),
          });
          if (res.ok) return;
        } catch {
          // Fall through to window.open best-effort fallback.
        }
        if (typeof window !== 'undefined' && typeof window.open === 'function') {
          window.open(url, '_blank', 'noopener,noreferrer');
        }
      }

      function openEvents() {
        if (disposed || typeof EventSource === 'undefined') {
          void fetchSnapshot('');
          return;
        }
        if (eventSource) {
          try { eventSource.close(); } catch {}
          eventSource = null;
        }
        const es = new EventSource(EVENTS_URL);
        eventSource = es;
        es.addEventListener('snapshot', function (ev) {
          if (disposed) return;
          try {
            const data = JSON.parse(ev.data);
            applyServerSnapshot(data, '');
          } catch {
            // Ignore malformed frame.
          }
        });
        es.onerror = function () {
          if (disposed) return;
          void fetchSnapshot('');
        };
      }

      openEvents();
      ctx.effect(
        function () {
          return function () {
            disposed = true;
            if (eventSource) {
              try { eventSource.close(); } catch {}
              eventSource = null;
            }
          };
        },
        'browseokay-browser-context: sse lifecycle',
      );
      ctx.effect(
        function () {
          return ctx.on('connection/reset', function () {
            loadedSessions.clear();
            openEvents();
            void fetchSnapshot('');
          });
        },
        'browseokay-browser-context: connection reset',
      );

      ctx.uiConversation.userText.register(browserTabUserTextRule);
      ctx.slots.inject('conversation.user.text.node', function () {
        return ctx.slots.register(
          {
            name: 'conversation.user.text.node',
            key: 'browser-tab',
            priority: 100,
          },
          BrowserTabUserNode,
        );
      });

      ctx.slots.inject('conversation.input.left', function () {
        return ctx.slots.register(
          {
            name: 'conversation.input.left',
            id: 'browseokay-tab-selector',
            order: 50,
            locale: NS,
            inject: function (sessionId) {
              return {
                hooks: { browserContext: store },
                sessionId: sessionId,
                ensureSessionLoaded: ensureSessionLoaded,
                setSelection: setSelection,
                installSkill: installSkill,
                refreshCatalog: refreshCatalog,
                openUrl: openUrl,
              };
            },
          },
          BrowserTabSelector,
        );
      });

      ctx.effect(
        function () {
          return ctx.inputTriggers.registerSource({
            trigger: '@',
            name: 'browser-tabs',
            order: -10,
            showGroupTitle: false,
            candidates: async function (_session, req) {
              const snap = store.getSnapshot();
              if (!snap.connected || !snap.context || !Array.isArray(snap.context.tabs)) {
                return [];
              }
              const q = (req.query || '').trim().toLowerCase();
              const ordered = snap.context.tabs.slice().sort(function (a, b) {
                return (b.active ? 1 : 0) - (a.active ? 1 : 0);
              });
              const matches = [];
              const usedNames = new Map();
              for (let i = 0; i < ordered.length; i++) {
                const tab = ordered[i];
                const title = (tab.title || '').trim();
                const url = (tab.url || '').trim();
                if (q && !title.toLowerCase().includes(q) && !url.toLowerCase().includes(q)) {
                  continue;
                }
                const host = hostOf(url);
                const baseLabel = clip(title, 48) || host || t('tab.untitled');
                const count = (usedNames.get(baseLabel) || 0) + 1;
                usedNames.set(baseLabel, count);
                const displayName = count === 1 ? baseLabel : baseLabel + ' (' + String(count) + ')';
                const descParts = [];
                if (tab.active) descParts.push(t('menu.activeBadge'));
                if (host) descParts.push(host);
                const payload = {
                  title: title || host || t('tab.untitled'),
                  url: url || 'about:blank',
                  targetId: tab.targetId || '',
                  spaceId: snap.context.spaceId,
                };
                matches.push({
                  name: displayName,
                  description: descParts.join(' · '),
                  icon: IconBrowseOutlineRegular,
                  section: t('section.tabs'),
                  value: JSON.stringify(payload),
                });
                if (matches.length >= 15) break;
              }
              return matches;
            },
            onPick: function (pick) {
              let parsed = null;
              try {
                parsed = pick.candidate.value ? JSON.parse(pick.candidate.value) : null;
              } catch {
                parsed = null;
              }
              if (!parsed) return undefined;
              const safeTitle = sanitizeInlineTitle(parsed.title);
              const safeUrl = sanitizeInlineUrl(parsed.url);
              const clipText = '[Browser Tab: "' + safeTitle + '" (' + safeUrl + ')]';
              return {
                insert: {
                  source: 'browser-tabs',
                  ref: JSON.stringify(parsed),
                  label: clip(parsed.title, 28) || hostOf(parsed.url) || t('tab.untitled'),
                  appearance: 'session',
                  clipboardText: clipText,
                },
              };
            },
            codec: {
              clipboardText: function (ref) {
                try {
                  const parsed = JSON.parse(ref);
                  return '[Browser Tab: "' + sanitizeInlineTitle(parsed.title) + '" (' + sanitizeInlineUrl(parsed.url) + ')]';
                } catch {
                  return ref;
                }
              },
              serialize: function (ref) {
                try {
                  const parsed = JSON.parse(ref);
                  const safeTitle = sanitizeInlineTitle(parsed.title);
                  const safeUrl = sanitizeInlineUrl(parsed.url);
                  const meta = [];
                  if (parsed.spaceId !== null && parsed.spaceId !== undefined) {
                    meta.push('spaceId=' + String(parsed.spaceId));
                  }
                  if (parsed.targetId) {
                    meta.push('targetId=' + String(parsed.targetId));
                  }
                  const suffix = meta.length > 0 ? ' | ' + meta.join(', ') : '';
                  return Promise.resolve('[Browser Tab: "' + safeTitle + '" (' + safeUrl + ')' + suffix + ']');
                } catch {
                  return Promise.resolve(ref);
                }
              },
            },
          });
        },
        'browseokay-browser-context: @ source',
      );

      ctx.effect(
        function () {
          return ctx.commandUi.register({
            name: 'tab',
            label: function () { return t('command.label'); },
            description: function () { return t('command.description'); },
            icon: IconBrowseOutlineRegular,
            available: function () {
              const snap = store.getSnapshot();
              return Boolean(snap.connected && snap.context);
            },
            ui: {
              kind: 'popupSelect',
              searchLabels: function () {
                return {
                  placeholder: t('popup.search'),
                  empty: t('popup.empty'),
                  noResults: t('popup.noResults'),
                };
              },
              options: async function (session) {
                const snap = store.getSnapshot();
                const selection = (session?.sessionId && snap.selectionsBySession[session.sessionId]) || { mode: 'follow' };
                const tabs = Array.isArray(snap.context?.tabs) ? snap.context.tabs : [];
                const modeGroup = { name: 'mode', label: t('popup.groupActions') };
                const tabsGroup = { name: 'tabs', label: t('popup.groupTabs') };
                const result = [
                  {
                    id: 'follow',
                    label: t('menu.follow'),
                    badge: t('menu.followHint'),
                    group: modeGroup,
                    active: selection.mode === 'follow',
                  },
                ];
                for (let i = 0; i < tabs.length; i++) {
                  const tab = tabs[i];
                  const key = tabStableId(tab, i);
                  const isPinned = selection.mode === 'pinned' && (
                    (selection.targetId && tab.targetId === selection.targetId) ||
                    (selection.url && tab.url === selection.url)
                  );
                  result.push({
                    id: 'tab:' + key,
                    label: clip(tab.title, 48) || hostOf(tab.url) || t('tab.untitled'),
                    badge: tab.active ? t('menu.activeBadge') : undefined,
                    detail: clip(tab.url, 80),
                    group: tabsGroup,
                    active: isPinned,
                  });
                }
                result.push({
                  id: 'off',
                  label: t('menu.off'),
                  group: modeGroup,
                  active: selection.mode === 'off',
                });
                return result;
              },
              onSelect: function (option, session) {
                if (!session?.sessionId || !option?.id) return;
                const snap = store.getSnapshot();
                if (option.id === 'follow') {
                  void setSelection(session.sessionId, { mode: 'follow' });
                  return;
                }
                if (option.id === 'off') {
                  void setSelection(session.sessionId, { mode: 'off' });
                  return;
                }
                if (option.id.startsWith('tab:')) {
                  const pickedKey = option.id.slice(4);
                  const tabs = Array.isArray(snap.context?.tabs) ? snap.context.tabs : [];
                  const picked = tabs.find(function (tab, i) {
                    return tabStableId(tab, i) === pickedKey;
                  });
                  if (!picked) return;
                  void setSelection(session.sessionId, {
                    mode: 'pinned',
                    targetId: picked.targetId || '',
                    url: picked.url || '',
                    title: picked.title || '',
                    spaceId: snap.context?.spaceId,
                  });
                }
              },
            },
          });
        },
        'browseokay-browser-context: /tab command',
      );
    }

    exports.inject = ['slots', 'locale', 'inputTriggers', 'commandUi', 'uiConversation'];
    exports.apply = apply;
    return module.exports;
  },
});
