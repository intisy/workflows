#!/usr/bin/env bash
# check-pins.sh: refuses anything in this repository's workflows and actions that a later upstream change could move.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

found=0
report() {
  echo "::error file=$1::$2"
  found=1
}

while IFS= read -r file; do
  while IFS= read -r match; do
    line=${match%%:*}
    text=${match#*:}
    case "$text" in
      *uses:*)
        target=$(sed -E "s/.*uses:[[:space:]]*//; s/[[:space:]]+#.*//; s/[[:space:]]*\$//; s/^['\"]//; s/['\"]\$//" <<< "$text")
        case "$target" in
          ./*)
            case "$file" in
              .github/workflows/self-*) ;;
              *) report "$file,line=$line" "$target resolves in the caller's workspace, not this repository; write \$/${target#./}." ;;
            esac
            ;;
          '${{'*) ;;
          '$/'*@*) report "$file,line=$line" "$target carries a ref; \$/ resolves to the running commit and takes none." ;;
          '$/'*) ;;
          intisy/workflows/*)
            local_path=${target#intisy/workflows/}
            report "$file,line=$line" "$target reaches this repository through a ref, so a caller pinned to a sha runs another commit's action; write \$/${local_path%@*}."
            ;;
          docker://*@sha256:*) ;;
          '' | '>'* | '|'*) report "$file,line=$line" "a uses: spread over lines cannot be checked; write it on one line." ;;
          *@*) grep -Eq '@[0-9a-f]{40}$' <<< "$target" || report "$file,line=$line" "$target is not pinned by a full commit sha." ;;
          *) report "$file,line=$line" "$target names no version." ;;
        esac
        ;;
      *container:* | *image:*)
        value=$(sed -E 's/.*(container|image):[[:space:]]*//' <<< "$text")
        case "$value" in
          '${{'* | '') ;;
          *@sha256:*) ;;
          *) report "$file,line=$line" "image $value is not pinned by digest." ;;
        esac
        ;;
      *-latest*) report "$file,line=$line" "a runner label ending in -latest moves with GitHub's images; name the exact one." ;;
      *@latest* | *npx\ --yes* | *npm\ install* | *npm\ i\ * | *npm\ add\ * | *pip\ install* | *curl*\|*sh*) report "$file,line=$line" "an install that resolves versions nobody committed." ;;
    esac
  done < <(grep -nE 'uses:|container:|image:|-latest|@latest|npx --yes|npm (install|i|add)( |$)|pip install|curl.*\|.*sh' "$file" \
    | grep -vE '^[0-9]+:[[:space:]]*#|^[0-9]+:[[:space:]]*(description|echo)|::error::' || true)
done < <(find .github/workflows .github/actions -name '*.yml' -o -name '*.yaml')

[ "$found" -eq 0 ] && echo "every action, image, runner and install is pinned."
exit "$found"
