(() => {
  const initializers = new Map();
  const api = {
    registerPage(id, initialize) {
      if (initializers.has(id)) throw new Error('Duplicate page initializer: ' + id);
      initializers.set(id, initialize);
    },
    async request(path, options = {}) {
      const response = await fetch(path, { cache: 'no-store', ...options });
      if (!response.ok) throw new Error(await response.text());
      return response;
    },
    async config(path) { return (await api.request(path)).json(); },
    async submit(form, path, message, body = new URLSearchParams(new FormData(form))) {
      const button = form.querySelector('button[type=submit]');
      button.disabled = true;
      try {
        message.textContent = await (await api.request(path, { method: 'POST', body })).text();
        return true;
      } catch (error) {
        message.textContent = 'Error: ' + error.message;
        return false;
      } finally {
        button.disabled = false;
      }
    }
  };
  window.AdminPortal = api;
  const tabs = document.getElementById('portal-tabs');
  const pages = document.getElementById('portal-pages');
  const message = document.getElementById('portal-message');
  const mounted = new Map();
  let selected;
  async function mount(tab, panel) {
    const response = await api.request(tab.page);
    const template = document.createElement('template');
    template.innerHTML = await response.text();
    if (template.content.querySelector('script')) throw new Error('Page fragments cannot contain scripts.');
    panel.replaceChildren(template.content);
    if (!initializers.has(tab.id)) {
      await new Promise((resolve, reject) => {
        const script = document.createElement('script');
        script.src = tab.script;
        script.onload = () => { script.remove(); resolve(); };
        script.onerror = () => { script.remove(); reject(new Error('Could not load ' + tab.script)); };
        document.head.append(script);
      });
    }
    const initialize = initializers.get(tab.id);
    if (!initialize) throw new Error('Missing initializer for ' + tab.id);
    await initialize(panel, api);
  }
  async function select(tab) {
    selected = tab.id;
    message.textContent = '';
    for (const button of tabs.children) {
      const active = button.dataset.tab === selected;
      button.setAttribute('aria-selected', String(active));
      button.tabIndex = active ? 0 : -1;
    }
    for (const panel of pages.children) panel.hidden = panel.dataset.tab !== selected;
    let panel = document.getElementById('page-' + tab.id);
    if (!panel) {
      panel = document.createElement('section');
      panel.id = 'page-' + tab.id;
      panel.dataset.tab = tab.id;
      panel.setAttribute('role', 'tabpanel');
      panel.setAttribute('aria-labelledby', 'tab-' + tab.id);
      pages.append(panel);
    }
    if (!mounted.has(tab.id)) {
      const pending = mount(tab, panel).catch(error => {
        mounted.delete(tab.id);
        throw error;
      });
      mounted.set(tab.id, pending);
    }
    try { await mounted.get(tab.id); }
    catch (error) { if (selected === tab.id) message.textContent = 'Could not load page: ' + error.message; }
  }
  async function start() {
    try {
      const config = await api.config('/api/portal/tabs');
      document.title = config.title;
      document.getElementById('portal-title').textContent = config.title;
      document.getElementById('portal-description').textContent = config.description;
      if (!config.tabs.length) throw new Error('No settings pages registered.');
      for (const tab of config.tabs) {
        const button = document.createElement('button');
        button.type = 'button';
        button.id = 'tab-' + tab.id;
        button.dataset.tab = tab.id;
        button.setAttribute('role', 'tab');
        button.setAttribute('aria-controls', 'page-' + tab.id);
        button.textContent = tab.title;
        button.addEventListener('click', () => select(tab));
        button.addEventListener('keydown', event => {
          const index = config.tabs.indexOf(tab);
          let next;
          if (event.key === 'ArrowRight') next = (index + 1) % config.tabs.length;
          if (event.key === 'ArrowLeft') next = (index - 1 + config.tabs.length) % config.tabs.length;
          if (event.key === 'Home') next = 0;
          if (event.key === 'End') next = config.tabs.length - 1;
          if (next === undefined) return;
          event.preventDefault();
          tabs.children[next].focus();
          select(config.tabs[next]);
        });
        tabs.append(button);
      }
      await select(config.tabs[0]);
    } catch (error) {
      message.textContent = 'Could not load portal: ' + error.message;
    }
  }
  start();
})();
