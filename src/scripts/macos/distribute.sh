#!/bin/bash
if [ -z "${BASH_VERSION:-}" ] || shopt -oq posix; then
    exec /bin/bash "$0" "$@"
fi
set +x
set -euo pipefail
umask 077

usage() {
    cat <<'EOF'
Usage: distribute.sh [notary-profile]
       distribute.sh --method direct [notary-profile]
       distribute.sh [--method appstore] [--package-only]
       distribute.sh [--method appstore] --validate-only package.pkg

With no arguments, the script runs both distribution methods.
The direct method exports a signed, notarized app in a ZIP under build/dist/direct.
It uses the swift-pal-notary Keychain profile unless another profile is supplied.
The appstore method exports an installer package under build/dist/app-connect.
The script validates App Store packages when all three API key settings are supplied.
The game resources are never included.

Environment:
  SWIFT_PAL_STORE_TEAM_ID       Override the Apple Developer team selected in Xcode
  SWIFT_PAL_STORE_KEY_ID        App Store Connect team API key ID
  SWIFT_PAL_STORE_ISSUER_ID     App Store Connect issuer ID
  SWIFT_PAL_STORE_KEY_PATH      Path to the .p8 key outside the repository
  SWIFT_PAL_BUILD_NUMBER        Bundle build number (default: 2)
  SWIFT_PAL_STORE_KEEP_LOGS     Set to 1 to retain private diagnostic logs

Packaging can use an account already signed in to Xcode.
--package-only skips validation and selects appstore when --method is omitted.
Validation requires all three API key settings and an App Store Connect app record.
EOF
}

fail() {
    printf '%s\n' "$1" >&2
    exit 1
}

mode=auto
package=
method=
notary_profile=swift-pal-notary
if [[ ${1:-} == --method ]]; then
    case "${2:-}" in
        direct|appstore) method=$2; shift 2 ;;
        *) usage >&2; exit 2 ;;
    esac
fi
case "${1:-}" in
    "") [[ $# == 0 ]] || { usage >&2; exit 2; } ;;
    --help|-h) usage; exit 0 ;;
    --package-only)
        [[ $# == 1 ]] || { usage >&2; exit 2; }
        mode=package
        method=${method:-appstore}
        ;;
    --validate-only)
        [[ $# == 2 ]] || { usage >&2; exit 2; }
        mode=validate
        method=${method:-appstore}
        [[ "$method" == appstore ]] || fail "Validation requires a Mac App Store package."
        [[ "$2" == *.pkg && -f "$2" ]] || fail "Provide an existing installer package."
        package=$(cd -- "$(dirname -- "$2")" && pwd -P)/$(basename -- "$2")
        ;;
    -*) usage >&2; exit 2 ;;
    *)
        [[ $# == 1 && "$method" != appstore ]] || { usage >&2; exit 2; }
        notary_profile=$1
        ;;
esac
method=${method:-both}

root=$(cd -- "$(dirname -- "$0")/../../.." && pwd -P)
if [[ "$method" == both ]]; then
    status=0
    printf 'Direct distribution\n'
    "$root/src/scripts/macos/distribute.sh" --method direct "$notary_profile" || status=1
    printf '\nMac App Store distribution\n'
    "$root/src/scripts/macos/distribute.sh" --method appstore || status=1
    exit "$status"
fi

key_id=${SWIFT_PAL_STORE_KEY_ID:-}
issuer=${SWIFT_PAL_STORE_ISSUER_ID:-}
key=${SWIFT_PAL_STORE_KEY_PATH:-}
if [[ "$mode" == validate || ( -n "$key_id" && -n "$issuer" && -n "$key" ) ]]; then
    [[ "$key_id" =~ ^[A-Z0-9]+$ && "$issuer" =~ ^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$ && -r "$key" ]] ||
        fail "Set the App Store Connect key ID, issuer ID, and readable private key path."
    key=$(/usr/bin/realpath "$key")
    [[ "$key" != "$root/"* ]] || fail "Keep the App Store Connect key outside the repository."
else
    key=
fi

team=${SWIFT_PAL_STORE_TEAM_ID:-}
if [[ "$mode" != validate ]]; then
    if [[ -z "$team" ]]; then
        team=$(/usr/bin/defaults read com.apple.dt.Xcode IDEProvisioningTeamManagerLastSelectedTeamID 2>/dev/null) || team=
        if [[ ! "$team" =~ ^[A-Z0-9]{10}$ ]]; then
            team=$(/usr/bin/security find-identity -v -p codesigning 2>/dev/null |
                /usr/bin/sed -nE '/"Apple Distribution:/s/.* \(([A-Z0-9]{10})\)".*/\1/p' |
                /usr/bin/sort -u) || team=
        fi
    fi
    [[ "$team" =~ ^[A-Z0-9]{10}$ ]] ||
        fail "Select your Apple Developer team in Xcode or set SWIFT_PAL_STORE_TEAM_ID to its team ID."
fi

work=$(/usr/bin/mktemp -d /tmp/swift-pal-distribute.XXXXXXXX)
cleanup() {
    if [[ "${SWIFT_PAL_STORE_KEEP_LOGS:-}" == 1 ]]; then
        printf 'Private diagnostic logs: %s\n' "$work/logs" >&2
    else
        /bin/rm -rf "$work/logs"
    fi
    /bin/rm -rf "$work/archive.xcarchive" "$work/Products" "$work/export" "$work/private_keys" "$work/ExportOptions.plist"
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
        fail "$phase failed. Set SWIFT_PAL_STORE_KEEP_LOGS=1 to keep the diagnostic output locally."
    fi
}

validate() {
    mkdir "$work/private_keys"
    ln -s "$key" "$work/private_keys/AuthKey_$key_id.p8"
    run Validate /usr/bin/env API_PRIVATE_KEYS_DIR="$work/private_keys" /usr/bin/xcrun altool \
        --validate-app -f "$1" -t macos --apiKey "$key_id" --apiIssuer "$issuer"
    printf 'App Store validation passed.\n'
}

if [[ "$mode" == validate ]]; then
    validate "$package"
    exit 0
fi

preset=macos
artifacts="$root/build/artifacts"
app_store=false
export_method=developer-id
if [[ "$method" == appstore ]]; then
    preset=macos-app-store
    artifacts="$artifacts/app-store"
    app_store=true
    export_method=app-store-connect
fi
project="$artifacts/SwiftPal.xcodeproj"
archive="$work/archive.xcarchive"
auth=(-allowProvisioningUpdates)
if [[ -n "$key" ]]; then
    auth+=(-authenticationKeyPath "$key" -authenticationKeyID "$key_id" -authenticationKeyIssuerID "$issuer")
fi

run Configure cmake -S "$root" --preset "$preset" -DCMAKE_XCODE_GENERATE_SCHEME=ON \
    -DSWIFT_PAL_APP_STORE="$app_store" \
    -DSWIFT_PAL_BUILD_NUMBER="${SWIFT_PAL_BUILD_NUMBER:-2}"
run Archive /usr/bin/xcodebuild -project "$project" -scheme SwiftPal -configuration Release \
    -destination 'generic/platform=macOS' -derivedDataPath "$artifacts/DerivedDataSigning" \
    -archivePath "$archive" "${auth[@]}" SWIFT_PAL_APP_OUTPUT_DIR="$work/Products" \
    SWIFT_PAL_ARCHIVE_SIGNING=YES DEVELOPMENT_TEAM="$team" archive

app="$archive/Products/Applications/Swift Pal.app"
info="$app/Contents/Info.plist"
[[ -f "$info" && "$(/usr/bin/plutil -extract SwiftPalAppStoreBuild raw "$info")" == "$app_store" ]] ||
    fail "The archive did not contain the application for the selected distribution method."
[[ ! -e "$app/Contents/Resources/share" ]] || fail "The archive must not contain game resources."
run VerifyArchive /usr/bin/codesign --verify --deep --strict "$app"

/usr/bin/plutil -create xml1 "$work/ExportOptions.plist"
/usr/bin/plutil -insert method -string "$export_method" "$work/ExportOptions.plist"
/usr/bin/plutil -insert destination -string export "$work/ExportOptions.plist"
/usr/bin/plutil -insert teamID -string "$team" "$work/ExportOptions.plist"
/usr/bin/plutil -insert signingStyle -string automatic "$work/ExportOptions.plist"
run Export /usr/bin/xcodebuild -exportArchive -archivePath "$archive" -exportPath "$work/export" \
    -exportOptionsPlist "$work/ExportOptions.plist" "${auth[@]}"

version=$(/usr/bin/plutil -extract CFBundleShortVersionString raw "$info")
build=$(/usr/bin/plutil -extract CFBundleVersion raw "$info")
if [[ "$method" == direct ]]; then
    exported_app="$work/export/Swift Pal.app"
    [[ -d "$exported_app" ]] || fail "Xcode did not export the Developer ID application."
    run VerifyApp /usr/bin/codesign --verify --deep --strict "$exported_app"
    signature=$(/usr/bin/codesign --display --verbose=2 "$exported_app" 2>&1) ||
        fail "Could not inspect the exported code signature."
    [[ "$signature" == *'Authority=Developer ID Application:'* ]] ||
        fail "The exported application does not have a Developer ID Application signature."

    submission="$work/export/notarization.zip"
    response="$work/logs/Notarize.plist"
    run ZipForNotarization /usr/bin/ditto -c -k --keepParent "$exported_app" "$submission"
    printf 'Notarize\n'
    if ! /usr/bin/xcrun notarytool submit "$submission" --keychain-profile "$notary_profile" \
        --wait --output-format plist > "$response" 2> "$work/logs/Notarize.log"; then
        fail "Notarization submission failed. Set SWIFT_PAL_STORE_KEEP_LOGS=1 to keep the diagnostic output locally."
    fi
    notary_status=$(/usr/bin/plutil -extract status raw "$response" 2>/dev/null) ||
        fail "Could not read the notarization status. Set SWIFT_PAL_STORE_KEEP_LOGS=1 to keep the response locally."
    [[ "$notary_status" == Accepted ]] ||
        fail "Apple did not accept the notarization submission. Set SWIFT_PAL_STORE_KEEP_LOGS=1 to keep the response locally."
    run Staple /usr/bin/xcrun stapler staple "$exported_app"
    run VerifyTicket /usr/bin/xcrun stapler validate "$exported_app"

    archive_name="Swift-Pal-$version-$build.zip"
    run Zip /usr/bin/ditto -c -k --keepParent "$exported_app" "$work/export/$archive_name"
    dist="$root/build/dist/direct"
    mkdir -p "$dist"
    mv -f -- "$work/export/$archive_name" "$dist/$archive_name"
    printf 'Direct distribution archive: %s\n' "$dist/$archive_name"
    exit 0
fi

shopt -s nullglob
packages=("$work/export/"*.pkg)
[[ "${#packages[@]}" == 1 ]] || fail "Xcode did not export exactly one installer package."
run VerifyPackage /usr/sbin/pkgutil --check-signature "${packages[0]}"

dist="$root/build/dist/app-connect"
mkdir -p "$dist"
package="$dist/Swift-Pal-$version-$build.pkg"
mv -f -- "${packages[0]}" "$package"
printf 'Store package: %s\n' "$package"
if [[ "$mode" == auto && -n "$key" ]]; then
    validate "$package"
fi
