import test from 'node:test';
import assert from 'node:assert/strict';
import { execFile } from 'node:child_process';
import { cp, mkdir, mkdtemp, readFile, rm, stat, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { promisify } from 'node:util';
import { BUILD, decodePackage, sha256 } from '../dist/firmware-update/firmware.mjs';
import { availableCombinedBuilds, selectCombinedBuild } from '../dist/firmware-update/combined-builds.mjs';
import { buildBundle, CHIP_SLOT } from '../dist/apps/bundle.mjs';
import { fetchApp } from '../dist/apps/catalog.mjs';

const root = new URL('../', import.meta.url);
const previousRobot36Release = '0.1.10-rc.2';
const rc11Release = '0.1.10-rc.11';
const previousFeatureRelease = '0.1.10-rc.12';
const pfScanRelease = '0.1.10-rc.14';
const featureRelease = '0.1.10-rc.15';
const featureReleases = ['0.1.10-rc.10', rc11Release, previousFeatureRelease, pfScanRelease, featureRelease];
const legacyBandReleases = ['0.1.8', '0.1.9', previousRobot36Release];
const stagedBandReleases = [...legacyBandReleases, ...featureReleases];
function numericVersion(version) {
  assert.match(version, /^\d{1,3}\.\d{1,3}\.\d{1,3}$/);
  const parts = version.split('.').map(Number);
  assert.ok(parts.every(part => part < 256));
  return parts.reduce((value, part) => value * 256 + part, 0);
}

function decodeApplicationBytes(image, offset, length) {
  const start = 0x5100 + offset;
  const aligned = start & ~31;
  const decoded = Buffer.from(image.subarray(aligned, (start + length + 31) & ~31));
  for (let block = 0; block < decoded.length; block += 32) {
    let key = (0xf181 ^ ((aligned + block - 0x5000) >> 2)) & 0xffff;
    for (let i = block; i < block + 32; i++) {
      decoded[i] ^= key & 255;
      key = ((key << 1) ^ ((key & 0x8000) ? 0x1021 : 0)) & 0xffff;
    }
  }
  return decoded.subarray(start - aligned, start - aligned + length);
}

test('the updater retains the pinned v0.1.5 recovery package', async () => {
  const text = (await readFile(new URL('firmware-research/module-loader/VERSION', root), 'utf8')).trim();
  const [, version, candidate] = /^(\d+\.\d+\.\d+)(?:-rc\.([1-9]\d{0,2}))?$/.exec(text) ?? [];
  assert.ok(version, 'the loader version is a stable release or numbered release candidate');
  const loaderVersion = numericVersion(version);
  const publishedVersion = numericVersion(BUILD.version);
  if (candidate) {
    assert.ok(Number(candidate) < 256);
    assert.ok(publishedVersion < loaderVersion);
  } else {
    assert.ok(publishedVersion <= loaderVersion);
  }
  assert.ok(BUILD.label.endsWith(`v${BUILD.version}`), 'the label names the published version');
  assert.equal(BUILD.packageFile, `h9-toolbox-firmware-v${BUILD.version}.fw`);
});

test('production and staging publish the firmware and catalog pinned by their checkout', async t => {
  const versionPath = 'firmware-research/module-loader/VERSION';
  const productionRelease = (await readFile(new URL(versionPath, root), 'utf8')).trim();
  const workflow = await readFile(new URL('.github/workflows/pages.yml', root), 'utf8');
  assert.match(workflow, /run: bash scripts\/build-site\.sh/);
  const site = await mkdtemp(join(tmpdir(), 'h9-pages-'));
  t.after(() => rm(site, { recursive: true, force: true }));
  for (const dir of ['dist', 'scripts', 'prototypes/kiss-tnc', 'prototypes/aprs-update',
    'firmware-research/h9-flasher',
    'firmware-research/kiss-tnc', 'firmware-research/module-loader/releases',
    'firmware-research/module-loader/smartbeacon-release',
    'firmware-research/module-loader/combined-preview-release']) {
    await mkdir(join(site, dir), { recursive: true });
    await cp(new URL(`${dir}/`, root), join(site, dir), { recursive: true });
  }
  await cp(new URL(versionPath, root), join(site, versionPath));
  await promisify(execFile)('bash', ['scripts/build-site.sh'], { cwd: site });
  const updater = await readFile(join(site, 'dist/firmware-update/index.html'), 'utf8');
  assert.match(updater, /id="optBuild" data-release-firmware data-next-firmware/);
  assert.ok(updater.includes(`Load H9 Toolbox v${productionRelease}`));
  assert.ok(updater.includes(`data-33cm-firmware="${productionRelease}"`));
  assert.ok(updater.includes(`data-feature-release="${productionRelease}"`));
  assert.ok(updater.includes(`update your installed apps in <a href="../apps/?catalog=${productionRelease}">App Manager</a>`));
  assert.doesNotMatch(updater, /data-legacy-dev-firmware|Load H9 Toolbox v0\.1\.5/);
  assert.match(updater, /href="\.\/h9-desktop-backup\.zip"/);
  assert.match(updater, /<input id="exactBackup" type="checkbox" disabled>/);
  assert.match(updater, /<input type="checkbox" id="includeModem" checked>/);
  assert.match(updater, /id="flashMap"/);
  assert.doesNotMatch(updater, /id="skipBackup"/);
  await assert.rejects(stat(join(site, 'dist/aprs-update/index.html')), { code: 'ENOENT' });
  const zip = join(site, 'dist/firmware-update/h9-desktop-backup.zip');
  await promisify(execFile)('python3', ['-m', 'zipfile', '-e', zip, site]);
  const { stdout } = await promisify(execFile)('python3', [
    join(site, 'h9-desktop-backup/h9_flasher.py'), 'recovery-backup', '--help',
  ]);
  assert.match(stdout, /--device.*--output/s);
  const apps = await readFile(join(site, 'dist/apps/index.html'), 'utf8');
  assert.match(apps, /id="catalog" data-release-catalog data-next-catalog/);
  assert.ok(apps.includes(`data-33cm-catalog="${productionRelease}"`));
  assert.doesNotMatch(apps, /data-legacy-dev-catalog/);
  const firmware = await readFile(join(site, 'dist/firmware/index.html'), 'utf8');
  assert.ok(firmware.includes(`V${productionRelease}`));
  assert.match(firmware, /href="\/apps\/"/);
  const catalog = JSON.parse(await readFile(join(site, 'dist/apps/catalog/rc5/catalog.json'), 'utf8'));
  assert.ok(catalog.apps.some(app => app.id === 'aprs'));
  for (const file of ['h9-toolbox-firmware-v0.1.6-rc.4.fw', 'h9-toolbox-v0.1.6-rc.4-far.bin',
    'h9-toolbox-firmware-v0.1.6-rc.5.fw', 'h9-toolbox-v0.1.6-rc.5-far.bin']) {
    assert.ok((await stat(join(site, 'dist/firmware-update/dev', file))).size > 0);
  }
  const farWithout = await readFile(join(site, 'dist/firmware-update/dev/h9-toolbox-v0.1.6-rc.4-far.bin'));
  const farWith = await readFile(join(site, 'dist/firmware-update/dev/h9-toolbox-v0.1.6-rc.5-far.bin'));
  const modemStart = farWith.findIndex((byte, i) => byte !== farWithout[i]);
  const modemEnd = 0xfa000 - 0xea000;
  assert.ok(modemStart >= 0xf7a00 - 0xea000 && modemStart < modemEnd);
  assert.equal(farWithout.length, farWith.length);
  assert.deepEqual(farWithout.subarray(0, modemStart), farWith.subarray(0, modemStart));
  assert.ok(farWithout.subarray(modemStart, modemEnd).every(byte => byte === 0xff));
  assert.ok(farWith.subarray(modemStart, modemEnd).some(byte => byte !== 0xff));
  assert.deepEqual(farWithout.subarray(modemEnd), farWith.subarray(modemEnd));

  async function verifyBuilds(builds) {
    for (const build of builds) {
      const pkg = new Uint8Array(await readFile(join(site, 'dist/firmware-update', build.file)));
      const far = await readFile(join(site, 'dist/firmware-update', build.farFile));
      assert.equal(await sha256(pkg), build.packageSha256);
      const image = decodePackage(pkg);
      assert.equal(await sha256(image), build.imageSha256);
      // Stock view reset, draw callback and tail call from the white-screen fix.
      assert.ok(decodeApplicationBytes(image, 0x6d326, 104)
        .includes(Buffer.from('c4ffd01a0100402052ee4603c0ff445de501d2ec4d003404d000', 'hex')), build.id);
      assert.equal(far.length, 0x12000);
      assert.equal(await sha256(far), build.farSha256);
      const hasFeatureOptions = featureReleases.includes(build.version);
      if (hasFeatureOptions) {
        const loader = decodeApplicationBytes(image, 0xa77f0, 0xa7e50 - 0xa77f0);
        const api = loader.indexOf('H9AP');
        assert.ok(api >= 0 && api + 28 <= loader.length, build.id);
        const candidate = Number(build.version.split('.').at(-1));
        assert.deepEqual(loader.subarray(api + 24, api + 28), Buffer.from([10, 1, 0, candidate]), build.id);

        const noModem = build.id.endsWith('-no-modem');
        const variant = build.id.slice(build.version.length);
        const noBand = variant.includes('-no-33cm');
        const dispatch = variant.includes('-no-quick') ? '7f04e292' : (noBand ? 'c1eaaf30' : 'c1eab130');
        assert.equal(decodeApplicationBytes(image, 0x818f0, 4).toString('hex'), dispatch, build.id);
        assert.equal(decodeApplicationBytes(image, 0x56616, 4).toString('hex'), noBand ? 'c5fff0c0' : 'c1ea2e8c', build.id);
        assert.equal(decodeApplicationBytes(image, 0x8847e, 4).toString('hex'), noModem ? 'bfea688d' : 'beea56fe', build.id);
        assert.equal(decodeApplicationBytes(image, 0x88488, 4).toString('hex'), noModem ? 'bfea398e' : 'beea9efe', build.id);
      }
      const catalogDir = build.catalog === '0.1.6' ? 'rc5' : build.catalog;
      const matching = JSON.parse(await readFile(join(site, 'dist/apps/catalog', catalogDir, 'catalog.json'), 'utf8'));
      assert.ok(matching.apps.some(app => app.id === 'aprs'));
      assert.ok(!matching.apps.some(app => app.id === 'robot_36'), catalogDir);
      await assert.rejects(stat(join(site, 'dist/apps/catalog', catalogDir, 'robot_36.h9mod')), { code: 'ENOENT' });
      if (build.version === previousRobot36Release || hasFeatureOptions) {
        const satPass = matching.apps.find(app => app.id === 'sat_pass');
        assert.ok(satPass?.modules.some(module => module.name === '.SAT TRACK'));
      }
      assert.match(matching.menu.notes.join(' '), new RegExp(build.version.replaceAll('.', '\\.')));
      for (const item of [matching.menu, ...matching.apps])
        assert.equal(await sha256(await readFile(join(site, 'dist/apps/catalog', catalogDir, item.file))), item.sha256);
      const about = matching.apps.find(app => app.id === 'about');
      const appUpdate = [rc11Release, previousFeatureRelease, pfScanRelease, featureRelease].includes(build.version);
      if ([pfScanRelease, featureRelease].includes(build.version)) {
        assert.equal(about.version, build.version === pfScanRelease ? '1.4' : '1.5');
        // Both PF action handlers route to the linked scan shims in every installer preset.
        const replyWindow = build.version === featureRelease;
        assert.equal(decodeApplicationBytes(image, 0x7e218, 4).toString('hex'), replyWindow ? 'c1ea4548' : 'c1eac148', build.id);
        assert.equal(decodeApplicationBytes(image, 0x7e2f6, 4).toString('hex'), replyWindow ? 'c1eade47' : 'c1ea5a48', build.id);
        assert.equal(decodeApplicationBytes(image, 0x7bacc, 4).toString('hex'), replyWindow ? 'c1eafd5b' : '50ee4914', build.id);
      } else {
        assert.equal(about.version, appUpdate ? '1.3' : hasFeatureOptions ? '1.2' : '1.1');
      }
      if (appUpdate) {
        const brick = matching.apps.find(app => app.id === 'brick_breaker');
        assert.equal(brick.version, '1.1-dev');
        assert.match(brick.controls.join(' '), /Back exits/);
        assert.equal(matching.apps.find(app => app.id === 'gps').version, '0.4-dev');
      }
      assert.equal(await sha256(await readFile(join(site, 'dist/apps/catalog', catalogDir, about.file))), about.sha256);
      if (hasFeatureOptions) {
        assert.match(matching.menu.controls.join(' '), /If Quick Change was included at install/);
      }
    }
  }
  // Check the known release binaries once, independent of which version is current.
  await verifyBuilds(availableCombinedBuilds(true, featureRelease));
  assert.ok((await readFile(join(site, 'dist/index.html'), 'utf8')).includes(`In v${productionRelease},`));
  // A checkout with a different release must reject the old output, then build its own defaults.
  const stagingRelease = productionRelease === pfScanRelease ? previousFeatureRelease : pfScanRelease;
  await writeFile(join(site, versionPath), stagingRelease + '\n');
  await assert.rejects(promisify(execFile)('node', ['scripts/verify-site-release.mjs'], { cwd: site }),
    error => error.code === 1 && error.stderr.includes('Installer v' + stagingRelease));
  await rm(join(site, 'dist'), { recursive: true });
  await cp(new URL('dist/', root), join(site, 'dist'), { recursive: true });
  await promisify(execFile)('bash', ['scripts/build-dev-site.sh'], {
    cwd: site, env: { ...process.env, CF_PAGES_COMMIT_SHA: 'test' },
  });
  const stagedUpdater = await readFile(join(site, 'dist/firmware-update/index.html'), 'utf8');
  assert.ok(stagedUpdater.includes('data-legacy-dev-firmware'));
  assert.ok(stagedUpdater.includes(`data-33cm-firmware="${stagingRelease}"`));
  assert.ok(stagedUpdater.includes(`data-feature-release="${stagingRelease}"`));
  assert.ok(stagedUpdater.includes(`Load H9 Toolbox v${stagingRelease}`));
  assert.ok(stagedUpdater.includes(`update your installed apps in <a href="../apps/?catalog=${stagingRelease}">App Manager</a>`));
  const stagedApps = await readFile(join(site, 'dist/apps/index.html'), 'utf8');
  assert.ok(stagedApps.includes('data-legacy-dev-catalog'));
  assert.ok(stagedApps.includes(`data-33cm-catalog="${stagingRelease}"`));
  const stagedFirmware = await readFile(join(site, 'dist/firmware/index.html'), 'utf8');
  assert.ok(stagedFirmware.includes(`V${stagingRelease}`));
  assert.match(stagedFirmware, /href="\/apps\/"/);
  assert.ok((await readFile(join(site, 'dist/index.html'), 'utf8')).includes(`In v${stagingRelease},`));
  assert.ok((await stat(join(site, 'dist/aprs-update/index.html'))).size > 0);
  const publishedBuilds = availableCombinedBuilds(true, featureRelease);
  const versionedBuilds = publishedBuilds
    .filter(build => stagedBandReleases.includes(build.version));
  assert.deepEqual(versionedBuilds.map(build => build.id).sort(),
    [...legacyBandReleases.flatMap(version => [version, `${version}-no-modem`]),
      ...featureReleases.flatMap(version => ['', '-no-33cm', '-no-quick', '-no-quick-no-33cm'].flatMap(suffix =>
        [`${version}${suffix}`, `${version}${suffix}-no-modem`]))].sort());
  await promisify(execFile)('python3', ['-m', 'zipfile', '-e',
    join(site, 'dist/firmware-update/h9-kiss-bridge.zip'), site]);
  assert.deepEqual(await readFile(join(site, 'H9-KISS-Bridge/bridge.py')),
    await readFile(join(site, 'firmware-research/kiss-tnc/host/bridge.py')));

});

test('the current App Manager offers Spectrum and the contributed apps within the radio capacity', async () => {
  const current = (await readFile(new URL('firmware-research/module-loader/VERSION', root), 'utf8')).trim();
  const base = new URL(`firmware-research/module-loader/releases/${current}/apps/`, root);
  const catalog = { ...JSON.parse(await readFile(new URL('catalog.json', base), 'utf8')), base };
  const fetcher = async url => new Response(await readFile(url));
  const apps = new Map(catalog.apps.map(app => [app.id, app]));
  const firstBatch = ['tracker', 'bootscreen', 'snake', 'mines', 'reversi', 'pool'];
  const expansion = ['fuse_maze', 'blast_grid', 'relay_tanks', 'shaft_runner', 'stack_shift',
    'sea_fight', 'radio_pool', 'waypoints', 'picture_viewer', 'passlock', 'lock_status', 'lock_research'];
  for (const id of [...firstBatch, ...expansion]) {
    const app = apps.get(id);
    assert.equal(app.credits.author, 'dkxce');
    assert.equal(app.credits.license, 'MIT');
    assert.match(await readFile(new URL(app.credits.licenseFile, base), 'utf8'), /MIT License/);
  }
  const originalNames = {
    reversi: 'OTHELLO', mines: 'MINESWIPER', pool: '8BALLPOOL',
    fuse_maze: 'BOMBERMAN', blast_grid: 'BOMBERMAN2', relay_tanks: 'BATTLECITY',
    shaft_runner: 'LOADRUNNER', stack_shift: 'TETRIS', sea_fight: 'SEAFIGHT',
    radio_pool: 'APRSPOOL', waypoints: 'TRACKSVR', picture_viewer: 'DKXCEPIC', lock_status: 'DIAGLOCK',
  };
  for (const [id, name] of Object.entries(originalNames)) {
    assert.equal(apps.get(id).name, name);
    assert.notEqual(apps.get(id).previousName, name);
  }
  for (const id of ['aprs', 'tracker']) assert.equal(apps.get(id).version, '1.1.1');
  for (const id of ['waypoints', 'sea_fight']) assert.equal(apps.get(id).version, '1.0.1');
  assert.match(apps.get('aprs').controls.join(' '), /6 \(NAV\)/);
  assert.equal(apps.get('aprs').modules.find(part => part.name === 'APRS BEACON').crc16, '8105');
  assert.match(apps.get('tracker').controls.join(' '), /Open Tracker Saver/);


  const downloads = new Map(await Promise.all(
    [catalog.menu, ...catalog.apps].map(async app => [app.id, await fetchApp(catalog, app, fetcher)])
  ));
  const modules = [...downloads.values()].flat();
  const [gps] = downloads.get('gps');
  assert.ok(gps.bss > 0 && gps.body.length + gps.bss <= 0x2B818 - 0x29F00);
  const [spectrum] = downloads.get('spectrum');
  assert.equal(spectrum.name, 'SPECTRUM');
  assert.equal(spectrum.category, 'tools');
  assert.ok(spectrum.body.length + spectrum.bss <= 0x2B368 - 0x29F00);
  const catalogOnly = [...expansion, 'spectrum'];
  const starter = [catalog.menu, ...catalog.apps.filter(app => !catalogOnly.includes(app.id))]
    .flatMap(app => downloads.get(app.id));
  assert.ok(buildBundle(starter).length <= CHIP_SLOT);
  assert.throws(() => buildBundle(modules), /modules slot/);
  for (const id of catalogOnly) {
    assert.ok(buildBundle([...downloads.get('menu'), ...downloads.get('tracker'), ...downloads.get(id)]).length <= CHIP_SLOT);
  }
  for (const module of modules.filter(part => ['.SF RADIO', '.PL RADIO'].includes(part.name))) {
    assert.ok(module.body.length + module.bss <= 0x2B818 - 0x29F00);
  }
  assert.deepEqual(downloads.get('waypoints').map(part => part.name), ['TRACKSVR', '.WPT EDIT']);
  for (const module of downloads.get('waypoints')) {
    assert.ok(module.body.length + module.bss <= 0x2B368 - 0x29F00 - 32);
  }
  assert.equal(modules[0].name, 'MENU');
  for (const name of ['SNAKE', 'MINESWIPER', 'OTHELLO', '8BALLPOOL',
    'BOMBERMAN', 'BOMBERMAN2', 'BATTLECITY', 'LOADRUNNER', 'TETRIS']) {
    const game = modules.find(module => module.name === name);
    assert.equal(game.category, 'games');
    assert.ok(game.bss > 0);
    assert.ok(game.body.length + game.bss <= 0x2B368 - 0x29F00);
  }
  const tracker = [...apps.get('tracker').modules].map(part => part.name);
  assert.deepEqual(tracker, ['TRACKER', '.TRK FIXED', '.TRK SETUP', '.TRK RADAR', '.TRK MAP', '.TRK POINTS']);
  assert.ok(modules.filter(module => tracker.includes(module.name))
    .every(module => module.body.length <= 0x2B368 - 0x29F00));
});

test('installer options resolve separately from the modem updater and require release support for 33 cm', () => {
  assert.equal(selectCombinedBuild().id, '0.1.6-rc.5');
  assert.equal(selectCombinedBuild({ quickControls: true }).id, '0.1.7');
  assert.equal(selectCombinedBuild({ quickControls: true, includeModem: false }).id, '0.1.7-no-modem');
  assert.equal(selectCombinedBuild({ quickControls: true, band33cm: true, allow33cm: true, includeModem: false }).id, '0.1.8-no-modem');
  assert.equal(selectCombinedBuild({ quickControls: true, band33cm: true, allow33cm: true, bandVersion: '0.1.9' }).id, '0.1.9');
  assert.equal(selectCombinedBuild({ quickControls: true, band33cm: true, allow33cm: true, bandVersion: previousRobot36Release }).id, previousRobot36Release);
  for (const version of featureReleases) {
    for (const [quickControls, band33cm, variant] of [[true, true, ''], [true, false, '-no-33cm'],
      [false, true, '-no-quick'], [false, false, '-no-quick-no-33cm']]) {
      for (const includeModem of [true, false]) {
        const build = selectCombinedBuild({ featureRelease: version, quickControls, band33cm, includeModem, allow33cm: true });
        assert.equal(build.id, `${version}${variant}${includeModem ? '' : '-no-modem'}`);
        assert.equal(build.version, version);
        assert.equal(build.catalog, version);
      }
    }
  }
  assert.throws(() => selectCombinedBuild({ quickControls: true, band33cm: true }), /unavailable in this firmware release/);
  assert.throws(() => selectCombinedBuild({ band33cm: true, allow33cm: true }), /Quick Change/);
});
