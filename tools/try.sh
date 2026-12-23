# Builds and, when that works, runs a scripted capture with the user's settings put back after it.
# usage: bash tools/try.sh <name> <seconds,...> <script in analysis> [extra settings line]   (NOBUILD=1 skips the build)
cd "$(dirname "$0")/.."
if [ -z "$NOBUILD" ]; then
  cmd //c 'tools\build.bat' > analysis/build.log 2>&1
  grep -E "error:|undefined symbol|BUILD (OK|FAILED)" analysis/build.log
  grep -q "BUILD OK" analysis/build.log || exit 1
fi
if tasklist | grep -qi mxunleashed; then echo 'the game is already running: left alone'; exit 1; fi
U=out/build/release/settings.toml
cp $U analysis/settings.user.toml   # the user's own, back when this ends, however it ends
trap 'cp analysis/settings.user.toml $U' EXIT
cp analysis/settings.test.toml $U   # a window, for the captures
echo 'pause_on_focus_loss = false' >> $U
printf "$4\n" | while read -r line; do   # each in place of the user's own
  [ -n "$line" ] && sed -i "/^${line%% *} *=/d" $U && echo "$line" >> $U
done
timeout 90 powershell -NoProfile -ExecutionPolicy Bypass -File tools/capture.ps1 -At "$2" -Name "$1" -Script "analysis/$3" $WINDOW 2>&1 | grep -v ": saved"
echo "-- settings after"; cat $U
grep -aE "video mode|crash|xception|TRACE" out/build/release/logs/mxunleashed.log | head
python tools/sheet.py "$1" 2 | tail -1
