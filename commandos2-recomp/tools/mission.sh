#!/bin/bash
# A hidden test in Training Camp 1: mission.sh NAME SECONDS "line" "line" ... (the lines of drive.sh).
# Goes past the movies, picks the first player, starts the mission and skips its briefing (about 32 s),
# then runs the lines. Coordinates are for 640x480. GAME=folder: another copy of the game, so that several
# can run at once. All pictures together: work/t/NAME.sheet.png.
cd "$(dirname "$0")/.."; N=$1; S=$2; shift 2
export COMM2_ARGS="${GAME:+--game $GAME} $COMM2_ARGS"
bash tools/drive.sh $N $S "wait 6000" "key 0x1B" "wait 2000" "key 0x1B" "wait 2000" "key 0x1B" "wait 3000" \
  "click 319 194" "wait 2000" "click 220 117" "wait 500" "click 308 465" "wait 3000" \
  "click 120 103" "wait 400" "click 318 463" "wait 5000" "key 0x1B" "wait 3500" "$@" "quit"
python - "$N" <<'P'
import glob, sys
from PIL import Image
f = sorted(glob.glob(f'work/t/{sys.argv[1]}-*.png'))
if f:
    o = Image.new('RGB', (1920, 480 * ((len(f) + 2) // 3)), (90, 90, 90))
    for i, p in enumerate(f): o.paste(Image.open(p).convert('RGB').resize((640, 480)), (i % 3 * 640, i // 3 * 480))
    o.save(f'work/t/{sys.argv[1]}.sheet.png')
P
