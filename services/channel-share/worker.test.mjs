import assert from 'node:assert/strict';
import test from 'node:test';
import worker, { MAX_PAYLOAD_LENGTH, SHARE_TTL } from './worker.mjs';

const SERVICE = 'https://share.h9toolbox.com/v1/shares';
const SITE = 'https://h9toolbox.com';
const EXAMPLE = 'a_f-19';

function fixture(config = {}) {
  const shares = new Map();
  const expirations = new Map();
  const env = {
    CHANNEL_SHARES: {
      async put(key, payload, options) {
        shares.set(key, payload);
        expirations.set(key, options.expirationTtl);
      },
      async get(key) { return shares.get(key) ?? null; },
    },
    ...config,
  };
  const request = (init, url = SERVICE) => worker.fetch(new Request(url, init), env);
  const post = (body, headers = {}) => request({
    method: 'POST', body, headers: { Origin: SITE, 'Content-Type': 'text/plain; charset=UTF-8', ...headers },
  });
  return { shares, expirations, request, post };
}

test('stores exact ciphertext, creates fresh IDs, and expires records at 30 days', async () => {
  const { shares, expirations, request, post } = fixture();
  const response = await post(EXAMPLE);
  assert.equal(response.status, 201);
  assert.equal(response.headers.get('Access-Control-Allow-Origin'), SITE);
  assert.equal(response.headers.get('Cache-Control'), 'no-store');
  const { id } = await response.json();
  assert.match(id, /^[A-Za-z0-9_-]{21}[AQgw]$/);
  const key = `v1:${id}`;
  assert.equal(shares.get(key), EXAMPLE);
  assert.equal(expirations.get(key), 2_592_000);
  assert.equal(SHARE_TTL, 2_592_000);
  assert.notEqual((await (await post(EXAMPLE)).json()).id, id);

  const url = `${SERVICE}/${id}`;
  const read = await request({ headers: { Origin: SITE } }, url);
  assert.equal(read.status, 200);
  assert.equal(read.headers.get('Content-Type'), 'text/plain; charset=utf-8');
  assert.equal(read.headers.get('Cache-Control'), 'no-store');
  assert.equal(await read.text(), EXAMPLE);
  assert.equal(await (await request({}, url)).text(), EXAMPLE);
  shares.delete(key);
  assert.equal((await request({}, url)).status, 404);
});

test('matches exact allowed browser origins and requires one for creation', async () => {
  const { post, request, shares } = fixture();
  for (const origin of ['https://h9toolbox.com.evil.example', 'https://dev.h9toolbox.com', 'null', '*', 'http://h9toolbox.com']) {
    const denied = await post(EXAMPLE, { Origin: origin });
    assert.equal(denied.status, 403);
    assert.equal(denied.headers.get('Access-Control-Allow-Origin'), null);
  }
  assert.equal((await request({ method: 'POST', body: EXAMPLE })).status, 403);
  assert.equal(shares.size, 0);

  const preview = 'https://test.h9toolbox.com';
  const custom = fixture({ ALLOWED_ORIGINS: `${SITE}, ${preview}` });
  const ok = await custom.post(EXAMPLE, { Origin: preview });
  assert.equal(ok.status, 201);
  assert.equal(ok.headers.get('Access-Control-Allow-Origin'), preview);
  const { id } = await ok.json();
  assert.equal((await custom.request({ headers: { Origin: 'https://stranger.example' } }, `${SERVICE}/${id}`)).status, 403);
});

test('allows preflights only for the endpoint method and content type', async () => {
  const { request } = fixture();
  const headers = { Origin: SITE, 'Access-Control-Request-Method': 'POST', 'Access-Control-Request-Headers': 'content-type' };
  const response = await request({ method: 'OPTIONS', headers });
  assert.equal(response.status, 204);
  assert.equal(response.headers.get('Access-Control-Allow-Origin'), SITE);
  assert.equal(response.headers.get('Access-Control-Allow-Methods'), 'POST, OPTIONS');
  assert.equal(response.headers.get('Access-Control-Allow-Headers'), 'Content-Type');
  assert.equal((await request({ method: 'OPTIONS', headers: { ...headers, 'Access-Control-Request-Method': 'DELETE' } })).status, 403);
  assert.equal((await request({ method: 'OPTIONS', headers: { ...headers, 'Access-Control-Request-Headers': 'Content-Type, X-Unknown' } })).status, 403);
});

test('rejects listing, mutation, and unknown endpoints', async () => {
  const { request } = fixture();
  assert.equal((await request({})).status, 405);
  const url = `${SERVICE}/${'A'.repeat(22)}`;
  assert.equal((await request({ method: 'DELETE', headers: { Origin: SITE } }, url)).status, 405);
  assert.equal((await request({}, `${SERVICE}/bad-id`)).status, 404);
  assert.equal((await request({}, `${url}?extra=1`)).status, 404);
});

test('validates media type and payload shape without storing failed submissions', async () => {
  const { post, shares } = fixture();
  assert.equal((await post(EXAMPLE, { 'Content-Type': 'application/json' })).status, 415);
  for (const body of ['', 'A', 'abcd=', ' space ', 'abc+d', 'abc/d', 'αβγ', 'abc\n']) {
    assert.equal((await post(body)).status, 400);
  }
  assert.equal(shares.size, 0);
});

test('enforces the size bound even for streamed bodies without a Content-Length header', async () => {
  const { post, request, shares } = fixture();
  assert.equal((await post('a'.repeat(MAX_PAYLOAD_LENGTH))).status, 201);
  assert.equal((await post(EXAMPLE, { 'Content-Length': String(MAX_PAYLOAD_LENGTH + 1) })).status, 413);
  assert.equal((await post('a'.repeat(MAX_PAYLOAD_LENGTH + 1))).status, 413);
  let cancelled = false;
  const body = new ReadableStream({
    start(controller) {
      controller.enqueue(new Uint8Array(MAX_PAYLOAD_LENGTH).fill(65));
      controller.enqueue(new Uint8Array([65]));
    },
    cancel() { cancelled = true; },
  });
  const denied = await request({ method: 'POST', body, duplex: 'half', headers: { Origin: SITE, 'Content-Type': 'text/plain' } });
  assert.equal(denied.status, 413);
  assert.equal(cancelled, true);
  assert.equal(shares.size, 1);
});

test('KV failures produce a generic service error', async () => {
  const unavailable = async () => { throw new Error('internal store details'); };
  const { post, request } = fixture({ CHANNEL_SHARES: { get: unavailable, put: unavailable } });
  const write = await post(EXAMPLE);
  assert.equal(write.status, 503);
  assert.deepEqual(await write.json(), { error: 'Channel sharing is temporarily unavailable.' });
  assert.equal((await request({}, `${SERVICE}/${'A'.repeat(22)}`)).status, 503);
});
