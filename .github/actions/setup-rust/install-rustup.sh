#!/usr/bin/env bash
set -euo pipefail

portable_path() {
  if [ "$RUNNER_OS" = Windows ]; then cygpath -m "$1"; else printf '%s\n' "$1"; fi
}

bin=$(bash "$ACTION_PATH/../../pins/install.sh" rustup "$VERSION")
installer="$bin/rustup-init"
[ "$RUNNER_OS" != Windows ] || installer="$installer.exe"

cargo_home=$(portable_path "$RUNNER_TEMP/rust/cargo")
rustup_home=$(portable_path "$RUNNER_TEMP/rust/rustup")
export CARGO_HOME=$cargo_home RUSTUP_HOME=$rustup_home
"$installer" -y --no-modify-path --profile minimal --default-toolchain none
"$cargo_home/bin/rustup" set auto-self-update disable

{
  echo "CARGO_HOME=$cargo_home"
  echo "RUSTUP_HOME=$rustup_home"
} >> "$GITHUB_ENV"
echo "$cargo_home/bin" >> "$GITHUB_PATH"
"$cargo_home/bin/rustup" --version
