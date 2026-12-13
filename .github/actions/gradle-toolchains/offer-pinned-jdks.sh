#!/usr/bin/env bash
set -euo pipefail

fail() {
  echo "::error::$1" >&2
  exit 1
}

pins="$ACTION_PATH/../../pins"
lib="$ACTION_PATH/../../lib"

portable_path() {
  if [ "$RUNNER_OS" = Windows ]; then cygpath -m "$1"; else printf '%s\n' "$1"; fi
}

specification_of() {
  "$1/bin/java" -XshowSettings:properties -version 2>&1 \
    | awk -F' = ' '/java.specification.version/ { sub(/^1\./, "", $2); print $2 }'
}

exact_version_of() {
  local exact
  exact=$(awk -v line="$1" '$1 == "line" && $2 == "temurin" && $3 "" == line "" { print $4 }' "$pins/tools.tsv")
  printf '%s\n' "${exact:-$1}"
}

without_comments() {
  awk '
    FNR == 1 { in_block = 0 }
    {
      rest = $0; kept = ""
      while (rest != "") {
        if (in_block) {
          end = index(rest, "*/")
          if (!end) { rest = ""; break }
          rest = substr(rest, end + 2); in_block = 0
        } else {
          block = index(rest, "/*"); line = index(rest, "//")
          if (line && (!block || line < block)) { kept = kept substr(rest, 1, line - 1); rest = "" }
          else if (block) { kept = kept substr(rest, 1, block - 1); rest = substr(rest, block + 2); in_block = 1 }
          else { kept = kept rest; rest = "" }
        }
      }
      print kept
    }' "$@"
}

requested_by_build_scripts() {
  local scripts=() file
  while IFS= read -r file; do scripts+=("$file"); done < <(bash "$lib/repository-files.sh" \
    -name '*.gradle' -o -name '*.gradle.kts' \
    -o \( -path '*/buildSrc/*' -o -path '*/build-logic/*' \) \( -name '*.kt' -o -name '*.kts' -o -name '*.groovy' -o -name '*.java' \))
  if [ "${#scripts[@]}" -gt 0 ]; then
    without_comments "${scripts[@]}" \
      | grep -oE "(JavaLanguageVersion\.of|jvmToolchain)[[:space:]]*\(?[[:space:]]*[\"']?[0-9]+" || true
  fi
  while IFS= read -r file; do
    grep -E '^[[:space:]]*toolchainVersion[[:space:]]*[=:]' "$file" || true
  done < <(bash "$lib/repository-files.sh" -name gradle-daemon-jvm.properties -path '*/gradle/*')
}

requested_majors() {
  requested_by_build_scripts | grep -oE '[0-9]+[^0-9]*$' | grep -oE '^[0-9]+' | sort -un
}

homes=""
offered=" "

offer() {
  local home
  home=$(portable_path "$1")
  [[ ",$homes," == *",$home,"* ]] && return
  homes="${homes:+$homes,}$home"
  offered+="$2 $(specification_of "$home") "
}

tools=$(portable_path "$RUNNER_TEMP/tools")
if [ -n "${JAVA_HOME:-}" ]; then
  java_home=$(portable_path "$JAVA_HOME")
  case "$java_home" in
    "$tools"/*/*)
      installed=${java_home#"$tools"/}
      installed=${installed%%/*}
      offer "$java_home" "${installed#temurin-}"
      ;;
    *) echo "::notice::JAVA_HOME $java_home is not a JDK the pin table installed, so Gradle is not offered it as a toolchain." ;;
  esac
fi

for version in $VERSIONS $(requested_majors); do
  [[ "$offered" == *" $version "* || "$offered" == *" $(exact_version_of "$version") "* ]] && continue
  bin=$(bash "$pins/install.sh" temurin "$version") \
    || fail "Java $version is asked for as a Gradle toolchain, and .github/pins/tools.tsv pins no temurin JDK for it, so Gradle would have to fetch one nobody hashed. Fix: add its line and pins to the table."
  offer "$(dirname "$bin")" "$version $(exact_version_of "$version")"
done

# A -D or -P on the gradle command line still outranks this file; it outranks only the project's gradle.properties.
properties="${GRADLE_USER_HOME:-$HOME/.gradle}/gradle.properties"
mkdir -p "$(dirname "$properties")"
touch "$properties"
kept=$(grep -v '^[[:space:]]*org\.gradle\.java\.installations\.' "$properties" || true)
{
  [ -z "$kept" ] || printf '%s\n' "$kept"
  echo "org.gradle.java.installations.auto-detect=false"
  echo "org.gradle.java.installations.auto-download=false"
  [ -z "$homes" ] || echo "org.gradle.java.installations.paths=$homes"
} > "$properties"
echo "Gradle may use only these JDKs: ${homes:-none}"
