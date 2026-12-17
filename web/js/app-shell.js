/*
 * app-shell.js - shared navigation for every signed-in page.
 * Desktop: sidebar on the left. Phone: top bar + bottom tab bar.
 */
const path = window.location.pathname;
const current = path.split('/').pop() || 'dashboard.html';

const ICONS = {
  home: '<path d="M4 10.5 12 4l8 6.5V20a1 1 0 0 1-1 1h-5v-6h-4v6H5a1 1 0 0 1-1-1z"/>',
  sales: '<path d="M4 5h2l2 10h10l2-7H7.2"/><circle cx="9.5" cy="19" r="1.4"/><circle cx="17" cy="19" r="1.4"/>',
  inventory: '<path d="M4 8 12 4l8 4v8l-8 4-8-4z"/><path d="M4 8l8 4 8-4M12 12v8"/>',
  finance: '<rect x="3.5" y="6" width="17" height="12" rx="2.5"/><circle cx="12" cy="12" r="2.6"/><path d="M7 9.5v5M17 9.5v5"/>',
  simulation: '<path d="M4 18l5-6 4 3 7-9"/><path d="M15 6h5v5"/>',
  businesses: '<path d="M4 20V9l8-5 8 5v11"/><path d="M9 20v-6h6v6M3 20h18"/>'
};
const icon = (name) => `<svg class="nav-svg" viewBox="0 0 24 24" aria-hidden="true">${ICONS[name]}</svg>`;

const links = [
  ['dashboard.html', icon('home'), 'Overview'],
  ['sales.html', icon('sales'), 'Sales'],
  ['inventory.html', icon('inventory'), 'Inventory'],
  ['finance.html', icon('finance'), 'Finance'],
  ['simulation.html', icon('simulation'), 'Simulation'],
  ['businesses.html', icon('businesses'), 'Businesses']
];

const header = document.querySelector('.topbar');
const publicPages = ['login.html', 'register.html', 'index.html', ''];

if (header && !publicPages.includes(current)) {
  const ui = window.MarketMindUI || { logo: '', wordmark: 'MarketMind', bindToggles() {} };
  const brand = `<a class="sidebar-brand" href="/dashboard.html">${ui.logo}<span class="brand-text">${ui.wordmark}<small>BUSINESS WORKSPACE</small></span></a>`;
  const themeButton = `<button class="theme-switch" type="button" data-theme-toggle aria-label="Toggle dark mode"></button>`;

  const sidebar = document.createElement('aside');
  sidebar.className = 'app-sidebar';
  sidebar.innerHTML = `${brand}
    <div class="sidebar-label">WORKSPACE</div>
    <nav class="sidebar-nav">${links.map(([href, icon, label]) =>
      `<a href="/${href}" class="${current === href ? 'active' : ''}"><span class="nav-icon">${icon}</span><span>${label}</span></a>`).join('')}</nav>
    <div class="sidebar-bottom">
      <div class="sidebar-help"><span>✦</span><strong>Make smarter moves.</strong><small>Record sales, watch stock, test prices.</small></div>
      <div class="sidebar-theme"><span>Appearance</span>${themeButton}</div>
      <button class="sidebar-logout" type="button" data-logout>↪ <span>Log out</span></button>
    </div>`;

  const mobileHeader = document.createElement('header');
  mobileHeader.className = 'mobile-header';
  mobileHeader.innerHTML = `${brand}<div class="mobile-header-actions">${themeButton}<button class="mini-btn" type="button" data-logout>Log out</button></div>`;

  const tabs = document.createElement('nav');
  tabs.className = 'mobile-tabs';
  tabs.innerHTML = links.map(([href, icon, label]) =>
    `<a href="/${href}" class="${current === href ? 'active' : ''}" aria-label="${label}" title="${label}">${icon}</a>`).join('');

  document.body.prepend(mobileHeader);
  document.body.prepend(sidebar);
  document.body.append(tabs);
  header.classList.add('app-topbar-hidden');

  const logout = document.getElementById('logoutButton');
  document.querySelectorAll('[data-logout]').forEach(button =>
    button.addEventListener('click', () => logout && logout.click()));

  ui.bindToggles(document);

  const main = document.querySelector('main');
  if (main) main.classList.add('app-main-offset');
}
