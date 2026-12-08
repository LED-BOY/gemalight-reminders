export const CAPACITY = 16;
export const MESSAGE_LENGTH = 32;
export const SERVICE = '58eaee40-09b4-46c8-b23a-cd8af52c0210';
export const TRANSFER = '58eaee40-09b4-46c8-b23a-cd8af52c0211';

const VERSION = 1;
const RECORD_SIZE = 4 + MESSAGE_LENGTH;
const CHUNK_SIZE = 17;
const encoder = new TextEncoder();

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
    throw new Error('Use 1 to 32 characters from the clock’s supported character set.');
  }
  return { date, time, message: trimmed };
}

export function* syncPackets(reminders) {
  if (reminders.length > CAPACITY) throw new Error(`The clock holds up to ${CAPACITY} reminders.`);
  const bytes = new Uint8Array(RECORD_SIZE * reminders.length);
  const view = new DataView(bytes.buffer);
  for (const [index, entry] of reminders.entries()) {
    const { date, time, message } = validateReminder(entry.date, entry.time, entry.message);
    const offset = index * RECORD_SIZE;
    view.setUint32(offset, wallTime(date, time), true);
    bytes.set(encoder.encode(message), offset + 4);
  }
  yield Uint8Array.of(1, VERSION, reminders.length);
  for (let offset = 0; offset < bytes.length; offset += CHUNK_SIZE) {
    const chunk = bytes.subarray(offset, offset + CHUNK_SIZE);
    const packet = new Uint8Array(3 + chunk.length);
    packet.set([2, offset & 255, offset >> 8]);
    packet.set(chunk, 3);
    yield packet;
  }
  yield Uint8Array.of(3);
}

function readReceipt(value) {
  if (value.byteLength !== 4 || value.getUint8(0) !== VERSION) {
    throw new Error('This clock uses an incompatible reminder protocol.');
  }
  return { status: value.getUint8(1), saved: value.getUint8(2), skipped: value.getUint8(3) };
}

export async function upload(characteristic, reminders) {
  // The first protected read triggers the system passkey prompt if required.
  const initial = readReceipt(await characteristic.readValue());
  if (initial.status === 2 || initial.status === 3) {
    throw new Error('The previous sync is finishing. Reopen Reminder Sync to send a new list.');
  }
  for (const packet of syncPackets(reminders)) {
    await characteristic.writeValueWithResponse(packet);
  }

  for (let attempt = 0; attempt < 20; attempt++) {
    const receipt = readReceipt(await characteristic.readValue());
    switch (receipt.status) {
      case 3:
        if (receipt.saved + receipt.skipped !== reminders.length) {
          throw new Error('The clock returned an unexpected reminder count. Reopen Reminder Sync and try again.');
        }
        return receipt;
      case 4: throw new Error('The clock rejected the reminder list. Check it and try again.');
      case 5: throw new Error('The clock could not save the list. Try again.');
      case 6: throw new Error('Set the date and time on the clock, then try again.');
    }
    await new Promise(resolve => setTimeout(resolve, 150));
  }
  throw new Error('The clock did not confirm receipt. Reopen Reminder Sync and try again.');
}
