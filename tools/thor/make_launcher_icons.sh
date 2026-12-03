#!/usr/bin/env bash
# Ordinary Android asset scaling/wrapping. The generated source artwork remains unchanged.
set -euo pipefail
root_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
source_png="${1:-$root_dir/tools/android/artwork/icon-source.png}"
res_dir="$root_dir/tools/android/app/res"
command -v magick >/dev/null || { printf '%s\n' 'ImageMagick 7 (magick) is required.' >&2; exit 2; }
[[ -f "$source_png" ]] || { printf 'Source icon is missing: %s\n' "$source_png" >&2; exit 2; }

for entry in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
    density="${entry%%:*}"
    pixels="${entry##*:}"
    mkdir -p "$res_dir/mipmap-$density"
    magick "$source_png" -resize "${pixels}x${pixels}" \
        "$res_dir/mipmap-$density/ic_launcher.png"
    cp "$res_dir/mipmap-$density/ic_launcher.png" "$res_dir/mipmap-$density/ic_launcher_round.png"
done
mkdir -p "$res_dir/drawable-nodpi" "$res_dir/mipmap-anydpi-v26" \
         "$res_dir/mipmap-anydpi-v33" "$res_dir/values"
# The opaque V occupies approximately 72% of its transparent source canvas.
# This scale/padding keeps its visible corners within the adaptive safe circle.
magick "$source_png" -resize 280x280 -background none -gravity center -extent 432x432 \
    "$res_dir/drawable-nodpi/ic_launcher_foreground.png"
magick "$res_dir/drawable-nodpi/ic_launcher_foreground.png" -channel RGB -evaluate set 100% +channel \
    "$res_dir/drawable-nodpi/ic_launcher_monochrome.png"
cat > "$res_dir/values/launcher_icon.xml" <<'EOF'
<?xml version="1.0" encoding="utf-8"?>
<resources>
    <color name="ic_launcher_background">#101315</color>
</resources>
EOF
for name in ic_launcher ic_launcher_round; do
    cat > "$res_dir/mipmap-anydpi-v26/$name.xml" <<'EOF'
<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@color/ic_launcher_background" />
    <foreground android:drawable="@drawable/ic_launcher_foreground" />
</adaptive-icon>
EOF
    cat > "$res_dir/mipmap-anydpi-v33/$name.xml" <<'EOF'
<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@color/ic_launcher_background" />
    <foreground android:drawable="@drawable/ic_launcher_foreground" />
    <monochrome android:drawable="@drawable/ic_launcher_monochrome" />
</adaptive-icon>
EOF
done
printf '%s\n' 'Generated legacy, adaptive and Android 13 themed launcher icon resources.'
