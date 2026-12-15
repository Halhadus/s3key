// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
let pageUrl, entries = [], all = false, busy = false, revision = 0, vaultRevision, state = 'checking', checkingStatus = false, loaded = false, pageSupported = false;
const element = id => document.getElementById(id), status = message => { element('status').textContent = message; };
async function send(action, slot, entry_id, scan = false) { const result = await browser.runtime.sendMessage({action, slot, entry_id, scan}); if (!result || result.error) throw new Error(result?.error || 'S3Key did not respond'); return result; }
async function openEditor(action, row, scan = false) { if (busy || state !== 'unlocked' || !pageSupported) return; const current = ++revision; busy = true; render(); status(scan ? 'Scanning the visible page…' : 'Opening login editor…'); try { const result = await send(action, row?.slot, row?.entry_id, scan); if (current === revision) { if (result.opened !== true) throw new Error('Login editor was not opened'); status(scan ? 'Review and create the TOTP account in S3Key, then save the login.' : 'Create or edit the login in S3Key, then save.'); } } catch (error) { if (current === revision) status(error.message); } finally { if (current === revision) { busy = false; render(); } } }
function render() {
  const list = element('entries'), query = element('search').value.toLocaleLowerCase(), unlocked = state === 'unlocked'; list.replaceChildren();
  element('vault-state').textContent = {checking: 'Checking vault…', locked: 'Vault locked', unlocked: 'Vault unlocked', unavailable: 'Client unavailable', unknown: 'Vault state unknown', 'no-device': 'No S3Key selected'}[state];
  element('lock').hidden = !unlocked; element('lock').disabled = !unlocked; element('open').textContent = state === 'locked' ? 'Unlock in S3Key' : 'Open app'; element('open').disabled = state === 'checking';
  element('search').hidden = element('tabs').hidden = list.hidden = !unlocked || !pageSupported; element('search').disabled = element('matching').disabled = element('all').disabled = busy || !loaded; element('refresh').disabled = busy; element('login-actions').hidden = !unlocked || !pageSupported; element('new-login').disabled = element('new-login-qr').disabled = busy || !unlocked || !pageSupported;
  if (!unlocked || !pageSupported) return;
  const visible = entries.filter(row => (all || query || row.match) && `${row.name} ${row.username}`.toLocaleLowerCase().includes(query)).sort((a, b) => Number(b.match) - Number(a.match) || a.name.localeCompare(b.name));
  for (const row of visible) {
    const article = document.createElement('article'), title = document.createElement('h3'), username = document.createElement('p'), actions = document.createElement('div'); title.textContent = row.name; username.textContent = `${row.username || 'No username'}${row.match ? '' : ' · Other login'}`; actions.className = 'actions';
    for (const action of row.totp ? ['fill', 'totp'] : ['fill']) { const button = document.createElement('button'); button.textContent = action === 'fill' ? 'Fill login' : 'Fill TOTP'; button.disabled = busy; button.addEventListener('click', async () => { if (busy || state !== 'unlocked') return; const current = ++revision; busy = true; render(); status('Waiting for S3Key…'); try { const result = await send(action, row.slot, row.entry_id); if (current !== revision) return; status(result.warning ? `${result.filled ? 'Filled' : 'No suitable field found'} · ${result.warning}` : result.filled ? 'Filled' : 'No suitable field found'); } catch (error) { if (current === revision) status(error.message); } finally { if (current === revision) { busy = false; render(); } } }); actions.append(button); }
    const edit = document.createElement('button'); edit.textContent = 'Edit login'; edit.disabled = busy; edit.addEventListener('click', () => openEditor('edit_login', row)); actions.append(edit);
    const scan = document.createElement('button'); scan.textContent = 'Scan TOTP QR'; scan.disabled = busy; scan.addEventListener('click', () => openEditor('scan_otp', row, true)); actions.append(scan);
    article.append(title, username, actions); list.append(article);
  }
  if (!visible.length) { const hint = document.createElement('p'); hint.textContent = !loaded ? 'Loading logins…' : all || query ? 'No logins found' : 'No matching logins. Choose All logins or search your vault.'; list.append(hint); }
}
function updateState(result) { if (typeof result.unlocked !== 'boolean' || typeof result.device_selected !== 'boolean' || typeof result.revision !== 'string') throw new Error('Invalid vault status'); const changed = state !== 'unlocked' || result.revision !== vaultRevision; state = result.unlocked ? 'unlocked' : result.device_selected === false ? 'no-device' : 'locked'; if (!result.unlocked || changed) { entries = []; loaded = false; } vaultRevision = result.revision; if (!result.unlocked) { element('search').value = ''; all = false; element('matching').setAttribute('aria-pressed', 'true'); element('all').setAttribute('aria-pressed', 'false'); status(state === 'no-device' ? 'Connect and select an S3Key in the app.' : 'Open S3Key to unlock or set up your vault.'); } render(); }
function unavailable(error, next = 'unavailable') { state = next; entries = []; loaded = false; vaultRevision = undefined; element('search').value = ''; status(error.message); render(); }
async function refresh(force = true) {
  if (checkingStatus || busy && (force || state === 'checking')) return; checkingStatus = true; const current = revision; let listing = false;
  try {
    const [tab] = await browser.tabs.query({active: true, currentWindow: true}); if (current !== revision) return; let page; try { page = new URL(tab?.url); } catch (_) { page = null; } if (tab?.url !== pageUrl) { pageUrl = tab?.url; entries = []; loaded = false; } pageSupported = !!page && ['http:', 'https:'].includes(page.protocol) && !page.username && !page.password; element('site').textContent = pageSupported ? page.host : '';
    const result = await send('status'); if (current !== revision) return; updateState(result);
    if (state !== 'unlocked') return;
    if (!pageSupported) { status('Autofill is available on HTTP(S) pages.'); return; }
    if (busy || !force && loaded) return;
    listing = true; busy = true; entries = []; loaded = false; render(); const list = await send('list'); if (current !== revision) return; updateState(list); if (state === 'unlocked') { entries = list.entries || []; loaded = true; status(`${entries.filter(row => row.match).length} matching logins`); }
  } catch (error) { if (current === revision) unavailable(error, listing ? 'unknown' : 'unavailable'); } finally { checkingStatus = false; if (current === revision) { if (listing) busy = false; render(); } }
}
element('search').addEventListener('input', render);
for (const name of ['matching', 'all']) element(name).addEventListener('click', () => { all = name === 'all'; element('matching').setAttribute('aria-pressed', String(!all)); element('all').setAttribute('aria-pressed', String(all)); render(); });
element('refresh').addEventListener('click', () => refresh());
element('new-login').addEventListener('click', () => openEditor('new_login'));
element('new-login-qr').addEventListener('click', () => openEditor('new_login', undefined, true));
element('open').addEventListener('click', async () => { try { const result = await send(state === 'locked' || state === 'no-device' ? 'open_vault' : 'open'); if (result.opened !== true) throw new Error('Window activation was not confirmed'); status(state === 'locked' ? 'Unlock your vault in S3Key.' : 'S3Key opened'); await refresh(); } catch (error) { status(error.message); } });
element('lock').addEventListener('click', async () => { if (state !== 'unlocked') return; const current = ++revision; busy = true; state = 'checking'; entries = []; loaded = false; element('search').value = ''; render(); try { const result = await send('lock'); if (current !== revision) return; if (result.locked !== true) throw new Error('Lock was not confirmed'); state = 'locked'; status('Vault locked'); } catch (error) { if (current === revision) unavailable(error, 'unknown'); } finally { if (current === revision) { busy = false; render(); } } });
render(); refresh();
setInterval(() => refresh(false), 2000);
