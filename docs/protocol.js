export const CAPACITY = 25;
const LEGACY_CAPACITY = 16;
export const MESSAGE_LENGTH = 32;
export const SERVICE = '58eaee40-09b4-46c8-b23a-cd8af52c0210';
export const TRANSFER = '58eaee40-09b4-46c8-b23a-cd8af52c0211';
export const ABOUT = '58eaee40-09b4-46c8-b23a-cd8af52c0212';
export const SETTINGS = '58eaee40-09b4-46c8-b23a-cd8af52c0213';

const VERSION = 1;
const RECORD_SIZE = 4 + MESSAGE_LENGTH;
const CHUNK_SIZE = 17;
const NOTIFICATION_DURATIONS = [30, 60, 120];
const encoder = new TextEncoder();

export function currentWallTime(now = new Date()) {
  return Date.UTC(now.getFullYear(), now.getMonth(), now.getDate(),
    now.getHours(), now.getMinutes(), now.getSeconds()) / 1000;
}

export function wallTime(date, time) {
  if (!/^20\d{2}-\d{2}-\d{2}$/.test(date) || !/^\d{2}:\d{2}$/.test(time)) {
    throw new Error('Choose a valid date and time.');
  }
  const stamp = `${date}T${time}`;
  // UTC is used as an encoding for the clock's displayed wall time.
  const epoch = Date.parse(stamp + ':00Z');
  if (date < '2020-01-01' || !Number.isFinite(epoch) ||
      new Date(epoch).toISOString().slice(0, 16) !== stamp) {
    throw new Error('Choose a valid date and time between 2020 and 2099.');
  }
  return epoch / 1000;
}

export function validateReminder(date, time, message) {
  wallTime(date, time);
  const trimmed = message.trim();
  if (!trimmed || trimmed.length > MESSAGE_LENGTH || !/^[ -~]+$/.test(trimmed)) {
    throw new Error('Use 1 to 32 printable ASCII characters.');
  }
  return { date, time, message: trimmed };
}

function clockPacket(header, now) {
  if (!Number.isInteger(now) || now < 1577836800 || now > 4102444799) {
    throw new Error('Set this phone or computer’s date between 2020 and 2099.');
  }
  const packet = new Uint8Array(header.length + 4);
  packet.set(header);
  new DataView(packet.buffer).setUint32(header.length, now, true);
  return packet;
}

export function* syncPackets(reminders, now = null) {
  if (reminders === null) {
    yield clockPacket([4], now);
    return;
  }
  if (reminders.length > CAPACITY) throw new Error(`The clock holds up to ${CAPACITY} reminders.`);
  const bytes = new Uint8Array(RECORD_SIZE * reminders.length);
  const view = new DataView(bytes.buffer);
  for (const [index, entry] of reminders.entries()) {
    const { date, time, message } = validateReminder(entry.date, entry.time, entry.message);
    const offset = index * RECORD_SIZE;
    view.setUint32(offset, wallTime(date, time), true);
    bytes.set(encoder.encode(message), offset + 4);
  }
  const header = [1, VERSION, reminders.length];
  yield now === null ? Uint8Array.from(header) : clockPacket(header, now);
  for (let offset = 0; offset < bytes.length; offset += CHUNK_SIZE) {
    const chunk = bytes.subarray(offset, offset + CHUNK_SIZE);
    const packet = new Uint8Array(3 + chunk.length);
    packet.set([2, offset & 255, offset >> 8]);
    packet.set(chunk, 3);
    yield packet;
  }
  yield Uint8Array.of(3);
}

export function decodeCardInfo(value) {
  if (value.byteLength !== 9 || value.getUint8(0) !== 1) {
    throw new Error('This clock uses an incompatible About format.');
  }
  const battery = value.getUint8(4);
  const wallTime = value.getUint32(5, true) || null;
  if (battery > 100 && battery !== 255) throw new Error('The clock returned invalid device information.');
  return {
    version: [1, 2, 3].map(index => value.getUint8(index)).join('.'),
    batteryPercent: battery === 255 ? null : battery,
    wallTime
  };
}

export function decodeNotificationSettings(value) {
  if (value.byteLength !== 3 || value.getUint8(0) !== 2 || value.getUint8(2) > 1 ||
      !NOTIFICATION_DURATIONS.includes(value.getUint8(1))) {
    throw new Error('The clock returned invalid notification settings.');
  }
  return { seconds: value.getUint8(1), mode: value.getUint8(2) ? 'both' : 'led' };
}

function readReceipt(value) {
  if (value.byteLength !== 4 || value.getUint8(0) !== VERSION) {
    throw new Error('This device uses an incompatible reminder protocol.');
  }
  return { status: value.getUint8(1), saved: value.getUint8(2), skipped: value.getUint8(3) };
}

async function sendPackets(characteristic, packets, expectedCount, storageError, checkHeader = false, receiptAtStart = null) {
  // The first protected read triggers the system passkey prompt if required.
  const initial = receiptAtStart ?? readReceipt(await characteristic.readValue());
  if (initial.status === 2 || initial.status === 3) {
    throw new Error('The previous sync is finishing. Reopen REMINDER SYNC.');
  }
  let legacy = false;
  for (const packet of packets()) {
    await characteristic.writeValueWithResponse(packet);
    if (checkHeader && packet[0] === 1) {
      // A 6.4 clock explicitly rejects the extended begin packet. Only retry
      // that header, before any data or commit, never replay a saved list.
      const response = readReceipt(await characteristic.readValue());
      if (response.status === 4) {
        await characteristic.writeValueWithResponse(packet.slice(0, 3));
        legacy = true;
      } else if (response.status !== 1) {
        throw new Error('The clock rejected the sync data. Check the time and reminders and try again.');
      }
    }
  }

  for (let attempt = 0; attempt < 20; attempt++) {
    const receipt = readReceipt(await characteristic.readValue());
    switch (receipt.status) {
      case 3:
        if (receipt.saved + receipt.skipped !== expectedCount) {
          throw new Error('The clock returned an unexpected reminder count. Reopen REMINDER SYNC and try again.');
        }
        return { ...receipt, legacy };
      case 4: throw new Error('The clock rejected the sync data. Check the time and reminders and try again.');
      case 5: throw new Error(storageError);
      case 6: throw new Error('Set the date and time on the clock, then try again.');
    }
    await new Promise(resolve => setTimeout(resolve, 150));
  }
  throw new Error('The clock did not confirm receipt. Reopen REMINDER SYNC and try again.');
}

export async function upload(characteristic, reminders, syncTime = false, checkHeader = false) {
  // Updated clocks advertise their limit in the idle receipt's unused saved byte.
  const initial = readReceipt(await characteristic.readValue());
  const capacity = initial.status === 0 && initial.saved === CAPACITY ? CAPACITY : LEGACY_CAPACITY;
  if (reminders?.length > CAPACITY) throw new Error(`The clock holds up to ${CAPACITY} reminders.`);
  const batch = reminders === null ? null : reminders.slice(0, capacity);
  const { legacy, ...receipt } = await sendPackets(characteristic, () => syncPackets(batch, syncTime ? currentWallTime() : null),
    batch?.length ?? 0, 'The clock could not save the reminders. Try again.', checkHeader && syncTime, initial);
  return { ...receipt, capacity, timeSynced: syncTime && !legacy };
}

export function saveNotificationSettings(characteristic, seconds, mode) {
  if (!NOTIFICATION_DURATIONS.includes(seconds)) throw new Error('Choose a notification duration.');
  if (!['both', 'led'].includes(mode)) throw new Error('Choose a notification mode.');
  const packet = Uint8Array.of(5, seconds, Number(mode === 'both'));
  return sendPackets(characteristic, () => [packet], 0,
    'The clock could not save notification settings. Try again.');
}
