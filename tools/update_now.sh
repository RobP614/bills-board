#!/usr/bin/env bash
# Owner-only "update now" switch, local version of .github/workflows/update-now.yml (SPEC section 7).
# Sets or clears `now` in a channel manifest in the "channels" GitHub release. Needs gh (logged in with write access)
# and jq. Do not run it while a release workflow is writing the manifests (the Actions version waits for those).
#
#   tools/update_now.sh beta true      # dev board installs the current beta within a few minutes, even mid-game
#   tools/update_now.sh stable true    # same for MOM's board
#   tools/update_now.sh beta false     # back to nightly only
set -euo pipefail

usage() { echo "usage: $0 <beta|stable> <true|false> [owner/repo]" >&2; exit 2; }
[[ $# -ge 2 ]] || usage
CHANNEL="$1"
NOW="$2"
REPO="${3:-RobP614/bills-board}"
case "$CHANNEL" in beta|stable) ;; *) usage ;; esac
case "$NOW" in true|false) ;; *) usage ;; esac
command -v gh > /dev/null || { echo "gh not found" >&2; exit 1; }
command -v jq > /dev/null || { echo "jq not found" >&2; exit 1; }

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

gh release download channels --repo "$REPO" --pattern "$CHANNEL.json" --dir "$WORK" --clobber
echo "before: $(cat "$WORK/$CHANNEL.json")"
if ! jq -e '(.version|type=="string") and (.url|type=="string") and (.sha256|type=="string")' \
    "$WORK/$CHANNEL.json" > /dev/null; then
  echo "$CHANNEL.json is not a manifest; not touching it" >&2
  exit 1
fi
if [[ "$NOW" == "true" ]]; then
  jq -c '. + {now: true}' "$WORK/$CHANNEL.json" > "$WORK/new.json"
else
  jq -c 'del(.now)' "$WORK/$CHANNEL.json" > "$WORK/new.json"
fi
mv "$WORK/new.json" "$WORK/$CHANNEL.json"
echo "after:  $(cat "$WORK/$CHANNEL.json")"
gh release upload channels --repo "$REPO" "$WORK/$CHANNEL.json" --clobber
echo "done: boards on $CHANNEL see it within ~2 min (relay cache) + up to 6 min (their 5-min check)."
