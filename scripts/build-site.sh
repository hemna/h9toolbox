#!/usr/bin/env bash
set -euo pipefail

production_release=0.1.10-rc.11
site_release=${1:-$production_release}
versions=(0.1.7 0.1.8 0.1.9 0.1.10-rc.2 0.1.10-rc.10 "$production_release")
update_apps=APRS
if [[ "$site_release" != "$production_release" ]]; then
  versions+=("$site_release")
  update_apps="About, Brick Breaker, GPS Info and APRS"
fi

# Publish the KISS TNC test page.
mkdir -p dist/kiss-tnc
cp prototypes/kiss-tnc/{index.html,style.css,app.mjs,kiss.mjs,tnc.mjs} dist/kiss-tnc/

# The updater recognizes earlier dev images as backup and upgrade sources.
older_release=firmware-research/module-loader/smartbeacon-release
(cd "$older_release" && sha256sum -c SHA256SUMS)
mkdir -p dist/firmware-update/dev
cp "$older_release"/{h9-toolbox-firmware-v0.1.5.fw,h9-toolbox-earlier-dev.fw,h9-toolbox-dev-before-aprs.fw} dist/firmware-update/dev/

python3 - <<'PY'
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

source = Path("firmware-research/h9-flasher")
files = ["README.md", "h9_flasher.py", "vendor/LICENSE.jl-uboot-tool", "vendor/data/br23loader.bin"]
paths = [source / name for name in files] + sorted((source / "vendor").rglob("*.py"))
with ZipFile("dist/firmware-update/h9-desktop-backup.zip", "w", compression=ZIP_DEFLATED) as archive:
    for path in paths:
        archive.write(path, Path("h9-desktop-backup") / path.relative_to(source))
PY

# Publish the v0.1.6 firmware and its matching app catalog.
preview_release=firmware-research/module-loader/combined-preview-release
(cd "$preview_release" && sha256sum -c SHA256SUMS)
cp "$preview_release"/{h9-toolbox-firmware-v0.1.6-rc.{4,5}.fw,h9-toolbox-v0.1.6-rc.{4,5}-far.bin} dist/firmware-update/dev/
mkdir -p dist/apps/catalog/rc5
cp "$preview_release"/apps/* dist/apps/catalog/rc5/

# Publish the current firmware and retain earlier versions for recovery.
for version in "${versions[@]}"; do
  release=firmware-research/module-loader/releases/"$version"
  (cd "$release" && sha256sum -c SHA256SUMS)
  cp "$release"/h9-toolbox-{firmware-v"$version"*.fw,v"$version"*-far.bin} dist/firmware-update/dev/
  mkdir -p "dist/apps/catalog/$version"
  cp "$release"/apps/* "dist/apps/catalog/$version/"
done
python3 scripts/package-kiss-bridge.py

sed -e "s|id=\"optBuild\">|id=\"optBuild\" data-release-firmware data-next-firmware data-33cm-firmware=\"$site_release\" data-feature-release=\"$site_release\">|" \
  -e "s|H9 Toolbox Firmware v0.1.5|H9 Toolbox Firmware v$site_release|g" \
  -e "s|Load H9 Toolbox v0.1.5|Load H9 Toolbox v$site_release|g" \
  -e 's|hold Back from the channel screen to open the app menu|press Menu from the channel screen to open Toolbox|' \
  -e "s|<!-- release-install-notes -->|<p class=\"fine\">If you have an armed APRS schedule, disarm it on the radio before entering update mode. An armed schedule can resume on restart.</p><p class=\"fine\">After installing v$site_release, update $update_apps in <a href=\"../apps/?catalog=$site_release\">App Manager</a>. You can also add Robot 36 and update SAT PASS for the ISS-TV shortcut.</p>|" \
  dist/firmware-update/index.html > dist/firmware-update/index.html.tmp
mv dist/firmware-update/index.html.tmp dist/firmware-update/index.html

# Select the matching catalog at the normal App Manager URL.
test -s "dist/apps/catalog/$site_release/catalog.json"
sed -e "s|id=\"catalog\" class=|id=\"catalog\" data-release-catalog data-next-catalog data-33cm-catalog=\"$site_release\" class=|" \
  -e "s|hold <b>Back</b> on the radio for the menu|press <b>Menu</b> on the radio with v$site_release|" \
  dist/apps/index.html > dist/apps/index.html.tmp
mv dist/apps/index.html.tmp dist/apps/index.html

sed -e "s|v0\.1\.8|v$site_release|g" -e "s|V0\.1\.8|V$site_release|g" \
  dist/firmware/index.html > dist/firmware/index.html.tmp
mv dist/firmware/index.html.tmp dist/firmware/index.html

sed "s|In v0\.1\.10-rc\.11,|In v$site_release,|" dist/index.html > dist/index.html.tmp
mv dist/index.html.tmp dist/index.html
