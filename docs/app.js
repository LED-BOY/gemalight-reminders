import { CAPACITY, SERVICE, TRANSFER, upload, validateReminder, wallTime } from './protocol.js';

const STORAGE_KEY = 'gemalight-reminders-v1';
const editor = document.querySelector('#editor');
const title = document.querySelector('#editor-title');
const dateInput = document.querySelector('#date');
const timeInput = document.querySelector('#time');
const messageInput = document.querySelector('#message');
const save = document.querySelector('#save');
const cancel = document.querySelector('#cancel');
const editorStatus = document.querySelector('#editor-status');
const sync = document.querySelector('#sync');
const clearAll = document.querySelector('#clear-all');
const clearDialog = document.querySelector('#clear-dialog');
const confirmClear = document.querySelector('#confirm-clear');
const syncStatus = document.querySelector('#sync-status');
const list = document.querySelector('#reminders');
const count = document.querySelector('#count');
const empty = document.querySelector('#empty');
const formatDate = new Intl.DateTimeFormat(undefined, {
  dateStyle: 'medium', timeStyle: 'short', timeZone: 'UTC'
});

let reminders = [];
let editing = null;
let syncing = false;
const bluetoothAvailable = Boolean(window.isSecureContext && navigator.bluetooth);

function announce(element, message, error = false) {
  element.textContent = message;
  element.dataset.error = error;
}

function load() {
  try {
    const stored = JSON.parse(localStorage.getItem(STORAGE_KEY) ?? '[]');
    return stored.slice(0, CAPACITY).map(({ id, date, time, message }) => ({
      ...validateReminder(date, time, message), id
    }));
  } catch {
    announce(editorStatus, 'Saved drafts could not be loaded in this browser.', true);
    return [];
  }
}

function store(next) {
  reminders = next;
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(next));
  } catch {
    announce(editorStatus, 'Drafts are stored in this tab until it closes.', true);
  }
  render();
}

function resetEditor() {
  editing = null;
  editor.reset();
  const now = new Date();
  const local = new Date(now.getTime() - now.getTimezoneOffset() * 60000);
  dateInput.value = local.toISOString().slice(0, 10);
  render();
}

function edit(entry) {
  editing = entry.id;
  dateInput.value = entry.date;
  timeInput.value = entry.time;
  messageInput.value = entry.message;
  render();
  messageInput.focus();
}

function button(label, entry, handler) {
  const control = document.createElement('button');
  control.type = 'button';
  control.className = 'secondary';
  control.textContent = label;
  control.setAttribute('aria-label', `${label} ${entry.message}`);
  control.disabled = syncing;
  control.addEventListener('click', () => handler(entry));
  return control;
}

function remove(entry) {
  announce(editorStatus, '');
  if (editing === entry.id) resetEditor();
  store(reminders.filter(item => item.id !== entry.id));
}

function render() {
  const ordered = [...reminders].sort((a, b) => wallTime(a.date, a.time) - wallTime(b.date, b.time));
  list.replaceChildren();
  for (const entry of ordered) {
    const item = document.createElement('li');
    const details = document.createElement('div');
    const name = document.createElement('strong');
    const when = document.createElement('time');
    const actions = document.createElement('div');
    name.textContent = entry.message;
    when.dateTime = `${entry.date}T${entry.time}`;
    when.textContent = formatDate.format(wallTime(entry.date, entry.time) * 1000);
    details.append(name, when);
    actions.className = 'actions';
    actions.append(button('Edit', entry, edit), button('Delete', entry, remove));
    item.append(details, actions);
    list.append(item);
  }
  title.textContent = editing ? 'Edit reminder' : 'Add a reminder';
  save.textContent = editing ? 'Save changes' : 'Add reminder';
  save.disabled = syncing || (!editing && reminders.length >= CAPACITY);
  cancel.hidden = !editing;
  count.textContent = `${reminders.length} / ${CAPACITY}`;
  empty.hidden = ordered.length > 0;
  const unavailable = syncing || !bluetoothAvailable;
  sync.disabled = unavailable || Boolean(editing) || reminders.length === 0;
  clearAll.disabled = unavailable;
}

editor.addEventListener('submit', event => {
  event.preventDefault();
  const currentId = editing;
  if (syncing || (!currentId && reminders.length >= CAPACITY)) return;
  try {
    const value = validateReminder(dateInput.value, timeInput.value, messageInput.value);
    const entry = { ...value, id: currentId ?? globalThis.crypto.randomUUID() };
    const updated = currentId
      ? reminders.map(item => item.id === currentId ? entry : item)
      : [...reminders, entry];
    announce(editorStatus, currentId ? 'Draft updated. Sync to send the changes.' : 'Added to your list.');
    store(updated);
    resetEditor();
  } catch (error) {
    announce(editorStatus, error.message, true);
  }
});

cancel.addEventListener('click', resetEditor);

async function sendReminders(entries, clearing = false) {
  syncing = true;
  render();
  announce(syncStatus, 'Choose GemaLight in the Bluetooth device list.');
  let device;
  try {
    device = await navigator.bluetooth.requestDevice({ filters: [{ services: [SERVICE] }] });
    announce(syncStatus, 'Connecting. If prompted, enter the code on the clock.');
    const server = await device.gatt.connect();
    const service = await server.getPrimaryService(SERVICE);
    const characteristic = await service.getCharacteristic(TRANSFER);
    const { saved, skipped } = await upload(characteristic, entries);
    if (clearing) {
      announce(editorStatus, '');
      store([]);
      resetEditor();
      announce(syncStatus, 'All reminders cleared.');
    } else {
      const summary = saved === 1 ? '1 reminder synced.' : `${saved} reminders synced.`;
      announce(syncStatus, skipped ? `${summary} Skipped ${skipped} past entries.` : summary);
    }
  } catch (error) {
    const message = error.name === 'NotFoundError'
      ? 'No clock selected. Open Reminder Sync on the clock and try again.'
      : error.name === 'NetworkError' || error.name === 'NotAllowedError'
        ? 'Bluetooth connection interrupted. Check the pairing prompt and reopen Reminder Sync before retrying.'
        : error.message;
    announce(syncStatus, message, true);
  } finally {
    if (device?.gatt.connected) device.gatt.disconnect();
    syncing = false;
    render();
  }
}

sync.addEventListener('click', () => sendReminders(reminders));
clearAll.addEventListener('click', () => clearDialog.showModal());
confirmClear.addEventListener('click', () => {
  clearDialog.close();
  return sendReminders([], true);
});

reminders = load();
resetEditor();
if (!bluetoothAvailable) {
  announce(syncStatus, 'Bluetooth sync requires Chrome on Android or Chrome or Edge on a compatible computer.', true);
}
