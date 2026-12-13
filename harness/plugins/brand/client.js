window.__ModuleLoader__.load({
  id: '@browseokay/dsh-brand',
  factory: function (require) {
    var module = { exports: {} };
    var exports = module.exports;
    Object.defineProperty(exports, Symbol.toStringTag, { value: 'Module' });

    const React = require('react');

    const PLUGIN_ID = '@browseokay/dsh-brand';
    const STYLE_ID = 'browseokay-brand-css';

    const CSS_TEXT = `
.bokbrand_mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: none;
  line-height: 0;
}
.bokbrand_heroMark {
  transition: transform 180ms ease;
}
@media (hover: hover) {
  .bokbrand_heroMark:hover {
    transform: translateY(-1px) scale(1.03);
  }
}
.bokbrand_wordmark {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  font-size: 14px;
  font-weight: 600;
  line-height: 20px;
  letter-spacing: -0.01em;
  color: var(--dsw-alias-label-primary);
  white-space: nowrap;
}
[class*="previewBadge"]:empty {
  display: none;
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

    function BrowseokayLogoSvg(props) {
      const size = props.size || 24;
      const rawId = typeof React.useId === 'function' ? React.useId() : 'bok';
      const safeId = rawId.replace(/[^A-Za-z0-9_-]/g, '');
      const bgId = 'bok-bg-' + safeId;
      const vermId = 'bok-vm-' + safeId;

      return React.createElement(
        'svg',
        {
          xmlns: 'http://www.w3.org/2000/svg',
          viewBox: '0 0 256 256',
          width: size,
          height: size,
          fill: 'none',
          'aria-hidden': true,
        },
        React.createElement(
          'defs',
          null,
          React.createElement(
            'linearGradient',
            { id: bgId, x1: '20', y1: '12', x2: '236', y2: '244', gradientUnits: 'userSpaceOnUse' },
            React.createElement('stop', { offset: '0%', stopColor: '#1E1E22' }),
            React.createElement('stop', { offset: '100%', stopColor: '#0D0D0F' }),
          ),
          React.createElement(
            'linearGradient',
            { id: vermId, x1: '120', y1: '90', x2: '220', y2: '205', gradientUnits: 'userSpaceOnUse' },
            React.createElement('stop', { offset: '0%', stopColor: '#FF5630' }),
            React.createElement('stop', { offset: '100%', stopColor: '#DF330E' }),
          ),
        ),
        React.createElement('rect', {
          x: '12',
          y: '12',
          width: '232',
          height: '232',
          rx: '52',
          fill: 'url(#' + bgId + ')',
        }),
        React.createElement('rect', {
          x: '12.75',
          y: '12.75',
          width: '230.5',
          height: '230.5',
          rx: '51.25',
          stroke: '#FFFFFF',
          strokeOpacity: '0.11',
          strokeWidth: '1.5',
        }),
        React.createElement(
          'g',
          { transform: 'translate(128,128) scale(0.96) translate(-128,-131)' },
          React.createElement('path', {
            fillRule: 'evenodd',
            fill: 'url(#' + vermId + ')',
            d: 'M 132.837 122.886 A 48.00 48.00 0 1 1 132.837 181.114 A 56.00 56.00 0 0 0 132.837 122.886 Z M 171.00 128.00 A 24.00 24.00 0 1 0 171.00 176.00 A 24.00 24.00 0 1 0 171.00 128.00 Z',
          }),
          React.createElement('path', {
            fillRule: 'evenodd',
            fill: '#FAF9F6',
            d: 'M 37.00 64.50 Q 37.00 62.00 39.50 62.00 H 58.50 Q 61.00 62.00 61.00 64.50 V 110.43 A 48.00 48.00 0 1 1 37.00 152.00 Z M 85.00 128.00 A 24.00 24.00 0 1 0 85.00 176.00 A 24.00 24.00 0 1 0 85.00 128.00 Z',
          }),
        ),
      );
    }

    function SidebarBrandMark(props) {
      const size = props?.size || 24;
      return React.createElement(
        'span',
        { className: 'bokbrand_mark' },
        React.createElement(BrowseokayLogoSvg, { size: size }),
      );
    }

    function HeroBrandMark(props) {
      const size = props?.size || 34;
      return React.createElement(
        'span',
        { className: 'bokbrand_mark bokbrand_heroMark ' + (props?.className || '') },
        React.createElement(BrowseokayLogoSvg, { size: size }),
      );
    }

    function BrowseokayWordmark() {
      return React.createElement(
        'span',
        { className: 'bokbrand_wordmark' },
        'Browseokay',
      );
    }

    function applyLocaleBrandOverrides(localeService) {
      if (!localeService || !(localeService.dicts instanceof Map)) {
        return function () {};
      }

      const saved = [];
      let patching = false;

      const setOverride = function (dict, key, nextValue) {
        if (!dict || typeof dict !== 'object') return;
        if (dict[key] === nextValue) return;
        saved.push({ dict: dict, key: key, hasOwn: Object.prototype.hasOwnProperty.call(dict, key), prev: dict[key] });
        dict[key] = nextValue;
      };

      const replaceText = function (dict, key, from, to) {
        if (!dict || typeof dict[key] !== 'string') return;
        if (!dict[key].includes(from)) return;
        const nextValue = dict[key].split(from).join(to);
        setOverride(dict, key, nextValue);
      };

      const patchAll = function () {
        if (patching) return;
        patching = true;
        let changed = false;
        const beforeLen = saved.length;
        try {
          const common = localeService.dicts.get('common');
          if (common instanceof Map) {
            for (const dict of common.values()) {
              setOverride(dict, 'brand.localBuild', 'Browseokay AI');
            }
          }

          const conversation = localeService.dicts.get('conversation');
          if (conversation instanceof Map) {
            for (const dict of conversation.values()) {
              setOverride(dict, 'hero.headline', 'Browseokay');
              setOverride(dict, 'hero.preview', '');
            }
          }

          const pluginManager = localeService.dicts.get('pluginManager');
          if (pluginManager instanceof Map) {
            for (const dict of pluginManager.values()) {
              replaceText(dict, 'installGuideSafety', 'DeepSeek Harness', 'Browseokay AI');
            }
          }

          const settingsAccount = localeService.dicts.get('settings.account');
          if (settingsAccount instanceof Map) {
            for (const dict of settingsAccount.values()) {
              if (dict && Object.prototype.hasOwnProperty.call(dict, 'onboardingBrand')) {
                setOverride(dict, 'onboardingBrand', 'Browseokay AI');
              }
              if (dict) {
                for (const k of Object.keys(dict)) {
                  replaceText(dict, k, 'DeepSeek Harness', 'Browseokay AI');
                }
              }
            }
          }

          changed = saved.length !== beforeLen;
          if (changed && typeof localeService.publish === 'function') {
            const active = localeService.getSnapshot?.()?.active;
            if (active !== undefined) {
              localeService.publish(active, false);
            }
          }
        } finally {
          patching = false;
        }
      };

      patchAll();
      const unsub = typeof localeService.subscribe === 'function'
        ? localeService.subscribe(patchAll)
        : function () {};

      return function () {
        unsub();
        for (let i = saved.length - 1; i >= 0; i--) {
          const entry = saved[i];
          if (entry.hasOwn) entry.dict[entry.key] = entry.prev;
          else delete entry.dict[entry.key];
        }
        if (typeof localeService.publish === 'function') {
          const active = localeService.getSnapshot?.()?.active;
          if (active !== undefined) {
            localeService.publish(active, false);
          }
        }
      };
    }

    function installDocumentTitleSync() {
      if (typeof document === 'undefined' || !document.head) return function () {};
      const syncTitle = function () {
        const cur = document.title || '';
        if (cur.includes('DeepSeek Harness')) {
          document.title = cur.split('DeepSeek Harness').join('Browseokay AI');
        } else if (cur.includes('DSH Local Build') || cur.includes('DSH 本地构建')) {
          document.title = cur
            .split('DSH Local Build').join('Browseokay AI')
            .split('DSH 本地构建').join('Browseokay AI');
        } else if (!cur) {
          document.title = 'Browseokay AI';
        }
      };
      syncTitle();
      const titleEl = document.querySelector('title');
      if (!titleEl || typeof MutationObserver === 'undefined') return function () {};
      const observer = new MutationObserver(syncTitle);
      observer.observe(titleEl, { childList: true, characterData: true, subtree: true });
      return function () {
        observer.disconnect();
      };
    }

    function apply(ctx) {
      injectStyles();

      ctx.slots.inject('conversation.hero.brand.mark', function () {
        return ctx.slots.register(
          { name: 'conversation.hero.brand.mark', priority: 100 },
          HeroBrandMark,
        );
      });

      ctx.slots.inject('sidebar.brand.mark', function () {
        return ctx.slots.register(
          { name: 'sidebar.brand.mark', priority: 100 },
          SidebarBrandMark,
        );
      });

      ctx.slots.inject('sidebar.brand.name', function () {
        return ctx.slots.register(
          { name: 'sidebar.brand.name', priority: 100 },
          BrowseokayWordmark,
        );
      });

      ctx.effect(
        function () {
          return applyLocaleBrandOverrides(ctx.locale);
        },
        'browseokay-brand: locale copy overrides',
      );

      ctx.effect(installDocumentTitleSync, 'browseokay-brand: document title sync');
    }

    exports.inject = ['slots', 'locale'];
    exports.apply = apply;
    return module.exports;
  },
});
