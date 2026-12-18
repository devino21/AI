#!/usr/bin/env bash
# Exercise the installer and the menu's CLI without touching the real desktop.
set -euo pipefail
cd "$(dirname "$0")/.."
sandbox=$(mktemp -d)
trap 'rm -rf -- "$sandbox"' EXIT
export HOME="$sandbox/test home" HYPRLAND_INSTANCE_SIGNATURE=fixture
export PATH="$sandbox/bin:$PATH"
config="$HOME/.config/hypr/hyprland.lua"
dest="$HOME/.config/hypr/OmaKeepOnScreen"
menu="$HOME/.config/omarchy/extensions/omarchy-menu.jsonc"
mkdir -p "$sandbox/bin" "$(dirname "$config")" "$(dirname "$menu")"
cat > "$sandbox/bin/hyprctl" <<'MOCK'
#!/usr/bin/env bash
dir="$HOME/.config/hypr/OmaKeepOnScreen"
case "$1" in
    reload) [[ -z ${RELOAD_FAIL:-} ]] || exit 1; echo ok ;;
    configerrors) echo ok ;;
    repl)
        [[ -z ${REPL_FAIL:-} ]] || exit 1
        if [[ -n ${NOT_LOADED:-} ]]; then echo nil; exit 0; fi
        if [[ -e "$dir/disabled" ]]; then echo nil
        elif [[ "$2" == *version* ]]; then echo v0.4
        elif [[ -e "$dir/mode" ]]; then cat "$dir/mode"
        else echo snap
        fi ;;
    *) exit 1 ;;
esac
MOCK
chmod +x "$sandbox/bin/hyprctl"

reject() {
    if "$@" >"$sandbox/log" 2>&1; then
        echo "Unexpected success: $*" >&2
        exit 1
    fi
}

printf '%s\n' '-- before' '' '-- user settings' > "$config"
cp "$config" "$sandbox/original.lua"
# A failed first load must leave neither a dangling require nor a menu entry.
reject env NOT_LOADED=1 bash install
cmp "$config" "$sandbox/original.lua"
[[ ! -e $menu && ! -e $dest/load.lua && ! -e $dest/control ]]
printf '%s\n' '{' '  // other extension' '  "personal": {"label":"Personal"}' '}' > "$menu"
cp "$menu" "$sandbox/original.jsonc"
reject bash install --unknown
bash install
for backup in "$config".bak.*; do cmp "$sandbox/original.lua" "$backup"; done
cmp "$sandbox/original.jsonc" "$menu".bak.*
cmp load.lua "$dest/load.lua"
cmp geometry.lua "$dest/geometry.lua"
[[ $("$dest/control" mode) == snap ]]
[[ $("$dest/control" status) == 'OmaKeepOnScreen is on: Mode: Snap Back (v0.4)' ]]
lua tests/events_test.lua snap
reject "$dest/control" mode bogus
reject env REPL_FAIL=1 "$dest/control" status
"$dest/control" off
lua tests/events_test.lua off
reject "$dest/control" enabled
"$dest/control" mode leave
bash install
[[ $("$dest/control" mode) == leave && -f "$dest/disabled" ]]
"$dest/control" on
lua tests/events_test.lua leave
"$dest/control" enabled
"$dest/control" mode titlebar
lua tests/events_test.lua titlebar
[[ $(grep -Fc 'require("hypr.OmaKeepOnScreen.load")' "$config") == 1 ]]
[[ $(grep -Fc '"setup.omakeeponscreen' "$menu") == 6 ]]
grep -F '"setup.omakeeponscreen' "$menu" | cmp menu.jsonc -

# A broken marker in either file must stop both actions before any writes.
for file in "$config" "$menu"; do
    cp "$file" "$sandbox/intact"
    sed -i '/<<< OmaKeepOnScreen <<</d' "$file"
    cp "$menu" "$sandbox/menu"
    cp "$config" "$sandbox/config"
    reject bash install --uninstall
    reject bash install
    cmp "$menu" "$sandbox/menu"
    cmp "$config" "$sandbox/config"
    cp "$sandbox/intact" "$file"
done

cp "$menu" "$sandbox/menu"
cp "$config" "$sandbox/config"
printf '\n-- previous installation\n' >> "$dest/load.lua"
cp "$dest/load.lua" "$sandbox/previous.lua"
reject env RELOAD_FAIL=1 bash install
cmp "$dest/load.lua" "$sandbox/previous.lua"
cmp "$menu" "$sandbox/menu"
cmp "$config" "$sandbox/config"
[[ $("$dest/control" mode) == titlebar ]]
reject env RELOAD_FAIL=1 bash install --uninstall
cmp "$menu" "$sandbox/menu"
cmp "$config" "$sandbox/config"
[[ -x "$dest/control" ]]

touch "$dest/notes"
bash install --uninstall
cmp "$config" "$sandbox/original.lua"
cmp "$menu" "$sandbox/original.jsonc"
[[ -e "$dest/notes" && ! -e "$dest/control" && ! -e "$dest/mode" ]]
reject bash install --uninstall
printf '{}\n' > "$menu"
bash install
grep -Fq '"setup.omakeeponscreen"' "$menu"
bash install --uninstall
[[ $(tr -d '[:space:]' < "$menu") == '{}' ]]
echo 'Installer, control and window event checks passed.'
