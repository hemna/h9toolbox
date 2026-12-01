import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import test from 'node:test';
import {
  CHIP_SLOT, HEADER, ENTRY, RAM_SLOT, buildBundle, checkModule, layout, parseBundle, usage,
} from '../dist/apps/bundle.mjs';
import { describeChanges } from '../dist/apps/changes.mjs';
import { SLOTS, readPack, uploadPack } from '../dist/doom/upload.mjs';
import { crc16 } from '../dist/boot-logo/resource.mjs';
import { SimulatedRadio } from './support/simulated-radio.mjs';

const body = (n, seed = 1) => Uint8Array.from({ length: n }, (_, i) => (i * 37 + seed) & 255);
const mod = (name, n, extra = {}) => ({ name, body: body(n, name.length), bss: 0, entry: 0, ...extra });
const MENU = mod('MENU', 1853, { entry: 0x268 });
const BB = mod('BRICK BREAKER', 1628, { entry: 0x52 });
const ABOUT = mod('ABOUT', 1590);

test('bundle layout matches the loader stub and build.py', () => {
  const bytes = buildBundle([MENU, BB]);
  const view = new DataView(bytes.buffer);
  assert.equal(new TextDecoder().decode(bytes.subarray(0, 8)), 'H9MODS01');
  assert.equal(view.getUint16(8, true), 1);
  assert.equal(view.getUint16(10, true), 2);
  assert.equal(view.getUint32(12, true), bytes.length);
  const first = HEADER + ENTRY * 2;                   // bodies follow the entries
  assert.equal(view.getUint32(HEADER + 16, true), first);
  assert.equal(view.getUint32(HEADER + ENTRY + 16, true) % 4, 0);  // 4-byte aligned bodies
  assert.equal(view.getUint16(HEADER + 30, true), crc16(MENU.body));
  assert.equal(crc16(new TextEncoder().encode('123456789')), 0x31c3);  // XMODEM, as the stub
  assert.equal(layout([MENU, BB]).bytes, bytes.length);
});

test('round trip and corruption', () => {
  const bytes = buildBundle([MENU, BB, ABOUT]);
  const back = parseBundle(bytes);
  assert.deepEqual(back.map(m => [m.name, m.entry, m.body.length]), [['MENU', 0x268, 1853], ['BRICK BREAKER', 0x52, 1628], ['ABOUT', 0, 1590]]);
  bytes[bytes.length - 1] ^= 1;
  assert.throws(() => parseBundle(bytes), /CRC/);
  assert.throws(() => parseBundle(new Uint8Array(64)), /Not an H9MODS01/);
});

test('app-declared menu categories survive export and bundle rebuild', () => {
  const game = { ...BB, category: 'games' };
  const built = buildBundle([MENU, game, ABOUT]);
  const parsed = parseBundle(built);
  assert.equal(parsed[1].category, 'games');
  assert.equal(parsed[2].category, undefined);
  assert.equal(parseBundle(buildBundle([parsed[0], parsed[2], parsed[1]]))[2].category, 'games');
  assert.equal(describeChanges([MENU, BB], [MENU, game]).updated.length, 1);
  built[built.length - 2] = 255;
  assert.throws(() => parseBundle(built), /menu metadata/);
  assert.throws(() => buildBundle([MENU, { ...BB, category: 'unknown' }]), /category/);
});

function bundleOffsets(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  return parseBundle(bytes).map((_, i) => view.getUint32(HEADER + ENTRY * i + 16, true));
}

test('a larger replacement preserves unaffected module offsets and menu categories', () => {
  const previous = buildBundle([MENU, BB, ABOUT]);
  const [menuAt, oldGameAt, aboutAt] = bundleOffsets(previous);
  const bigger = mod(BB.name, BB.body.length + 400, { entry: BB.entry, category: 'games' });
  const next = buildBundle([MENU, bigger, ABOUT], previous);
  const [nextMenuAt, nextGameAt, nextAboutAt] = bundleOffsets(next);
  assert.equal(nextMenuAt, menuAt);
  assert.equal(nextAboutAt, aboutAt);
  assert.ok(nextGameAt >= aboutAt + ABOUT.body.length);
  assert.ok(next.subarray(oldGameAt, oldGameAt + BB.body.length).every(byte => byte === 0xff));
  const parsed = parseBundle(next);
  assert.deepEqual(parsed.map(module => module.name), [MENU.name, BB.name, ABOUT.name]);
  assert.deepEqual(parsed[1].body, bigger.body);
  assert.equal(parsed[1].category, 'games');
});

test('adding an app reuses a removed app’s gap without moving surviving bodies', () => {
  const scout = mod('SCOUT', 1000);
  const previous = buildBundle([MENU, BB, ABOUT, scout]);
  const [menuAt, gap, aboutAt, scoutAt] = bundleOffsets(previous);
  const removed = buildBundle([MENU, ABOUT, scout], previous);
  assert.deepEqual(bundleOffsets(removed), [menuAt, aboutAt, scoutAt]);

  const added = mod('GPS', 1000, { category: 'tools' });
  const next = buildBundle([MENU, ABOUT, scout, added], removed);
  assert.deepEqual(bundleOffsets(next), [menuAt, aboutAt, scoutAt, gap]);
  assert.deepEqual(parseBundle(next).at(-1).body, added.body);
  assert.equal(parseBundle(next).at(-1).category, 'tools');
});

test('fragmented or invalid previous packs fall back to the compact layout', () => {
  const modules = Array.from({ length: 15 }, (_, i) => mod(`APP ${i}`, 8000));
  const previous = buildBundle(modules);
  const updated = modules.slice();
  updated[2] = mod(modules[2].name, 8100);
  assert.deepEqual(buildBundle(updated, previous), buildBundle(updated));

  const broken = buildBundle([MENU, BB, ABOUT]);
  broken[0] ^= 1;
  const remaining = [MENU, ABOUT];
  assert.deepEqual(buildBundle(remaining, broken), buildBundle(remaining));
});

test('memory limits: RAM slot, chip slot, names', () => {
  assert.deepEqual(checkModule(mod('OK', RAM_SLOT)).errors, []);
  assert.match(checkModule(mod('BIG', RAM_SLOT, { bss: 1 })).errors.join(), /RAM/);
  assert.match(checkModule(mod('X', 10, { entry: 10 })).errors.join(), /entry/);
  assert.match(checkModule(mod('A NAME LONGER THAN 16', 10)).errors.join(), /name/);
  assert.match(checkModule(mod('TETRIS_2', 10)).warnings.join(), /"_"/);
  const many = [MENU, ...Array.from({ length: 16 }, (_, i) => mod(`APP ${i}`, 8000))];
  assert.throws(() => buildBundle(many), /larger than/);
  const u = usage([MENU, BB]);
  assert.equal(u.chipTotal, CHIP_SLOT);
  assert.equal(u.largestRam, 1853);
  assert.equal(u.listed, 1);
});

test('describeChanges: add, remove, update, reorder, first install', () => {
  const installed = parseBundle(buildBundle([MENU, BB]));
  assert.equal(describeChanges(installed, installed).any, false);
  assert.deepEqual(describeChanges(installed, [...installed, ABOUT]).added, ['ABOUT']);
  assert.deepEqual(describeChanges(installed, [installed[0]]).removed, ['BRICK BREAKER']);
  const newer = { ...installed[1], body: body(1700, 9) };
  assert.deepEqual(describeChanges(installed, [installed[0], newer]).updated, ['BRICK BREAKER']);
  const three = parseBundle(buildBundle([MENU, BB, ABOUT]));
  assert.equal(describeChanges(three, [three[0], three[2], three[1]]).reordered, true);
  assert.match(describeChanges([], three).lines.join(), /install 3 module/);
});

test('a bundle written to the modules slot reads back for the manager', async () => {
  const sim = new SimulatedRadio();
  const empty = await readPack(sim.radio, SLOTS.modules);
  assert.equal(empty.pack, null);
  const bytes = buildBundle([MENU, BB, ABOUT]);
  await uploadPack(sim.radio, bytes, { name: 'H9 modules', slot: SLOTS.modules });
  const { dir, pack } = await readPack(sim.radio, SLOTS.modules);
  assert.equal(dir.complete, true);
  assert.deepEqual(pack, bytes);
  assert.deepEqual(parseBundle(pack).map(m => m.name), ['MENU', 'BRICK BREAKER', 'ABOUT']);
  // remove a module and write again: the slot then holds the smaller bundle
  const smaller = buildBundle([MENU, ABOUT]);
  await uploadPack(sim.radio, smaller, { name: 'H9 modules', slot: SLOTS.modules });
  assert.deepEqual((await readPack(sim.radio, SLOTS.modules)).pack, smaller);
});

const built = new URL('../firmware-research/module-loader/build/h9_modules.bin', import.meta.url);
test('the Python-built bundle parses here (when built)', { skip: !existsSync(built) }, () => {
  const modules = parseBundle(new Uint8Array(readFileSync(built)));
  assert.equal(modules[0].name, 'MENU');
  assert.deepEqual(parseBundle(buildBundle(modules)).map(m => m.crc), modules.map(m => m.crc));
});

// ---- catalog (dist/apps/catalog.mjs, catalog/ written by publish_catalog.py)
import { appState, fetchApp, fetchModule, groupCatalogApps, loadCatalog, menuState, partsOf, selectAppCatalog, withApp, withModule, withModules, withUpdatedMenu, withoutApp, withoutModule } from '../dist/apps/catalog.mjs';

import { appPreviews } from '../dist/apps/previews.mjs';

const catalogDir = new URL('../dist/apps/catalog/', import.meta.url);
const fileFetch = async url => {
  const path = new URL(url);
  if (!existsSync(path)) return { ok: false, status: 404 };
  const bytes = readFileSync(path);
  return { ok: true, status: 200, json: async () => JSON.parse(bytes), arrayBuffer: async () => bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length) };
};

test('app sections group the RC11 catalog and keep catalog order within each section', async () => {
  const catalog = await loadCatalog(new URL('../firmware-research/module-loader/releases/0.1.10-rc.11/apps/', import.meta.url), fileFetch);
  const groups = groupCatalogApps(catalog.apps);
  assert.deepEqual(groups.map(group => group.title), ['Games', 'Utilities', 'Research Probes']);
  assert.deepEqual(groups.map(group => group.apps.length), [13, 10, 4]);
  assert.deepEqual(groups[0].apps, catalog.apps.filter(app => app.category === 'Games'));
  assert.ok(groups[1].apps.some(app => app.id === 'aprs'));
  assert.deepEqual(groups[2].apps.map(app => app.id), ['aprs_monitor', 'lock_status', 'lock_research', 'vfo_probe']);
  assert.deepEqual(groupCatalogApps([{ id: 'uncategorized' }]).map(group => group.title), ['Utilities']);
});

test('the classic and RC11 Info pages resolve screen previews for every app', async () => {
  const classic = await loadCatalog(catalogDir, fileFetch);
  const rc11 = await loadCatalog(new URL('../firmware-research/module-loader/releases/0.1.10-rc.11/apps/', import.meta.url), fileFetch);
  for (const catalog of [classic, rc11]) {
    for (const app of catalog.apps) {
      const previews = appPreviews(app, catalog.base);
      assert.ok(previews.length, app.id);
      for (const { src, caption } of previews) {
        const image = readFileSync(src);
        assert.equal(image.toString('ascii', 1, 4), 'PNG', src.href);
        assert.equal(image.readUInt32BE(16) * 4, image.readUInt32BE(20) * 5, src.href);
        assert.ok(caption.trim(), src.href);
      }
    }
  }
});

test('published catalog: every file matches its entry', async () => {
  const catalog = await loadCatalog(catalogDir, fileFetch);
  assert.ok(catalog.apps.some(a => a.name === 'BRICK BREAKER'));
  for (const item of [catalog.menu, ...catalog.apps]) {
    const modules = await fetchApp(catalog, item, fileFetch);
    assert.equal(modules[0].name, item.name);
    assert.deepEqual(modules.map(m => m.name), partsOf(item).map(p => p.name));
    assert.equal(modules.reduce((n, m) => n + m.body.length, 0), item.bytes);
    for (const m of modules) assert.deepEqual(checkModule(m).errors, []);
  }
  const names = catalog.apps.flatMap(a => partsOf(a).map(p => p.name));
  assert.equal(new Set(names).size, names.length);
  const aprs = catalog.apps.find(a => a.id === 'aprs');
  assert.deepEqual(partsOf(aprs).map(p => p.name), ['APRS', '.APRS LIST', '.APRS INFO', 'APRS MAP', 'APRS MSG', 'APRS SEND', 'APRS BEACON', '.APRS BG']);
  assert.ok(buildBundle([await fetchModule(catalog, catalog.menu, fileFetch), ...await fetchApp(catalog, aprs, fileFetch)]).length < CHIP_SLOT);
});

test('a tampered catalog download is refused', async () => {
  const catalog = await loadCatalog(catalogDir, fileFetch);
  const item = { ...catalog.apps[0], sha256: '0'.repeat(64) };
  await assert.rejects(fetchModule(catalog, item, fileFetch), /does not match/);
});

test('catalog add/remove/update states and the menu on first add', () => {
  const item = { name: 'BRICK BREAKER', crc16: crc16(BB.body).toString(16).padStart(4, '0') };
  const menu = parseBundle(buildBundle([MENU]))[0];
  const bb = parseBundle(buildBundle([BB]))[0];
  assert.equal(appState(item, null, []).status, 'available');
  const first = withModule([], bb, menu);                       // first app brings the menu
  assert.deepEqual(first.map(m => m.name), ['MENU', 'BRICK BREAKER']);
  assert.throws(() => withModule([], bb, null), /menu/);
  assert.equal(appState(item, null, first).status, 'adding');
  assert.equal(appState(item, first, first).status, 'installed');
  assert.equal(appState(item, first, withoutModule(first, 'BRICK BREAKER')).status, 'removing');
  const older = { ...bb, body: body(100, 3) };
  const onRadio = [menu, older];
  assert.equal(appState(item, onRadio, onRadio).status, 'outdated');
  assert.equal(appState(item, onRadio, withModule(onRadio, bb)).status, 'updating');
  assert.equal(withModule(first, bb).length, 2);                 // same name replaces
});

test('dev catalog recognizes the bench apps and restores a downgraded menu in one staged bundle', async () => {
  const classic = await loadCatalog(catalogDir, fileFetch);
  const bench = await loadCatalog(new URL('smartbeacon/', catalogDir), fileFetch);
  const oldMenu = await fetchModule(classic, classic.menu, fileFetch);
  const newMenu = await fetchModule(bench, bench.menu, fileFetch);
  const classicApp = id => fetchApp(classic, classic.apps.find(item => item.id === id), fileFetch);
  const expectedApps = (await Promise.all(bench.apps.map(item => fetchApp(bench, item, fileFetch)))).flat();
  const benchAprs = bench.apps.find(item => item.id === 'aprs');
  assert.deepEqual(partsOf(benchAprs).map(p => p.name),
    ['APRS', '.APRS LIST', '.APRS INFO', 'APRS MAP', 'APRS MSG', 'APRS SEND', '.APRS STORE', 'APRS BEACON']);
  const beacon = expectedApps.find(m => m.name === 'APRS BEACON');
  assert.ok(beacon);
  assert.equal(selectAppCatalog(classic, bench, [newMenu]), bench);
  assert.equal(selectAppCatalog(classic, bench, [oldMenu, beacon]), bench);
  assert.equal(selectAppCatalog(classic, bench, [oldMenu]), classic);
  assert.equal(selectAppCatalog(classic, bench, [oldMenu], true), bench);
  assert.equal(selectAppCatalog(classic, null, [oldMenu], true), null);
  assert.deepEqual(menuState(bench, [], true), { status: 'missing', canUpdate: false });
  assert.deepEqual(menuState(bench, [newMenu], true), { status: 'current', canUpdate: false });
  assert.deepEqual(menuState(classic, [newMenu], true), { status: 'different', canUpdate: false });
  assert.deepEqual(menuState(bench, [oldMenu]), { status: 'outdated', canUpdate: true });

  const diagnostic = { ...BB, name: 'POWER PROBE' };
  const aprs = await classicApp('aprs');
  const gps = await classicApp('gps');
  const satellite = await classicApp('sat_pass');
  const satData = satellite.find(m => m.name === '.SAT DATA');
  const installed = [oldMenu, diagnostic, ...aprs, ...gps, ...satellite];
  const restored = await withUpdatedMenu(bench, installed, { fetcher: fileFetch });
  assert.deepEqual(restored[0], newMenu);
  assert.equal(restored[1], diagnostic);
  assert.equal(restored.find(m => m.name === '.SAT DATA'), satData);
  assert.ok(!restored.some(m => m.name === '.APRS BG'));
  assert.ok(!restored.some(m => m.name === 'BRICK BREAKER'));
  for (const name of ['APRS', 'APRS BEACON', 'GPS', '.SAT TRACKER']) {
    assert.deepEqual(restored.find(m => m.name === name), expectedApps.find(m => m.name === name));
  }
  assert.deepEqual(parseBundle(buildBundle(restored)).map(m => m.name), restored.map(m => m.name));

  const standaloneBeacon = [oldMenu, diagnostic, aprs.find(m => m.name === 'APRS BEACON')];
  assert.deepEqual(await withUpdatedMenu(bench, standaloneBeacon, { fetcher: fileFetch }), [newMenu, diagnostic, beacon]);

  const renamed = { ...benchAprs, previousName: 'OLD STATIONS' };
  const renamedBench = { ...bench, apps: [renamed] };
  const oldName = { ...beacon, name: renamed.previousName };
  assert.deepEqual(await withUpdatedMenu(renamedBench, [oldMenu, diagnostic, oldName], { fetcher: fileFetch }),
    [newMenu, diagnostic, ...expectedApps.filter(module => partsOf(renamed).some(part => part.name === module.name))]);

  const differentMenu = [MENU, ...installed.slice(1)];
  assert.deepEqual(menuState(bench, differentMenu), { status: 'different', canUpdate: false });
  assert.deepEqual(menuState(bench, differentMenu, true), { status: 'different', canUpdate: true });
  await assert.rejects(withUpdatedMenu(bench, differentMenu, { fetcher: fileFetch }), /has no update/);
  assert.deepEqual(await withUpdatedMenu(bench, differentMenu, { fetcher: fileFetch, restoreBench: true }), restored);
});

test('multi-module app: added, updated and removed together', () => {
  const menu = parseBundle(buildBundle([MENU]))[0];
  const parts = parseBundle(buildBundle([mod('APRS', 300), mod('.APRS INFO', 200), mod('APRS MAP', 250)]));
  const hex = m => crc16(m.body).toString(16).padStart(4, '0');
  const item = { name: 'APRS', modules: parts.map(m => ({ name: m.name, crc16: hex(m) })) };
  assert.equal(appState(item, null, []).status, 'available');
  const staged = withModules([], parts, menu);
  assert.deepEqual(staged.map(m => m.name), ['MENU', 'APRS', '.APRS INFO', 'APRS MAP']);
  assert.equal(appState(item, null, staged).status, 'adding');
  assert.equal(appState(item, staged, staged).status, 'installed');
  // one part on the radio differs from the catalog: update offered
  const old = staged.map(m => (m.name === 'APRS MAP' ? { ...m, body: body(90, 4) } : m));
  assert.equal(appState(item, old, old).status, 'outdated');
  assert.equal(appState(item, old, withModules(old, parts)).status, 'updating');
  // a part missing (e.g. installed before it existed) also counts as outdated
  const partial = old.filter(m => m.name !== '.APRS INFO');
  assert.equal(appState(item, partial, partial).status, 'outdated');
  assert.deepEqual(withoutApp(staged, item).map(m => m.name), ['MENU']);
  assert.equal(appState(item, staged, withoutApp(staged, item)).status, 'removing');
});

test('updating or removing an app replaces its previous main module name', () => {
  const parts = parseBundle(buildBundle([mod('TRACKSVR', 300), mod('.WPT EDIT', 200)]));
  const item = {
    name: 'TRACKSVR', previousName: 'WAYPOINTS',
    modules: parts.map(part => ({ name: part.name, crc16: part.crc.toString(16).padStart(4, '0') })),
  };
  const other = mod('OTHER APP', 120);
  const installed = [MENU, { ...parts[0], name: item.previousName }, other, parts[1]];
  assert.equal(appState(item, installed, installed).status, 'outdated');
  const updated = withApp(installed, parts, null, item);
  assert.equal(appState(item, installed, updated).status, 'updating');
  assert.deepEqual(updated, [MENU, parts[0], other, parts[1]]);
  assert.deepEqual(withApp([...installed, parts[0]], parts, null, item), [MENU, other, parts[1], parts[0]]);
  assert.deepEqual(withApp(updated, parts, null, item), updated);
  assert.deepEqual(withoutApp(installed, item), [MENU, other]);
  assert.deepEqual(withoutApp(updated, item), [MENU, other]);
});

test('updating Mines keeps both numbered game shortcuts', () => {
  const old = mod('MINES', 160);
  const current = mod('MINESWIPER', 180);
  const snake = mod('SNAKE', 100);
  const item = { name: current.name, previousName: old.name };
  assert.deepEqual(withApp([MENU, old, snake], [current], null, item), [MENU, current, snake]);
});
