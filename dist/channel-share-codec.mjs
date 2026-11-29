import { CHANNEL_COUNT } from './channel.mjs';
import { checkLongName } from './channel-labels.mjs';
import { CHANNELS_FORMAT, CHANNELS_VERSION } from './channels-file.mjs';

// A versioned UTF-8 JSON array [version, radioMode, rows], gzip-compressed
// and encoded as unpadded base64url. Each row is a populated merge entry.
export const CHANNEL_SHARE_VERSION = 1;
export const CHANNEL_SHARE_MAX_SLOTS = CHANNEL_COUNT;
export const CHANNEL_SHARE_MAX_PAYLOAD_LENGTH = 49152;
const MAX_GZIP_BYTES = CHANNEL_SHARE_MAX_PAYLOAD_LENGTH * 3 / 4;
const MAX_JSON_BYTES = 36000;
const MAX_FREQUENCY = 99999999;
const RADIO_MODES = ['Normal', 'HAM', 'GMRS'];
const CHANNEL_MODES = ['FM', 'NFM', 'AM', 'NAM'];
const TX_OFF = null;
const DCS_NORMAL = 0x1000, DCS_REVERSE = 0x2000, RAW_TONE = 0x10000;

function invalid() { return new Error('Invalid channel share data.'); }
function tooLarge() { return new Error('Channel share data exceeds the size limit.'); }
function inRange(value, min, max) { return Number.isInteger(value) && value >= min && value <= max; }
function validName(name) { return typeof name === 'string' && name.length <= 8 && !/[^\x01-\xfe]/.test(name); }

function frequencyUnits(value) {
  if (typeof value !== 'string' || !/^\d{1,3}\.\d{5}$/.test(value)) throw invalid();
  const units = Number(value.replace('.', ''));
  if (!inRange(units, 1, MAX_FREQUENCY) || frequencyLabel(units) !== value) throw invalid();
  return units;
}

function frequencyLabel(units) { return (units / 100000).toFixed(5); }

function packTone(tone) {
  if (!tone || typeof tone.value !== 'string') throw invalid();
  if (tone.type === 'dcs' && tone.value.length === 3 && /^[0-7]{3}$/.test(tone.value) && ['N', 'R'].includes(tone.polarity)) {
    return (tone.polarity === 'R' ? DCS_REVERSE : DCS_NORMAL) + Number.parseInt(tone.value, 8);
  }
  if (tone.polarity === 'N') {
    if (tone.type === 'off' && tone.value === '') return 0;
    if (tone.type === 'ctcss' && /^\d{2,3}\.\d$/.test(tone.value)) {
      const value = Number(tone.value.replace('.', ''));
      if (inRange(value, 500, 3000) && (value / 10).toFixed(1) === tone.value) return value;
    }
    if (tone.type === 'raw' && tone.value.length === 4 && /^[0-9a-f]{4}$/.test(tone.value)) return RAW_TONE + Number.parseInt(tone.value, 16);
  }
  throw invalid();
}

function unpackTone(value) {
  if (value === 0) return {type:'off', value:'', polarity:'N'};
  if (inRange(value, 500, 3000)) return {type:'ctcss', value:(value / 10).toFixed(1), polarity:'N'};
  if (inRange(value, DCS_NORMAL, DCS_NORMAL + 0x1ff) || inRange(value, DCS_REVERSE, DCS_REVERSE + 0x1ff)) {
    return {type:'dcs', value:(value & 0x1ff).toString(8).padStart(3, '0'), polarity:value >= DCS_REVERSE ? 'R' : 'N'};
  }
  if (inRange(value, RAW_TONE, RAW_TONE + 0xffff)) {
    return {type:'raw', value:(value - RAW_TONE).toString(16).padStart(4, '0'), polarity:'N'};
  }
  throw invalid();
}

function checkSlot(n, seen) {
  if (!inRange(n, 1, CHANNEL_SHARE_MAX_SLOTS) || seen.has(n)) throw invalid();
  seen.add(n);
}

function packDocument(document) {
  const radioMode = RADIO_MODES.indexOf(document?.mode);
  if (!document || document.format !== CHANNELS_FORMAT || document.formatVersion !== CHANNELS_VERSION ||
      document.model !== 'TD-H9' || radioMode < 0 || document.replaceAll !== false ||
      !Array.isArray(document.channels) || document.channels.length > CHANNEL_SHARE_MAX_SLOTS) throw invalid();

  const seen = new Set();
  let previous = 0;
  const rows = Array.from(document.channels, channel => {
    if (!channel || channel.clear || !validName(channel.name)) throw invalid();
    const {n, name, used, scan, hopping, busyLock, power, pttId, offsetDirection, scramble} = channel;
    checkSlot(n, seen);
    const mode = CHANNEL_MODES.indexOf(channel.mode);
    if ([used, scan, hopping, busyLock].some(value => typeof value !== 'boolean') ||
        [power, pttId, offsetDirection].some(value => !inRange(value, 0, 3)) ||
        !inRange(scramble, 0, 255) || mode < 0) throw invalid();
    const options = Number(used) | Number(scan) << 1 | Number(hopping) << 2 | Number(busyLock) << 3 |
      power << 4 | pttId << 6 | offsetDirection << 8 | mode << 10;
    const rx = frequencyUnits(channel.rx);
    const tx = channel.tx === '' ? TX_OFF : frequencyUnits(channel.tx) - rx;
    // Slot and TX deltas shrink consecutively numbered channels and simplex rows.
    const row = [n - previous, name, rx, tx, options, scramble, packTone(channel.rxTone), packTone(channel.txTone)];
    if (Object.hasOwn(channel, 'longName')) row.push(checkLongName(channel.longName));
    previous = n;
    return row;
  });
  return [CHANNEL_SHARE_VERSION, radioMode, rows];
}

function unpackDocument(value) {
  if (!Array.isArray(value) || value.length !== 3) throw invalid();
  const [version, radioMode, rows] = value;
  if (version !== CHANNEL_SHARE_VERSION) throw new Error('Unsupported channel share version.');
  if (!inRange(radioMode, 0, RADIO_MODES.length - 1) || !Array.isArray(rows) ||
      rows.length > CHANNEL_SHARE_MAX_SLOTS) throw invalid();

  const seen = new Set();
  let previous = 0;
  const channels = rows.map(row => {
    if (!Array.isArray(row) || (row.length !== 8 && row.length !== 9)) throw invalid();
    const [slotDelta, name, rx, txDelta, options, scramble, rxTone, txTone, longName] = row;
    if (!inRange(slotDelta, -CHANNEL_SHARE_MAX_SLOTS, CHANNEL_SHARE_MAX_SLOTS) || !validName(name) ||
        !inRange(rx, 1, MAX_FREQUENCY) || !inRange(options, 0, 0xfff) || !inRange(scramble, 0, 255) ||
        (txDelta !== TX_OFF && (!Number.isInteger(txDelta) || !inRange(rx + txDelta, 1, MAX_FREQUENCY)))) throw invalid();
    const n = previous + slotDelta;
    checkSlot(n, seen);
    previous = n;
    const channel = {
      n, name, rx:frequencyLabel(rx), tx:txDelta === TX_OFF ? '' : frequencyLabel(rx + txDelta),
      used:!!(options & 1), scan:!!(options & 2), rxTone:unpackTone(rxTone), txTone:unpackTone(txTone),
      scramble, pttId:(options >> 6) & 3, hopping:!!(options & 4), busyLock:!!(options & 8),
      power:(options >> 4) & 3, mode:CHANNEL_MODES[(options >> 10) & 3], offsetDirection:(options >> 8) & 3,
    };
    if (row.length === 9) channel.longName = checkLongName(longName);
    return channel;
  });
  return {format:CHANNELS_FORMAT, formatVersion:CHANNELS_VERSION, model:'TD-H9',
    mode:RADIO_MODES[radioMode], replaceAll:false, channels};
}

function toBase64Url(bytes) {
  let binary = '';
  for (let start = 0; start < bytes.length; start += 8192) {
    binary += String.fromCharCode(...bytes.subarray(start, start + 8192));
  }
  return btoa(binary).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function fromBase64Url(payload) {
  if (typeof payload !== 'string' || !payload.length) throw invalid();
  if (payload.length > CHANNEL_SHARE_MAX_PAYLOAD_LENGTH) throw tooLarge();
  if (payload.length % 4 === 1 || /[^A-Za-z0-9_-]/.test(payload)) throw invalid();
  const bytes = Uint8Array.from(atob(payload.replace(/-/g, '+').replace(/_/g, '/')), code => code.charCodeAt(0));
  if (toBase64Url(bytes) !== payload) throw invalid();
  return bytes;
}

async function transform(bytes, stream, limit) {
  // Feed small chunks so a highly compressible payload cannot inflate the
  // entire output at once before the reader can enforce its byte limit.
  let offset = 0;
  const source = new ReadableStream({pull(controller) {
    const end = Math.min(offset + 256, bytes.length);
    if (end > offset) controller.enqueue(bytes.subarray(offset, end));
    offset = end;
    if (offset === bytes.length) controller.close();
  }});
  const reader = source.pipeThrough(stream).getReader();
  const chunks = [];
  let length = 0;
  try {
    for (;;) {
      const {value, done} = await reader.read();
      if (done) break;
      if (value.length > limit - length) {
        await reader.cancel().catch(() => {});
        throw tooLarge();
      }
      length += value.length;
      chunks.push(value);
    }
  } finally {
    reader.releaseLock();
  }
  const output = new Uint8Array(length);
  offset = 0;
  for (const chunk of chunks) {
    output.set(chunk, offset);
    offset += chunk.length;
  }
  return output;
}

export async function encodeChannelShare(document) {
  const json = new TextEncoder().encode(JSON.stringify(packDocument(document)));
  if (json.length > MAX_JSON_BYTES) throw tooLarge();
  if (typeof CompressionStream !== 'function') throw new Error('This browser cannot compress channel shares.');
  return toBase64Url(await transform(json, new CompressionStream('gzip'), MAX_GZIP_BYTES));
}

export async function decodeChannelShare(payload) {
  const bytes = fromBase64Url(payload);
  if (bytes[0] !== 0x1f || bytes[1] !== 0x8b || bytes[2] !== 0x08) throw invalid();
  if (typeof DecompressionStream !== 'function') throw new Error('This browser cannot open compressed channel shares.');
  let json;
  try {
    json = await transform(bytes, new DecompressionStream('gzip'), MAX_JSON_BYTES);
  } catch (error) {
    if (error instanceof TypeError) throw invalid();
    throw error;
  }
  let value;
  try {
    value = JSON.parse(new TextDecoder('utf-8', {fatal:true}).decode(json));
  } catch { throw invalid(); }
  return unpackDocument(value);
}
