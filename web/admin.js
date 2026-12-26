AdminPortal.registerPage('admin', async (root, api) => {
  const form = root.querySelector('#admin-password-form');
  const message = root.querySelector('#admin-password-message');
  const currentPassword = form.elements.currentPassword;
  const currentPasswordLabel = root.querySelector('#current-password-label');
  const status = await api.config('/api/admin/status');
  currentPassword.required = status.passwordConfigured;
  currentPasswordLabel.hidden = !status.passwordConfigured;
  try {
    const config = await api.config('/api/networks');
    root.querySelector('#ap-password-card').hidden = !config.apPasswordEditable;
  } catch (error) {
    if (!error.message.includes('Not found')) throw error;
  }
  form.addEventListener('submit', async event => {
    event.preventDefault();
    if (await api.submit(form, '/api/admin/password', message)) {
      form.reset();
      window.location.reload();
    }
  });
  const apForm = root.querySelector('#ap-password-form');
  apForm.addEventListener('submit', async event => {
    event.preventDefault();
    await api.submit(apForm, '/api/ap-password', root.querySelector('#ap-password-message'));
  });
});
