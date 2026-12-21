#!/usr/bin/env bash
# Builds a release's files into release/<tag>/:
#   GrokBot-Glucose-<tag>-full.bin  bootloader, partition table, boot_app0 and app, written at 0x0 (erases settings)
#   GrokBot-Glucose-<tag>-app.bin   the app alone, written at 0x10000 (keeps settings)
#   SHA256SUMS.txt
# and the update feed into release/<tag>/site/, which the workflow deploys to GitHub Pages: firmware/latest.json and
# firmware/GrokBot-Glucose-<tag>-app.bin, read by the display's update page and its automatic updates.
# The tag must match GROKBOT_VERSION in platformio.ini (v0.1.0 for "0.1.0").
#
#   tools/make-release.sh v0.1.0                                          # with pio on the PATH (CI)
#   PIO="$HOME/.local/bin/uvx --from platformio pio" tools/make-release.sh v0.1.0
#
# GitHub Actions runs this when a v* tag is pushed and publishes the files (.github/workflows/firmware.yml).
set -euo pipefail

tag=${1:?usage: tools/make-release.sh v0.1.0}
cd "$(dirname "$0")/.."
read -r -a pio <<<"${PIO:-pio}"

version=$(sed -n 's/.*-DGROKBOT_VERSION=\\"\([^\\]*\)\\".*/\1/p' platformio.ini)
if [ "v$version" != "$tag" ]; then
    echo "The tag $tag doesn't match GROKBOT_VERSION $version in platformio.ini" >&2
    exit 1
fi

"${pio[@]}" run -e fnk0104n
build=.pio/build/fnk0104n
boot_app0="$HOME/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
out=release/$tag
name=GrokBot-Glucose-$tag
rm -rf "$out"
mkdir -p "$out"

# The offsets and flash settings PlatformIO's upload uses for this board (qio flash is written as dio, 80 MHz).
"${pio[@]}" pkg exec -p tool-esptoolpy -- esptool.py --chip esp32s3 merge_bin -o "$out/$name-full.bin" \
    --flash_mode dio --flash_freq 80m --flash_size 16MB \
    0x0 "$build/bootloader.bin" 0x8000 "$build/partitions.bin" 0xe000 "$boot_app0" 0x10000 "$build/firmware.bin"
cp "$build/firmware.bin" "$out/$name-app.bin"
strings -a "$out/$name-app.bin" | grep -q 'GROKBOT-GLUCOSE-FIRMWARE-ID:' ||
    { echo "The firmware lacks its ID text: the update page would refuse it" >&2; exit 1; }
(cd "$out" && shasum -a 256 ./*.bin | sed 's# \./# #' >SHA256SUMS.txt)

# The update feed, with the newest release only.
site=$out/site
mkdir -p "$site/firmware"
cp "$out/$name-app.bin" "$site/firmware/"
python3 - "$version" "$site" "$name-app.bin" <<'PY'
import hashlib, json, pathlib, sys
version, site, name = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3]
data = (site / "firmware" / name).read_bytes()
latest = {"version": version,
          "esp32s3": {"file": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}}
(site / "firmware" / "latest.json").write_text(json.dumps(latest, indent=2) + "\n")
repo = "https://github.com/vortecguy/Grok-bot-gluroo-display-ESP32"
(site / "index.html").write_text(
    f'<!doctype html><meta charset="utf-8"><title>Grok Bot Glucose</title>'
    f'<meta http-equiv="refresh" content="0; url={repo}"><a href="{repo}">Grok Bot Glucose on GitHub</a>\n')
PY
ls -l "$out" "$site/firmware"
