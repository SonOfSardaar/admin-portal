AdminPortal.registerPage('admin', async (root, api) => {
  const form = root.querySelector('#admin-password-form');
  const message = root.querySelector('#admin-password-message');
  form.addEventListener('submit', async event => {
    event.preventDefault();
    if (await api.submit(form, '/api/admin/password', message)) {
      form.reset();
      window.location.reload();
    }
  });
});
