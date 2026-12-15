// SPDX-License-Identifier: GPL-3.0-or-later
(() => {
  'use strict';
  if (window.s3keyInstalled) return;
  window.s3keyInstalled = true;
  const documentToken = Array.from(crypto.getRandomValues(new Uint8Array(16)), byte => byte.toString(16).padStart(2, '0')).join('');
  browser.runtime.onMessage.addListener(message => {
    if (message.action === 's3key-document' && window === window.top && message.url === location.href) return Promise.resolve({token: documentToken});
    if (message.action !== 's3key-fill' || message.token !== documentToken || location.origin !== message.origin || window !== window.top || !['https:', 'http:'].includes(location.protocol) || message.url !== location.href) return;
    const inputs = [...document.querySelectorAll('input')].filter(input => !input.disabled && !input.readOnly && input.getClientRects().length && getComputedStyle(input).visibility !== 'hidden');
    const passwords = typeof message.password === 'string' ? inputs.filter(input => input.type === 'password' && input.autocomplete !== 'new-password') : [];
    const password = passwords.includes(document.activeElement) ? document.activeElement : passwords.length === 1 ? passwords[0] : null;
    const form = password?.form ?? document.activeElement?.form ?? null;
    const local = inputs.filter(input => input.form === form);
    let count = 0;
    const set = (input, value) => {
      if (!input || typeof value !== 'string') return;
      Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set.call(input, value);
      count++; input.dispatchEvent(new Event('input', {bubbles: true})); input.dispatchEvent(new Event('change', {bubbles: true}));
    };
    if (password) {
      const usernames = local.filter(input => input.autocomplete === 'username' || input.type === 'email');
      const username = usernames.length === 1 ? usernames[0] : local.filter(input => input.type === 'text' && (input.compareDocumentPosition(password) & Node.DOCUMENT_POSITION_FOLLOWING)).pop();
      set(username, message.username); set(password, message.password);
    }
    if (!password) {
      const usernames = local.filter(input => input.autocomplete === 'username' || input.type === 'email');
      if (usernames.length === 1) set(usernames[0], message.username);
    }
    const codes = local.filter(input => input.autocomplete === 'one-time-code' || /^(?:otp|totp|verification[-_]?code|auth[-_]?code)$/i.test(input.name || input.id || ''));
    if (codes.length === 1) set(codes[0], message.totp);
    return Promise.resolve({count});
  });
})();
