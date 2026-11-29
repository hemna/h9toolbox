import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import { runInNewContext } from 'node:vm';
import { writeChannel } from '../dist/channel.mjs';
import { exportChannels } from '../dist/channels-file.mjs';
import { channelShareApi, createChannelShare, openChannelShare, parseChannelShareUrl } from '../dist/channel-share.mjs';

const page = 'https://h9toolbox.com/programmer/?old=1#other';
const api = 'https://share.h9toolbox.com';
const id = 'A'.repeat(22);

function channels() {
  const image = new Uint8Array(0x3148).fill(0xff);
  image.set([0x54,0x44,0x48,0x39,0xff,0xff,0xff,0x4e]);
  const off = {type:'off', value:'', polarity:'N'};
  const row = {n:199, name:'CALL', rx:'146.52000', tx:'', used:true, scan:false,
    rxTone:off, txTone:off, scramble:0, pttId:0, hopping:false, busyLock:false,
    power:1, mode:'NFM', offsetDirection:0};
  return exportChannels(writeChannel(image, row.n, row), new Map([[row.n, 'Local calling']]));
}

test('GitHub Pages share includes channel data in a fragment and needs no service', async () => {
  const expected = channels();
  const {url, short} = await createChannelShare(expected, page, '', () => assert.fail('Unexpected fetch'));
  assert.equal(short, false);
  assert.equal(new URL(url).search, '?share=1');
  assert.match(new URL(url).hash, /^#c=[A-Za-z0-9_-]+$/);
  assert.deepEqual(await openChannelShare(parseChannelShareUrl(url)), expected);
  assert.equal(parseChannelShareUrl(page), null);
  assert.equal(parseChannelShareUrl('https://h9toolbox.com/programmer/#c=BA'), null);
  assert.throws(() => parseChannelShareUrl(`${page.split('?')[0]}?share=1#c=bad!`), /invalid/);
});

test('short services only receive ciphertext and the lookup ID', async () => {
  const expected = channels();
  let packet;
  const send = async (url, init) => {
    assert.equal(url, `${api}/v1/shares`);
    assert.equal(init.method, 'POST');
    assert.equal(init.credentials, 'omit');
    assert.equal(init.referrerPolicy, 'no-referrer');
    packet = init.body;
    assert.match(packet, /^[A-Za-z0-9_-]+$/);
    return Response.json({id}, {status:201});
  };
  const get = async (url, init) => {
    assert.equal(url, `${api}/v1/shares/${id}`);
    assert.equal(init.referrerPolicy, 'no-referrer');
    return new Response(packet);
  };
  const {url, short} = await createChannelShare(expected, page, api, send);
  const link = parseChannelShareUrl(url);
  assert.equal(short, true);
  assert.ok(url.length < 100);
  const direct = await createChannelShare(expected, page);
  assert.notEqual(packet, parseChannelShareUrl(direct.url).payload);
  assert.deepEqual(await openChannelShare(link, api, get), expected);
  const key = (link.key[0] === 'A' ? 'B' : 'A') + link.key.slice(1);
  await assert.rejects(openChannelShare({...link, key}, api, get), /could not be opened/);
  await assert.rejects(openChannelShare(link, api, async () => new Response(null, {status:404})), /expired/);
});

test('an unavailable configured share service falls back to a full link', async () => {
  const result = await createChannelShare(channels(), page, api, async () => new Response(null, {status:429}));
  assert.equal(result.short, false);
  assert.equal(result.serviceUnavailable, true);
  assert.deepEqual(await openChannelShare(parseChannelShareUrl(result.url)), channels());
  assert.equal(channelShareApi(`${api}/`, page), api);
  assert.throws(() => channelShareApi('http://attacker.example', page), /Invalid/);
});

test('production analytics skips incoming shared channels before loading Google code', async () => {
  const script = await readFile(new URL('../dist/analytics.js', import.meta.url), 'utf8');
  const href = 'https://h9toolbox.com/programmer/';
  function run(search) {
    const head = [];
    runInNewContext(script, {
      URLSearchParams, location:new URL(href + search), window:{},
      document:{currentScript:{hasAttribute:name => name === 'data-private-channel-links'},
        title:'Programmer', createElement:() => ({}), head:{appendChild:node => head.push(node)}},
    });
    return head;
  }
  assert.equal(run('').length, 1);
  assert.deepEqual(run('?share=1#c=secret'), []);
  assert.deepEqual(run('?share=1#id=secret'), []);
});
