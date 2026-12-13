#!/usr/bin/env bash
# install.sh <tool> <line or exact version>
# Installs the release tools.tsv pins for this runner's platform, refused unless its archive hashes to the committed
# sha256, and prints the directory holding the tool's commands.
set -euo pipefail

fail() {
  echo "::error::$1" >&2
  exit 1
}

[ $# -eq 2 ] || fail "usage: install.sh <tool> <line or exact version>"
tool=$1
requested=$2
table="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/tools.tsv"

case "${RUNNER_OS:-}-${RUNNER_ARCH:-}" in
  Linux-X64) platform=linux-x64 ;;
  Linux-ARM64) platform=linux-arm64 ;;
  macOS-X64) platform=macos-x64 ;;
  macOS-ARM64) platform=macos-arm64 ;;
  Windows-X64) platform=windows-x64 ;;
  Windows-ARM64) platform=windows-arm64 ;;
  *) fail "no platform is known for runner OS '${RUNNER_OS:-}' on '${RUNNER_ARCH:-}'." ;;
esac

version=$(awk -v tool="$tool" -v line="$requested" '$1 == "line" && $2 "" == tool "" && $3 "" == line "" { print $4 }' "$table")
[ -n "$version" ] || version=$requested

rows=$(awk -v tool="$tool" -v version="$version" -v platform="$platform" \
  '$1 == "pin" && $2 "" == tool "" && $3 "" == version "" && ($4 "" == platform "" || $4 == "any")' "$table")
[ -n "$rows" ] || fail "$tool '$requested' has no pin for $platform in .github/pins/tools.tsv. Fix: name a line or version the table pins, or add its row with the vendor's sha256."
[ "$(printf '%s\n' "$rows" | wc -l)" -eq 1 ] || fail "$tool $version has more than one pin for $platform in .github/pins/tools.tsv."
read -r _ _ _ _ expected directory url <<< "$rows"

destination="$RUNNER_TEMP/tools/$tool-$version"
rm -rf "$destination"
mkdir -p "$destination"
archive="$destination/${url##*/}"

# curl's plain --retry skips statuses it does not class as transient, and GitHub's release CDN has answered 618.
status=$(curl --proto =https -sSfL --retry 5 --retry-all-errors --retry-max-time 300 -w '%{http_code}' -o "$archive" "$url") || true
[ "$status" = 200 ] || fail "downloading $url answered status ${status:-none} after retrying."

# From stdin: given a path holding a backslash, as RUNNER_TEMP does on Windows, sha256sum escapes its line with a leading \.
if command -v sha256sum > /dev/null; then
  actual=$(sha256sum < "$archive" | awk '{ print $1 }')
else
  actual=$(shasum -a 256 < "$archive" | awk '{ print $1 }')
fi
[ "$actual" = "$expected" ] || { rm -rf "$destination"; fail "${url##*/} hashes to $actual, and .github/pins/tools.tsv pins $expected."; }

cd "$destination"
case "$url" in
  *.tar.gz) tar -xzf "${archive##*/}"; rm -f "${archive##*/}" ;;
  *.zip)
    if [ "$platform" = windows-x64 ] || [ "$platform" = windows-arm64 ]; then
      7z x -y "${archive##*/}" > /dev/null
    else
      unzip -q "${archive##*/}"
    fi
    rm -f "${archive##*/}"
    ;;
  *.toml) ;;
  *) chmod +x "${archive##*/}" ;;
esac

[ -d "$destination/$directory" ] || fail "$tool $version unpacked without the directory $directory that .github/pins/tools.tsv names."
echo "$tool $version for $platform, sha256 $actual" >&2
echo "$destination/$directory"
