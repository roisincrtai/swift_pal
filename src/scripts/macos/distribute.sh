#!/bin/bash
if [ -z "${BASH_VERSION:-}" ] || shopt -oq posix; then
    exec /bin/bash "$0" "$@"
fi
set +x
set -euo pipefail
umask 077

usage() {
    cat <<'EOF'
Usage: distribute.sh [keychain-profile]
       distribute.sh --notarize-only keychain-profile Swift-Pal-version.zip

Builds Swift Pal, signs it with a Developer ID Application certificate and hardened
runtime, and writes a ZIP under build/dist/direct. The game resources are not included.
With a notarytool keychain profile, the script also notarizes and staples the app.
Store the profile once with:

  xcrun notarytool store-credentials swift-pal-notary --apple-id <apple-id> --team-id <team-id>

--notarize-only notarizes, staples and re-zips an existing ZIP made by this script.

Environment:
  SWIFT_PAL_TEAM_ID             Apple Developer team whose Developer ID certificate signs the app
  SWIFT_PAL_ARCHS               Architectures to build (default: arm64 x86_64)
  SWIFT_PAL_KEEP_LOGS           Set to 1 to retain private diagnostic logs
EOF
}

fail() {
    printf '%s\n' "$1" >&2
    exit 1
}

mode=package
package=
profile=
case "${1:-}" in
    "") [[ $# == 0 ]] || { usage >&2; exit 2; } ;;
    --help|-h) usage; exit 0 ;;
    --notarize-only)
        [[ $# == 3 ]] || { usage >&2; exit 2; }
        mode=notarize
        profile=$2
        [[ "$3" == *.zip && -f "$3" ]] || fail "Provide an existing ZIP made by this script."
        package=$(cd -- "$(dirname -- "$3")" && pwd -P)/$(basename -- "$3")
        ;;
    -*) usage >&2; exit 2 ;;
    *)
        [[ $# == 1 ]] || { usage >&2; exit 2; }
        mode=auto
        profile=$1
        ;;
esac
[[ -z "$profile" || "$profile" =~ ^[A-Za-z0-9._-]+$ ]] || fail "Invalid keychain profile name: $profile"

root=$(cd -- "$(dirname -- "$0")/../../.." && pwd -P)
name="Swift Pal.app"

identity=
if [[ "$mode" != notarize ]]; then
    team=${SWIFT_PAL_TEAM_ID:-}
    [[ -z "$team" || "$team" =~ ^[A-Z0-9]{10}$ ]] || fail "SWIFT_PAL_TEAM_ID must be a 10-character team ID."
    identities=$(/usr/bin/security find-identity -v -p codesigning 2>/dev/null) || identities=
    identity=$(/usr/bin/awk -v team="$team" '
        /"Developer ID Application: / && (team == "" || index($0, "(" team ")\"") > 0) { print $2; exit }
    ' <<< "$identities")
    [[ -n "$identity" ]] ||
        fail "No Developer ID Application certificate found${team:+ for team $team}. Create one in Xcode > Settings > Accounts > Manage Certificates."
fi

work=$(/usr/bin/mktemp -d /tmp/swift-pal-distribute.XXXXXXXX)
cleanup() {
    if [[ "${SWIFT_PAL_KEEP_LOGS:-}" == 1 ]]; then
        printf 'Private diagnostic logs: %s\n' "$work/logs" >&2
    else
        /bin/rm -rf "$work/logs"
    fi
    /bin/rm -rf "$work/stage" "$work/unpack" "$work/notary.json"
    /bin/rmdir "$work" 2>/dev/null || true
}
trap cleanup EXIT
mkdir "$work/logs"
cd "$work"

run() {
    local phase=$1
    shift
    printf '%s\n' "$phase"
    if ! "$@" > "$work/logs/$phase.log" 2>&1; then
        fail "$phase failed. Set SWIFT_PAL_KEEP_LOGS=1 to keep the diagnostic output locally."
    fi
}

zip_app() {
    /bin/rm -f "$2"
    run "$3" /usr/bin/ditto -c -k --keepParent "$1" "$2"
}

notarize() {
    local app=$1 archive=$2
    printf 'Notarize\n'
    if ! /usr/bin/xcrun notarytool submit "$archive" --keychain-profile "$profile" \
        --wait --output-format json > "$work/notary.json" 2> "$work/logs/Notarize.log"; then
        fail "Notarize failed. Set SWIFT_PAL_KEEP_LOGS=1 to keep the diagnostic output locally."
    fi
    local status submission
    status=$(/usr/bin/plutil -extract status raw "$work/notary.json" 2>/dev/null) || status=
    if [[ "$status" != Accepted ]]; then
        submission=$(/usr/bin/plutil -extract id raw "$work/notary.json" 2>/dev/null) || submission=
        if [[ -n "$submission" ]]; then
            /usr/bin/xcrun notarytool log "$submission" --keychain-profile "$profile" \
                "$work/logs/NotaryLog.json" > /dev/null 2>&1 || true
        fi
        fail "Notarization returned ${status:-no status}. Set SWIFT_PAL_KEEP_LOGS=1 to keep the notary log locally."
    fi
    run Staple /usr/bin/xcrun stapler staple "$app"
    run ValidateStaple /usr/bin/xcrun stapler validate "$app"
    run Assess /usr/sbin/spctl --assess --type execute "$app"
    zip_app "$app" "$archive" Rezip
    printf 'Notarization passed.\n'
}

if [[ "$mode" == notarize ]]; then
    mkdir "$work/unpack"
    run Unzip /usr/bin/ditto -x -k "$package" "$work/unpack"
    [[ -d "$work/unpack/$name" ]] || fail "The ZIP does not contain $name."
    run VerifyApp /usr/bin/codesign --verify --deep --strict "$work/unpack/$name"
    notarize "$work/unpack/$name" "$package"
    printf 'Direct distribution archive: %s\n' "$package"
    exit 0
fi

archs=${SWIFT_PAL_ARCHS:-arm64 x86_64}
[[ "$archs" =~ ^[a-z0-9_]+( [a-z0-9_]+)*$ ]] || fail "SWIFT_PAL_ARCHS must list architectures separated by spaces."
artifacts="$root/build/artifacts"
run Configure cmake -S "$root" --preset macos -DCMAKE_XCODE_GENERATE_SCHEME=ON
run Build /usr/bin/xcodebuild -project "$artifacts/SwiftPal.xcodeproj" -scheme SwiftPal -configuration Release \
    -destination 'generic/platform=macOS' -derivedDataPath "$artifacts/DerivedData" \
    ARCHS="$archs" ONLY_ACTIVE_ARCH=NO build

built="$root/build/unsigned/$name"
info="$built/Contents/Info.plist"
[[ -f "$info" ]] || fail "The build did not produce $name."
[[ ! -e "$built/Contents/Resources/share" ]] || fail "The app bundle must not contain game resources."

mkdir "$work/stage"
app="$work/stage/$name"
run Stage /usr/bin/ditto "$built" "$app"
/usr/bin/find "$app" -name .DS_Store -delete
/usr/bin/xattr -cr "$app"

sign() {
    /usr/bin/codesign --force --sign "$identity" --options runtime --timestamp "$@"
}
sign_all() {
    /usr/bin/find "$app/Contents" \( -name '*.dylib' -o -name '*.so' \) -type f -print0 |
        while IFS= read -r -d '' nested; do
            sign "$nested" || exit 1
        done || return 1
    sign --entitlements "$root/src/ui/SwiftPal.entitlements" "$app"
}
run Sign sign_all
run VerifyApp /usr/bin/codesign --verify --deep --strict "$app"
signature=$(/usr/bin/codesign --display --verbose=2 "$app" 2>&1) ||
    fail "Could not inspect the code signature."
[[ "$signature" == *'Authority=Developer ID Application:'* ]] ||
    fail "The application does not have a Developer ID Application signature."

version=$(/usr/bin/plutil -extract CFBundleShortVersionString raw "$info")
build=$(/usr/bin/plutil -extract CFBundleVersion raw "$info")
dist="$root/build/dist/direct"
mkdir -p "$dist"
archive="$dist/Swift-Pal-$version-$build.zip"
zip_app "$app" "$archive" Zip
if [[ "$mode" == auto ]]; then
    notarize "$app" "$archive"
fi
printf 'Direct distribution archive: %s\n' "$archive"
