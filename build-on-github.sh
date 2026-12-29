#!/usr/bin/env bash
# Run on Linux. By running this script you choose to upload THIS open-source mod source
# to a new private GitHub repository in your own account and trigger the Win32 build.
set -euo pipefail
cd "$(dirname "$0")"
command -v gh >/dev/null || { echo 'Install GitHub CLI first: sudo apt install gh'; exit 1; }
command -v git >/dev/null || { echo 'Install git first: sudo apt install git'; exit 1; }
gh auth status >/dev/null 2>&1 || gh auth login --hostname github.com --git-protocol https --web --scopes workflow
if [[ -d .git ]]; then
  echo 'This script intentionally requires a freshly extracted source archive, with no .git directory.'
  exit 1
fi
printf 'Create a new PRIVATE GitHub repo for this source and run the Windows build? [y/N] '
read -r answer
[[ "$answer" =~ ^[Yy]$ ]] || exit 0
repo="parallax-hud-ginput-$(date +%Y%m%d-%H%M%S)"
# Existing OAuth tokens may need the workflow scope to push the included workflow.
if ! gh auth status --hostname github.com 2>&1 | grep -q "'workflow'"; then
  gh auth refresh --hostname github.com --scopes workflow
fi
gh auth setup-git
git init -b main
git add .
git -c user.name='ParallaxHUD Build' -c user.email='build@localhost' commit -m 'Build controller and map performance beta'
gh repo create "$repo" --private --source=. --remote=origin --push
remote="$(gh repo view --json nameWithOwner --jq .nameWithOwner)"
echo "Build repository: https://github.com/$remote/actions"
head="$(git rev-parse HEAD)"
for i in {1..60}; do
  run="$(gh run list --repo "$remote" --workflow ginput-build.yml --commit "$head" --json databaseId --jq '.[0].databaseId // empty' 2>/dev/null || true)"
  if [[ -n "$run" ]]; then break; fi
  sleep 5
done
if [[ -z "${run:-}" ]]; then
  echo 'Build not discovered yet; open the Actions link above and run GInput Performance Build manually.'
  exit 1
fi
gh run watch "$run" --repo "$remote" --exit-status
mkdir -p build-output
gh run download "$run" --repo "$remote" --name ParallaxHUD-GInput-Performance --dir build-output
echo 'Installable archive:'
ls -lh build-output/*.zip
