/*
 * app-shell.js - shared navigation for every signed-in page.
 * Desktop: sidebar on the left. Phone: top bar + bottom tab bar.
 */
const path = window.location.pathname;
const current = path.split('/').pop() || 'dashboard.html';

const links = [
  ['dashboard.html', '⌂', 'Overview'],
  ['sales.html', '◎', 'Sales'],
  ['inventory.html', '▦', 'Inventory'],
  ['finance.html', '◒', 'Finance'],
  ['simulation.html', '⌁', 'Simulation'],
  ['businesses.html', '▣', 'Businesses']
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
    `<a href="/${href}" class="${current === href ? 'active' : ''}"><b>${icon}</b>${label}</a>`).join('');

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
