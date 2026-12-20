#!/bin/bash
# Lisztmachine on a new Mac (Apple silicon), in one command (Kerem, 2026-11-14: "install this with a command to another
# computer"):
#
#   curl -fsSL https://raw.githubusercontent.com/KeremAltaylar/Lisztmachine/master/tools/setup-mac.sh | bash
#
# It installs what building needs (Xcode's command line tools, CMake), gets the code into ~/Lisztmachine (a version:
# LISZT_VERSION=v0.12.0 before bash), installs every instrument the songs use and the visuals' media
# (tools/install-mac.sh: asks for the Mac's password once), builds the app and puts "Start Lisztmachine" on the Desktop.
# Safe to run again: it updates and keeps what is there.

say() { printf '\n==== %s\n' "$*"; }
die() { printf '\n!! %s\n' "$*"; exit 1; }
DIR="$HOME/Lisztmachine"
REPO_URL=https://github.com/KeremAltaylar/Lisztmachine.git

[ "$(uname -s)" = Darwin ] || die "This is for a Mac."
[ "$(uname -m)" = arm64 ] || echo "Note: built for Apple silicon (M1 and later); this Mac is $(uname -m)."

say "1/6 Xcode command line tools (the compiler)"
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install 2>/dev/null
  die "A window asks to install the command line tools: click Install, wait for it to finish, then run this command again."
fi
echo "   ready: $(xcode-select -p)"

say "2/6 CMake (the build tool)"
export PATH="$(python3 -m site --user-base)/bin:$PATH"
if ! command -v cmake >/dev/null; then python3 -m pip install --user --quiet cmake || die "Could not install CMake."; fi
cmake --version | head -1 | sed 's/^/   /'
# the same PATH in new Terminal windows, for rebuilding later
grep -q 'site --user-base' "$HOME/.zprofile" 2>/dev/null || echo 'export PATH="$(python3 -m site --user-base)/bin:$PATH"' >> "$HOME/.zprofile"

say "3/6 The code (into $DIR)"
if [ -d "$DIR/.git" ]; then
  # a file changed here (by hand or by a tool) used to stop the update silently (Kerem ran old code, 2026-11-18): it is
  # put aside with git stash (git stash list shows it) and the copy matches GitHub's
  git -C "$DIR" fetch --tags --quiet || die "Could not reach GitHub."
  if [ -n "$(git -C "$DIR" status --porcelain --untracked-files=no)" ]; then
    git -C "$DIR" stash --quiet && echo "   local changes put aside (git -C ~/Lisztmachine stash list)"
  fi
  git -C "$DIR" checkout --quiet master 2>/dev/null
  git -C "$DIR" merge --quiet --ff-only origin/master || die "Could not update the code: send this to Claude."
else git clone --quiet "$REPO_URL" "$DIR" || die "Could not download the code."; fi
if [ -n "$LISZT_VERSION" ]; then git -C "$DIR" checkout --quiet "$LISZT_VERSION" || die "No version $LISZT_VERSION."; fi
echo "   at $(git -C "$DIR" describe --tags --always)"

say "4/6 Instruments, synths, Surge XT and the visuals' media (asks for your password once)"
bash "$DIR/tools/install-mac.sh" || die "The instrument install stopped: send its output to Claude."

say "5/6 Building the app (10-20 minutes the first time)"
cmake -S "$DIR" -B "$DIR/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 >/dev/null || die "Could not prepare the build."
# a failed build used to leave the old app in place and the launcher opened it (2026-11-18): the build's own result counts
cmake --build "$DIR/build" --target Lisztmachine --parallel 8 > "$DIR/build/last-build.log" 2>&1
OK=$?
grep -E " error |error:|Built target Lisztmachine" "$DIR/build/last-build.log" | tail -5
[ $OK -eq 0 ] && [ -d "$DIR/build/Lisztmachine_artefacts/Release/Lisztmachine.app" ] || die "The build failed: send the lines above (or ~/Lisztmachine/build/last-build.log) to Claude."
# each build is a new ad-hoc signature, and macOS then silently hands the app silence for its inputs (both at -120 dB,
# 2026-11-15): the old answer is forgotten so the app asks again ("Allow") when it opens
tccutil reset Microphone com.keremaltaylar.lisztmachine >/dev/null 2>&1 || true

say "6/6 A launcher on the Desktop"
L="$HOME/Desktop/Start Lisztmachine.command"
# over SSH macOS refuses the Desktop (privacy): keep the launcher that is there (it only points at $DIR)
if { printf '#!/bin/bash\nexec bash "%s/Start Lisztmachine.command"\n' "$DIR" > "$L" && chmod +x "$L"; } 2>/dev/null; then echo "   $L"
else echo "   (Desktop not writable from here: the launcher already there is kept)"; fi

say "Done. Double-click \"Start Lisztmachine\" on the Desktop: the app opens, and the visuals in Chrome (install Chrome if this Mac has none)."
