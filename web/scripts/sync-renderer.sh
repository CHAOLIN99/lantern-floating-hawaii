#!/usr/bin/env bash
# Copies the WebAssembly renderer built by `emcmake cmake ... -B build-web` (see docs/development.md) into
# public/renderer/, where Vite serves and bundles it as-is. Fails if any file is missing or empty, so
# a stale or partial build is never shipped silently.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
src="${1:-$here/../../build-web}"
dst="$here/../public/renderer"
mkdir -p "$dst"
for f in lanterns.js lanterns.wasm lanterns.data; do
  if [[ ! -s "$src/$f" ]]; then
    echo "sync-renderer: missing or empty $src/$f (build the web target first)" >&2
    exit 1
  fi
  cp "$src/$f" "$dst/$f"
done
echo "sync-renderer: copied lanterns.{js,wasm,data} from $src"
