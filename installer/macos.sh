#!/bin/bash
# macOS installer for FlatCheck (VST3 and AU). Build the plugin first, then run this
# from the top of the repository. The .pkg ends up in dist/.
set -euo pipefail

built=build/plugins/FlatCheck/FlatCheck_artefacts/Release
work=$(mktemp -d)
root="$work/root"
trap 'rm -rf "$work"' EXIT

mkdir -p dist "$root/VST3" "$root/Components"
ditto "$built/VST3/FlatCheck.vst3" "$root/VST3/FlatCheck.vst3"
ditto "$built/AU/FlatCheck.component" "$root/Components/FlatCheck.component"
version=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$root/VST3/FlatCheck.vst3/Contents/Info.plist")

# Without this, macOS may "update" some other copy of the plugin it finds instead of
# installing into the plugin folder.
pkgbuild --analyze --root "$root" "$work/parts.plist"
for i in 0 1; do
  plutil -replace "$i.BundleIsRelocatable" -bool NO "$work/parts.plist"
done

pkgbuild --root "$root" --component-plist "$work/parts.plist" \
  --identifier com.flatcheck.plugin.installer --version "$version" \
  --install-location /Library/Audio/Plug-Ins \
  "dist/FlatCheck-$version-macOS.pkg"
