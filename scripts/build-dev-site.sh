#!/usr/bin/env bash
set -euo pipefail

bash scripts/build-site.sh

stage_release=0.1.10-rc.12
# Stage the current build and retain the previous releases for recovery.
for version in 0.1.8 0.1.9 0.1.10-rc.2 0.1.10-rc.10 0.1.10-rc.11 "$stage_release"; do
  band_release=firmware-research/module-loader/releases/"$version"
  (cd "$band_release" && sha256sum -c SHA256SUMS)
  cp "$band_release"/h9-toolbox-{firmware-v"$version"*.fw,v"$version"*-far.bin} dist/firmware-update/dev/
  mkdir -p "dist/apps/catalog/$version"
  cp "$band_release"/apps/* "dist/apps/catalog/$version/"
done
python3 scripts/package-kiss-bridge.py

# The experimental APRS flasher is published only by the dev build.
mkdir -p dist/aprs-update
cp prototypes/aprs-update/{index.html,aprs.css,aprs.js,protocol.mjs} dist/aprs-update/
cp firmware-research/kiss-tnc/APRS-1.0.15-rx15-rxff.bin dist/aprs-update/

# Keep v0.1.5 and its catalog available by explicit selection.
dev_release=firmware-research/module-loader/smartbeacon-release
cp "$dev_release"/{SHA256SUMS,h9-toolbox-aprs-scheduler.bin,h9-toolbox-aprs-stage.bin,h9-toolbox-dev-apps.bin} dist/firmware-update/dev/
rm -f dist/firmware-update/smartbeacon/index.html
sed -e "s|data-next-firmware>|data-next-firmware data-legacy-dev-firmware data-33cm-firmware=\"$stage_release\" data-feature-release=\"$stage_release\">|" \
  -e "s|v0\.1\.7|v$stage_release|g" \
  -e "s|<!-- dev-before-install -->|<p class=\"fine\">If you have an armed APRS schedule, disarm it on the radio before entering update mode. An armed schedule can resume on restart.</p><p class=\"fine\">After installing v$stage_release, update About, Brick Breaker, GPS Info and APRS in <a href=\"../apps/?catalog=$stage_release\">App Manager</a>. You can also add Robot 36 and update SAT PASS for the ISS-TV shortcut.</p>|" \
  -e 's|H9 Toolbox Firmware also stages the optional APRS modem update if space is available.|The updater verifies the APRS scheduler and stages the optional modem update when space is available.|' \
  dist/firmware-update/index.html > dist/firmware-update/index.html.tmp
mv dist/firmware-update/index.html.tmp dist/firmware-update/index.html

test -s "dist/apps/catalog/$stage_release/catalog.json"
test -s dist/apps/catalog/smartbeacon/catalog.json
sed -e "s|data-next-catalog class=|data-next-catalog data-legacy-dev-catalog data-33cm-catalog=\"$stage_release\" class=|" \
  -e "s|press <b>Menu</b> on the radio with v0\.1\.7|press <b>Menu</b> on the radio with v$stage_release|" \
  dist/apps/index.html > dist/apps/index.html.tmp
mv dist/apps/index.html.tmp dist/apps/index.html

sed -e "s|v0\.1\.7|v$stage_release|g" -e "s|V0\.1\.7|V$stage_release|g" \
  -e 's|Hold <strong>Back</strong> for Quick Change|If you included Quick Change, hold <strong>Back</strong>|' \
  -e 's|<p>Hold <kbd>Back</kbd> on the channel screen.|<p>With Quick Change installed, hold <kbd>Back</kbd> on the channel screen.|' \
  dist/firmware/index.html > dist/firmware/index.html.tmp
mv dist/firmware/index.html.tmp dist/firmware/index.html

# Keep development URLs out of search results while allowing crawlers to see the header.
printf '/*\n  X-Robots-Tag: noindex\n/dev-build.txt\n  Cache-Control: no-store\n' > dist/_headers
printf 'User-agent: *\nAllow: /\n' > dist/robots.txt
rm -f dist/sitemap.xml

commit_sha=${CF_PAGES_COMMIT_SHA:-$(git rev-parse HEAD)}
printf 'dev %s\n' "${commit_sha}" > dist/dev-build.txt
