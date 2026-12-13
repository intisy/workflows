#!/usr/bin/env bash
set -euo pipefail

fail() {
  echo "::error::$1" >&2
  exit 1
}

install="$ACTION_PATH/../../pins/install.sh"

portable_path() {
  if [ "$RUNNER_OS" = Windows ]; then cygpath -m "$1"; else printf '%s\n' "$1"; fi
}

specification_of() {
  "$1/bin/java" -XshowSettings:properties -version 2>&1 \
    | awk -F' = ' '/java.specification.version/ { sub(/^1\./, "", $2); print $2 }'
}

requested_by_build_scripts() {
  { find . \( -name '*.gradle' -o -name '*.gradle.kts' \) -not -path './.git/*' -not -path '*/node_modules/*' \
      -exec grep -hoE 'JavaLanguageVersion\.of\([[:space:]]*[0-9]+[[:space:]]*\)|jvmToolchain\([[:space:]]*[0-9]+[[:space:]]*\)' {} + || true; } \
    | grep -oE '[0-9]+' | sort -un
}

homes=""
offered=" "
if [ -n "${JAVA_HOME:-}" ]; then
  homes=$(portable_path "$JAVA_HOME")
  offered+="$(specification_of "$homes") "
fi

for version in $VERSIONS $(requested_by_build_scripts); do
  [[ "$offered" == *" $version "* ]] && continue
  bin=$(bash "$install" temurin "$version") \
    || fail "Java $version is asked for as a Gradle toolchain, and .github/pins/tools.tsv pins no temurin JDK for it, so Gradle would have to fetch one nobody hashed. Fix: add its line and pins to the table."
  home=$(dirname "$bin")
  homes="${homes:+$homes,}$(portable_path "$home")"
  offered+="$version $(specification_of "$home") "
done

properties="${GRADLE_USER_HOME:-$HOME/.gradle}/gradle.properties"
mkdir -p "$(dirname "$properties")"
touch "$properties"
kept=$(grep -v '^[[:space:]]*org\.gradle\.java\.installations\.' "$properties" || true)
{
  [ -z "$kept" ] || printf '%s\n' "$kept"
  echo "org.gradle.java.installations.auto-detect=false"
  echo "org.gradle.java.installations.auto-download=false"
  echo "org.gradle.java.installations.paths=$homes"
} > "$properties"
echo "Gradle may use only these JDKs: ${homes:-none}"
