// H9MODS01 module bundles for H9 Toolbox Firmware's module loader
// (firmware-research/module-loader). Mirrors build.py's bundle()/parse_bundle()
// and the checks the main-flash stub makes before it runs a module.
//
//   +0  "H9MODS01"  +8 u16 version 1  +10 u16 count (1-255)  +12 u32 bundle bytes
//   +16 + 32*i: name[16], u32 offset, u32 size, u32 bss, u16 entry, u16 CRC-16/XMODEM
// Module 0 is the menu. A .h9mod file is a bundle holding one module.

import { crc16 } from '../boot-logo/resource.mjs';

export const MAGIC = 'H9MODS01';
export const VERSION = 1;
export const HEADER = 16;
export const ENTRY = 32;
export const NAME_BYTES = 16;
export const LOAD_ADDRESS = 0x29f00;
export const RAM_SLOT = 0x2000;          // 0x29F00-0x2BEFF, taken from the stock heap
export const CHIP_SLOT = 0x1f000;        // the modules upload slot: 0xCC1000-0xCDFFFF
export const MAX_MODULES = 255;
export const MENU_LIST_MAX = 64;         // menu.c shows at most this many modules
// Characters the menu's font can draw (modules/menu/font5x7.py; lower case is shown as upper case).
export const MENU_CHARS = ' 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-.:>/?';

// Optional trailer. Older loaders continue to consume the same entry layout.
const MENU_METADATA = 'H9MENU01';
export const MENU_CATEGORIES = Object.freeze(['', 'apps', 'games', 'tools', 'diagnostics', 'setup', 'aprs']);

const text = new TextEncoder();
const ascii = bytes => String.fromCharCode(...bytes);

// Problems with a module that would stop the stub loading it (errors) or make
// it look wrong in the menu (warnings).
export function checkModule(m) {
  const errors = [], warnings = [];
  if (!m.name || m.name.length > NAME_BYTES || !/^[\x20-\x7e]+$/.test(m.name)) errors.push(`name must be 1-${NAME_BYTES} ASCII characters`);
  if (!(m.body?.length > 0)) errors.push('empty body');
  if (m.body?.length + m.bss > RAM_SLOT) errors.push(`needs ${(m.body.length + m.bss).toLocaleString()} bytes of RAM; the slot has ${RAM_SLOT.toLocaleString()}`);
  if (!(m.entry >= 0 && m.entry < m.body?.length && m.entry <= 0xffff)) errors.push('entry point outside the body');
  if (!(m.bss >= 0 && m.bss < RAM_SLOT)) errors.push('bad bss size');
  if (!MENU_CATEGORIES.includes(m.category ?? '')) errors.push('unknown menu category');
  const unsupported = [...new Set([...(m.name ?? '').toUpperCase()].filter(c => !MENU_CHARS.includes(c)))];
  if (unsupported.length) warnings.push(`the menu shows ${unsupported.map(c => JSON.stringify(c)).join(' ')} as blank`);
  return { errors, warnings };
}

// Bundle layout: offsets and sizes without building the bytes.
export function layout(modules) {
  let offset = HEADER + ENTRY * modules.length;
  const placed = modules.map(m => {
    offset += (-offset) & 3;
    const at = offset;
    offset += m.body.length;
    return at;
  });
  const hasMetadata = modules.some(m => m.category);
  return { offsets: placed, metadataAt: offset,
    bytes: offset + (hasMetadata ? MENU_METADATA.length + modules.length : 0) };
}

// Keep installed bodies in place where possible so a small app update does
// not shift the remaining bytes across flash sectors.
function layoutUpdate(modules, previousPack, compact) {
  if (!(previousPack instanceof Uint8Array) || previousPack.length > CHIP_SLOT) return compact;
  let previous;
  try { previous = parseBundle(previousPack); }
  catch { return compact; }
  const view = new DataView(previousPack.buffer, previousPack.byteOffset, previousPack.byteLength);
  const oldTableEnd = HEADER + ENTRY * previous.length;
  const old = new Map(previous.map((module, i) => [module.name, {
    body: module.body, offset: view.getUint32(HEADER + ENTRY * i + NAME_BYTES, true),
  }]));
  if (old.size !== previous.length || new Set(modules.map(module => module.name)).size !== modules.length) return compact;

  const tableEnd = HEADER + ENTRY * modules.length;
  const trailerBytes = compact.bytes - compact.metadataAt;
  const free = [{ start: tableEnd, end: CHIP_SLOT - trailerBytes }];
  const offsets = new Array(modules.length);
  let metadataAt = tableEnd;

  function place(index, start) {
    const end = start + modules[index].body.length;
    const gapIndex = free.findIndex(gap => start >= gap.start && end <= gap.end);
    if (gapIndex < 0) return;
    const gap = free[gapIndex];
    const remaining = [];
    if (gap.start < start) remaining.push({ start: gap.start, end: start });
    if (end < gap.end) remaining.push({ start: end, end: gap.end });
    free.splice(gapIndex, 1, ...remaining);
    offsets[index] = start;
    metadataAt = Math.max(metadataAt, end);
  }

  // Give unchanged modules priority when an updated module has grown into
  // the next module's former space.
  for (const keepUnchanged of [true, false]) {
    for (const [index, module] of modules.entries()) {
      const prior = old.get(module.name);
      if (!prior || prior.offset < oldTableEnd || prior.offset % 4 || offsets[index] !== undefined) continue;
      const unchanged = prior.body.length === module.body.length && prior.body.every((byte, i) => byte === module.body[i]);
      if (unchanged === keepUnchanged) place(index, prior.offset);
    }
  }

  for (const [index, module] of modules.entries()) {
    if (offsets[index] !== undefined) continue;
    const gap = free.find(({ start, end }) => ((start + 3) & ~3) + module.body.length <= end);
    if (!gap) return compact;
    place(index, (gap.start + 3) & ~3);
  }
  return { offsets, metadataAt, bytes: metadataAt + trailerBytes };
}

export function buildBundle(modules, previousPack) {
  if (modules.length < 1 || modules.length > MAX_MODULES) throw new Error(`A bundle holds 1-${MAX_MODULES} modules.`);
  for (const m of modules) {
    const { errors } = checkModule(m);
    if (errors.length) throw new Error(`${m.name || 'module'}: ${errors.join('; ')}`);
  }
  const compact = layout(modules);
  if (compact.bytes > CHIP_SLOT) throw new Error(`The bundle (${compact.bytes.toLocaleString()} bytes) is larger than the ${CHIP_SLOT.toLocaleString()}-byte modules slot.`);
  const { offsets, metadataAt, bytes } = layoutUpdate(modules, previousPack, compact);
  const out = new Uint8Array(bytes).fill(0xff);
  const view = new DataView(out.buffer);
  out.set(text.encode(MAGIC), 0);
  view.setUint16(8, VERSION, true);
  view.setUint16(10, modules.length, true);
  view.setUint32(12, bytes, true);
  modules.forEach((m, i) => {
    const e = HEADER + ENTRY * i;
    out.fill(0, e, e + NAME_BYTES);
    out.set(text.encode(m.name), e);
    view.setUint32(e + 16, offsets[i], true);
    view.setUint32(e + 20, m.body.length, true);
    view.setUint32(e + 24, m.bss, true);
    view.setUint16(e + 28, m.entry, true);
    view.setUint16(e + 30, crc16(m.body), true);
    out.set(m.body, offsets[i]);
  });
  if (metadataAt < bytes) {
    out.set(text.encode(MENU_METADATA), metadataAt);
    modules.forEach((m, i) => { out[metadataAt + MENU_METADATA.length + i] = MENU_CATEGORIES.indexOf(m.category ?? ''); });
  }
  return out;
}

export function parseBundle(bytes) {
  if (bytes.length < HEADER || ascii(bytes.subarray(0, 8)) !== MAGIC) throw new Error('Not an H9MODS01 module bundle.');
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const version = view.getUint16(8, true), count = view.getUint16(10, true), length = view.getUint32(12, true);
  if (version !== VERSION) throw new Error(`Unsupported bundle version ${version}.`);
  if (count < 1 || count > MAX_MODULES || length !== bytes.length || HEADER + ENTRY * count > length) throw new Error('Bad bundle header.');
  const modules = [];
  const trailer = length - MENU_METADATA.length - count;
  const hasMetadata = trailer >= HEADER + ENTRY * count &&
    ascii(bytes.subarray(trailer, trailer + MENU_METADATA.length)) === MENU_METADATA;
  for (let i = 0; i < count; i++) {
    const e = HEADER + ENTRY * i;
    const name = ascii(bytes.subarray(e, e + NAME_BYTES)).replace(/\0+$/, '');
    const offset = view.getUint32(e + 16, true), size = view.getUint32(e + 20, true), bss = view.getUint32(e + 24, true);
    const entry = view.getUint16(e + 28, true), crc = view.getUint16(e + 30, true);
    if (!(size > 0 && size + bss <= RAM_SLOT && entry < size && offset + size <= length)) throw new Error(`Module ${i} (${name}) has a bad entry.`);
    const body = bytes.slice(offset, offset + size);
    if (crc16(body) !== crc) throw new Error(`Module ${i} (${name}) fails its CRC.`);
    const group = hasMetadata ? bytes[trailer + MENU_METADATA.length + i] : 0;
    if (group >= MENU_CATEGORIES.length || (hasMetadata && offset + size > trailer))
      throw new Error(`Module ${i} (${name}) has bad menu metadata.`);
    modules.push({ name, body, bss, entry, crc, ...(group ? { category: MENU_CATEGORIES[group] } : {}) });
  }
  return modules;
}

// Chip and RAM use of a module list (menu first), for the memory view.
export function usage(modules) {
  const { bytes } = layout(modules);
  return {
    chipUsed: bytes, chipFree: CHIP_SLOT - bytes, chipTotal: CHIP_SLOT,
    largestRam: Math.max(0, ...modules.map(m => m.body.length + m.bss)), ramTotal: RAM_SLOT,
    listed: Math.max(0, modules.length - 1), listMax: MENU_LIST_MAX,
  };
}
