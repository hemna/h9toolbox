import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { selectCombinedBuild, supportsFeatureSelection } from '../dist/firmware-update/combined-builds.mjs';

const loader = 'firmware-research/module-loader';
const version = readFileSync(join(loader, 'VERSION'), 'utf8').trim();
const release = join(loader, 'releases', version);
const catalog = join('dist/apps/catalog', version);
const readText = path => readFileSync(path, 'utf8');
function verifyFile(path, expected) {
  assert.equal(createHash('sha256').update(readFileSync(path)).digest('hex'), expected, path);
}

const installer = readText('dist/firmware-update/index.html');
const installerOptions = installer.match(/<[^>]*\bid="optBuild"[^>]*>/)?.[0] ?? '';
for (const attribute of ['data-release-firmware', `data-33cm-firmware="${version}"`, `data-feature-release="${version}"`]) {
  assert.ok(installerOptions.includes(attribute), `Installer v${version} requires ${attribute}`);
}
assert.ok(installer.includes(`Load H9 Toolbox v${version}<`), 'Installer button version');
const catalogOptions = readText('dist/apps/index.html').match(/<[^>]*\bid="catalog"[^>]*>/)?.[0] ?? '';
assert.ok(catalogOptions.includes('data-release-catalog') && catalogOptions.includes(`data-33cm-catalog="${version}"`),
  `App Manager must default to ${version}`);

assert.ok(readText('dist/firmware/index.html').includes(`V${version}<`), 'Firmware page version');
assert.ok(readText('dist/index.html').includes(`In v${version},`), 'Homepage version');

assert.ok(supportsFeatureSelection(version), `Installer has no feature builds for ${version}`);
const manifest = JSON.parse(readText(join(release, 'builds.json')));
const variants = new Map(manifest.map(row => [row.id, row]));
assert.equal(variants.size, manifest.length, 'Duplicate release manifest entry');
for (const quickControls of [true, false]) {
  for (const band33cm of [true, false]) {
    for (const includeModem of [true, false]) {
      const build = selectCombinedBuild({ featureRelease: version, quickControls, band33cm, includeModem });
      assert.equal(build.catalog, version, build.id);
      if (quickControls && band33cm && includeModem) assert.equal(build.id, version, 'Full preset');
      const row = variants.get(build.id);
      assert.ok(row, `Missing or duplicate combination: ${build.id}`);
      variants.delete(build.id);
      assert.deepEqual([row.quickControls, row.band33cm, row.includeModem], [quickControls, band33cm, includeModem], build.id);
      for (const key of ['packageSha256', 'imageSha256', 'farSha256']) assert.equal(build[key], row[key], build.id);
      verifyFile(join('dist/firmware-update', build.file), build.packageSha256);
      verifyFile(join('dist/firmware-update', build.farFile), build.farSha256);
    }
  }
}
assert.equal(variants.size, 0, 'Release manifest contains unpublished combinations');
const catalogText = readText(join(catalog, 'catalog.json'));
assert.equal(catalogText, readText(join(release, 'apps/catalog.json')), 'Published app catalog');
const { menu, apps } = JSON.parse(catalogText);
for (const app of [menu, ...apps]) verifyFile(join(catalog, app.file), app.sha256);
console.log(`Verified installer, firmware packages and App Manager catalog for v${version}.`);
