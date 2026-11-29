import assert from 'node:assert/strict';
import test from 'node:test';
import { readChannel, writeChannel } from '../dist/channel.mjs';
import { parseChannelsCsv, serializeChannelsCsv } from '../dist/channels-csv.mjs';
import { exportChannels, importChannels } from '../dist/channels-file.mjs';
import { openChannelShare, parseChannelShareUrl } from '../dist/channel-share.mjs';
import { gmrsPreset } from '../dist/gmrs-preset.mjs';

function gmrsImage() {
  const bytes = new Uint8Array(0x3148).fill(0xff);
  bytes.set([0x54,0x44,0x48,0x39,0xff,0xff,0xff,0x47]);
  return bytes;
}

test('both Programmer hosts open the GMRS preset locally', async () => {
  for (const host of ['h9toolbox.com', 'dev.h9toolbox.com']) {
    const share = parseChannelShareUrl(`https://${host}/programmer/?preset=gmrs`);
    assert.deepEqual(await openChannelShare(share, '', () => assert.fail('Unexpected fetch')), gmrsPreset());
  }
  assert.equal(parseChannelShareUrl('https://h9toolbox.com/programmer/?preset=unknown'), null);
});

test('GMRS preset matches the published bands and merges slots 1–30', () => {
  const preset = gmrsPreset();
  const channels = preset.channels;
  assert.deepEqual(channels.map(row => row.n), Array.from({length:30}, (_, i) => i + 1));
  assert.deepEqual(channels.slice(0, 7).map(row => row.rx),
    ['462.56250','462.58750','462.61250','462.63750','462.66250','462.68750','462.71250']);
  assert.deepEqual(channels.slice(7, 14).map(row => row.rx),
    ['467.56250','467.58750','467.61250','467.63750','467.66250','467.68750','467.71250']);
  assert.deepEqual(channels.slice(14, 22).map(row => row.rx),
    ['462.55000','462.57500','462.60000','462.62500','462.65000','462.67500','462.70000','462.72500']);
  for (const row of channels.slice(0, 7).concat(channels.slice(14, 22))) assert.equal(row.tx, row.rx);
  for (const row of channels.slice(7, 14)) {
    assert.equal(row.tx, '');
    assert.equal(row.mode, 'NFM');
  }
  assert.deepEqual(channels.slice(22).map(row => [row.rx, row.tx]),
    channels.slice(14, 22).map(row => [row.rx, row.rx.replace(/^462/, '467')]));

  const image = writeChannel(gmrsImage(), 100, {...channels[0], name:'EXISTING'});
  const csv = parseChannelsCsv(serializeChannelsCsv(preset), image);
  const result = importChannels(image, csv);
  assert.deepEqual(exportChannels(result.image).channels.slice(0, 30), channels);
  assert.equal(readChannel(result.image, 100).name, 'EXISTING');
  assert.equal(readChannel(image, 1).valid, false);
  assert.deepEqual(result.removals, []);
});
