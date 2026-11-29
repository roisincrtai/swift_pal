#!/bin/bash
set -euo pipefail

if [[ "${CODE_SIGNING_ALLOWED:-NO}" != YES || -z "${EXPANDED_CODE_SIGN_IDENTITY:-}" ]]; then
    exit 0
fi
contents="$TARGET_BUILD_DIR/$CONTENTS_FOLDER_PATH"
/usr/bin/find "$contents/Frameworks" "$contents/PlugIns" \( -name '*.dylib' -o -name '*.so' \) -type f -print0 2>/dev/null |
    while IFS= read -r -d '' nested; do
        /usr/bin/codesign --force --sign "$EXPANDED_CODE_SIGN_IDENTITY" --options runtime --timestamp=none "$nested"
    done
