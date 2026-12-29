#!/bin/bash
# Makes the GitHub release of the version in package.json, with dist/prong.html, unless that version is out already.
# GitHub runs this after the tests of a push to main (workflows/tests.yml).
# .github/release.sh --notes    only shows what the release would say
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(node -p 'require("./package.json").version')
news=$(awk -v title="## $version" '$0 == title { on = 1; next } /^## / { on = 0 } on' CHANGELOG.md | sed '/./,$!d')
if [ -z "$news" ]; then
  echo "CHANGELOG.md doesn't say what is new in $version."
  exit 1
fi

notes="A Nintendo 64 emulator in one HTML file, for phones and computers.

**Phone, tablet or computer:** play at https://powerbeef.github.io/Prong/
**Computer, from a file:** download \`prong.html\` below and open it

## New in $version

$news

## Good to know

Needs Safari 26 or later, or a current Chrome. One small game, Bumper Stars, is built in. Add your own cartridge files; they stay on your device. No commercial games are included. To play online together, everyone needs the same version."

if [ "${1:-}" = --notes ]; then
  echo "$notes"
  exit
fi
if gh api "repos/$GITHUB_REPOSITORY/releases/tags/v$version" --silent 2>/dev/null; then
  echo "Version $version is out already. For a new release, raise the version in package.json."
  exit
fi
gh release create "v$version" dist/prong.html --target "$GITHUB_SHA" --title "Prong $version" --notes "$notes"
echo "Released version $version." | tee -a "$GITHUB_STEP_SUMMARY"
