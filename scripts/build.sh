#!/bin/bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
KEYMAP="${1:-via}"
QMK_HOME="${QMK_HOME:-$HOME/qmk_firmware}"

if [ ! -d "$QMK_HOME/keyboards/vertex/cycle7" ]; then
    echo "Error: QMK checkout not found at QMK_HOME=$QMK_HOME" >&2
    exit 1
fi

export QMK_HOME

cp "$REPO_DIR/qmk/keyboards/vertex/cycle7/keyboard.json" "$QMK_HOME/keyboards/vertex/cycle7/keyboard.json"
rm -rf "$QMK_HOME/keyboards/vertex/cycle7/keymaps/via" "$QMK_HOME/keyboards/vertex/cycle7/keymaps/capsreactive"
cp -r "$REPO_DIR/qmk/keyboards/vertex/cycle7/keymaps/via" "$QMK_HOME/keyboards/vertex/cycle7/keymaps/via"
cp -r "$REPO_DIR/qmk/keyboards/vertex/cycle7/keymaps/capsreactive" "$QMK_HOME/keyboards/vertex/cycle7/keymaps/capsreactive"

cd "$QMK_HOME"
qmk compile -kb vertex/cycle7 -km "$KEYMAP"

if [ "$KEYMAP" = "via" ]; then
    cp "$QMK_HOME/vertex_cycle7_via.uf2" "$REPO_DIR/custom/Cycle7-custom.uf2"
fi
