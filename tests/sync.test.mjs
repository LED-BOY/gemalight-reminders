import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { translate } from '../docs/i18n.js';
import { decodeCardInfo, decodeNotificationSettings, syncPackets, upload, saveNotificationSettings } from '../docs/protocol.js';

const stamp = 1800000000;
const view = (...bytes) => new DataView(Uint8Array.from(bytes).buffer);
function transfer(saved) {
  const writes = [];
  return {
    writes,
    readValue: () => view(1, writes.length ? 3 : 0, saved, 0),
    writeValueWithResponse: packet => writes.push([...packet])
  };
}

test('time sync uses a single command and clear never updates time', () => {
  const packets = [...syncPackets(null, stamp)];
  assert.equal(packets.length, 1);
  assert.equal(packets[0][0], 4);
  assert.equal(new DataView(packets[0].buffer).getUint32(1, true), stamp);
  assert.deepEqual([...syncPackets([])].map(p => [...p]), [[1, 1, 0], [3]]);
});

test('legacy and time-enabled uploads both transfer 16 complete reminders', async () => {
  const entries = Array.from({ length: 16 }, (_, i) => ({ date: '2099-01-01', time: '12:00', message: String(i) }));
  for (const modern of [false, true]) {
    const device = transfer(16);
    assert.equal((await upload(device, entries, modern)).saved, 16);
    assert.deepEqual(device.writes[0].slice(0, 3), [1, 1, 16]);
    assert.equal(device.writes[0].length, modern ? 7 : 3);
    assert.ok(device.writes.every(p => p.length <= 20));
    assert.equal(device.writes.slice(1, -1).reduce((total, p) => total + p.length - 3, 0), 576);
  }
});

test('settings and About match the compact clock payloads', async () => {
  for (const seconds of [30, 60, 120]) {
    for (const mode of ['both', 'led']) {
      const device = transfer(0);
      await saveNotificationSettings(device, seconds, mode);
      const flag = Number(mode === 'both');
      assert.deepEqual(device.writes, [[5, seconds, flag]]);
      assert.deepEqual(decodeNotificationSettings(view(2, seconds, flag)), { seconds, mode });
    }
  }
  assert.throws(() => decodeNotificationSettings(view(2, 90, 1)));
  assert.throws(() => decodeNotificationSettings(view(2, 60, 2)));
  assert.deepEqual(decodeCardInfo(view(1, 6, 5, 0, 0, 0, 0, 0, 0)), {
    version: '6.5.0', batteryPercent: 0, wallTime: null
  });
});

test('all static labels have Spanish translations and pairing uses the OLED PIN', () => {
  const html = readFileSync(new URL('../docs/index.html', import.meta.url), 'utf8');
  for (const [, label] of html.matchAll(/data-i18n>([^<]+)/g)) {
    assert.notEqual(translate('es', label), label);
  }
  assert.doesNotMatch(html, /0000|r-card/i);
});
