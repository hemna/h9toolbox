import { CHANNEL_SHARE_MAX_PAYLOAD_LENGTH, decodeChannelShare, encodeChannelShare } from './channel-share-codec.mjs';
import { gmrsPreset } from './gmrs-preset.mjs?v=gmrs-simplex';

const SHORT_PART = /^[A-Za-z0-9_-]{22}$/;
const SERIALIZED = /^[A-Za-z0-9_-]+$/;
const NONCE_BYTES = 12;
const TAG_BYTES = 16;
const MAX_CIPHERTEXT = CHANNEL_SHARE_MAX_PAYLOAD_LENGTH + 40;

function shareBytes(text) {
  return Uint8Array.from(atob(text.replaceAll('-', '+').replaceAll('_', '/')), char => char.charCodeAt(0));
}

function shareText(bytes) {
  let binary = '';
  for (const byte of bytes) binary += String.fromCharCode(byte);
  return btoa(binary).replaceAll('+', '-').replaceAll('/', '_').replace(/=+$/, '');
}

async function encryptShare(payload) {
  const secret = crypto.getRandomValues(new Uint8Array(16));
  const iv = crypto.getRandomValues(new Uint8Array(NONCE_BYTES));
  const key = await crypto.subtle.importKey('raw', secret, 'AES-GCM', false, ['encrypt']);
  const ciphertext = new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM', iv}, key, shareBytes(payload)));
  const packet = new Uint8Array(iv.length + ciphertext.length);
  packet.set(iv);
  packet.set(ciphertext, iv.length);
  return {key:shareText(secret), payload:shareText(packet)};
}

async function decryptShare(payload, secret) {
  try {
    const packet = shareBytes(payload);
    if (packet.length <= NONCE_BYTES + TAG_BYTES) throw new Error('Truncated share');
    const key = await crypto.subtle.importKey('raw', shareBytes(secret), 'AES-GCM', false, ['decrypt']);
    const iv = packet.subarray(0, NONCE_BYTES);
    const plaintext = await crypto.subtle.decrypt({name:'AES-GCM', iv}, key, packet.subarray(NONCE_BYTES));
    return shareText(new Uint8Array(plaintext));
  } catch {
    throw new Error('This short link could not be opened. Copy the entire link and try again.');
  }
}

// A query marker forces navigation from the ordinary programmer, so any
// analytics already loaded there cannot observe the new document's fragment.
export function parseChannelShareUrl(page) {
  const url = new URL(page);
  if (url.searchParams.get('share') !== '1') {
    return url.searchParams.get('preset') === 'gmrs' ? {preset:'gmrs'} : null;
  }
  if (url.hash.startsWith('#c=')) {
    const payload = url.hash.slice(3);
    if (payload.length <= CHANNEL_SHARE_MAX_PAYLOAD_LENGTH && SERIALIZED.test(payload)) return {payload};
  } else if (url.hash.startsWith('#id=')) {
    const parts = url.hash.slice(4).split('.');
    if (parts.length === 2 && parts.every(part => SHORT_PART.test(part))) {
      const [id, key] = parts;
      return {id, key};
    }
  }
  throw new Error('This channel share link is incomplete or invalid. Copy the entire link and try again.');
}

export function channelShareApi(config, page) {
  if (!config) return '';
  const url = new URL(config);
  if (url.origin !== new URL(page).origin && url.protocol !== 'https:') throw new Error('Invalid channel share service URL.');
  if (url.href !== `${url.origin}/`) throw new Error('Use the channel share service origin.');
  return url.origin;
}

function apiOptions(options = {}) {
  return {credentials:'omit', redirect:'error', referrerPolicy:'no-referrer',
    signal:AbortSignal.timeout(7000), ...options};
}

async function readShareResponse(response, max) {
  if (!response.body) throw new Error('Missing share data.');
  const reader = response.body.getReader();
  const decoder = new TextDecoder('utf-8', {fatal:true});
  let count = 0, result = '';
  try {
    while (true) {
      const {value, done} = await reader.read();
      if (done) return result + decoder.decode();
      count += value.length;
      if (count > max) {
        await reader.cancel();
        throw new Error('Share response is too large.');
      }
      result += decoder.decode(value, {stream:true});
    }
  } finally {
    reader.releaseLock();
  }
}

export async function createChannelShare(document, page, api = '', fetchShare = fetch) {
  const payload = await encodeChannelShare(document);
  const url = new URL(page);
  url.search = '?share=1';
  url.hash = `c=${payload}`;
  if (api) {
    try {
      const encrypted = await encryptShare(payload);
      const response = await fetchShare(`${api}/v1/shares`, apiOptions({
        method:'POST', headers:{'Content-Type':'text/plain'}, body:encrypted.payload,
      }));
      if (!response.ok) throw new Error('Share service declined the request.');
      const {id} = JSON.parse(await readShareResponse(response, 512));
      if (typeof id !== 'string' || !SHORT_PART.test(id)) throw new Error('Invalid share ID.');
      url.hash = `id=${id}.${encrypted.key}`;
      return {url:url.href, short:true};
    } catch {
      return {url:url.href, short:false, serviceUnavailable:true};
    }
  }
  return {url:url.href, short:false};
}

export async function openChannelShare(share, api = '', fetchShare = fetch) {
  if (share.preset === 'gmrs') return gmrsPreset();
  if (share.payload) return decodeChannelShare(share.payload);
  if (!api) throw new Error('This site has no short-link service configured. Ask the sender for a full link or a channel CSV.');
  try {
    const response = await fetchShare(`${api}/v1/shares/${share.id}`, apiOptions());
    if (response.status === 404 || response.status === 410) {
      throw new Error('This short link has expired or is not available yet.');
    }
    if (!response.ok) throw new Error('The short-link service is unavailable. Try again in a moment.');
    const ciphertext = await readShareResponse(response, MAX_CIPHERTEXT);
    if (!SERIALIZED.test(ciphertext)) throw new Error('The short-link service returned invalid data.');
    return decodeChannelShare(await decryptShare(ciphertext, share.key));
  } catch (error) {
    if (error.name === 'TimeoutError' || error instanceof TypeError) {
      throw new Error('The short-link service could not be reached. Try again in a moment.');
    }
    throw error;
  }
}
