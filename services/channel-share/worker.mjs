// 49,152 codec characters, plus base64url room for the AES-GCM nonce and tag.
export const MAX_PAYLOAD_LENGTH = 49_192;
export const SHARE_TTL = 30 * 24 * 60 * 60;

const DEFAULT_ORIGIN = 'https://h9toolbox.com';
const PATH = /^\/v1\/shares(?:\/([A-Za-z0-9_-]{22}))?$/;
const INVALID_BASE64URL = /[^A-Za-z0-9_-]/;
const TEXT = 'text/plain; charset=utf-8';

function allowedOrigin(origin, configured) {
  if (!origin || !/^https?:\/\//.test(origin)) return false;
  try {
    return new URL(origin).origin === origin &&
      (configured ?? DEFAULT_ORIGIN).split(',').some(value => value.trim() === origin);
  } catch {
    return false;
  }
}

function headersFor(origin) {
  const headers = new Headers({
    'Cache-Control': 'no-store',
    'Referrer-Policy': 'no-referrer',
    'X-Content-Type-Options': 'nosniff',
    Vary: 'Origin',
  });
  if (origin) headers.set('Access-Control-Allow-Origin', origin);
  return headers;
}

function failure(status, error, headers) {
  return Response.json({ error }, { status, headers });
}

function newId() {
  const bytes = crypto.getRandomValues(new Uint8Array(16));
  return btoa(String.fromCharCode(...bytes)).replaceAll('+', '-').replaceAll('/', '_').replace(/=+$/, '');
}

async function readPayload(body) {
  if (!body) return { status: 400, error: 'A share payload is required.' };
  const reader = body.getReader();
  const decoder = new TextDecoder('utf-8', { fatal: true });
  let size = 0;
  let payload = '';
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      size += value.byteLength;
      if (size > MAX_PAYLOAD_LENGTH) {
        await reader.cancel().catch(() => {});
        return { status: 413, error: 'Share payload is too large.' };
      }
      payload += decoder.decode(value, { stream: true });
    }
    payload += decoder.decode();
  } catch {
    return { status: 400, error: 'Could not read the share payload.' };
  } finally {
    reader.releaseLock();
  }
  if (!payload || payload.length !== size || payload.length % 4 === 1 || INVALID_BASE64URL.test(payload)) {
    return { status: 400, error: 'Expected an unpadded base64url share payload.' };
  }
  return { payload };
}

function preflight(request, method, headers) {
  const intended = request.headers.get('Access-Control-Request-Method');
  const requested = request.headers.get('Access-Control-Request-Headers');
  if (intended !== method || requested?.split(',').some(header => header.trim().toLowerCase() !== 'content-type')) {
    return failure(403, 'This cross-origin request is unavailable.', headers);
  }
  headers.set('Access-Control-Allow-Methods', `${method}, OPTIONS`);
  headers.set('Access-Control-Allow-Headers', 'Content-Type');
  headers.append('Vary', 'Access-Control-Request-Method, Access-Control-Request-Headers');
  return new Response(null, { status: 204, headers });
}

async function handle(request, env) {
  const origin = request.headers.get('Origin');
  const allowed = allowedOrigin(origin, env.ALLOWED_ORIGINS);
  const headers = headersFor(allowed ? origin : null);
  if ((origin !== null && !allowed) || (!allowed && request.method !== 'GET')) {
    return failure(403, 'This origin cannot access channel sharing.', headers);
  }

  const { pathname, search } = new URL(request.url);
  const route = PATH.exec(pathname);
  if (!route || search) return failure(404, 'Channel share endpoint unavailable.', headers);
  const id = route[1];
  const method = id ? 'GET' : 'POST';
  if (request.method === 'OPTIONS') return preflight(request, method, headers);
  if (request.method !== method) {
    headers.set('Allow', `${method}, OPTIONS`);
    return failure(405, 'This method is unavailable for this endpoint.', headers);
  }

  if (id) {
    let payload;
    try {
      payload = await env.CHANNEL_SHARES.get(`v1:${id}`);
    } catch {
      return failure(503, 'Channel sharing is temporarily unavailable.', headers);
    }
    if (payload === null) return failure(404, 'Channel share unavailable or expired.', headers);
    headers.set('Content-Type', TEXT);
    return new Response(payload, { headers });
  }

  if (request.headers.get('Content-Type')?.split(';')[0].trim().toLowerCase() !== 'text/plain') {
    return failure(415, 'Send the share payload as text/plain.', headers);
  }
  const length = request.headers.get('Content-Length');
  if (length !== null && Number(length) > MAX_PAYLOAD_LENGTH) {
    return failure(413, 'Share payload is too large.', headers);
  }
  const result = await readPayload(request.body);
  if (result.error) return failure(result.status, result.error, headers);

  const shareId = newId();
  try {
    await env.CHANNEL_SHARES.put(`v1:${shareId}`, result.payload, { expirationTtl: SHARE_TTL });
  } catch {
    return failure(503, 'Channel sharing is temporarily unavailable.', headers);
  }
  return Response.json({ id: shareId }, { status: 201, headers });
}

export default { fetch: handle };
