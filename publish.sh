#!/usr/bin/env bash
# Crea el repositorio público en GitHub, sube el código, etiqueta v0.1.0 y espera la release de CI.
set -euo pipefail
cd "$(dirname "$0")"
REPO="${1:-thickr}"
VERSION="${2:-v0.1.0}"

gh auth status >/dev/null
if ! git remote get-url origin >/dev/null 2>&1; then
  gh repo create "$REPO" --public --source . --remote origin \
     --description "Thickr: unison de 16 voces para cualquier audio (VST3/AU)"
fi
git push -u origin main
git tag -f "$VERSION"
git push -f origin "$VERSION"

echo "Esperando a GitHub Actions (Windows + macOS)..."
sleep 15
RUN_ID=$(gh run list --branch "$VERSION" --limit 1 --json databaseId -q '.[0].databaseId')
gh run watch "$RUN_ID" --exit-status
gh release view "$VERSION" --json url,assets -q '.url, (.assets[].url)'
