#!/usr/bin/env bash
set -euo pipefail

if (($# == 0)); then
  printf 'rustc-cafe-std-wrapper: missing rustc command\n' >&2
  exit 2
fi

real_rustc="$1"
shift

if [[ -z "${CAFE_RUST_SYSROOT:-}" ]]; then
  printf 'rustc-cafe-std-wrapper: CAFE_RUST_SYSROOT is not set\n' >&2
  exit 2
fi

if [[ " $* " == *" --print sysroot "* || " $* " == *" --print=sysroot "* ]]; then
  real_sysroot="$("${real_rustc}" --print sysroot)"
  output="$("${real_rustc}" "$@")"
  output="${output//$real_sysroot/$CAFE_RUST_SYSROOT}"
  printf '%s\n' "${output}"
  exit 0
fi

exec "${real_rustc}" "$@"
