#!/usr/bin/env bash
set -euo pipefail

fail() {
  echo "::error::$1" >&2
  exit 1
}

hashes_in() {
  grep -oE '(xz_)?hash = "[0-9a-f]{64}"' "$1" | sort
}

[ -f rust-toolchain.toml ] \
  || fail "no rust-toolchain.toml in $ROOT, so the runner image would choose the toolchain. Fix: commit one naming an exact release."
channel=$(sed -nE "s/^[[:space:]]*channel[[:space:]]*=[[:space:]]*[\"']([^\"']+)[\"'].*/\\1/p" rust-toolchain.toml | head -n 1)
[[ "$channel" =~ ^[0-9]+\.[0-9]+\.[0-9]+$|^(nightly|beta)-[0-9]{4}-[0-9]{2}-[0-9]{2}$ ]] \
  || fail "rust-toolchain.toml in $ROOT names the channel '$channel', which moves. Fix: name an exact release such as 1.100.0, or a dated nightly."

pinned=$(bash "$ACTION_PATH/../../pins/install.sh" rust "$channel") \
  || fail "rust $channel has no channel manifest pinned in .github/pins/tools.tsv. Fix: add its row with the sha256 static.rust-lang.org publishes beside the manifest."
manifest=$(find "$pinned" -maxdepth 1 -name 'channel-rust-*.toml' | head -n 1)

"$CARGO_HOME/bin/rustup" toolchain install
active=$("$CARGO_HOME/bin/rustup" show active-toolchain)
case "$active" in
  *rust-toolchain.toml*) echo "$active" ;;
  *) fail "the active toolchain is '$active', not the one rust-toolchain.toml names." ;;
esac

# rustup stores the manifest it installed from re-serialized, so its bytes differ from the pin while its hashes match.
installed=("$RUSTUP_HOME/toolchains/$channel-"*/lib/rustlib/multirust-channel-manifest.toml)
[ "${#installed[@]}" -eq 1 ] && [ -f "${installed[0]}" ] \
  || fail "rust $channel left no single toolchain directory in $RUSTUP_HOME/toolchains to check against the pin."
[ "$(hashes_in "${installed[0]}")" = "$(hashes_in "$manifest")" ] \
  || fail "rust $channel was installed from a channel manifest whose component hashes differ from the one .github/pins/tools.tsv pins."
echo "rust $channel installed from the manifest .github/pins/tools.tsv pins."
