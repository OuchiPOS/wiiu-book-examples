#!/usr/bin/env bash
set -euo pipefail

if (($# != 1)); then
  printf 'usage: %s <generated-sysroot-dir>\n' "$0" >&2
  exit 2
fi

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
script_file="${repo_root}/scripts/prepare-cafe-std.sh"
output_root="$1"
patch_file="${repo_root}/cmake/cafe-std.patch"
manifest="${repo_root}/03-hybrid-sdl/rust/Cargo.toml"
target="${repo_root}/03-hybrid-sdl/rust/targets/powerpc-cafe-nintendo.json"
real_sysroot="$(rustc --print sysroot)"
rust_source="${real_sysroot}/lib/rustlib/src/rust"
generated_rust="${output_root}/lib/rustlib/src/rust"
stamp="${output_root}/.cafe-std-ready"

if [[ ! -d "${rust_source}/library/std" ]]; then
  printf 'rust-src is missing from %s\n' "${real_sysroot}" >&2
  exit 1
fi

fingerprint="$(rustc --version) $(sha256sum "${patch_file}" "${script_file}" | sha256sum | cut -d' ' -f1)"

if ! RUSTC_WRAPPER= cargo fetch --manifest-path "${manifest}" --locked --offline \
  --target "${target}" -Zjson-target-spec; then
  RUSTC_WRAPPER= cargo fetch --manifest-path "${manifest}" --locked \
    --target "${target}" -Zjson-target-spec
fi

if [[ -f "${stamp}" ]] && [[ "$(<"${stamp}")" == "${fingerprint}" ]]; then
  exit 0
fi

cargo_cache_root="${CARGO_HOME:-${HOME}/.cargo}/registry/src"
libc_source="$(find "${cargo_cache_root}" -mindepth 2 -maxdepth 2 -type d \
  -name 'libc-0.2.185' -print -quit)"
if [[ -z "${libc_source}" ]]; then
  printf 'libc 0.2.185 source was not found below %s\n' "${cargo_cache_root}" >&2
  exit 1
fi

mkdir -p "${output_root}/lib/rustlib/src"
rsync -a --delete "${rust_source}/" "${generated_rust}/"
mkdir -p "${generated_rust}/library/libc"
rsync -a --delete "${libc_source}/" "${generated_rust}/library/libc/"
patch --batch --forward -d "${generated_rust}" -p1 < "${patch_file}"
printf '%s\n' "${fingerprint}" > "${stamp}"
