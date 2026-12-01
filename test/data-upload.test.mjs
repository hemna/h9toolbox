import assert from 'node:assert/strict';
import test from 'node:test';
import {
  AREAS, DIRECTORY, MODULES_DIRECTORY, MUSIC_DIRECTORY, SLOTS, VOICE_UPLOAD_END, COMPLETE_OFFSET, buildDirectory,
  completeBlock, parseDirectory, planLayout, readPack, restore, sectorPlan, uploadPack,
} from '../prototypes/data-upload/upload.mjs';
import { SECTOR } from '../dist/boot-logo/resource.mjs';
import { SimulatedRadio } from './support/simulated-radio.mjs';

const pack = (length, seed = 1) => Uint8Array.from({ length }, (_, i) => (i * 131 + seed + (i >> 9)) & 255);

// A chip like the user's: stock data right up to each tail, tails erased.
function stockLikeChip(sim) {
  for (const area of AREAS) sim.chip.fill(0x42, area.start - SECTOR, area.start);
  sim.chip.fill(0x24, 0xa00000, 0xa1f000); // stock images and the boot logo
}

test('layout fills resource after the directory, then font, then voice', () => {
  assert.deepEqual(planLayout(10), [{ area: 'resource', address: DIRECTORY + SECTOR, length: 10 }]);
  const resourceRoom = MODULES_DIRECTORY - (DIRECTORY + SECTOR);  // the modules and music slots follow
  const two = planLayout(resourceRoom + 5);
  assert.deepEqual(two.map(s => [s.area, s.address, s.length]), [['resource', 0xa20000, resourceRoom], ['font', 0x717000, 5]]);
  const capacity = SLOTS.game.areas.reduce((n, a) => n + a.end - a.start, 0);
  const last = planLayout(capacity).at(-1);
  assert.equal(VOICE_UPLOAD_END, 0x3b6000);
  assert.equal(last.address + last.length, VOICE_UPLOAD_END);
  assert.throws(() => planLayout(capacity + 1), /larger than the stock-safe space/);
  assert.throws(() => planLayout(5 << 20), /larger than the stock-safe space/);
});

test('directory round-trips and rejects corruption', async () => {
  const { sector } = await buildDirectory(pack(5000), 'freedoom E1M1S');
  const dir = parseDirectory(sector);
  assert.equal(dir.name, 'freedoom E1M1S');
  assert.equal(dir.length, 5000);
  sector[13] ^= 1;
  assert.equal(parseDirectory(sector), null);
});

test('sector plans never leave the stock-safe areas or overwrite foreign data', () => {
  const blank = new Uint8Array(SECTOR).fill(0xff);
  assert.throws(() => sectorPlan(0xa1e000, blank, blank), /outside the stock-safe areas/);   // boot-logo/stock images
  assert.throws(() => sectorPlan(0x900000, blank, blank), /outside the stock-safe areas/);   // rw_freq
  assert.equal(sectorPlan(VOICE_UPLOAD_END - SECTOR, blank, pack(SECTOR)).length, 1);
  for (let address = VOICE_UPLOAD_END; address < 0x400000; address += SECTOR)
    assert.throws(() => sectorPlan(address, blank, blank), /outside the stock-safe areas/);
  const foreign = new Uint8Array(SECTOR).fill(7);
  assert.throws(() => sectorPlan(0xa20000, foreign, pack(SECTOR)), /did not write/);
  assert.equal(sectorPlan(0xa20000, blank, pack(SECTOR))[0].erase, false);              // erased: program only
});

test('upload writes the pack and directory, verifies, and leaves stock data alone', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  sim.chip.fill(0x49, 0x3b6000, 0x3f6000);              // saved Robot 36 images
  sim.chip.fill(0x4e, 0x3f6000, 0x3fa000);              // channel labels journal
  sim.chip.fill(0x4f, 0x3fa000, 0x3fb000);              // APRS mailbox journal
  sim.chip.fill(0x50, 0x3fb000, 0x3fc000);
  const before = sim.chip.slice();
  const data = pack(3 * SECTOR + 100);
  const manifest = await uploadPack(sim.radio, data, { name: 'test pack' });
  assert.equal(manifest.verified, true);
  assert.equal(manifest.sectorsWritten, 5);                 // directory + 4 data sectors
  assert.equal(manifest.complete, true);
  assert.equal(manifest.bytesProgrammed, 5 * SECTOR);
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).complete, true);
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + data.length), data);
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).name, 'test pack');
  assert.equal(sim.erases, 0);                              // erased targets need no erase
  const changed = [];
  for (let a = 0; a < sim.chip.length; a += SECTOR) {
    if (sim.chip.subarray(a, a + SECTOR).some((b, i) => b !== before[a + i])) changed.push(a);
  }
  assert.deepEqual(changed, [0xa1f000, 0xa20000, 0xa21000, 0xa22000, 0xa23000]);
});

test('the live write rate counts every programmed sector as it completes', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  let clock = 0;
  const rates = [];
  await uploadPack(sim.radio, pack(4 * SECTOR), {
    name: 'rate', now: () => (clock += 250),
    onProgress: (fraction, phase, rate) => { if (rate !== undefined && phase.startsWith('Writing')) rates.push(rate); },
  });
  assert.equal(rates.length, 5);
  assert.ok(rates.every(r => r > 0));
  assert.ok(rates.at(-1) > rates[0] * 0.5, `rate should not decay toward zero: ${rates}`);
});

test('re-upload of the same pack writes nothing; a new pack replaces the old one', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  await uploadPack(sim.radio, pack(2 * SECTOR), { name: 'one' });
  assert.equal((await uploadPack(sim.radio, pack(2 * SECTOR), { name: 'one' })).sectorsWritten, 0);
  const second = pack(2 * SECTOR, 9);
  const manifest = await uploadPack(sim.radio, second, { name: 'two' });
  assert.equal(manifest.verified, true);
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).name, 'two');
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + second.length), second);
});

test('an interrupted upload is marked in progress and resumes where it stopped', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  const data = pack(4 * SECTOR);
  sim.failProgramAt = 0xa22000 + 0x200;
  await assert.rejects(uploadPack(sim.radio, data, { name: 'x' }));
  const half = parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR));
  assert.equal(half.complete, false);                       // readers must ignore it
  const erasesBefore = sim.erases;
  const manifest = await uploadPack(sim.radio, data, { name: 'x' });
  assert.equal(manifest.complete, true);
  assert.equal(manifest.sectorsWritten, 2);                 // the failed sector and the one after
  assert.equal(sim.erases - erasesBefore, 1);               // only the half-written sector is erased
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).complete, true);
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + data.length), data);
});

test('a deep restore clears writable tails and preserves the saved images', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  sim.chip.fill(0x49, 0x3b6000, 0x3f6000);              // saved Robot 36 images
  sim.chip.fill(0x51, 0x3fc000, 0x3fd000);              // prospective mute settings
  sim.chip.fill(0x52, 0x3fd000, 0x3fe000);
  sim.chip.fill(0x53, 0x3fe000, 0x3ff000);              // VFO recovery
  sim.chip.fill(0x54, 0x3ff000, 0x400000);              // last GPS fix
  const before = sim.chip.slice();
  sim.chip.fill(0x11, VOICE_UPLOAD_END - SECTOR, VOICE_UPLOAD_END); // last writable voice sector
  await uploadPack(sim.radio, pack(SECTOR), { name: 'd' });
  await restore(sim.radio, { deep: true });
  assert.deepEqual(sim.chip, before);
});

test('legacy game allocation crossing the reserved tail requires migration', async () => {
  const legacySlot = { ...SLOTS.game, areas: [
    ...SLOTS.game.areas.slice(0, 2),
    { name: 'voice', start: 0x3a7000, end: 0x3f6000 },
  ] };
  const beforeVoice = legacySlot.areas.slice(0, 2).reduce((n, a) => n + a.end - a.start, 0);
  const length = beforeVoice + VOICE_UPLOAD_END - 0x3a7000 + 1;
  const payload = new Uint8Array(length);
  const { sector, segments } = await buildDirectory(payload, 'legacy', legacySlot);
  assert.equal(parseDirectory(sector), null);
  const sim = new SimulatedRadio();
  sector.set(completeBlock(), COMPLETE_OFFSET);
  sim.chip.set(sector, DIRECTORY);
  for (const { address, length } of segments) sim.chip.fill(0, address, address + length);
  const before = sim.chip.slice();
  assert.deepEqual((await readPack(sim.radio, SLOTS.game)).pack, payload);
  await assert.rejects(restore(sim.radio), /legacy game upload claims/);
  await assert.rejects(restore(sim.radio, { deep: true }), /legacy game upload claims/);
  await assert.rejects(uploadPack(sim.radio, new Uint8Array([1, 2, 3])), /legacy game upload claims/);
  assert.deepEqual(sim.chip, before);

  sim.chip.fill(0xff, DIRECTORY + COMPLETE_OFFSET, DIRECTORY + SECTOR);
  const interrupted = await readPack(sim.radio, SLOTS.game);
  assert.equal(interrupted.pack, null);
  assert.equal(interrupted.dir.complete, false);
  await assert.rejects(restore(sim.radio, { deep: true }), /legacy game upload claims/);
  assert.deepEqual(sim.chip.subarray(VOICE_UPLOAD_END, 0x400000), before.subarray(VOICE_UPLOAD_END, 0x400000));
});

test('restore returns every written sector to erased, stock data untouched', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  const before = sim.chip.slice();
  await uploadPack(sim.radio, pack(5 * SECTOR + 7), { name: 'r' });
  const result = await restore(sim.radio);
  assert.equal(result.erased, 7);
  assert.deepEqual(sim.chip, before);
  assert.equal((await restore(sim.radio)).erased, 0);
});

test('music slot: own directory, last 124 KiB of the resource tail, never touches the game pack', async () => {
  assert.deepEqual(planLayout(10, SLOTS.music), [{ area: 'music', address: MUSIC_DIRECTORY + SECTOR, length: 10 }]);
  assert.throws(() => planLayout(200 << 10, SLOTS.music), /music slot/);
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  const game = pack(2 * SECTOR + 7, 3);
  await uploadPack(sim.radio, game, { name: 'game' });
  const song = pack(SECTOR + 33, 9);
  const manifest = await uploadPack(sim.radio, song, { name: 'E1M1', slot: SLOTS.music });
  assert.equal(manifest.slot, 'music');
  assert.equal(parseDirectory(sim.chip.subarray(MUSIC_DIRECTORY, MUSIC_DIRECTORY + SECTOR)).complete, true);
  assert.deepEqual(sim.chip.subarray(MUSIC_DIRECTORY + SECTOR, MUSIC_DIRECTORY + SECTOR + song.length), song);
  // the game pack is untouched by the music upload and by a music restore
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + game.length), game);
  await restore(sim.radio, { slot: SLOTS.music });
  assert.ok(sim.chip.subarray(MUSIC_DIRECTORY, 0xd00000).every(b => b === 0xff));
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + game.length), game);
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).complete, true);
});

test('modules slot: own directory between the game pack and music, matches the loader stub', async () => {
  // firmware-research/module-loader/src/stub.s reads the directory at 0xCC0000
  // and the bundle at 0xCC1000 (one segment, at most 124 KiB).
  assert.equal(MODULES_DIRECTORY, 0xcc0000);
  assert.deepEqual(planLayout(10, SLOTS.modules), [{ area: 'modules', address: 0xcc1000, length: 10 }]);
  assert.equal(planLayout(124 << 10, SLOTS.modules).length, 1);
  assert.throws(() => planLayout((124 << 10) + 1, SLOTS.modules), /modules slot/);
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  const game = pack(2 * SECTOR + 7, 3);
  const song = pack(SECTOR + 33, 9);
  await uploadPack(sim.radio, game, { name: 'game' });
  await uploadPack(sim.radio, song, { name: 'E1M1', slot: SLOTS.music });
  const bundle = pack(3468, 5);
  assert.equal((await uploadPack(sim.radio, bundle, { name: 'H9 modules', slot: SLOTS.modules })).slot, 'modules');
  const dir = parseDirectory(sim.chip.subarray(MODULES_DIRECTORY, MODULES_DIRECTORY + SECTOR));
  assert.equal(dir.complete, true);
  assert.deepEqual(dir.segments, [{ address: 0xcc1000, length: bundle.length }]);
  assert.deepEqual(sim.chip.subarray(0xcc1000, 0xcc1000 + bundle.length), bundle);
  await restore(sim.radio, { slot: SLOTS.modules });
  assert.ok(sim.chip.subarray(MODULES_DIRECTORY, MUSIC_DIRECTORY).every(b => b === 0xff));
  assert.deepEqual(sim.chip.subarray(0xa20000, 0xa20000 + game.length), game);
  assert.deepEqual(sim.chip.subarray(MUSIC_DIRECTORY + SECTOR, MUSIC_DIRECTORY + SECTOR + song.length), song);
});

test('a module update rewrites only its changed sector and directory', async () => {
  const sim = new SimulatedRadio();
  const options = { slot: SLOTS.modules, name: 'H9 modules' };
  const address = SLOTS.modules.areas[0].start;
  const original = pack(4 * SECTOR + 7);
  await uploadPack(sim.radio, original, options);
  const erases = sim.erases;
  const replacement = original.slice();
  replacement[2 * SECTOR + 16] ^= 1;
  const result = await uploadPack(sim.radio, replacement, options);
  assert.equal(sim.erases - erases, 2);
  assert.equal(result.sectorsWritten, 2);
  assert.deepEqual((await readPack(sim.radio, SLOTS.modules)).pack, replacement);

  // A COMPLETE directory from an interrupted older operation is insufficient.
  sim.chip[address + SECTOR + 16] ^= 1;
  await assert.rejects(readPack(sim.radio, SLOTS.modules), /recorded SHA-256/);
  assert.equal((await uploadPack(sim.radio, replacement, options)).sectorsWritten, 2);
  assert.deepEqual((await readPack(sim.radio, SLOTS.modules)).pack, replacement);
  assert.equal((await uploadPack(sim.radio, replacement, options)).sectorsWritten, 0);
});

test('a shrinking module upload resumes after interruption in the directory or payload', async () => {
  const sim = new SimulatedRadio();
  const options = { slot: SLOTS.modules, name: 'H9 modules' };
  const address = SLOTS.modules.areas[0].start;
  const original = pack(4 * SECTOR + 19);
  await uploadPack(sim.radio, original, options);
  const replacement = pack(SECTOR + 7, 9);
  sim.failProgramAt = MODULES_DIRECTORY + 2 * 32;
  await assert.rejects(uploadPack(sim.radio, replacement, { ...options, previousPack: original }));
  assert.equal((await readPack(sim.radio, SLOTS.modules)).dir, null);
  assert.deepEqual(sim.chip.slice(address, address + original.length), original);

  sim.failProgramAt = address + 32;
  await assert.rejects(uploadPack(sim.radio, replacement, { ...options, previousPack: original }));
  const interrupted = await readPack(sim.radio, SLOTS.modules);
  assert.equal(interrupted.dir.complete, false);
  assert.equal(interrupted.dir.extent, 5 * SECTOR);

  await uploadPack(sim.radio, replacement, options);
  assert.deepEqual((await readPack(sim.radio, SLOTS.modules)).pack, replacement);
  assert.ok(sim.chip.slice(address + replacement.length, address + 5 * SECTOR).every(byte => byte === 0xff));
});

test('a first modules install retries a partially written directory', async () => {
  const sim = new SimulatedRadio();
  const options = { slot: SLOTS.modules, name: 'H9 modules' };
  const original = pack(1024);
  sim.failProgramAt = MODULES_DIRECTORY + 32;
  await assert.rejects(uploadPack(sim.radio, original, options));
  assert.equal((await readPack(sim.radio, SLOTS.modules)).dir, null);
  await assert.rejects(uploadPack(sim.radio, pack(1024, 11), options), /did not write/);
  await uploadPack(sim.radio, original, options);
  assert.deepEqual((await readPack(sim.radio, SLOTS.modules)).pack, original);
});

test('a modules directory cannot claim another slot or adopt its data', async () => {
  const sim = new SimulatedRadio();
  const original = pack(284);
  const { sector } = await buildDirectory(original, 'wrong slot', SLOTS.music);
  sector.set(completeBlock(), COMPLETE_OFFSET);
  sim.chip.set(sector, MODULES_DIRECTORY);
  sim.chip.set(original, MUSIC_DIRECTORY + SECTOR);
  const before = sim.chip.slice(MODULES_DIRECTORY);
  await assert.rejects(uploadPack(sim.radio, original, { slot: SLOTS.modules }), /did not write/);
  await assert.rejects(restore(sim.radio, { slot: SLOTS.modules }), /could not be verified/);
  assert.deepEqual(sim.chip.subarray(MODULES_DIRECTORY), before);
});

test('an upload that is already complete reads only its directory sector', async () => {
  const sim = new SimulatedRadio();
  stockLikeChip(sim);
  const data = pack(5 * SECTOR + 9, 4);
  let before = sim.reads;
  await uploadPack(sim.radio, data, { name: 'game' });
  const fullUpload = sim.reads - before;
  before = sim.reads;
  const again = await uploadPack(sim.radio, data, { name: 'game' });
  assert.equal(again.alreadyComplete, true);
  assert.equal(again.sectorsWritten, 0);
  // only the 4 KiB directory: a small fraction of the reads a real upload makes
  assert.ok((sim.reads - before) * 5 < fullUpload, `read ${sim.reads - before} times (upload: ${fullUpload})`);
  // a different pack still goes the long way and replaces it
  const other = await uploadPack(sim.radio, pack(3 * SECTOR, 8), { name: 'other' });
  assert.equal(other.alreadyComplete, undefined);
  assert.equal(parseDirectory(sim.chip.subarray(DIRECTORY, DIRECTORY + SECTOR)).name, 'other');
});
