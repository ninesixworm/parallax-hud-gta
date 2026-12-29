#!/usr/bin/env bash
# Run in the fork clone after merging and committing changes.
set -euo pipefail
repo='ninesixworm/parallax-hud-gta'
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }
cd "$(dirname "$0")"
[[ "$(git rev-parse --show-toplevel 2>/dev/null)" == "$(pwd -P)" ]] || die 'Expected fork repository root.'
origin="$(git config --get remote.origin.url)"
case "$origin" in
  https://github.com/"$repo"|https://github.com/"$repo".git|git@github.com:"$repo"|git@github.com:"$repo".git|ssh://git@github.com/"$repo"|ssh://git@github.com/"$repo".git) ;;
  *) die "Refusing to push to non-fork origin: $origin";;
esac
# Verify pushurl too, since git allows a different push destination.
pushurl="$(git config --get remote.origin.pushurl || true)"
[[ -z "$pushurl" || "$pushurl" == "$origin" ]] || die 'Origin push URL differs from its checked fetch URL.'
branch="$(git branch --show-current)"
case "$branch" in main|ginput-salf) ;; *) die "Use main or ginput-salf, not $branch";; esac
[[ -z "$(git status --porcelain --untracked-files=no)" ]] || die 'Commit or resolve tracked changes before building.'
[[ ! -e "$(git rev-parse --git-path MERGE_HEAD)" ]] || die 'A merge is still in progress.'
gh auth status --hostname github.com >/dev/null 2>&1 || die 'Sign into GitHub CLI first.'
if [[ "${1:-}" == --rebuild ]]; then
    git commit --allow-empty -m 'Trigger Windows build on fork'
elif [[ $# -ne 0 ]]; then
    die 'Usage: bash build-on-github.sh [--rebuild]'
fi
git push --set-upstream origin "$branch"
head="$(git rev-parse HEAD)"
printf 'Looking for fork build of %s (%s)\n' "$head" "$branch"
run=''
for i in {1..60}; do
    run="$(gh run list --repo "$repo" --branch "$branch" --commit "$head" --json databaseId,workflowName --jq '[.[] | select(.workflowName == "GInput Performance Build")][0].databaseId // empty' 2>/dev/null || true)"
    [[ -n "$run" ]] && break
    sleep 5
done
[[ -n "$run" ]] || die "No build found. Enable Actions at https://github.com/$repo/actions and run bash build-on-github.sh --rebuild."
gh run watch "$run" --repo "$repo" --exit-status || die "Build failed: https://github.com/$repo/actions/runs/$run"
out="build-output/$branch-$run"
mkdir -p "$out"
shopt -s nullglob
zips=("$out"/ParallaxHUD_GInput_Performance_v*.zip)
if [[ ${#zips[@]} -eq 0 ]]; then
    gh run download "$run" --repo "$repo" --name ParallaxHUD-GInput-Performance --dir "$out"
    zips=("$out"/ParallaxHUD_GInput_Performance_v*.zip)
fi
[[ ${#zips[@]} -eq 1 && -s "${zips[0]}" ]] || die "Expected one nonempty installation ZIP in $out"
if command -v unzip >/dev/null; then unzip -tq "${zips[0]}"; fi
printf '\nReady to install: %s/%s\n' "$PWD" "${zips[0]}"
printf 'Close GTA, back up the ASI and extract the ZIP over the old mod. Preserve map-scene.bin and settings.json.\n'
