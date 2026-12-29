#!/bin/bash
# La version Mac à publier : VST3, AU et AAX signés (Apple, et PACE pour l'AAX), validés par Apple, dans
# dist/OniriquePunch.vst3.zip. À lancer après la compilation des trois formats dans build-aax (ou dans le dossier COMPIL) :
#   cmake -S . -B build-aax -G Ninja -DCMAKE_BUILD_TYPE=Release -DONIRIQUE_AAX=ON -DPUNCH_COPY_AFTER_BUILD=OFF
#   cmake --build build-aax --target OniriquePunch_VST3 OniriquePunch_AU OniriquePunch_AAX
#   PACE_COMPTE=<compte iLok> PACE_GUIDS=<table des Wrap GUID> NOTAIRE=<profil du trousseau> bash tools/signer-mac.sh
set -euo pipefail
cd "$(dirname "$0")/.."
: "${PACE_COMPTE:?}" "${PACE_GUIDS:?}" "${NOTAIRE:?}"
identity=$(security find-identity -v -p codesigning | sed -nE 's/.*"(Developer ID Application: [^"]+)".*/\1/p' | head -1)
[ -n "$identity" ] || { echo "Pas de certificat Developer ID"; exit 1; }
wraptool=$(ls /Applications/PACEAntiPiracy/Eden/Fusion/Versions/*/bin/wraptool | tail -1)
built="${COMPIL:-build-aax}/OniriquePunch_artefacts/Release"
aax=OniriquePunch.aaxplugin

# Hors du Bureau : iCloud y remet des attributs qui cassent la signature.
staging=$(mktemp -d)
trap 'rm -rf "$staging"' EXIT
mkdir "$staging/pret"

for file in VST3/OniriquePunch.vst3 AU/OniriquePunch.component; do
    out="$staging/pret/$(basename "$file")"
    ditto "$built/$file" "$out"
    xattr -cr "$out"
    codesign --force --timestamp --options runtime -s "$identity" "$out" 2> /dev/null
done

guid=$(awk -F '\t' -v n="$aax" '$1 == n { print $2 }' "$PACE_GUIDS")
[ -n "$guid" ] || { echo "Pas de Wrap GUID pour $aax"; exit 1; }
ditto "$built/AAX/$aax" "$staging/$aax"
xattr -cr "$staging/$aax"
"$wraptool" sign --account "$PACE_COMPTE" --signid "$identity" --wcguid "$guid" --dsig1-compat off \
    --extrasigningoptions "--timestamp --options runtime" --in "$staging/$aax" --out "$staging/pret/$aax" > "$staging/pace.txt" 2>&1 \
    || { cat "$staging/pace.txt"; exit 1; }

ditto -c -k --norsrc "$staging/pret" "$staging/envoi.zip"
xcrun notarytool submit "$staging/envoi.zip" --keychain-profile "$NOTAIRE" --wait | tee "$staging/notaire.txt"
grep -q "status: Accepted" "$staging/notaire.txt"

versions=$(for bundle in "$staging/pret"/*; do
    xcrun stapler staple -q "$bundle" > /dev/null
    codesign --verify --deep --strict "$bundle"
    plutil -extract CFBundleShortVersionString raw "$bundle/Contents/Info.plist"
done | sort -u)
[ "$(echo "$versions" | wc -l)" -eq 1 ] || { echo "Versions différentes : $versions"; exit 1; }
"$wraptool" verify --in "$staging/pret/$aax" > /dev/null
echo "$aax : signature PACE valide"

mkdir -p dist
rm -f "dist/OniriquePunch.vst3.zip"
ditto -c -k --norsrc "$staging/pret" "dist/OniriquePunch.vst3.zip"
echo "dist/OniriquePunch.vst3.zip, version $versions"
