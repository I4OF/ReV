#!/usr/bin/env bash
# Resize/compress the custom generated illustration for Android. No creative edits.
set -euo pipefail
root_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
source_png="${1:-$root_dir/tools/android/artwork/los-santos-source.png}"
resource_dir="$root_dir/tools/android/app/res/drawable-nodpi"
command -v magick >/dev/null || { printf '%s\n' 'ImageMagick 7 (magick) is required.' >&2; exit 2; }
[[ -f "$source_png" ]] || { printf 'Source illustration is missing: %s\n' "$source_png" >&2; exit 2; }
mkdir -p "$resource_dir"
magick "$source_png" -resize '1600x1600>' -quality 88 -define webp:method=6 \
    "$resource_dir/los_santos_backdrop.webp"
printf '%s\n' 'Generated compressed Android backdrop (maximum dimension 1600 pixels).'
