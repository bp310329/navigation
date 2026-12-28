#!/bin/sh
# Builds the offline map: vector tiles for the area of an OSM extract (OpenMapTiles
# schema, the same as OpenFreeMap), plus the style, fonts and icons, all stored
# locally. The app loads the style from ~/dev/map-data/style/bright.json.
#
#   scripts/build-offline-map.sh <extract.osm.pbf> [data-dir]   # everything
#   scripts/build-offline-map.sh --style-only [data-dir]        # style only
#
# Needs about 2.5x the extract size in free disk space while building, and
# downloads ~1 GB of coastline and Natural Earth data on the first run.
set -eu

PLANETILER_VERSION=0.12.0
JAVA_VERSION=25
OFM=https://tiles.openfreemap.org

if [ "${1:-}" = "--style-only" ]; then
    EXTRACT=""
else
    EXTRACT=$(realpath "${1:?usage: $0 <extract.osm.pbf> [data-dir]}")
fi
DATA=$(realpath -m "${2:-$HOME/dev/map-data}")
mkdir -p "$DATA/tools" "$DATA/style/sprites" "$DATA/style/fonts"
cd "$DATA"

tools() {
    # A Java runtime of its own, so nothing has to be installed system-wide
    if [ ! -x tools/jre/bin/java ]; then
        arch=$(uname -m); [ "$arch" = x86_64 ] && arch=x64
        info=$(curl -sfL "https://api.adoptium.net/v3/assets/latest/$JAVA_VERSION/hotspot?architecture=$arch&image_type=jre&os=linux")
        link=$(printf %s "$info" | python3 -I -c "import json,sys;print(json.load(sys.stdin)[0]['binary']['package']['link'])")
        sum=$(printf %s "$info" | python3 -I -c "import json,sys;print(json.load(sys.stdin)[0]['binary']['package']['checksum'])")
        curl -sfL -o tools/jre.tar.gz "$link"
        echo "$sum  tools/jre.tar.gz" | sha256sum -c -
        rm -rf tools/jre && mkdir tools/jre
        tar -xzf tools/jre.tar.gz -C tools/jre --strip-components=1 && rm tools/jre.tar.gz
    fi
    if [ ! -f tools/planetiler.jar ]; then
        curl -sfL -o tools/planetiler.jar \
            "https://github.com/onthegomap/planetiler/releases/download/v$PLANETILER_VERSION/planetiler.jar"
    fi
}

tiles() {
    # Built into a temporary file, so a failed run never replaces working tiles
    mkdir -p tmp
    nice -n 10 tools/jre/bin/java -Xmx1200m -jar tools/planetiler.jar \
        --osm-path="$EXTRACT" --download --download-dir="$DATA/sources" \
        --output="$DATA/map.mbtiles.new" --tmpdir="$DATA/tmp" \
        --storage=mmap --nodemap-type=sparsearray --nodemap-storage=mmap --force
    mv map.mbtiles.new map.mbtiles
    rm -rf tmp
}

assets() {
    for f in ofm.json ofm.png ofm@2x.json ofm@2x.png; do
        [ -s "style/sprites/$f" ] || curl -sfL -o "style/sprites/$f" "$OFM/sprites/ofm_f384/$f"
    done
    for stack in "Noto Sans Regular" "Noto Sans Bold" "Noto Sans Italic"; do
        mkdir -p "style/fonts/$stack"
        start=0
        while [ $start -le 65280 ]; do
            range="$start-$((start + 255))"
            file="style/fonts/$stack/$range.pbf"
            [ -s "$file" ] || curl -sfL -o "$file" \
                "$OFM/fonts/$(printf %s "$stack" | sed 's/ /%20/g')/$range.pbf"
            start=$((start + 256))
        done
    done
}

style() {
    curl -sfL -o style/bright.online.json "$OFM/styles/bright"
    python3 -I - "$DATA" <<'PY'
import json, sys
data = sys.argv[1]
s = json.load(open(f"{data}/style/bright.online.json"))
s["sources"] = {"openmaptiles": {"type": "vector", "url": f"mbtiles://{data}/map.mbtiles"}}
s["glyphs"] = f"file://{data}/style/fonts/{{fontstack}}/{{range}}.pbf"
s["sprite"] = f"file://{data}/style/sprites/ofm"
used = {l.get("source") for l in s["layers"]} - {None}
assert used <= set(s["sources"]), f"layers use missing sources: {used}"
json.dump(s, open(f"{data}/style/bright.json", "w"), ensure_ascii=False)
PY
    echo "Style: $DATA/style/bright.json"
}

if [ -n "$EXTRACT" ]; then
    tools
    tiles
    assets
fi
style
