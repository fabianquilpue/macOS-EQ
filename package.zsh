#!/bin/zsh
# Build a standalone, offline macOS EQ payload from the local Intel executable.
set -eu
export LC_ALL=C
cd "${0:A:h}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export COPYFILE_DISABLE=1
tar -czf "$work/payload" eq install uninstall 'macOS EQ.command' LICENSE README.md Login.tar.gz
checksum=$(shasum -a 256 "$work/payload" | cut -d' ' -f1)
mkdir -p dist
out='dist/Install macOS EQ.command'
cat > "$work/installer" <<'SCRIPT'
#!/bin/zsh
set -eu
export LC_ALL=C
umask 077
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
destination="${HOME:A}/Applications/macOS EQ"
commandFile="$HOME/.local/bin/eq"
/usr/bin/openssl base64 -d -out "$work/payload" <<'ARCHIVE'
SCRIPT
/usr/bin/openssl base64 -in "$work/payload" >> "$work/installer"
printf '\nARCHIVE\nexpected=%s\n' "$checksum" >> "$work/installer"
cat >> "$work/installer" <<'SCRIPT'
actual=$(shasum -a 256 "$work/payload" | cut -d' ' -f1)
[[ "$expected" == "$actual" ]] || { echo "Damaged installer."; exit 1; }
mkdir "$work/app"
tar -xzf "$work/payload" -C "$work/app"
for file in eq install uninstall 'macOS EQ.command'; do
 [[ -x "$work/app/$file" ]] || { echo "Missing executable: $file"; exit 1; }
done
if [[ ${1:-} == --check ]]; then
 echo "Payload verified. No installation performed."
 exit 0
fi
if [[ -e "$commandFile" || -L "$commandFile" ]]; then
 [[ -L "$commandFile" && "$(readlink "$commandFile")" == "$destination/eq" ]] || {
  echo "Existing eq command left unchanged: $commandFile"; exit 1
 }
fi
if [[ ! -d /Library/Audio/Plug-Ins/HAL/BlackHole2ch.driver && ! -x /usr/local/bin/brew ]]; then
 echo "Install BlackHole 2ch from https://existential.audio/blackhole/ before running this installer."
 exit 1
fi
if [[ -e "$destination" || -L "$destination" ]]; then
 [[ ! -L "$destination" && -f "$destination/.eq-installer" ]] || {
  echo "Existing folder left unchanged: $destination"; exit 1
 }
 for file in install uninstall 'macOS EQ.command' LICENSE README.md Login.tar.gz eq; do
  [[ ! -d "$destination/$file" && ! -L "$destination/$file" ]] || { echo "Unexpected destination: $file"; exit 1; }
 done
 for file in install uninstall 'macOS EQ.command' LICENSE README.md Login.tar.gz eq; do
  mv -f "$work/app/$file" "$destination/$file"
 done
else
 mkdir -p "$HOME/Applications"
 touch "$work/app/.eq-installer"
 mv "$work/app" "$destination"
fi
"$destination/install"
echo "Select your stereo output in Sound, then open $destination/macOS EQ.command."
SCRIPT
chmod 755 "$work/installer"
"$work/installer" --check
mv "$work/installer" "$out"
