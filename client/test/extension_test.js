// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
const assert = require('node:assert/strict'), fs = require('node:fs'), vm = require('node:vm'), path = require('node:path');
class Input {
  constructor(type, autocomplete, form = null) { Object.assign(this, {type, autocomplete, form, disabled: false, readOnly: false, events: [], stored: ''}); }
  getClientRects() { return [{}]; }
  dispatchEvent(event) { this.events.push(event.type); }
  compareDocumentPosition() { return 4; }
}
Object.defineProperty(Input.prototype, 'value', {get() { return this.stored; }, set(value) { this.stored = value; }});
const script = fs.readFileSync(path.join(__dirname, '../extension/fill.js'), 'utf8');
async function fill(inputs, active, origin = 'https://example.com', stale = false) {
  let listener; const window = {}; window.top = window;
  vm.runInNewContext(script, {crypto: require('node:crypto').webcrypto, window, location: {origin, href: origin + '/login', protocol: 'https:'}, document: {querySelectorAll: () => inputs, activeElement: active}, getComputedStyle: () => ({visibility: 'visible'}), HTMLInputElement: Input, Event: class { constructor(type) { this.type = type; } }, Node: {DOCUMENT_POSITION_FOLLOWING: 4}, browser: {runtime: {onMessage: {addListener: fn => { listener = fn; }}}}});
  const identity = await listener({action: 's3key-document', url: origin + '/login'});
  await listener({action: 's3key-fill', token: stale ? 'old-document' : identity.token, origin: 'https://example.com', url: 'https://example.com/login', username: 'alice', password: 'secret', totp: '123456'});
}
(async () => {
const form = {}, other = {}, user = new Input('text', 'username', form), password = new Input('password', 'current-password', form), code = new Input('text', 'one-time-code', form), unrelated = new Input('text', 'username', other);
await fill([user, password, code, unrelated], password); assert.equal(user.value, 'alice'); assert.equal(password.value, 'secret'); assert.equal(code.value, '123456'); assert.equal(unrelated.value, ''); assert.deepEqual(password.events, ['input', 'change']);
const standalone = new Input('text', 'one-time-code'); await fill([standalone], {}); assert.equal(standalone.value, '123456');
const username = new Input('email', 'username'); await fill([username], {}); assert.equal(username.value, 'alice');
const wrong = new Input('password', 'current-password'); await fill([wrong], wrong, 'https://other.example'); assert.equal(wrong.value, '');
const fresh = new Input('password', 'new-password'); await fill([fresh], fresh); assert.equal(fresh.value, '');


const codeOnly = new Input('text', 'one-time-code', other); await fill([codeOnly], codeOnly); assert.equal(codeOnly.value, '123456');

const stale = new Input('password', 'current-password'); await fill([stale], stale, 'https://example.com', true); assert.equal(stale.value, '');
console.log('Firefox field filling: 7 functional cases passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
async function background(request, changed = false, sender = {id: 's3key'}, reloaded = false) {
  let handler, native, fills = 0, documents = 0; const tab = {id: 7, url: 'https://example.com/login?next=home'};
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../extension/background.js'), 'utf8'), {URL, browser: {runtime: {id: 's3key', onMessage: {addListener: fn => { handler = fn; }}, sendNativeMessage: async (_, value) => { native = value; return ['scan_otp', 'new_login', 'edit_login'].includes(value.action) ? {opened: true} : value.action === 'list' ? {unlocked: true, entries: []} : {url: tab.url, origin: 'https://example.com', username: 'alice', password: 'secret'}; }}, tabs: {captureVisibleTab: async () => 'data:image/png;base64,AA==', query: async () => [tab], get: async () => ({...tab, url: changed ? 'https://example.com/other' : tab.url}), executeScript: async () => { fills++; }, sendMessage: async (_, msg) => msg.action === 's3key-document' ? {token: reloaded && ++documents > 1 ? 'doc2' : 'doc1'} : reloaded ? undefined : (assert.equal(msg.token, 'doc1'), {count: 2})}}});
  const result = await handler(request, sender); return {result, native, fills};
}
(async () => {
  const listed = await background({action: 'list'}); assert.equal(listed.native.url, 'https://example.com/login?next=home'); assert.equal(listed.fills, 0);
  const filled = await background({action: 'fill', slot: 3, entry_id: 'test-id'}); assert.equal(filled.native.slot, 3); assert.equal(filled.native.entry_id, 'test-id'); assert.equal(filled.result.filled, 2); assert.equal(filled.fills, 1);
  const moved = await background({action: 'fill', slot: 3}, true); assert.equal(moved.result.error, 'The page changed'); assert.equal(moved.fills, 1); const reloaded = await background({action: 'fill', slot: 3}, false, {id: 's3key'}, true); assert.equal(reloaded.result.error, 'The page changed');
  const opened = await background({action: 'open_vault'}); assert.equal(opened.native.action, 'open_vault'); assert.equal(opened.fills, 0);
  const page = await background({action: 'fill', slot: 3}, false, {id: 's3key', tab: {id: 7}}); assert.equal(page.native, undefined);
  const scanned = await background({action: 'scan_otp', slot: 3, entry_id: 'test-id'}); assert.equal(scanned.result.opened, true); assert.equal(scanned.native.action, 'scan_otp'); assert.equal(scanned.native.slot, 3); assert.equal(scanned.native.entry_id, 'test-id'); assert.equal(scanned.native.image, 'AA=='); assert.equal(scanned.fills, 1); const denied = await background({action: 'scan_otp', slot: 3}, false, {id: 's3key', tab: {id: 7}}); assert.equal(denied.native, undefined);
  const created = await background({action: 'new_login'}); assert.equal(created.result.opened, true); assert.equal(created.native.url, 'https://example.com/login?next=home'); assert.equal(created.native.slot, undefined); assert.equal(created.native.image, undefined); assert.equal(created.fills, 0);
  const edited = await background({action: 'edit_login', slot: 0, entry_id: 'existing'}); assert.equal(edited.result.opened, true); assert.equal(edited.native.slot, 0); assert.equal(edited.native.entry_id, 'existing'); assert.equal(edited.fills, 0);
  const createdQr = await background({action: 'new_login', scan: true}); assert.equal(createdQr.result.opened, true); assert.equal(createdQr.native.action, 'new_login'); assert.equal(createdQr.native.image, 'AA=='); assert.equal(createdQr.native.slot, undefined); assert.equal(createdQr.fills, 1);
  const staleQr = await background({action: 'new_login', scan: true}, false, {id: 's3key'}, true); assert.equal(staleQr.result.error, 'The page changed'); assert.equal(staleQr.native, undefined);
  const blockedEditor = await background({action: 'edit_login', slot: 0, entry_id: 'existing'}, false, {id: 's3key', tab: {id: 7}}); assert.equal(blockedEditor.native, undefined);
  console.log('Firefox background routing: 13 functional cases passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
async function popupTests() {
  const elements = new Map(), tick = () => new Promise(resolve => setImmediate(resolve)); const element = id => { if (!elements.has(id)) elements.set(id, {value: '', textContent: '', children: [], handlers: {}, addEventListener(name, fn) { this.handlers[name] = fn; }, replaceChildren() { this.children = []; }, append(...items) { this.children.push(...items); }, setAttribute() {}}); return elements.get(id); };
  let poll, unlocked = false, selected = true, revision = 'one', offline = false, pendingList, delayList = false, lockFails = false, url = 'https://example.com/', entries = [], actions = [], requests = [];
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../extension/popup.js'), 'utf8'), {URL, setInterval: fn => { poll = fn; }, document: {getElementById: element, createElement: () => ({textContent: '', children: [], handlers: {}, append(...items) { this.children.push(...items); }, addEventListener(name, fn) { this.handlers[name] = fn; }})}, browser: {tabs: {query: async () => [{url}]}, runtime: {sendMessage: async (request) => { const {action} = request; actions.push(action); requests.push(request); if (offline) throw Error('Client disconnected'); if (action === 'status') return {unlocked, device_selected: selected, revision}; if (action === 'list') { if (delayList) return new Promise(resolve => { pendingList = resolve; }); return {unlocked, device_selected: selected, revision, entries}; } if (action === 'lock') { if (lockFails) return {error: 'Lock failed'}; unlocked = false; return {locked: true}; } if (['open_vault', 'open', 'scan_otp', 'new_login', 'edit_login'].includes(action)) return {opened: true}; throw Error('Unexpected action'); }}}});
  await tick(); assert.equal(element('vault-state').textContent, 'Vault locked'); assert.equal(element('lock').hidden, true); assert.equal(element('search').hidden, true); assert.deepEqual(actions, ['status']); assert.equal(element('login-actions').hidden, true); await element('new-login').handlers.click(); assert.deepEqual(actions, ['status']);
  await element('open').handlers.click(); assert.ok(actions.includes('open_vault')); assert.equal(element('open').textContent, 'Unlock in S3Key');
  unlocked = true; revision = 'two'; await poll(); assert.equal(element('vault-state').textContent, 'Vault unlocked'); assert.equal(element('lock').hidden, false); assert.equal(element('entries').children.length, 1); assert.match(element('entries').children[0].textContent, /No matching/);
  assert.equal(element('login-actions').hidden, false); await element('new-login').handlers.click(); assert.equal(requests.at(-1).action, 'new_login'); assert.equal(requests.at(-1).scan, false); await element('new-login-qr').handlers.click(); assert.equal(requests.at(-1).action, 'new_login'); assert.equal(requests.at(-1).scan, true);
  entries = [{slot: 0, entry_id: 'new', name: 'New', username: 'user', match: true}]; revision = 'three'; await poll(); assert.equal(element('entries').children[0].children[0].textContent, 'New'); assert.ok(!actions.includes('scan_otp')); const scan = element('entries').children[0].children[2].children.find(button => button.textContent === 'Scan TOTP QR'); await scan.handlers.click(); assert.ok(actions.includes('scan_otp')); assert.match(element('status').textContent, /Review and create/); const edit = element('entries').children[0].children[2].children.find(button => button.textContent === 'Edit login'); await edit.handlers.click(); assert.equal(requests.at(-1).action, 'edit_login'); assert.equal(requests.at(-1).slot, 0); assert.equal(requests.at(-1).entry_id, 'new');
  unlocked = false; revision = 'four'; await poll(); assert.equal(element('entries').children.length, 0); assert.equal(element('lock').hidden, true);
  unlocked = true; revision = 'five'; await poll(); lockFails = true; await element('lock').handlers.click(); assert.equal(element('status').textContent, 'Lock failed'); assert.equal(element('vault-state').textContent, 'Vault state unknown'); assert.equal(element('entries').children.length, 0);
  lockFails = false; await poll(); delayList = true; const refresh = element('refresh').handlers.click(); await tick(); assert.ok(pendingList); await element('lock').handlers.click(); pendingList({unlocked: true, revision: 'five', entries}); await refresh; assert.equal(element('vault-state').textContent, 'Vault locked'); assert.equal(element('entries').children.length, 0);
  delayList = false; unlocked = true; revision = 'six'; url = 'about:config'; await poll(); assert.equal(element('vault-state').textContent, 'Vault unlocked'); assert.equal(element('search').hidden, true); assert.equal(element('login-actions').hidden, true); assert.equal(element('lock').hidden, false);
  unlocked = false; selected = false; await poll(); assert.equal(element('vault-state').textContent, 'No S3Key selected'); assert.equal(element('lock').hidden, true); offline = true; await poll(); assert.equal(element('vault-state').textContent, 'Client unavailable'); assert.equal(element('lock').hidden, true); assert.equal(element('open').textContent, 'Open app'); console.log('Firefox popup: 15 state, lock, editor and QR cases passed');
}
popupTests().catch(error => { console.error(error); process.exitCode = 1; });
