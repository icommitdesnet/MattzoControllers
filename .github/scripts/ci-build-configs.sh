#!/usr/bin/env bash
# Builds one firmware (MLC or MTC4PF) once per controller configuration:
# the default config plus every file below the given example directories.
#
# usage (from repo root): .github/scripts/ci-build-configs.sh <firmware-dir> <pio-env> [example-dir ...]
# e.g.:                   .github/scripts/ci-build-configs.sh src/MLC esp12e conf/examples
set -uo pipefail

fw="$1"; env="$2"; shift 2
cd "$fw" || exit 2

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
  if pio run -e "$env"; then
    echo "OK: $cfg"
  else
    failed+=("$cfg")
    echo "::error title=Build failed::$fw with $cfg"
  fi
  echo "::endgroup::"
done

echo "Built ${#configs[@]} configurations, ${#failed[@]} failed."
if [ "${#failed[@]}" -gt 0 ]; then
  printf 'FAILED: %s\n' "${failed[@]}"
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
    { echo "### $fw: ${#failed[@]} of ${#configs[@]} configurations failed"; printf -- '- `%s`\n' "${failed[@]}"; } >> "$GITHUB_STEP_SUMMARY"
  fi
  exit 1
fi
