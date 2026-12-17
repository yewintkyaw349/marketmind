/*
 * theme.js - light / dark mode and the MarketMind logo.
 * Loaded as a normal script in <head> so the saved theme is applied
 * before the page is painted (no flash of the wrong colours).
 */
(function () {
    var KEY = 'marketmind_theme';
    var root = document.documentElement;

    function savedTheme() {
        try {
            var value = localStorage.getItem(KEY);
            if (value === 'light' || value === 'dark') return value;
        } catch (e) { /* storage blocked */ }
        return 'light';
    }

    function paintMeta(theme) {
        var meta = document.querySelector('meta[name="theme-color"]');
        if (meta) meta.setAttribute('content', theme === 'dark' ? '#0d1a2d' : '#f3efe6');
    }

    function apply(theme) {
        root.setAttribute('data-theme', theme);
        paintMeta(theme);
        var buttons = document.querySelectorAll('[data-theme-toggle]');
        for (var i = 0; i < buttons.length; i++) {
            buttons[i].setAttribute('aria-pressed', theme === 'dark' ? 'true' : 'false');
            buttons[i].setAttribute('title', theme === 'dark' ? 'Switch to light mode' : 'Switch to dark mode');
        }
    }

    function toggle() {
        var next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
        root.classList.add('theme-switching');
        apply(next);
        try { localStorage.setItem(KEY, next); } catch (e) { /* ignore */ }
        window.setTimeout(function () { root.classList.remove('theme-switching'); }, 400);
    }

    apply(savedTheme());

    /* The logo: two parallel zig-zag strokes. Uses currentColor. */
    var LOGO =
        '<svg class="mm-logo" viewBox="0 0 392 185" aria-hidden="true">' +
        '<path fill="currentColor" d="M138 129 L178.2 78.8 L224 133.6 L336.4 0 L310.3 0 L224 102.4 L177.8 47.2 L138 97 L97.2 46 L5.4 185 L29.4 185 L98.8 80Z M139.2 185 L140.8 185 L180.2 135.8 L221.3 185 L230.7 185 L386.4 0 L360.3 0 L226 159.4 L179.8 104.2 L140 154 L99.2 103 L45.1 185 L69.1 185 L100.8 137Z"/></svg>';

    var WORDMARK = '<span class="mm-wordmark"><span>Market</span><b>Mind</b></span>';

    /* Toggle button: a sun/moon switch that slides. */
    var TOGGLE =
        '<span class="theme-switch-track"><span class="theme-switch-thumb">' +
        '<svg class="i-sun" viewBox="0 0 24 24"><circle cx="12" cy="12" r="4.2"/><path d="M12 2.5v2.2M12 19.3v2.2M2.5 12h2.2M19.3 12h2.2M5.3 5.3l1.6 1.6M17.1 17.1l1.6 1.6M5.3 18.7l1.6-1.6M17.1 6.9l1.6-1.6"/></svg>' +
        '<svg class="i-moon" viewBox="0 0 24 24"><path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"/></svg>' +
        '</span></span>';

    window.MarketMindUI = {
        logo: LOGO,
        wordmark: WORDMARK,
        toggleMarkup: TOGGLE,
        toggleTheme: toggle,
        bindToggles: function (scope) {
            var buttons = (scope || document).querySelectorAll('[data-theme-toggle]:not([data-bound])');
            for (var i = 0; i < buttons.length; i++) {
                buttons[i].setAttribute('data-bound', '1');
                if (!buttons[i].innerHTML.trim()) buttons[i].innerHTML = TOGGLE;
                buttons[i].addEventListener('click', toggle);
            }
            apply(root.getAttribute('data-theme'));
        }
    };

    document.addEventListener('DOMContentLoaded', function () {
        /* Brand links on the login / register / landing pages. */
        var brands = document.querySelectorAll('.brand');
        for (var i = 0; i < brands.length; i++) {
            brands[i].innerHTML = LOGO + WORDMARK;
        }

        /* Public pages get a floating switch in the corner. */
        if (document.querySelector('.auth-layout') && !document.querySelector('[data-theme-toggle]')) {
            var button = document.createElement('button');
            button.type = 'button';
            button.className = 'theme-switch floating';
            button.setAttribute('data-theme-toggle', '');
            button.setAttribute('aria-label', 'Toggle dark mode');
            document.body.appendChild(button);
        }

        window.MarketMindUI.bindToggles();
    });
})();
