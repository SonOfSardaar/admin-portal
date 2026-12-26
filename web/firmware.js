AdminPortal.registerPage('firmware', async (root, api) => {
    const bluetoothStatus = root.querySelector('#bluetooth-status');
    function showBluetoothStatus(config) {
      if (config.bluetoothStatus === 'ready')
        bluetoothStatus.textContent = 'Bluetooth firmware upload ready: ' + config.bluetoothName;
      else if (config.bluetoothStatus === 'starting')
        bluetoothStatus.textContent = 'Bluetooth firmware upload is starting.';
      else if (config.bluetoothStatus === 'error')
        bluetoothStatus.textContent = 'Bluetooth firmware upload failed to start; check the serial log.';
      else if (config.bluetoothStatus === 'disabled')
        bluetoothStatus.textContent = 'Bluetooth firmware upload is disabled in this build.';
      else
        bluetoothStatus.textContent = 'Bluetooth firmware status is unavailable.';
    }
    async function pollBluetoothStatus() {
      try {
        const response = await fetch('/api/firmware', { cache: 'no-store' });
        if (!response.ok) throw new Error(await response.text());
        const config = await response.json();
        bluetoothStatus.hidden = !config.bluetoothStatus;
        if (config.bluetoothStatus) showBluetoothStatus(config);
        if (config.bluetoothStatus === 'starting') setTimeout(pollBluetoothStatus, 5000);
      } catch (error) {
        bluetoothStatus.hidden = false;
        bluetoothStatus.textContent = 'Could not load Bluetooth status: ' + error.message;
      }
    }
    const updateForm = root.querySelector('#' + 'update');
    const updateMessage = root.querySelector('#' + 'update-message');
    updateForm.addEventListener('submit', event => {
      event.preventDefault();
      const button = updateForm.querySelector('button');
      const request = new XMLHttpRequest();
      button.disabled = true;
      updateMessage.textContent = 'Uploading firmware...';
      request.open('POST', '/update');
      request.timeout = 120000;
      request.upload.onprogress = progress => {
        if (progress.lengthComputable) {
          updateMessage.textContent = 'Uploading: ' + Math.floor(progress.loaded * 100 / progress.total) + '%';
        }
      };
      request.onload = () => {
        updateMessage.textContent = (request.status === 200 ? '' : 'Error: ') + request.responseText;
        button.disabled = false;
      };
      request.onerror = request.ontimeout = () => {
        updateMessage.textContent = 'Connection interrupted. Check the device before retrying.';
        button.disabled = false;
      };
      request.send(new FormData(updateForm));
    });

    root.querySelector('#reboot').addEventListener('click', async () => {
      const message = root.querySelector('#reboot-message');
      try { message.textContent = await (await api.request('/reboot', { method: 'POST' })).text(); }
      catch (error) { message.textContent = 'Error: ' + error.message; }
    });
    await pollBluetoothStatus();

});
