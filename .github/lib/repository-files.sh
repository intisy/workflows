#!/usr/bin/env bash
# repository-files.sh <find test...>: the primary checkout's files, without the clones or siblings/ checked out in it.
set -euo pipefail

prune=(-path ./.git -o -path ./siblings -o -name node_modules)
while IFS= read -r nested; do
  prune+=(-o -path "${nested%/.git}")
done < <(find . -path ./.git -prune -o -type d -name .git -print -prune)

find . \( "${prune[@]}" \) -prune -o -type f \( "$@" \) -print
