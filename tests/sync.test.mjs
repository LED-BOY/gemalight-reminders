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

test('missing About still syncs time on 6.5 and only retries a rejected header on 6.4', async () => {
  for (const legacy of [true, false]) {
    const writes = [];
    let status = 0;
    const device = {
      readValue: () => view(1, status, status === 3 ? 1 : 0, 0),
      writeValueWithResponse(packet) {
        writes.push([...packet]);
        if (packet[0] === 1) status = legacy && packet.length === 7 ? 4 : 1;
        if (packet[0] === 3) status = 3;
      }
    };
    const result = await upload(device, [{ date: '2099-01-01', time: '12:00', message: 'Test' }], true, true);
    assert.equal(result.timeSynced, !legacy);
    assert.deepEqual(writes.filter(p => p[0] === 1).map(p => p.length), legacy ? [7, 3] : [7]);
    assert.equal(writes.filter(p => p[0] === 3).length, 1);
  }
});

test('capacity negotiation sends 25 full records or 16 to legacy clocks', async () => {
  const entries = Array.from({ length: 25 }, (_, i) => ({
    date: '2099-01-01', time: '12:' + String(i).padStart(2, '0'), message: String(i).padStart(32, 'X')
  }));
  for (const limit of [16, 25]) {
    const device = transfer(limit);
    device.readValue = () => device.writes.length ? view(1, 3, limit, 0) : view(1, 0, limit === 25 ? 25 : 0, 0);
    const result = await upload(device, entries, true);
    assert.equal(result.capacity, limit);
    assert.equal(result.saved, limit);
    assert.equal(device.writes[0][2], limit);
    assert.deepEqual(device.writes.at(-1), [3]);
    const bytes = [];
    for (const packet of device.writes.slice(1, -1)) {
      assert.ok(packet.length <= 20);
      assert.equal(packet[1] + 256 * packet[2], bytes.length);
      bytes.push(...packet.slice(3));
    }
    assert.equal(bytes.length, limit * 36);
    assert.equal(String.fromCharCode(...bytes.slice(-32)), entries[limit - 1].message);
    assert.equal(entries.length, 25);
  }
  assert.throws(() => [...syncPackets([...entries, entries[0]])]);
});
