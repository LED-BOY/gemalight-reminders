import test from 'node:test';
import assert from 'node:assert/strict';
import { BROWSER_CAPACITY, clockReminders, archiveDue, currentWallTime, decodeState } from '../docs/reminder-state.js';
import { syncPackets, wallTime } from '../docs/protocol.js';

const entry = (id, date = '2020-01-01', time = '12:00') => ({ id, date, time, message: `Message ${id}` });
const now = wallTime('2026-12-11', '12:00');

test('past and due-now reminders leave the sync list; future entries remain', () => {
  const state = archiveDue({ reminders: [entry('past'), entry('due', '2026-12-11'), entry('future', '2099-01-01')], history: [] }, now);
  assert.deepEqual(state.reminders.map(item => item.id), ['future']);
  assert.deepEqual(state.history.map(item => item.id), ['due', 'past']);
});

test('history keeps the latest ten scheduled notifications, newest first', () => {
  const reminders = Array.from({ length: 16 }, (_, i) => entry(`${i}`, `2020-01-${String(i + 1).padStart(2, '0')}`));
  const state = archiveDue({ reminders, history: [] }, now);
  assert.equal(state.reminders.length, 0);
  assert.equal(state.history.length, 10);
  assert.equal(state.history[0].id, '15');
  assert.equal(state.history.at(-1).id, '6');
});

test('repeated expiration checks do not duplicate history', () => {
  const first = archiveDue({ reminders: [entry('old')], history: [] }, now);
  assert.deepEqual(archiveDue(first, now + 3600), first);
  const duplicate = archiveDue({ reminders: [entry('old')], history: first.history }, now);
  assert.equal(duplicate.history.length, 1);
});

test('legacy drafts migrate before applying the 25-upcoming capacity', () => {
  const legacy = [...Array.from({ length: 12 }, (_, i) => entry(`past${i}`)), ...Array.from({ length: 25 }, (_, i) => entry(`future${i}`, '2099-01-01'))];
  const state = decodeState(JSON.stringify(legacy), true);
  assert.equal(state.reminders.length, 25);
  assert.equal(state.history.length, 10);
});

test('saved history and upcoming reminders survive a reload together', () => {
  const state = { reminders: [entry('future', '2099-01-01')], history: [entry('past')] };
  assert.deepEqual(decodeState(JSON.stringify(state)), state);
});

test('clearing upcoming reminders preserves the latest notification and history', () => {
  const past = [entry('past')];
  assert.deepEqual(archiveDue({ reminders: [], history: past }, now), { reminders: [], history: past });
});

test('only upcoming reminders enter Bluetooth packets', () => {
  const state = archiveDue({ reminders: [entry('old'), entry('future', '2099-01-01')], history: [] }, now);
  const packets = [...syncPackets(state.reminders)];
  assert.deepEqual([...packets[0]], [1, 1, 1]);
  const payload = new TextDecoder().decode(Uint8Array.from(packets.slice(1, -1).flatMap(packet => [...packet.slice(3)])));
  assert.ok(payload.includes('Message future'));
  assert.ok(!payload.includes('Message old'));
});

test('wall-time comparison uses local fields rather than UTC conversion', () => {
  const local = new Date(2026, 11, 11, 12, 34, 56);
  assert.equal(currentWallTime(local), Date.UTC(2026, 11, 11, 12, 34, 56) / 1000);
});

test('corrupt saved data is rejected instead of silently replacing it', () => {
  for (const value of ['broken', '{}', 'null', '{"reminders":[],"history":null}']) {
    assert.throws(() => decodeState(value));
  }
});

test('browser retains 25 drafts while Bluetooth sends the earliest 16', () => {
  const reminders = Array.from({ length: 26 }, (_, i) =>
    entry(String(i), '2099-01-01', '12:' + String(25 - i).padStart(2, '0')));
  const state = decodeState(JSON.stringify({ reminders, history: [] }));
  assert.equal(BROWSER_CAPACITY, 25);
  assert.deepEqual(state.reminders, reminders.slice(0, 25));
  const batch = clockReminders(state.reminders);
  assert.deepEqual(batch, reminders.slice(9, 25).reverse());
  assert.equal([...syncPackets(batch)][0][2], 16);
  const next = archiveDue(state, wallTime('2099-01-01', '12:01'));
  assert.equal(clockReminders(next.reminders).at(-1).time, '12:17');
  assert.equal(state.reminders.length, 25);
});
