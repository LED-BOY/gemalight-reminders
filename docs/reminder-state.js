import { CAPACITY, validateReminder, wallTime } from './protocol.js?v=8';

export const BROWSER_CAPACITY = CAPACITY;

export function upcomingInOrder(reminders) {
  return [...reminders].sort((a, b) => wallTime(a.date, a.time) - wallTime(b.date, b.time));
}

export function clockReminders(reminders) {
  return upcomingInOrder(reminders).slice(0, CAPACITY);
}

export const STORAGE_KEY = 'gemalight-reminders-v2';
export const LEGACY_KEY = 'gemalight-reminders-v1';
export const HISTORY_LIMIT = 10;

// Schedules encode the clock's wall time, not a UTC instant. Compare them
// with this device's local wall time using the same encoding.
export function currentWallTime(now = new Date()) {
  return Date.UTC(now.getFullYear(), now.getMonth(), now.getDate(),
    now.getHours(), now.getMinutes(), now.getSeconds()) / 1000;
}

export function archiveDue(state, now = currentWallTime()) {
  const due = state.reminders.filter(entry => wallTime(entry.date, entry.time) <= now);
  const reminders = state.reminders.filter(entry => wallTime(entry.date, entry.time) > now);
  const unique = new Map(state.history.map(entry => [entry.id, entry]));
  for (const entry of due) unique.set(entry.id, entry);
  const history = [...unique.values()]
    .sort((a, b) => wallTime(b.date, b.time) - wallTime(a.date, a.time))
    .slice(0, HISTORY_LIMIT);
  return { reminders, history };
}

export function decodeState(value, legacy = false) {
  const parsed = JSON.parse(value);
  if (legacy ? !Array.isArray(parsed) : !parsed ||
      !Array.isArray(parsed.reminders) || !Array.isArray(parsed.history)) {
    throw new Error('Invalid saved reminder list.');
  }
  const readEntries = entries => entries.map(entry => ({
    ...validateReminder(entry.date, entry.time, entry.message),
    id: typeof entry.id === 'string' && entry.id ? entry.id : globalThis.crypto.randomUUID()
  }));
  const state = {
    reminders: readEntries(legacy ? parsed : parsed.reminders),
    history: readEntries(legacy ? [] : parsed.history)
  };
  const archived = archiveDue(state);
  return { ...archived, reminders: archived.reminders.slice(0, BROWSER_CAPACITY) };
}
