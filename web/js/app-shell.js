const path = window.location.pathname;
const current = path.split('/').pop() || 'dashboard.html';
const links = [
  ['dashboard.html','⌂','Overview'],['businesses.html','▣','Businesses'],['inventory.html','▦','Inventory'],
  ['finance.html','◒','Finance'],['simulation.html','⌁','Simulation']
];
const header = document.querySelector('.topbar');
if (header && !['login.html','register.html','index.html'].includes(current)) {
  const shell = document.createElement('aside');
  shell.className = 'app-sidebar';
  shell.innerHTML = `<a class="sidebar-brand" href="/dashboard.html"><span class="brand-mark">M</span><span>Market<span>Mind</span><small>BUSINESS WORKSPACE</small></span></a>
    <div class="sidebar-label">WORKSPACE</div><nav class="sidebar-nav">${links.map(([href,icon,label])=>`<a href="/${href}" class="${current===href?'active':''}"><span class="nav-icon">${icon}</span><span>${label}</span>${current===href?'<i></i>':''}</a>`).join('')}</nav>
    <div class="sidebar-bottom"><div class="sidebar-help"><span>✦</span><strong>Make smarter moves.</strong><small>Your business, in focus.</small></div><button class="sidebar-logout" id="sidebarLogout">↪ <span>Log out</span></button></div>`;
  document.body.prepend(shell);
  header.classList.add('app-topbar-hidden');
  const logout = document.getElementById('logoutButton');
  const sideLogout = shell.querySelector('#sidebarLogout');
  if (logout && sideLogout) sideLogout.addEventListener('click',()=>logout.click());
  const main = document.querySelector('main');
  if (main) main.classList.add('app-main-offset');
}
