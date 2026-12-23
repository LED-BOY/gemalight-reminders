import test from 'node:test';
import assert from 'node:assert/strict';
import { ABOUT, SETTINGS, TRANSFER } from '../docs/protocol.js';

test('About refreshes after sync and settings, and never shows a stale battery after a failed read', async () => {
  const elements = new Map();
  function element(id) {
    if (!elements.has(id)) elements.set(id, {
      dataset: {}, setAttribute() {}, reset() {}, replaceChildren() {}, showModal() {},
      addEventListener(event, callback) { this[event] = callback; }
    });
    return elements.get(id);
  }
  globalThis.document = {
    documentElement: {}, querySelector: element, querySelectorAll: () => [], addEventListener() {}
  };
  globalThis.window = { isSecureContext: true, setInterval() {}, addEventListener() {} };
  globalThis.localStorage = { getItem: () => null, setItem() {} };
  let level = 68;
  const view = (...bytes) => new DataView(Uint8Array.of(...bytes).buffer);
  let settings = view(2, 60, 1);
  const writes = [];
  let discovery = 'normal';
  let paired = false;
  const service = {
    getCharacteristics() {
      assert.equal(paired, true);
      if (discovery === 'missing') return [];
      return [
        { uuid: ABOUT, readValue: () => view(1, 6, 5, 0, 79, 0, 0, 0, 0) },
        { uuid: SETTINGS, readValue: () => view(2, 60, 0) }
      ];
    },
    getCharacteristic(uuid) {
      if (discovery !== 'normal' && uuid !== TRANSFER) throw new DOMException('Missing', 'NotFoundError');
      if (uuid === ABOUT) return { readValue() {
        if (level === null) throw new Error('Disconnected');
        return view(1, 6, 5, 0, level, 0, 0, 0, 0);
      } };
      if (uuid === SETTINGS) return { readValue: () => settings };
      assert.equal(uuid, TRANSFER);
      let saved = false;
      return {
        readValue() { paired = true; return view(1, saved ? 3 : 0, 0, 0); },
        writeValueWithResponse(packet) { writes.push([...packet]); saved = true; }
      };
    }
  };
  Object.defineProperty(globalThis, 'navigator', { configurable: true, value: {
    bluetooth: { requestDevice: () => ({ gatt: { connect: () => ({ getPrimaryService: () => service }) } }) }
  } });
  await import('../docs/app.js');
  await element('#sync-time').click();
  assert.equal(element('#card-battery').textContent, '68%');
  level = 255;
  await element('#read-card').click();
  assert.match(element('#card-battery').textContent, /No battery reading/);
  level = 0;
  await element('#read-duration').click();
  assert.equal(element('#card-battery').textContent, '0%');
  assert.equal(element('#card-details').hidden, false);
  const mode = element('#notification-mode');
  const duration = element('#notification-duration');
  assert.equal(duration.value, '60');
  assert.equal(mode.value, 'both');
  await element('#save-duration').click();
  assert.deepEqual(writes.at(-1), [5, 60, 1]);
  mode.value = 'led';

  settings = view(2, 120, 1);
  duration.value = '';
  await element('#save-duration').click();
  assert.deepEqual(writes.at(-1), [5, 120, 0]);
  settings = view(2, 120, 0);
  await element('#read-duration').click();
  assert.equal(mode.value, 'led');
  mode.value = 'both';
  duration.value = '30';
  await element('#save-duration').click();
  assert.deepEqual(writes.at(-1), [5, 30, 1]);
  level = null;
  await element('#sync-time').click();
  element('#about-button').click();
  assert.equal(element('#sync-status').textContent, 'Time synced.');
  assert.equal(element('#card-details').hidden, true);
  assert.match(element('#about-status').textContent, /could not be refreshed/);

  discovery = 'retry';
  paired = false;
  await element('#read-card').click();
  assert.equal(element('#card-firmware').textContent, '6.5.0');
  assert.equal(element('#card-battery').textContent, '79%');
  await element('#read-duration').click();
  assert.equal(mode.value, 'led');
  discovery = 'missing';
  await element('#read-card').click();
  assert.match(element('#about-status').textContent, /forget GemaLight/);
  await element('#read-duration').click();
  assert.match(element('#options-status').textContent, /forget GemaLight/);
  const previous = writes.length;
  await element('#sync-time').click();
  assert.equal(writes.length, previous + 1);
  assert.equal(writes.at(-1)[0], 4);
  assert.equal(element('#sync-status').textContent, 'Time synced.');
});
