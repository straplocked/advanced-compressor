#!/usr/bin/env bash
# Captures the documentation images in docs/images.
#
# Runs the real editor + processor (tests/DocShotHost.cpp, target
# AdvancedCompressorDocShotHost) on a private Xvfb display, feeds it a
# synthetic drum loop over pink noise, drives the mouse with xdotool and grabs
# the screen with ImageMagick `import` (stills) and ffmpeg x11grab (GIFs).
#
# Usage: tools/capture_screenshots.sh [build-dir] [out-dir]
# Needs: a build with -DADVANCED_COMPRESSOR_BUILD_TESTS=ON (then
#        `cmake --build <build-dir> --target AdvancedCompressorDocShotHost`),
#        Xvfb, xdotool, ImageMagick and ffmpeg.
set -euo pipefail
cd "$(dirname "$0")/.."
host="${1:-build}/tests/AdvancedCompressorDocShotHost"
out="${2:-docs/images}"
[ -x "$host" ] || { echo "missing $host (build target AdvancedCompressorDocShotHost)"; exit 1; }
mkdir -p "$out"
work="$(mktemp -d)"
W=960 H=620

export DISPLAY=:$((90 + RANDOM % 100)) HOME="$work" DOC_SHOT_SECONDS=120
export DOC_SHOT_APPLY="$work/apply.scene"
Xvfb "$DISPLAY" -screen 0 ${W}x${H}x24 -nolisten tcp >/dev/null 2>&1 &
xvfb_pid=$!
host_pid=
trap 'kill $host_pid $xvfb_pid 2>/dev/null || true; rm -rf "$work"' EXIT
sleep 1

park() { xdotool mousemove $((W - 1)) 45; }
start() { "$host" "$1" >/dev/null 2>&1 & host_pid=$!; sleep 4; }
stop() { kill $host_pid; wait $host_pid 2>/dev/null || true; host_pid=; }
apply() { cat > "$work/apply.tmp"; mv "$work/apply.tmp" "$DOC_SHOT_APPLY"; sleep 0.6; }
shot() { park; sleep "${2:-1.5}"; import -window root "$out/$1.png"; echo "  $out/$1.png"; }
record() {
    rec_name=$1
    ffmpeg -loglevel error -y -f x11grab -framerate 12 -video_size ${W}x${H} -t "$2" -i "$DISPLAY" \
        -c:v libx264rgb -crf 0 -preset ultrafast "$work/$1.mkv" &
    rec_pid=$!
    sleep 0.3
}
endrec() {
    wait $rec_pid
    ffmpeg -loglevel error -y -i "$work/$rec_name.mkv" \
        -vf "fps=12,scale=800:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=96:stats_mode=diff[p];[b][p]paletteuse=dither=none:diff_mode=rectangle" \
        "$out/$rec_name.gif"
    echo "  $out/$rec_name.gif ($(du -h "$out/$rec_name.gif" | cut -f1))"
}
glide() { for i in $(seq 1 "$5"); do xdotool mousemove $(( $1 + ($3 - $1) * i / $5 )) $(( $2 + ($4 - $2) * i / $5 )); sleep 0.05; done; }

# Tab buttons sit in the middle of the window, at the top of the bottom panel
tab() { xdotool mousemove $(( W / 2 - 80 + 80 * $1 )) "$2" click 1; park; sleep 1; }
BASIC_Y=434             # tab bar with the low panel
SIDECHAIN_Y=304         # and with the high one

cat > "$work/main.scene" <<'S'
threshold=-28
ratio=4
attack=5
release=80
char_mode=1
char_drive=6
dry_gain=-14
sc_lc_on=1
sc_lc_freq=90
sc_lc_slope=2
sc_band_freq=700
sc_band_gain=-5
sc_band2_freq=3200
sc_band2_gain=6
sc_band2_q=1.6
sc_hc_on=1
sc_hc_freq=12000
S

echo "capturing:"
start "$work/main.scene"
shot plugin-screenshot 2
tab 1 $BASIC_Y;     shot advanced-tab
tab 2 $BASIC_Y;     shot sidechain-tab

# Moving a band while the compressor works
record sidechain-eq 6
sleep 0.5
dot_x=600 dot_y=472
xdotool mousemove $dot_x $dot_y; sleep 0.4; xdotool mousedown 1
glide $dot_x $dot_y $((dot_x - 130)) $((dot_y - 60)) 25; sleep 0.4
glide $((dot_x - 130)) $((dot_y - 60)) $((dot_x + 60)) $((dot_y + 40)) 30; sleep 0.4
glide $((dot_x + 60)) $((dot_y + 40)) $dot_x $dot_y 20; xdotool mouseup 1; park
endrec

# Two bands at once, then a typed frequency
record sidechain-eq-bands 9
sleep 0.4
xdotool mousemove 540 370; sleep 0.3; xdotool mousedown 1
glide 540 370 790 500 20; sleep 0.3; xdotool mouseup 1; sleep 0.3
xdotool mousemove $dot_x $dot_y; sleep 0.3; xdotool mousedown 1
glide $dot_x $dot_y $((dot_x - 70)) $((dot_y - 35)) 20; sleep 0.3; xdotool mouseup 1; sleep 0.5
xdotool click --repeat 2 --delay 80 1; sleep 0.6
xdotool type --delay 120 "1.2k"; sleep 0.4; xdotool key Tab; sleep 0.6; xdotool key Return; park
endrec

# The curve of the Bus style bends further with True Ratio
tab 0 $SIDECHAIN_Y
apply <<'S'
comp_style=5
ratio=10
S
sleep 2
record true-ratio 6
sleep 1.5; xdotool mousemove 394 562 click 1; park; sleep 2.5; xdotool mousemove 394 562 click 1; park
endrec
apply <<'S'
comp_style=0
ratio=4
S
tab 2 $BASIC_Y

# Pulses in the tempo of the song
apply <<'S'
host_sync=1
sync_div=3
threshold=-34
ratio=10
attack=2
release=60
S
record host-sync 5
endrec
shot host-sync
stop

echo "compact_mode=1" >> "$work/main.scene"
start "$work/main.scene"
xdotool mousemove 5 $((H - 5)); sleep 2         # below the small window
import -window root "$out/compact-mode.png"
convert "$out/compact-mode.png" -crop ${W}x270+0+0 +repage "$out/compact-mode.png"

# On a display and with a setting of its own
libs/pfs-core/tools/capture_text_size.sh "$host" "$work/main.scene" "$out/text-size.png" $W $H 932 18

echo "done"
