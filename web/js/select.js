/*
 * select.js - rounded, animated dropdowns for every <select> on the site.
 *
 * The real <select> stays in the page (hidden but still focusable for form
 * validation). Page scripts keep using select.value, options and "change"
 * events exactly as before; this file only draws a nicer control on top
 * and keeps it in sync.
 */
(function () {
    var openState = null;           // { wrap, select, panel }
    var uid = 0;

    var CHEVRON = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M5.5 7.5 10 12l4.5-4.5"/></svg>';
    var CHECK = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="m5 10.5 3.2 3.2L15 7"/></svg>';

    function labelOf(select) {
        var option = select.options[select.selectedIndex];
        return option ? option.textContent.trim() : '';
    }

    function refresh(select) {
        var wrap = select._mmWrap;
        if (!wrap) return;
        var text = labelOf(select);
        var placeholder = !select.value && select.selectedIndex <= 0;
        wrap._value.textContent = text || 'Select…';
        wrap._button.classList.toggle('is-placeholder', placeholder);
        wrap._button.disabled = select.disabled;
        wrap.classList.toggle('is-disabled', select.disabled);
        if (openState && openState.select === select) buildOptions(select);
    }

    function buildOptions(select) {
        var panel = select._mmWrap._panel;
        panel.innerHTML = '';
        var index = 0;

        function addOption(option, inGroup) {
            var item = document.createElement('div');
            item.className = 'mm-option' + (inGroup ? ' in-group' : '');
            item.setAttribute('role', 'option');
            item.dataset.index = String(option.index);
            item.style.setProperty('--i', String(Math.min(index++, 12)));
            item.innerHTML = '<span></span>' + CHECK;
            item.firstChild.textContent = option.textContent.trim();
            if (option.selected) {
                item.classList.add('selected');
                item.setAttribute('aria-selected', 'true');
            }
            if (option.disabled) item.classList.add('disabled');
            panel.appendChild(item);
        }

        for (var i = 0; i < select.children.length; i++) {
            var child = select.children[i];
            if (child.tagName === 'OPTGROUP') {
                var head = document.createElement('div');
                head.className = 'mm-group';
                head.textContent = child.label;
                panel.appendChild(head);
                for (var j = 0; j < child.children.length; j++) addOption(child.children[j], true);
            } else if (child.tagName === 'OPTION') {
                addOption(child, false);
            }
        }

        if (!panel.children.length) {
            panel.innerHTML = '<div class="mm-empty">No options</div>';
        }
    }

    function place(wrap) {
        var panel = wrap._panel;
        var rect = wrap._button.getBoundingClientRect();
        var viewH = window.innerHeight;
        var below = viewH - rect.bottom - 12;
        var above = rect.top - 12;
        var wanted = Math.min(panel.scrollHeight || 300, 300);
        var up = below < Math.min(wanted, 200) && above > below;
        var maxH = Math.max(120, Math.min(300, up ? above : below));

        panel.style.left = rect.left + 'px';
        panel.style.width = Math.max(rect.width, 180) + 'px';
        panel.style.maxHeight = maxH + 'px';
        if (up) {
            panel.style.top = '';
            panel.style.bottom = (viewH - rect.top + 6) + 'px';
        } else {
            panel.style.bottom = '';
            panel.style.top = (rect.bottom + 6) + 'px';
        }
        wrap.classList.toggle('drop-up', up);
    }

    function setActive(panel, item) {
        var old = panel.querySelector('.mm-option.active');
        if (old) old.classList.remove('active');
        if (item) {
            item.classList.add('active');
            item.scrollIntoView({ block: 'nearest' });
        }
    }

    function open(select) {
        if (select.disabled) return;
        if (openState && openState.select === select) { close(); return; }
        close();
        var wrap = select._mmWrap;
        buildOptions(select);
        wrap.classList.add('open');
        wrap._button.setAttribute('aria-expanded', 'true');
        place(wrap);
        openState = { wrap: wrap, select: select, panel: wrap._panel };
        setActive(wrap._panel, wrap._panel.querySelector('.mm-option.selected') ||
                               wrap._panel.querySelector('.mm-option:not(.disabled)'));
    }

    function close(focusButton) {
        if (!openState) return;
        var wrap = openState.wrap;
        wrap.classList.remove('open');
        wrap._button.setAttribute('aria-expanded', 'false');
        openState = null;
        if (focusButton) wrap._button.focus();
    }

    function choose(select, index) {
        var option = select.options[index];
        if (!option || option.disabled) return;
        var changed = select.selectedIndex !== index;
        select.selectedIndex = index;
        refresh(select);
        close(true);
        if (changed) {
            select.dispatchEvent(new Event('input', { bubbles: true }));
            select.dispatchEvent(new Event('change', { bubbles: true }));
        }
    }

    function moveActive(step) {
        var panel = openState.panel;
        var items = Array.prototype.slice.call(panel.querySelectorAll('.mm-option:not(.disabled)'));
        if (!items.length) return;
        var current = panel.querySelector('.mm-option.active');
        var pos = items.indexOf(current);
        pos = pos < 0 ? 0 : Math.max(0, Math.min(items.length - 1, pos + step));
        setActive(panel, items[pos]);
    }

    function enhance(select) {
        if (select._mmWrap || select.multiple || select.size > 1 || select.hasAttribute('data-native')) return;

        var wrap = document.createElement('div');
        wrap.className = 'mm-select';

        var button = document.createElement('button');
        button.type = 'button';
        button.className = 'mm-select-button';
        button.setAttribute('aria-haspopup', 'listbox');
        button.setAttribute('aria-expanded', 'false');
        var id = select.id || ('mm-select-' + (++uid));
        if (select.getAttribute('aria-label')) button.setAttribute('aria-label', select.getAttribute('aria-label'));
        button.innerHTML = '<span class="mm-select-value"></span><span class="mm-chevron">' + CHEVRON + '</span>';

        var panel = document.createElement('div');
        panel.className = 'mm-select-panel';
        panel.setAttribute('role', 'listbox');
        panel.id = id + '-list';
        button.setAttribute('aria-controls', panel.id);

        select.parentNode.insertBefore(wrap, select);
        wrap.appendChild(select);
        wrap.appendChild(button);
        wrap.appendChild(panel);
        select.classList.add('mm-native');
        select.tabIndex = -1;

        wrap._button = button;
        wrap._panel = panel;
        wrap._value = button.firstChild;
        select._mmWrap = wrap;

        /* Clicking the field's <label> opens the dropdown. */
        if (select.id) {
            var labels = document.querySelectorAll('label[for="' + select.id + '"]');
            for (var i = 0; i < labels.length; i++) {
                labels[i].addEventListener('click', function (event) {
                    event.preventDefault();
                    button.focus();
                });
            }
        }

        button.addEventListener('click', function () { open(select); });
        button.addEventListener('keydown', function (event) {
            var isOpen = openState && openState.select === select;
            if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
                event.preventDefault();
                if (!isOpen) open(select); else moveActive(event.key === 'ArrowDown' ? 1 : -1);
            } else if (event.key === 'Enter' || event.key === ' ') {
                event.preventDefault();
                if (!isOpen) { open(select); return; }
                var active = panel.querySelector('.mm-option.active');
                if (active) choose(select, Number(active.dataset.index));
            } else if (event.key === 'Escape' || event.key === 'Tab') {
                if (isOpen) { if (event.key === 'Escape') event.preventDefault(); close(event.key === 'Escape'); }
            } else if (isOpen && event.key.length === 1) {
                var letter = event.key.toLowerCase();
                var items = panel.querySelectorAll('.mm-option:not(.disabled)');
                for (var k = 0; k < items.length; k++) {
                    if (items[k].textContent.trim().toLowerCase().indexOf(letter) === 0) { setActive(panel, items[k]); break; }
                }
            }
        });

        panel.addEventListener('mousedown', function (event) { event.preventDefault(); });
        panel.addEventListener('click', function (event) {
            var item = event.target.closest('.mm-option');
            if (item && !item.classList.contains('disabled')) choose(select, Number(item.dataset.index));
        });
        panel.addEventListener('mousemove', function (event) {
            var item = event.target.closest('.mm-option:not(.disabled)');
            if (item && !item.classList.contains('active')) setActive(panel, item);
        });

        /* The form's invalid event focuses our button instead of the hidden select. */
        select.addEventListener('invalid', function () {
            wrap.classList.add('invalid');
            button.focus();
        });
        select.addEventListener('change', function () {
            wrap.classList.remove('invalid');
            refresh(select);
        });

        /* Page scripts rebuild options at any time: keep the label in sync. */
        new MutationObserver(function () { refresh(select); })
            .observe(select, { childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ['disabled', 'selected', 'label'] });

        refresh(select);
    }

    /* select.value = "3" in page code does not fire events, so watch the setters. */
    function hook(proto, name) {
        var desc = Object.getOwnPropertyDescriptor(proto, name);
        if (!desc || !desc.set) return;
        Object.defineProperty(proto, name, {
            configurable: true,
            enumerable: desc.enumerable,
            get: desc.get,
            set: function (value) {
                desc.set.call(this, value);
                var select = this.tagName === 'OPTION' ? this.parentNode && this.parentNode.closest && this.parentNode.closest('select') : this;
                if (select && select._mmWrap) refresh(select);
            }
        });
    }
    hook(HTMLSelectElement.prototype, 'value');
    hook(HTMLSelectElement.prototype, 'selectedIndex');
    hook(HTMLSelectElement.prototype, 'disabled');
    hook(HTMLOptionElement.prototype, 'selected');

    function enhanceAll(scope) {
        var selects = (scope || document).querySelectorAll('select');
        for (var i = 0; i < selects.length; i++) enhance(selects[i]);
    }

    document.addEventListener('mousedown', function (event) {
        if (openState && !openState.wrap.contains(event.target)) close();
    });
    window.addEventListener('resize', function () { close(); });
    document.addEventListener('scroll', function (event) {
        if (openState && !openState.panel.contains(event.target)) place(openState.wrap);
    }, true);

    function start() {
        enhanceAll(document);
        new MutationObserver(function (records) {
            for (var i = 0; i < records.length; i++) {
                var added = records[i].addedNodes;
                for (var j = 0; j < added.length; j++) {
                    var node = added[j];
                    if (node.nodeType !== 1) continue;
                    if (node.tagName === 'SELECT') enhance(node);
                    else if (node.querySelector) enhanceAll(node);
                }
            }
        }).observe(document.body, { childList: true, subtree: true });
    }

    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', start);
    else start();

    window.MarketMindSelect = { refresh: refresh, enhance: enhance };
})();
