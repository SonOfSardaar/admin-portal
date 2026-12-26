AdminPortal.registerPage('networks', async (root, api) => {

    const message = root.querySelector('#message');
    const form = root.querySelector('#settings');
    const saveButton = form.querySelector('button');
    const networkList = root.querySelector('#networks');
    const cancelEdit = root.querySelector('#cancel-edit');
    const passwordHint = root.querySelector('#wifi-password-hint');
    const scanButton = root.querySelector('#scan-networks');
    const scanResults = root.querySelector('#scan-results');
    const hostnameForm = root.querySelector('#hostname-settings');
    const staticFields = root.querySelector('#static-ip');
    let networks = [], editing = null, wifiBusy = false, maxNetworks = 16, hostnameLoaded = false;
    function updateIpFields() {
      const active = form.elements.ipMode.value === 'static';
      staticFields.hidden = !active;
      for (const name of ['address', 'gateway', 'subnet', 'dns']) {
        form.elements[name].disabled = wifiBusy || !active;
        form.elements[name].required = active;
      }
    }
    function editNetwork(index) {
      editing = index;
      const network = index === null ? null : networks[index];
      form.reset();
      form.elements.ssid.value = network ? network.ssid : '';
      form.elements.open.checked = !!network && !network.passwordSaved;
      form.elements.ipMode.value = network && network.staticIp ? 'static' : 'dhcp';
      for (const name of ['address', 'gateway', 'subnet', 'dns'])
        form.elements[name].value = network && network[name] ? network[name] : '';
      updateIpFields();
      form.elements.password.placeholder = network && network.passwordSaved ? 'Leave blank to keep saved password' : '';
      passwordHint.textContent = network && network.passwordSaved
        ? 'Leave blank to keep the saved password, or select an open network.'
        : 'Enter the password, or select an open network.';
      root.querySelector('#' + 'editor-title').textContent = network ? 'Edit network' : 'Add a network';
      cancelEdit.hidden = !network;
      form.elements.password.disabled = wifiBusy || form.elements.open.checked;
      renderNetworks();
    }
    form.elements.open.addEventListener('change', () => {
      form.elements.password.disabled = form.elements.open.checked;
      if (form.elements.open.checked) form.elements.password.value = '';
    });
    form.elements.ipMode.addEventListener('change', updateIpFields);
    hostnameForm.addEventListener('submit', async event => {
      event.preventDefault();
      await api.submit(hostnameForm, '/api/hostname', root.querySelector('#hostname-message'));
    });
    scanResults.addEventListener('change', () => {
      const selected = scanResults.selectedOptions[0];
      if (!selected || !selected.value) return;
      form.elements.ssid.value = selected.value;
      form.elements.open.checked = selected.dataset.open === 'true';
      form.elements.open.dispatchEvent(new Event('change'));
    });
    scanButton.addEventListener('click', async () => {
      setWifiBusy(true);
      message.textContent = 'Scanning nearby networks...';
      try {
        await api.request('/api/networks/scan', { method: 'POST' });
        for (let attempt = 0; attempt < 30; ++attempt) {
          await new Promise(resolve => setTimeout(resolve, 1000));
          const response = await api.request('/api/networks/scan');
          if (response.status === 202) continue;
          const result = await response.json();
          scanResults.replaceChildren(new Option('Select a network', ''));
          for (const network of result.networks) {
            const option = new Option(network.ssid + ' (' + network.rssi + ' dBm)', network.ssid);
            option.dataset.open = String(network.open);
            scanResults.add(option);
          }
          root.querySelector('#scan-label').hidden = false;
          message.textContent = result.networks.length
            ? 'Select a network or enter its name manually.' + (result.truncated ? ' Only the first 64 results are shown.' : '')
            : 'No networks found.';
          return;
        }
        throw new Error('Scan timed out.');
      } catch (error) {
        message.textContent = 'Could not scan networks: ' + error.message;
      } finally {
        setWifiBusy(false);
      }
    });
    cancelEdit.addEventListener('click', () => editNetwork(null));
    function renderNetworks() {
      networkList.replaceChildren();
      if (!networks.length) {
        const empty = document.createElement('p');
        empty.className = 'hint';
        empty.textContent = 'No networks saved yet.';
        networkList.append(empty);
      }
      networks.forEach((network, index) => {
        const row = document.createElement('div');
        row.className = 'network';
        const info = document.createElement('div');
        const name = document.createElement('span');
        name.className = 'network-name';
        name.textContent = network.ssid;
        const badge = document.createElement('span');
        badge.className = 'badge' + (network.enabled ? '' : ' off');
        badge.textContent = network.enabled ? 'Enabled' : 'Disabled';
        info.append(name, badge);
        const actions = document.createElement('div');
        actions.className = 'actions';
        for (const [label, action, style] of [
          ['Edit', 'edit', 'secondary'],
          [network.enabled ? 'Disable' : 'Enable', network.enabled ? 'disable' : 'enable', 'secondary'],
          ['Remove', 'remove', 'danger']
        ]) {
          const button = document.createElement('button');
          button.type = 'button';
          button.className = style;
          button.textContent = label;
          button.setAttribute('aria-label', label + ' ' + network.ssid);
          button.disabled = wifiBusy;
          button.addEventListener('click', () => action === 'edit' ? editNetwork(index) : changeNetwork(index, action));
          actions.append(button);
        }
        row.append(info, actions);
        networkList.append(row);
      });
      saveButton.disabled = wifiBusy || (editing === null && networks.length >= maxNetworks);
    }
    function setWifiBusy(busy) {
      wifiBusy = busy;
      form.elements.ssid.disabled = busy;
      form.elements.open.disabled = busy;
      form.elements.ipMode.disabled = busy;
      form.elements.password.disabled = busy || form.elements.open.checked;
      scanButton.disabled = busy;
      scanResults.disabled = busy;
      cancelEdit.disabled = busy;
      updateIpFields();
      renderNetworks();
    }
    async function refreshNetworks() {
      const response = await fetch('/api/networks', { cache: 'no-store' });
      if (!response.ok) throw new Error(await response.text());
      const config = await response.json();
      networks = config.networks;
      maxNetworks = config.maxNetworks;
      if (!hostnameLoaded) {
        hostnameForm.elements.hostname.value = config.hostname || '';
        hostnameLoaded = true;
      }
      hostnameForm.elements.hostname.disabled = !config.hostnameEditable;
      hostnameForm.querySelector('button').disabled = !config.hostnameEditable;
      editNetwork(null);
      renderNetworks();
      return config;
    }
    async function changeNetwork(index, action) {
      const network = networks[index];
      if (action === 'remove' && !confirm('Remove "' + network.ssid + '"?')) return;
      setWifiBusy(true);
      try {
        const body = new URLSearchParams({ index: String(index), originalSsid: network.ssid, action });
        const response = await fetch('/wifi', { method: 'POST', body });
        const text = await response.text();
        if (!response.ok) throw new Error(text);
        await refreshNetworks();
        message.textContent = text;
      } catch (error) {
        message.textContent = 'Error: ' + error.message;
      } finally {
        setWifiBusy(false);
      }
    }
    async function waitForResult() {
      for (let attempt = 0; attempt < 200; attempt++) {
        await new Promise(resolve => setTimeout(resolve, 2000));
        try {
          const response = await fetch('/status', { cache: 'no-store' });
          const text = await response.text();
          message.textContent = text;
          if (response.status !== 202) {
            await refreshNetworks();
            return;
          }
        } catch (error) {
          message.textContent = 'Connection interrupted. Reconnect and check the device display for the result.';
        }
      }
      message.textContent = 'Could not confirm the result here. Check the device display.';
    }
    form.addEventListener('submit', async event => {
      event.preventDefault();
      const data = new URLSearchParams(new FormData(form));
      data.set('password', form.elements.open.checked ? '' : form.elements.password.value);
      data.set('open', form.elements.open.checked ? '1' : '0');
      data.set('index', editing === null ? 'new' : String(editing));
      if (editing !== null) data.set('originalSsid', networks[editing].ssid);
      setWifiBusy(true);
      try {
        const response = await fetch('/save', { method: 'POST', body: data });
        message.textContent = await response.text();
        if (response.status === 202) await waitForResult();
        else if (!response.ok) message.textContent = 'Error: ' + message.textContent;
      } catch (error) {
        message.textContent = 'Connection interrupted. Check the device display for the result.';
      } finally {
        setWifiBusy(false);
      }
    });

    try {
      await refreshNetworks();
      const status = await fetch('/status', { cache: 'no-store' });
      if (status.status === 202) {
        setWifiBusy(true);
        message.textContent = await status.text();
        try { await waitForResult(); } finally { setWifiBusy(false); }
      } else if (status.status !== 200 && status.status !== 409) {
        throw new Error(await status.text());
      }
    } catch (error) {
      message.textContent = 'Could not load Wi-Fi networks: ' + error.message;
      setWifiBusy(true);
      throw error;
    }

});
