#!/usr/bin/env python3
"""Publish the App Manager catalog: copy the built modules listed in
modules/catalog.json to dist/apps/catalog/ as .h9mod files (one bundle per
app, holding all of its modules, main first) and write dist/apps/catalog/catalog.json with their sizes, RAM,
CRC-16 and SHA-256. Run build.py first.

    python3 -I publish_catalog.py
    python3 -I publish_catalog.py --smartbeacon --bundle build/<dev-build>/h9_modules.bin
"""

from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
import build  # noqa: E402

SOURCE = ROOT / "modules" / "catalog.json"
BUNDLE = ROOT / "build" / "h9_modules.bin"
OUT = ROOT.parents[1] / "dist" / "apps" / "catalog"


def smartbeacon_catalog(meta: dict, bundle_path: Path, data: bytes, built: dict,
                       firmware_version: str | None = None) -> dict:
    manifest_path = bundle_path.with_name("h9_toolbox_modules-manifest.json")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    firmware = manifest["firmware"]
    version = firmware_version or firmware["firmware_version"]
    about_versions = {"0.1.10-rc.10": "1.2", "0.1.10-rc.11": "1.3", "0.1.10-rc.12": "1.3"}
    feature_presets = version in about_versions
    resident = firmware["resident_beacon"] or {}
    if (firmware["loader_api"] != 5 or not resident.get("auto_tx")
            or manifest["bundle"]["sha256"] != sha256(data).hexdigest()
            or resident["screen_crc16"] != f"{build.crc16(built['APRS BEACON']['body']):04x}"):
        raise SystemExit("The SmartBeacon catalog needs the matching API 5 automatic beacon build.")

    menu = {
        **meta["menu"], "title": "Toolbox menu", "version": "2.0-dev",
        "description": "Grouped Toolbox menu with keypad shortcuts and APRS Settings.",
        "summary": "Hold Back to open Toolbox. Type a row number to jump to it.",
        "controls": ["Up and Down move or adjust. Menu opens or saves. Back returns one level."],
        "notes": ["Use the dev build of H9 Toolbox Firmware v0.1.5."],
        "replaces": ["ac00", *meta["menu"].get("replaces", [])],
    }
    if firmware.get("unified_menu"):
        menu.update(
            version="2.1-dev",
            description="Unified Menu-key interface with settings, channels and APRS.",
            summary="Press Menu to open Toolbox from the channel screen.",
            notes=["Use H9 Toolbox Firmware v0.1.6."],
        )
        if (build.firmware_version_word(version) & 0xffffff) >= 0x000107:
            quick = "optional Quick Change" if feature_presets else "Quick Change"
            shortcut = "Hold Back on the channel screen to open Quick Change."
            if feature_presets:
                shortcut = "If Quick Change was included at install, hold Back on the channel screen to open it."
            menu.update(
                version="2.2",
                description=f"Unified Menu-key interface with settings, channels, APRS and {quick}.",
                controls=[*menu["controls"], shortcut],
                notes=[f"Use matching H9 Toolbox Firmware v{version}."],
            )
    apps = []
    for classic in meta["apps"]:
        app = {key: value for key, value in classic.items() if key != "screenshots"}
        if app["id"] != "aprs" and not app.get("optional"):
            app["version"] += "-dev"
        if app["id"] == "aprs":
            app.update(
                description="Browse stations and map, send APRS messages, and keep a six-message inbox/outbox across power cycles. Beacon Status shows the resident scheduler.",
                summary="Stations, Map, persistent Messages, Send and Beacon Status.",
                modules=[name for name in app["modules"] if name != ".APRS BG"],
                retiredModules=[".APRS BG"],
                controls=[
                    "Open APRS → Stations and use the keypad tabs for List, Map, Messages and Send.",
                    "In Messages, Menu reads the highlighted item; Menu again opens a reply with its station filled in. A Send draft survives APRS screen changes until reboot.",
                    "SENT means a packet was handed to the radio. ACK or REJ appears only after that reply is heard from the recipient. The six most recent messages and their reply state survive power cycles when mailbox storage is available.",
                    "Use APRS Settings in Toolbox to arm the schedule or change the mode, interval, symbol and mute.",
                    "Beacon Status shows the configured APRS VFO and the number of packets submitted to the modem.",
                ],
                notes=["Automatic beacons need a fresh GPS fix and send from the normal channel screen.",
                       "Persistent messages need the matching firmware guard and unclaimed sectors at 0x3FA000–0x3FBFFF. The radio reports when storage is unavailable."],
            )
            if feature_presets:
                app["notes"].append("For packet clients, use Bluetooth LE KISS or select USB KISS in Radio Tools. Turn USB KISS off to resume USB programming.")
        if app["id"] == "sat_pass" and "ROBOT 36" in built:
            app["notes"] = [*app["notes"], "With Robot 36 installed, press 5 on the ISS-TV Track screen to decode on the radio."]
        apps.append(app)
    apps.append({
        "id": "about", "name": "ABOUT", "title": "About", "version": about_versions.get(version, "1.1"),
        "category": "Setup", "description": "Show the installed firmware version and build options.",
    })
    if "ROBOT 36" in built:
        apps.append({
            "id": "robot_36", "name": "ROBOT 36", "title": "Robot 36",
            "version": "0.2" if feature_presets else "0.1", "category": "Radio",
            "description": "Decode received Robot 36 SSTV images on the radio's display.",
            "controls": [
                "Tune the FM downlink, open Robot 36 and press Menu to receive.",
                "For ISS Doppler correction, select ISS-TV in SAT PASS and press 5 on its Track screen.",
                *(["Press 2 from the Robot 36 setup screen to view saved images. Back stops reception and saves decoded rows."] if feature_presets else []),
            ],
            "notes": ["Requires firmware with Robot 36 audio capture support."],
        })
    return {"profile": "smartbeacon", "menu": menu, "apps": apps}


def catalog_modules(bundle_path: Path, data: bytes) -> dict:
    """Read the radio starter bundle and its manifest's optional downloads."""
    built = {module["name"]: module for module in build.parse_bundle(data)}
    manifest_path = bundle_path.with_name("h9_toolbox_modules-manifest.json")
    if not manifest_path.is_file():
        return built
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    extras = manifest.get("catalog_modules", [])
    if extras and manifest["bundle"]["sha256"] != sha256(data).hexdigest():
        raise SystemExit("The optional app downloads do not match this starter bundle.")
    for item in extras:
        filename = item["file"]
        if Path(filename).name != filename or not filename.endswith(".h9mod"):
            raise SystemExit(f"Invalid optional app filename {filename!r}")
        extra = (bundle_path.parent / "modules" / filename).read_bytes()
        if sha256(extra).hexdigest() != item["sha256"]:
            raise SystemExit(f"Optional module {filename} does not match its manifest checksum.")
        modules = build.parse_bundle(extra)
        if len(modules) != 1 or modules[0]["name"] in built:
            raise SystemExit(f"Optional module {filename} is not a unique single-module download.")
        built[modules[0]["name"]] = modules[0]
    return built


def publish(bundle_path: Path = BUNDLE, out: Path = OUT, *, smartbeacon: bool = False,
            firmware_version: str | None = None) -> dict:
    meta = json.loads(SOURCE.read_text(encoding="utf-8"))
    data = bundle_path.read_bytes()
    built = catalog_modules(bundle_path, data)
    if smartbeacon:
        meta = smartbeacon_catalog(meta, bundle_path, data, built, firmware_version)
    out.mkdir(parents=True, exist_ok=True)

    apps = []
    for item in meta["apps"]:
        app = dict(item)
        if app.pop("optional", False) and app["name"] not in built:
            continue
        if app["id"] == "aprs" and "TRACKER" in built:
            app["version"] = "1.1.1"
            app["controls"] = [
                *app["controls"],
                "With Tracker installed, press 6 (NAV) in Station Info or Map to open Tracker's Radar for the selected station with a known position. Press Back from Radar to reach the Tracker menu, then Back to return to APRS.",
            ]
        if app["id"] == "tracker" and "TRACKSVR" in built:
            app["version"] = "1.1.1"
            app["controls"] = [*app["controls"], "Open Tracker Saver from the Tracker menu to save or recall positions."]
        apps.append(app)

    def entry(item: dict) -> dict:
        names = item.get("modules", [item["name"]])
        if names[0] != item["name"]:
            raise SystemExit(f"{item['id']}: the main module must come first in `modules`")
        missing = [n for n in names if n not in built]
        if missing:
            raise SystemExit(f"{missing} in catalog.json but not in {bundle_path.name}; run build.py")
        mods = [built[n] for n in names]
        data = build.bundle(mods)
        for shot in item.get("screenshots", []):          # made by make_screenshots.py
            if not (out / shot["file"]).is_file():
                raise SystemExit(f"{item['id']}: screenshot {shot['file']} is missing; run make_screenshots.py")
        file = f"{item['id']}.h9mod"
        (out / file).write_bytes(data)
        parts = [{"name": m["name"], "bytes": len(m["body"]), "ram": len(m["body"]) + m["bss"],
                  "crc16": f"{build.crc16(m['body']):04x}"} for m in mods]
        return {**item, "modules": parts, "file": file, "bytes": sum(p["bytes"] for p in parts),
                "ram": max(p["ram"] for p in parts), "crc16": parts[0]["crc16"], "sha256": sha256(data).hexdigest()}

    catalog = {"format": 1, "menu": entry(meta["menu"]), "apps": [entry(app) for app in apps]}
    if smartbeacon:
        catalog["profile"] = meta["profile"]
    ids = [catalog["menu"]["id"], *(a["id"] for a in catalog["apps"])]
    names = [p["name"] for a in catalog["apps"] for p in a["modules"]]
    if len(set(ids)) != len(ids) or len(set(names)) != len(names):
        raise SystemExit("catalog ids and module names must be unique")
    for stale in out.glob("*.h9mod"):
        if stale.name not in {f"{i}.h9mod" for i in ids}:
            stale.unlink()
    license_files = {app["credits"]["licenseFile"] for app in apps if "credits" in app}
    for filename in license_files:
        (out / filename).write_bytes(SOURCE.with_name(filename).read_bytes())
    (out / "catalog.json").write_text(json.dumps(catalog, indent=1) + "\n", encoding="utf-8")
    # The satellites SAT PASS can track: the App Manager's settings list and the data it builds from them.
    (out / "satellites.json").write_bytes((ROOT / "modules" / "satpass" / "satellites.json").read_bytes())
    return catalog


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundle", type=Path, default=BUNDLE)
    parser.add_argument("--smartbeacon", action="store_true", help="Publish the matching API 5 bench catalog")
    parser.add_argument("--firmware-version", help="Version after combining the verified main build with the modem updater")
    parser.add_argument("--output", type=Path, help="Override the catalog output directory")
    args = parser.parse_args()
    out = args.output or (OUT / "smartbeacon" if args.smartbeacon else OUT)
    c = publish(args.bundle, out, smartbeacon=args.smartbeacon, firmware_version=args.firmware_version)
    print(json.dumps({"menu": c["menu"]["file"], "apps": [a["file"] for a in c["apps"]]}, indent=1))
