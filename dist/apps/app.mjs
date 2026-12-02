// H9 Toolbox App Manager: stage module changes, then write one verified
// bundle to the modules slot over Bluetooth or USB-C (dist/doom/upload.mjs).
import { readCloneCapabilities } from '../channel-labels.mjs';
import { MissingResourceServiceError, crc16 } from '../boot-logo/resource.mjs?v=20261127status';
import { availableBandVersions } from '../firmware-update/combined-builds.mjs?v=20261201rc12';
import { connectBluetooth, connectUsb } from '../boot-logo/radio.mjs?v=20261127status';
import { mountLogoTool } from '../boot-logo/logo-tool.mjs?v=usb3';
import { PackChecksumError, SLOTS, readPack, restore, uploadPack } from '../doom/upload.mjs?v=20261201apps2';
import { buildBundle, checkModule, parseBundle, usage } from './bundle.mjs?v=am4';
import { describeChanges } from './changes.mjs?v=am3';
import { appState, fetchApp, groupCatalogApps, isAppMain, loadCatalog, menuState, partsOf, selectAppCatalog, withApp, withModule, withModules, withUpdatedMenu, withoutApp } from './catalog.mjs?v=am8';
import { mountInfo } from './info.mjs?v=am7';

// No stale files: the service worker (sw.js) fetches everything uncached.
if ('serviceWorker' in navigator) navigator.serviceWorker.register('./sw.js', { scope: './', updateViaCache: 'none' }).catch(() => {});
const $ = id => document.getElementById(id);
const BUNDLE_NAME = 'H9 modules';
let session = null, busy = false, connecting = false, logoBusy = false;
let logoTool = null;    // the Boot logo section (boot-logo/logo-tool.mjs) on this page's link
let installed = null;   // modules on the radio (null: not read / none)
let installedPack;
let retryPack;
let hasUpload = false;
let staged = [];        // the list "Write to radio" will install
let catalog = null;     // catalog/catalog.json
const catalogs = { classic: null, bench: null };
const catalogElement = $('catalog');
const requestedCatalog = new URLSearchParams(location.search).get('catalog');
const useLegacyDevCatalog = catalogElement.hasAttribute('data-legacy-dev-catalog') && requestedCatalog === 'smartbeacon';
const usePreviewCatalog = catalogElement.hasAttribute('data-release-catalog') && !useLegacyDevCatalog;
const combinedCatalogs = ['0.1.6', 'rc5', '0.1.7'];
const bandCatalog = catalogElement.getAttribute('data-33cm-catalog');
if (bandCatalog !== null) combinedCatalogs.push(...availableBandVersions(bandCatalog || '0.1.8'));
const defaultCatalog = bandCatalog !== null ? bandCatalog || '0.1.8'
  : catalogElement.hasAttribute('data-next-catalog') ? '0.1.7' : 'rc5';
const selectedCatalog = combinedCatalogs.includes(requestedCatalog) ? requestedCatalog : defaultCatalog;
const benchCatalog = usePreviewCatalog ? selectedCatalog === '0.1.6' ? 'rc5' : selectedCatalog : 'smartbeacon';
const benchVersion = benchCatalog === 'rc5' ? '0.1.6' : benchCatalog;
const explicitlySelected = combinedCatalogs.includes(requestedCatalog);
const preferBench = usePreviewCatalog || useLegacyDevCatalog;
const downloaded = new Map();  // catalog SHA-256 -> modules
const collapsedSections = new Set();

async function catalogApp(item) {
  if (!downloaded.has(item.sha256)) downloaded.set(item.sha256, await fetchApp(catalog, item));
  return downloaded.get(item.sha256);
}
const catalogModule = async item => (await catalogApp(item))[0];

// Stage a whole catalog app (with the menu when it is the first one). Apps with refreshable data
// (SAT PASS) get fresh data in place of the built-in default unless `data` is given or the fetch fails.
async function stageApp(item, data, update = false) {
  const menu = staged.length ? null : await catalogModule(catalog.menu);
  let modules = await catalogApp(item);
  const refreshed = data ?? (item.config === 'satellites' ? await infoDialog.fresh(item) : null);
  if (refreshed) modules = modules.map(m => (m.name === refreshed.name ? refreshed : m));
  staged = refreshed ? withModules(staged, modules, menu) : withApp(staged, modules, menu, item);
  log(`Staged: ${update ? 'update' : 'add'} ${item.title}${menu ? ' (and the menu)' : ''}${refreshed ? ' with fresh satellite data' : ''}.`);
}

const infoDialog = mountInfo({
  dialog: $('appInfo'),
  catalog: () => catalog,
  staged: () => staged,
  installed: () => installed ?? [],
  stage: modules => { staged = modules.reduce((list, m) => withModule(list, m), staged); render(); },
  addApp: async (item, data) => { await stageApp(item, data); render(); },
  log: (message, level) => log(message, level),
  busy: () => busy,
});

function renderCatalog() {
  const box = catalogElement;
  const bench = catalog?.profile === 'smartbeacon';
  const menu = catalog && menuState(catalog, staged, preferBench);
  $('menuUpdate').hidden = usePreviewCatalog || !menu?.canUpdate;
  $('stageMenuUpdate').disabled = busy;
  if (!usePreviewCatalog && menu?.canUpdate) {
    let label = bench ? 'Update menu and apps' : 'Update menu';
    if (menu.status === 'different') label = 'Use matching menu and apps';
    $('stageMenuUpdate').textContent = label;
  }
  for (const section of box.querySelectorAll('.app-section')) {
    if (section.open) collapsedSections.delete(section.id);
    else collapsedSections.add(section.id);
  }
  if (!catalog) { box.replaceChildren(); return; }
  const sections = groupCatalogApps(catalog.apps);
  const links = document.createElement('nav');
  links.className = 'app-section-links';
  links.setAttribute('aria-label', 'App categories');
  const groups = sections.map(group => {
    const section = document.createElement('details');
    section.className = 'app-section';
    section.id = `apps-${group.id}`;
    section.open = !collapsedSections.has(section.id);
    const summary = document.createElement('summary');
    const heading = document.createElement('h3');
    heading.textContent = group.title;
    summary.append(heading);

    const grid = document.createElement('div');
    grid.className = 'apps';
    grid.append(...group.apps.map(item => appCard(item, group.title)));
    section.append(summary, grid);

    const link = document.createElement('a');
    link.href = `#${section.id}`;
    link.textContent = group.title;
    link.addEventListener('click', () => { section.open = true; });
    links.append(link);
    return section;
  });
  box.replaceChildren(...(groups.length > 1 ? [links, ...groups] : groups));
  $('catalogNote').textContent = bench
    ? `Requires H9 Toolbox Firmware ${usePreviewCatalog ? `v${benchVersion}` : 'v0.1.5 (development build)'}.`
    : `${catalog.apps.length} app(s) available. Add or remove them here, then Write to radio.`;
}

function appCard(item, groupTitle) {
  const state = appState(item, installed, staged);
  const card = document.createElement('div');
  card.className = `app${staged.some((m, i) => i > 0 && isAppMain(item, m.name)) ? ' staged' : ''}`;
  card.innerHTML = '<h4><span></span></h4><p class="summary"></p><div class="facts"></div><div class="row"><span class="status"></span><span class="buttons"></span></div>';
  card.querySelector('h4 span').textContent = item.title;
  if (item.category && item.category !== groupTitle && item.category !== 'Apps') {
    const category = document.createElement('span');
    category.className = 'tag';
    category.textContent = item.category;
    card.querySelector('h4').append(category);
  }
  card.querySelector('.summary').textContent = item.summary ?? item.description;
  const parts = partsOf(item).length;
  card.querySelector('.facts').textContent = `v${item.version} · ${parts > 1 ? `${parts} modules · ` : ''}${kib(item.bytes)}`;
  const status = card.querySelector('.status');
  status.className = `status ${state.status}`;
  status.textContent = state.label;
  const buttons = card.querySelector('.buttons');
  const button = (label, act, primary = false) => {
    const b = document.createElement('button');
    b.textContent = label; b.disabled = busy; if (primary) b.className = 'primary';
    b.addEventListener('click', () => run(act));
    buttons.append(b);
  };
  const info = document.createElement('button');
  info.textContent = item.config ? 'Info & settings' : 'Info'; info.className = 'info';
  info.addEventListener('click', () => infoDialog.open(item));
  buttons.append(info);
  if (state.action === 'update') button('Update', () => stageApp(item, null, true), true);
  if (state.action === 'add') button('Add', () => stageApp(item), true);
  else button('Remove', async () => { staged = withoutApp(staged, item); log(`Staged: remove ${item.title}.`); });
  return card;
}

function log(message, level = 'info') {
  $('log').textContent = `${new Date().toLocaleTimeString()} ${message}\n` + $('log').textContent;
  (level === 'error' ? console.error : console.info)('[app-manager]', message);
}
const kib = n => `${(n / 1024).toFixed(1)} KiB`;
const hex4 = n => n.toString(16).padStart(4, '0');

function meter(id, used, total, label) {
  $(`${id}Text`).textContent = label;
  $(`${id}Bar`).firstElementChild.style.width = `${Math.min(100, (used / total) * 100)}%`;
  $(`${id}Bar`).classList.toggle('full', used > total);
}

function render() {
  const connected = Boolean(session);
  logoTool?.refresh();
  const changes = describeChanges(installed ?? [], staged);
  let buildError = null;
  try { if (staged.length) buildBundle(staged); } catch (error) { buildError = error.message; }

  $('disconnect').disabled = busy || !connected;
  $('reload').disabled = busy || !connected;
  $('apply').disabled = busy || !connected || !staged.length || !changes.any || Boolean(buildError);
  $('discard').disabled = busy || !changes.any;
  $('removeAll').disabled = busy || !connected || !hasUpload;
  $('exportBundle').disabled = !staged.length || Boolean(buildError);
  $('addButton').disabled = busy || (!staged.length && !catalog);
  $('bundleButton').disabled = busy;
  // Keep both connection buttons disabled until the first read completes.
  const stateText = connecting ? (session ? `Connecting · ${session.name} · reading the radio…` : 'Connecting…')
    : connected ? `Connected · ${session.name}` : 'Disconnected';
  $('state').classList.toggle('connecting', connecting);
  $('state').textContent = stateText;
  $('connect').disabled = busy || connected || connecting;
  $('connectUsb').disabled = $('connect').disabled;

  const u = usage(staged);
  meter('chip', u.chipUsed, u.chipTotal, staged.length ? `${kib(u.chipUsed)} of ${kib(u.chipTotal)} (${kib(Math.max(0, u.chipFree))} free)` : '–');
  meter('ram', u.largestRam, u.ramTotal, staged.length ? `largest ${u.largestRam.toLocaleString()} of ${u.ramTotal.toLocaleString()} bytes` : '–');
  meter('list', u.listed, u.listMax, staged.length ? `${u.listed} of ${u.listMax}` : '–');

  $('summary').textContent = installed
    ? `On the radio: ${installed.length - 1} module(s) plus the menu.`
    : connected ? 'No modules on the radio yet: load a bundle (with the menu) to install.' : 'Not connected.';

  const rows = staged.map((m, i) => {
    const tr = document.createElement('tr');
    const { errors, warnings } = checkModule(m);
    const before = installed?.find(x => x.name === m.name);
    const status = !installed || !before ? 'new' : before.crc !== m.crc || before.bss !== m.bss || before.entry !== m.entry || before.category !== m.category ? 'changed' : '';
    const cells = [
      String(i),
      null,
      `${m.body.length.toLocaleString()} B`,
      `${(m.body.length + m.bss).toLocaleString()} B`,
      hex4(m.crc ?? crc16(m.body)),
      null,
      null,
    ];
    cells.forEach((text, c) => {
      const td = document.createElement('td');
      if (c >= 2 && c <= 4) td.className = 'num';
      if (text !== null) td.textContent = text;
      tr.append(td);
    });
    const [, nameCell, , , , statusCell, actions] = tr.children;
    if (i === 0) {
      nameCell.innerHTML = `<b>${m.name}</b> <span class="tag">system menu</span>`;
    } else {
      const input = document.createElement('input');
      input.type = 'text'; input.value = m.name; input.maxLength = 16; input.disabled = busy;
      input.addEventListener('change', () => {
        const name = input.value.trim();
        if (!name || staged.some((x, j) => j !== i && x.name === name)) { log(`"${name}" is empty or already used.`, 'error'); render(); return; }
        staged[i] = { ...m, name }; render();
      });
      nameCell.append(input);
    }
    const notes = [...errors.map(e => `<span class="bad">${e}</span>`), ...warnings.map(w => `<span class="warn">${w}</span>`)];
    statusCell.innerHTML = (status ? `<span class="tag ${status}">${status}</span> ` : '') + notes.join('<br>');
    if (i > 0) {
      const button = (label, title, disabled, act) => {
        const b = document.createElement('button');
        b.className = 'small'; b.textContent = label; b.title = title; b.disabled = busy || disabled;
        b.addEventListener('click', () => { act(); render(); });
        actions.append(b);
      };
      button('↑', 'Move up in the menu', i === 1, () => { [staged[i - 1], staged[i]] = [staged[i], staged[i - 1]]; });
      button('↓', 'Move down in the menu', i === staged.length - 1, () => { [staged[i + 1], staged[i]] = [staged[i], staged[i + 1]]; });
      button('Remove', 'Remove from the radio (on Write)', false, () => { staged.splice(i, 1); log(`Staged: remove ${m.name}.`); });
    }
    return tr;
  });
  for (const gone of changes.removed) {
    const tr = document.createElement('tr');
    tr.className = 'removed';
    tr.innerHTML = '<td>–</td><td></td><td></td><td></td><td></td><td><span class="tag">removed</span></td><td></td>';
    tr.children[1].textContent = gone;
    rows.push(tr);
  }
  $('modules').replaceChildren(...rows);

  renderCatalog();
  $('pending').className = buildError ? 'bad' : 'note';
  $('pending').textContent = buildError ?? (changes.any ? `Pending: ${changes.lines.join('; ')}.` : 'No changes.');
}

async function run(task) {
  if (busy) return;
  busy = true; render();
  try { await task(); } catch (error) { log(error.message, 'error'); $('result').textContent = `Stopped: ${error.message}`; }
  finally { busy = false; if (session) session.radio.stopRequested = false; render(); }
}
function progress(began) {
  return (fraction, phase, rate) => {
    $('progress').value = fraction;
    const elapsed = (performance.now() - began) / 1000;
    const left = fraction > 0.03 ? ` · about ${Math.ceil(elapsed * (1 - fraction) / fraction)} s left` : '';
    $('progressText').textContent = `${Math.floor(fraction * 100)}% · ${phase}${rate ? ` · writing ${(rate / 1024).toFixed(2)} KiB/s` : ''}${left}`;
  };
}

// Fetch the app catalog again (uncached) so every read of the radio compares it with the newest apps.
function pickCatalog() {
  catalog = selectAppCatalog(catalogs.classic, catalogs.bench, session ? (installed ?? []) : staged, preferBench);
}

async function refreshCatalog() {
  const sources = [['classic', undefined]];
  if (preferBench) sources.push(['bench', new URL(`catalog/${benchCatalog}/`, import.meta.url)]);
  await Promise.all(sources.map(async ([key, base]) => {
    try { catalogs[key] = await loadCatalog(base); }
    catch (error) { log(error.message, 'error'); }
  }));
  pickCatalog();
  if (!catalog) $('catalogNote').textContent = preferBench ? 'The selected app catalog did not load.' : 'The app catalog did not load.';
}
// After reading the radio: which installed apps have a newer version in the catalog.
function reportUpdates() {
  if (!catalog || !installed) return;
  const outdated = catalog.apps.filter(item => appState(item, installed, installed).status === 'outdated')
    .map(item => `${item.title} ${item.version}`);
  const menu = menuState(catalog, installed, preferBench);
  if (menu.status === 'outdated') outdated.unshift(`${catalog.menu.title} ${catalog.menu.version}`);
  if (outdated.length) log(`Updates available for ${outdated.join(', ')}.`);
  if (menu.status === 'different' && !usePreviewCatalog) {
    log(menu.canUpdate
      ? 'A different Toolbox menu is installed. Select Use matching menu and apps to stage the version for the dev firmware.'
      : 'The installed Toolbox menu differs from this catalog.');
  } else if (!menu.canUpdate && !outdated.length) {
    log('The Toolbox menu and installed catalog apps are up to date.');
  }
}

async function readRadio() {
  const opened = session;
  await refreshCatalog();
  $('progressText').textContent = 'Reading the modules slot…';
  let dir, pack;
  try {
    ({ dir, pack } = await readPack(opened.radio, SLOTS.modules, progress(performance.now())));
    hasUpload = Boolean(dir);
  } catch (error) {
    if (!(error instanceof PackChecksumError)) throw error;
    hasUpload = true;
    log(`${error.message} Write a saved bundle or select apps to repair the upload.`, 'error');
  }
  if (!pack) {
    installed = null;
    installedPack = undefined;
    pickCatalog();
    if (dir) log(`The modules slot holds an unfinished upload ("${dir.name}"). Write your staged apps to finish.`, 'error');
    else if (!hasUpload) log(retryPack ? 'Write your staged apps to retry the interrupted update.' : 'The modules slot is empty.');
    $('progressText').textContent = 'Idle.';
    return;
  }
  setInstalledPack(pack);
  log(`Read ${installed.length} module(s), ${pack.length.toLocaleString()} bytes: ${installed.map(m => m.name).join(', ')}.`);
  reportUpdates();
  $('progressText').textContent = 'Idle.';
}

function setInstalledPack(pack) {
  installed = parseBundle(pack);
  installedPack = pack;
  retryPack = undefined;
  hasUpload = true;
  staged = installed.map(m => ({ ...m }));
  pickCatalog();
}

async function applyPreviewBundle(opened) {
  // Apply the bundle automatically only when the URL explicitly selects that firmware.
  if (!usePreviewCatalog || !explicitlySelected ||
      catalog?.profile !== 'smartbeacon' || !installed?.length ||
      !menuState(catalog, installed, true).canUpdate) return;
  const radio = opened.radio;
  let capabilities;
  await radio.enterProgramming();
  try {
    capabilities = await readCloneCapabilities(radio);
  } finally {
    await radio.leaveProgramming();
  }
  // RC3 and later use this catalog's firmware menu and module API.
  if (!capabilities.sparseSerialWrites) {
    log(`The connected radio needs compatible firmware for the v${benchVersion} app bundle.`);
    return;
  }
  const updated = await withUpdatedMenu(catalog, installed, { restoreBench: true });
  if (session !== opened) throw new Error(`Radio disconnected before applying the v${benchVersion} app bundle.`);
  staged = updated;
  log(`Applying the v${benchVersion} app bundle to your installed apps.`);
  await writeBundle();
}

async function readFile(file) {
  const bytes = new Uint8Array(await file.arrayBuffer());
  return parseBundle(bytes);
}

const startConnection = connect => run(async () => {
  $('result').textContent = '';
  $('firmwareRequired').hidden = true;
  connecting = true; render();
  let opened;
  try {
    opened = await connect({
      log: (message, level) => { if (level !== 'debug') log(message, level); },
      onDisconnect: () => {
        if (session !== opened) return;
        session = null;
        log('Radio disconnected.');
        render();
      },
    });
    session = opened;
    const service = await opened.radio.checkService();
    if (service.version !== 2) throw new Error('This radio does not run H9 Toolbox Firmware (write service missing).');
    if (!service.ready) throw new Error('The resource flash is still starting. Power-cycle the radio and connect again.');
    log(`Connected to ${opened.name}. Resource flash ready.`);
    logoTool?.reset();
    render();
    await readRadio();
    await applyPreviewBundle(opened);
  } catch (error) {
    session = null;
    await opened?.disconnect();
    if (!opened && error.name === 'NotFoundError') {
      log('No radio selected.');
      return;
    }
    if (error instanceof MissingResourceServiceError) {
      log(error.message, 'error');
      $('firmwareRequired').hidden = false;
      return;
    }
    throw error;
  } finally {
    connecting = false;
  }
});
$('connect').addEventListener('click', () => startConnection(connectBluetooth));
$('connectUsb').addEventListener('click', () => startConnection(connectUsb));
$('disconnect').addEventListener('click', () => run(async () => {
  const opened = session;
  session = null;
  await opened?.disconnect();
}));
$('reload').addEventListener('click', () => run(readRadio));

$('stageMenuUpdate').addEventListener('click', () => run(async () => {
  staged = await withUpdatedMenu(catalog, staged, { restoreBench: preferBench });
  log('Staged the menu update.');
}));

$('addButton').addEventListener('click', () => $('addFile').click());
$('addFile').addEventListener('change', () => run(async () => {
  if (!staged.length && !catalog) throw new Error('Load a whole bundle or choose an available catalog first.');
  for (const file of $('addFile').files) {
    const modules = await readFile(file);
    if (modules.length !== 1) throw new Error(`${file.name} holds ${modules.length} modules; use Load whole bundle for bundles.`);
    const [m] = modules;
    const update = staged.some((x, i) => i > 0 && x.name === m.name);
    const menu = staged.length ? null : await catalogModule(catalog.menu);
    staged = withModule(staged, m, menu);
    log(`Staged: ${update ? 'update' : 'add'} ${m.name} (${m.body.length.toLocaleString()} bytes) from ${file.name}${menu ? ', with the menu' : ''}.`);
  }
  $('addFile').value = '';
}));
$('bundleButton').addEventListener('click', () => $('bundleFile').click());
$('bundleFile').addEventListener('change', () => run(async () => {
  const file = $('bundleFile').files[0];
  if (!file) return;
  staged = await readFile(file);
  pickCatalog();
  log(`Staged: whole bundle from ${file.name}: ${staged.map(m => m.name).join(', ')}.`);
  $('bundleFile').value = '';
}));
$('exportBundle').addEventListener('click', () => {
  const link = document.createElement('a');
  link.href = URL.createObjectURL(new Blob([buildBundle(staged)]));
  link.download = 'h9_modules.bin';
  document.body.append(link); link.click(); link.remove();
});

$('discard').addEventListener('click', () => { staged = installed ? installed.map(m => ({ ...m })) : []; pickCatalog(); log('Changes discarded.'); render(); });
async function writeBundle() {
  const opened = session;
  const previousPack = installedPack ?? retryPack;
  const bundle = buildBundle(staged, previousPack);
  retryPack = previousPack;
  $('result').textContent = '';
  const manifest = await uploadPack(opened.radio, bundle, {
    name: BUNDLE_NAME, slot: SLOTS.modules, previousPack, onProgress: progress(performance.now()),
  });
  if (session !== opened) return;
  setInstalledPack(bundle);
  const sectors = manifest.sectorsWritten;
  $('result').innerHTML = `<span class="ok">Upload verified.</span> ${sectors} flash ${sectors === 1 ? 'sector' : 'sectors'} updated in ${manifest.totalSeconds.toFixed(0)} s. ${usePreviewCatalog ? 'Press Menu on the radio to open Toolbox.' : 'Hold Back on the radio for the menu.'}`;
  log(`Bundle written: ${staged.map(m => m.name).join(', ')} (${manifest.bytes} bytes).`);
}
$('apply').addEventListener('click', () => run(writeBundle));
$('removeAll').addEventListener('click', () => run(async () => {
  const result = await restore(session.radio, { slot: SLOTS.modules, onProgress: progress(performance.now()) });
  $('result').textContent = result.note ?? `Removed: ${result.erased} sector(s) erased and read back as erased. Holding Back now does nothing.`;
  log($('result').textContent);
  installed = null;
  installedPack = undefined;
  retryPack = undefined;
  hasUpload = false;
  staged = [];
  pickCatalog();
}));

render();
refreshCatalog().then(() => {
  render();
  // The category targets only exist after the catalog has loaded.
  const section = document.getElementById(location.hash.slice(1));
  if (section?.matches('#catalog > .app-section')) section.scrollIntoView();
});

// Boot logo: the shared logo tool on this page's radio connection. While it
// writes, the module controls are busy, and it waits while they are.
logoTool = mountLogoTool($('logoTool'), {
  onStatus: (message, error) => log(message, error ? 'error' : undefined),
  connection: {
    session: () => (session ? { radio: session.radio, name: session.name } : null),
    onBusy: flag => { logoBusy = flag; busy = flag; render(); },
    blocked: () => busy && !logoBusy,
  },
});
render();
