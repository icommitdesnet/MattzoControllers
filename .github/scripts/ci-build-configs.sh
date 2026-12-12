#!/usr/bin/env bash
# Builds one firmware (MLC) once per controller configuration:
# the default config plus every file below the given example directories.
# Compiler warnings from the project's own files are reported as GitHub annotations
# and in the job summary. Warnings never fail the job; build errors do.
#
# usage (from repo root): .github/scripts/ci-build-configs.sh <firmware-dir> <pio-env> [example-dir ...]
# e.g.:                   .github/scripts/ci-build-configs.sh src/MLC esp12e conf/examples
set -uo pipefail

fw="$1"; env="$2"; shift 2
root="$(git rev-parse --show-toplevel)"
cd "$fw" || exit 2

summary="${GITHUB_STEP_SUMMARY:-/dev/stdout}"
log="$(mktemp)"
allwarn="$(mktemp)"

# conf/my and my_platformio.ini are git-ignored, so a fresh checkout has to create them
mkdir -p conf/my
cp conf/default/network_config.h conf/my/network_config.h
[ -f my_platformio.ini ] || cp my_platformio.example.ini my_platformio.ini

# Example configs that are not meant to compile (placeholders)
skip=(MLC_conf_empty.h)

configs=(conf/default/controller_config.h)
for dir in "$@"; do
  while IFS= read -r f; do
    for s in "${skip[@]}"; do [ "$(basename "$f")" = "$s" ] && continue 2; done
    configs+=("$f")
  done < <(find "$dir" -name '*.h' | sort)
done

failed=()
for cfg in "${configs[@]}"; do
  echo "::group::$fw: $cfg"
  cp "$cfg" conf/my/controller_config.h
  rm -rf ".pio/build/$env/src"   # force main.cpp to be rebuilt against the new config
  if pio run -e "$env" 2>&1 | tee "$log"; then
    echo "OK: $cfg"
  else
    failed+=("$cfg")
    echo "::error title=Build failed::$fw with $cfg"
  fi
  # collect gcc-style warnings (path:line:col: warning: message), tagged with the config that produced them
  # (warnings in conf/my/controller_config.h are mapped back to the tracked config file)
  grep -E '^[^ :]+:[0-9]+:[0-9]+: warning: ' "$log" \
    | sed "s|conf/my/controller_config.h|$cfg|" \
    | awk -v c="$(basename "$cfg")" '{print c "\t" $0}' >> "$allwarn" || true
  echo "::endgroup::"
done

# ---- warnings: merge identical ones across configs and remember which configs trigger them ----
sort -u "$allwarn" \
  | awk -F'\t' '{ c[$2] = c[$2] (c[$2] == "" ? "" : ", ") $1 } END { for (l in c) print l "\t" c[l] }' \
  | sort > "$allwarn.u"
project=(); other=0
while IFS=$'\t' read -r line cfgs; do
  file="${line%%:*}"; rest="${line#*:}"
  lno="${rest%%:*}"; rest="${rest#*:}"
  col="${rest%%:*}"; msg="${rest#*: warning: }"
  abs="$(realpath -m "$file")"
  case "$abs" in
    */.pio/*)       other=$((other + 1)) ;;                              # downloaded libraries
    "$root"/*)      project+=("${abs#"$root"/}|$lno|$col|$cfgs|$msg") ;;  # files in this repo
    *)              other=$((other + 1)) ;;                              # toolchain / framework
  esac
done < "$allwarn.u"

{
  echo "### $fw: ${#project[@]} warning(s) in repo files (${other} more in libraries/toolchain, not listed)"
  if [ "${#project[@]}" -gt 0 ]; then
    echo "<details><summary>show</summary>"; echo
    for w in "${project[@]}"; do
      IFS='|' read -r f l c cf m <<<"$w"
      printf -- '- `%s:%s` %s\n  - configs: %s\n' "$f" "$l" "$m" "$cf"
    done
    echo; echo "</details>"
  fi
} >> "$summary"

# GitHub shows at most 10 annotations per step. The first one is a roll-up that is always
# emitted when there are warnings, the other nine point at different files (first warning of each).
if [ "${#project[@]}" -gt 0 ]; then
  echo "::warning title=Compiler warnings::$fw: ${#project[@]} distinct warning(s) in repo files across ${#configs[@]} configurations - the job still passes, see the job summary for the full list"
  n=0; seen=" "
  for w in "${project[@]}"; do
    [ "$n" -ge 9 ] && break
    IFS='|' read -r f l c cf m <<<"$w"
    case "$seen" in *" $f "*) continue ;; esac
    seen="$seen$f "
    first="${cf%%,*}"; count=$(grep -o ', ' <<<"$cf" | wc -l); count=$((count + 1))
    echo "::warning file=$f,line=$l,col=$c,title=Compiler warning::$m (config: $first$([ "$count" -gt 1 ] && echo " and $((count - 1)) more"))"
    n=$((n + 1))
  done
fi

echo "Built ${#configs[@]} configurations, ${#failed[@]} failed, ${#project[@]} distinct repo warnings."
if [ "${#failed[@]}" -gt 0 ]; then
  printf 'FAILED: %s\n' "${failed[@]}"
  { echo "### $fw: ${#failed[@]} of ${#configs[@]} configurations failed"; printf -- '- `%s`\n' "${failed[@]}"; } >> "$summary"
  exit 1
fi
