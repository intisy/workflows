# check.sh <baseline> <marker> [--allow-deleted <path>...] [--exclude <path>...]
#
# The modification notices are the declaration of a fork's changes: a file that differs from the baseline carries the
# marker, and a file of the baseline that carries it differs. A deletion cannot carry one, so it is declared by hand.
set -u

baseline=$1
marker=$2
shift 2

scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
: > "$scratch/allow-deleted"
: > "$scratch/exclude"
list=
for word in "$@"; do
  case $word in
    --allow-deleted | --exclude) list=$scratch/${word#--} ;;
    *) printf '%s\n' "$word" >> "$list" ;;
  esac
done

if ! git rev-parse --verify --quiet "$baseline^{commit}" > /dev/null; then
  echo "error: the baseline $baseline does not exist in this repository"
  exit 1
fi

failed=0
refuse_all() {
  while IFS= read -r path; do
    echo "error: $path: $2"
    failed=1
  done < "$1"
}

git diff --no-renames --diff-filter=M --name-only "$baseline" HEAD > "$scratch/modified"
git diff --no-renames --diff-filter=D --name-only "$baseline" HEAD > "$scratch/deleted"
git ls-tree -r --name-only "$baseline" > "$scratch/baseline"
git grep -l --fixed-strings -e "$marker" HEAD -- | sed 's/^HEAD://' > "$scratch/marked"

grep -vxF -f "$scratch/exclude" "$scratch/modified" | grep -vxF -f "$scratch/marked" > "$scratch/unmarked"
grep -vxF -f "$scratch/allow-deleted" "$scratch/deleted" > "$scratch/undeclared"
grep -xF -f "$scratch/baseline" "$scratch/marked" | grep -vxF -f "$scratch/modified" > "$scratch/stale"

refuse_all "$scratch/unmarked" "differs from $baseline but carries no modification notice"
refuse_all "$scratch/undeclared" "is deleted since $baseline but not declared"
refuse_all "$scratch/stale" "carries a modification notice but does not differ from $baseline"

echo "modified: $(grep -c '' "$scratch/modified"), deleted: $(grep -c '' "$scratch/deleted")"
exit "$failed"
