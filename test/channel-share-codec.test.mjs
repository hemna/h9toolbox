import test from 'node:test';
import assert from 'node:assert/strict';
import { gzipSync } from 'node:zlib';
import { CHANNEL_COUNT, writeChannel } from '../dist/channel.mjs';
import { exportChannels, inspectChannelImport, importChannels } from '../dist/channels-file.mjs';
import { CHANNEL_SHARE_MAX_PAYLOAD_LENGTH, CHANNEL_SHARE_MAX_SLOTS, CHANNEL_SHARE_VERSION,
  encodeChannelShare, decodeChannelShare } from '../dist/channel-share-codec.mjs';

const off = {type:'off', value:'', polarity:'N'};
const ctcss = {type:'ctcss', value:'123.0', polarity:'N'};
const dcs = {type:'dcs', value:'023', polarity:'R'};

function image(mode = 0x4e) {
  const bytes = new Uint8Array(0x3148).fill(0xff);
  bytes.set([0x54, 0x44, 0x48, 0x39, 0xff, 0xff, 0xff, mode]);
  return bytes;
}

function channel(n, fields = {}) {
  return {n, name:`REPT ${n}`, rx:'146.94000', tx:'146.34000', used:true, scan:true, rxTone:ctcss,
    txTone:dcs, scramble:217, pttId:3, hopping:true, busyLock:true, power:2, mode:'NAM', offsetDirection:2, ...fields};
}

function fixture(value) { return gzipSync(Buffer.from(JSON.stringify(value))).toString('base64url'); }

test('round trips every field and can reimport as a merge', async () => {
  let bytes = writeChannel(image(), 1, channel(1));
  bytes = writeChannel(bytes, 7, channel(7, {name:'SIMPLEX', rx:'433.52500', tx:'', rxTone:off,
    txTone:{...dcs, polarity:'N'}, used:false, scan:false, hopping:false, busyLock:false, pttId:0, scramble:0,
    power:0, mode:'NFM', offsetDirection:0}));
  bytes = writeChannel(bytes, CHANNEL_COUNT, channel(CHANNEL_COUNT, {mode:'AM'}));
  // Additional radio byte must never leak into a channel-only share.
  bytes[8 + 0x3000] = 0x25;
  const names = new Map([[1, 'County repeater \"East\"'], [7, '']]);
  const document = exportChannels(bytes, names);
  const payload = await encodeChannelShare({...document, memoryBlocks:['secret'], password:'secret'});
  assert.match(payload, /^[A-Za-z0-9_-]+$/);
  const decoded = await decodeChannelShare(payload);
  assert.deepEqual(decoded, document);
  assert.equal(JSON.stringify(decoded), JSON.stringify(document));
  assert.deepEqual(inspectChannelImport(bytes, decoded, names).unchanged, [1, 7, CHANNEL_COUNT]);
  const target = writeChannel(image(), 4, channel(4));
  const result = importChannels(target, decoded);
  assert.deepEqual(result.additions, [1, 7, CHANNEL_COUNT]);
  assert.equal(result.image[8 + 0x3000], 0xff);
  assert.equal(exportChannels(result.image).channels.length, 4);
  assert.deepEqual(result.longNames, names);
});

test('preserves raw radio values and distinct radio modes', async () => {
  const document = {...exportChannels(image(0x47)), channels:[channel(2, {name:'LATIN\xe9', rx:'900.12345',
    tx:'930.12345', rxTone:{type:'raw', value:'ffff', polarity:'N'}, txTone:{type:'ctcss', value:'299.9', polarity:'N'}})]};
  assert.deepEqual(await decodeChannelShare(await encodeChannelShare(document)), document);
  assert.deepEqual(await decodeChannelShare(await encodeChannelShare(exportChannels(image(0x48)))), exportChannels(image(0x48)));
});

test('fits a regional repeater list comfortably inside a short URL', async () => {
  const document = {...exportChannels(image()), channels:Array.from({length:36}, (_, i) => channel(i + 1, {
    name:`${['N0HIX', 'W9HUB', 'K9RPT', 'N9NOD'][i % 4]} ${Math.floor(i / 4)}`,
    rx:((i < 18 ? 145.11 : 442.2) + i * 0.025).toFixed(5),
    tx:((i < 18 ? 144.51 : 447.2) + i * 0.025).toFixed(5),
    power:1, mode:'FM', scramble:0, pttId:0, hopping:false, busyLock:false,
    offsetDirection:i < 18 ? 2 : 1, rxTone:i % 3 === 0 ? ctcss : off, txTone:ctcss,
    longName:`${['North', 'West', 'East', 'South'][i % 4]} County Repeater ${i + 1}`,
  }))};
  const payload = await encodeChannelShare(document);
  assert.ok(payload.length < 1400, `36 repeaters produced ${payload.length} payload characters`);
  assert.deepEqual(await decodeChannelShare(payload), document);
});

test('handles a full image worth of channels with all editable fields at their limits', async () => {
  assert.equal(CHANNEL_SHARE_MAX_SLOTS, CHANNEL_COUNT);
  let random = 19;
  const text = (length, base, span) => Array.from({length}, () => {
    random = (Math.imul(random, 1664525) + 1013904223) >>> 0;
    return String.fromCharCode(base + ((random >>> 8) % span));
  }).join('');
  const document = {...exportChannels(image()), channels:Array.from({length:CHANNEL_COUNT}, (_, i) => channel(i + 1, {
    name:text(8, 1, 254), longName:text(32, 32, 95),
    rx:(100 + i * 2.67123).toFixed(5), tx:(599 - i * 2.32987).toFixed(5),
    rxTone:{type:'raw', value:((i * 257 + 33) % 65536).toString(16).padStart(4, '0'), polarity:'N'},
  }))};
  const payload = await encodeChannelShare(document);
  assert.ok(payload.length <= CHANNEL_SHARE_MAX_PAYLOAD_LENGTH);
  assert.deepEqual(await decodeChannelShare(payload), document);
});

test('rejects replacement, clearing, malformed fields, and invalid slot numbers', async () => {
  const document = {...exportChannels(image()), channels:[channel(1)]};
  await assert.rejects(encodeChannelShare({...document, replaceAll:true}), /Invalid channel share/);
  for (const channels of [
    [{n:1, clear:true}], [channel(1, {clear:true})], [channel(1), channel(1)], [channel(CHANNEL_COUNT + 1)],
    [channel(1, {name:'12345678\n'})], [channel(1, {longName:'Printable\n'})], [channel(1, {power:4})],
    [channel(1, {rx:'146.94001\n'})], [channel(1, {txTone:{...dcs, value:'023\n'}})], Array(1),
  ]) await assert.rejects(encodeChannelShare({...document, channels}), /Invalid channel share|Long name must be/);
});

test('rejects damaged, oversized, and unsupported payloads before import', async () => {
  const payload = await encodeChannelShare({...exportChannels(image()), channels:[channel(1)]});
  const row = [1, 'TONE', 14694000, -60000, 0, 0, 1230, 0];
  const broken = Buffer.from(payload, 'base64url');
  broken[broken.length - 1] ^= 1;
  for (const invalid of [null, '', 'A', '#'+payload, payload+'=', broken.toString('base64url'),
    fixture({replaceAll:true}), fixture([CHANNEL_SHARE_VERSION, 3, [row]]),
    fixture([CHANNEL_SHARE_VERSION, 0, [[CHANNEL_COUNT + 1, ...row.slice(1)]]]),
    fixture([CHANNEL_SHARE_VERSION, 0, [row, [0, ...row.slice(1)]]]),
    fixture([CHANNEL_SHARE_VERSION, 0, [[...row, '', false]]]),
  ]) await assert.rejects(decodeChannelShare(invalid), /Invalid channel share/);
  await assert.rejects(decodeChannelShare(fixture([CHANNEL_SHARE_VERSION + 1, 0, [row]])), /Unsupported channel share version/);
  await assert.rejects(decodeChannelShare('A'.repeat(CHANNEL_SHARE_MAX_PAYLOAD_LENGTH + 1)), /size limit/);
  const expansion = gzipSync(Buffer.from(' '.repeat(150000) + '[1,0,[]]')).toString('base64url');
  await assert.rejects(decodeChannelShare(expansion), /size limit/);
});
