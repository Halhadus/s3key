// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
const inFlight = new Set();
browser.runtime.onMessage.addListener(async (message, sender) => {
  if (sender.id !== browser.runtime.id || sender.tab || !['list', 'fill', 'totp', 'open', 'open_vault', 'lock', 'status', 'scan_otp', 'new_login', 'edit_login'].includes(message.action)) return;
  if (['open', 'open_vault', 'lock', 'status'].includes(message.action)) return browser.runtime.sendNativeMessage('rocks.halhadus.s3key', {action: message.action});
  const [tab] = await browser.tabs.query({active: true, currentWindow: true});
  if (!tab?.id || inFlight.has(tab.id)) return {error: 'An autofill request is already running'};
  let page; try { page = new URL(tab.url); } catch (_) { return {error: 'Use an HTTP(S) page'}; }
  if (!['https:', 'http:'].includes(page.protocol) || page.username || page.password) return {error: 'Use an HTTP(S) page'};
  if (message.action === 'list') return browser.runtime.sendNativeMessage('rocks.halhadus.s3key', {action: 'list', url: tab.url});
  inFlight.add(tab.id);
  try {
    const editor = ['new_login', 'edit_login', 'scan_otp'].includes(message.action), scan = message.action === 'scan_otp' || message.action === 'new_login' && message.scan === true;
    if (editor && !scan) { const result = await browser.runtime.sendNativeMessage('rocks.halhadus.s3key', {action: message.action, url: tab.url, ...(message.action === 'edit_login' ? {slot: message.slot, entry_id: message.entry_id} : {})}); if (result.error) throw new Error(result.error); if (result.opened !== true) throw new Error('Login editor was not opened'); return {opened: true}; }
    await browser.tabs.executeScript(tab.id, {file: 'fill.js', frameId: 0});
    const document = await browser.tabs.sendMessage(tab.id, {action: 's3key-document', url: tab.url}, {frameId: 0});
    if (!document?.token) throw new Error('The page changed');
    if (scan) {
      const captured = await browser.tabs.captureVisibleTab(tab.windowId, {format: 'png'}), prefix = 'data:image/png;base64,';
      const [active] = await browser.tabs.query({active: true, currentWindow: true}); const identity = await browser.tabs.sendMessage(tab.id, {action: 's3key-document', url: tab.url}, {frameId: 0});
      if (active?.id !== tab.id || active.url !== tab.url || identity?.token !== document.token) throw new Error('The page changed');
      if (typeof captured !== 'string' || !captured.startsWith(prefix) || captured.length > prefix.length + 5592412) throw new Error('QR image exceeds capacity');
      const result = await browser.runtime.sendNativeMessage('rocks.halhadus.s3key', {action: message.action, url: tab.url, ...(message.action === 'scan_otp' ? {slot: message.slot, entry_id: message.entry_id} : {}), image: captured.slice(prefix.length)});
      if (result.error) throw new Error(result.error); if (result.opened !== true) throw new Error('Login editor was not opened'); return {opened: true};
    }
    const response = await browser.runtime.sendNativeMessage('rocks.halhadus.s3key', {action: message.action, url: tab.url, slot: message.slot, entry_id: message.entry_id});
    if (response.error) throw new Error(response.error);
    const current = await browser.tabs.get(tab.id);
    if (current.url !== tab.url || response.url !== tab.url || response.origin !== page.origin) throw new Error('The page changed');
    if (response.expires_at && response.expires_at <= Date.now()) { if (message.action === 'totp') throw new Error('TOTP expired; request a new code'); delete response.totp; response.warning = 'TOTP expired; login filled without TOTP'; }
    const filled = await browser.tabs.sendMessage(tab.id, {action: 's3key-fill', token: document.token, url: tab.url, origin: page.origin, username: response.username, password: response.password, totp: response.totp}, {frameId: 0});
    if (!filled) throw new Error('The page changed');
    return {filled: filled.count ?? 0, warning: response.warning};
  } catch (error) { return {error: error.message || 'S3Key client is unavailable'}; }
  finally { inFlight.delete(tab.id); }
});
