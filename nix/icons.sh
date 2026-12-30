# Finds the picture of a flake: icons.sh "project name" "source folder" [package folder...]
# Prints the path of a .png or .svg, or nothing. It never fails: a picture must not stop a rebuild.

project=${1,,}
project=${project%[-._]nix}
source=$2
shift 2

# Only a real picture that is not too heavy for a card.
usable() {
  [[ -f $1 && $(stat -Lc %s "$1") -lt 2000000 ]] || return 1
  case ${1,,} in
    *.png) [[ $(head -c 4 "$1" | tail -c 3) == PNG ]] ;;
    *.svg) grep -qi '<svg' "$1" ;;
    *) return 1 ;;
  esac 2> /dev/null
}

# The first usable path of the list wins.
first() {
  local path
  while IFS= read -r path; do
    if usable "$path"; then
      printf '%s\n' "$path"
      exit 0
    fi
  done
}

# "Icon=" of the menu entries: the application itself says which one it is.
names() {
  find -L "$@" -name '*.desktop' -type f 2> /dev/null | sort | while IFS= read -r entry; do
    sed -n 's/^Icon=//p' "$entry" | head -n 1
  done | awk 'NF && !seen[$0]++'
}

# ---- What Was Built ---- #
for package in "$@"; do
  while IFS= read -r name; do
    [[ $name == /* ]] && first <<< "$name"
    name=${name##*/}
    name=${name%.png}
    name=${name%.svg}
    # The big drawings first, a small one is blurry on a card.
    for size in 256x256 128x128 512x512 scalable 1024x1024 96x96 64x64 ''; do
      first < <(find -L "$package/share/icons" "$package/share/pixmaps" -path "*$size*" \( -name "$name.png" -o -name "$name.svg" \) 2> /dev/null | sort)
    done
  done < <(names "$package/share/applications")
done

# ---- The Files of the Project ---- #
files=$(find "$source" \( -name node_modules -o -name 'test*' -o -name vendor -o -name third_party -o -name 'example*' \) -prune \
  -o -type f \( -iname '*.png' -o -iname '*.svg' \) -print 2> /dev/null | awk '{ print gsub("/", "/"), $0 }' | sort -n | cut -d ' ' -f 2-)

# Among them, the ones with this name, whatever the case and the separators.
called() {
  awk -v wanted="$1" 'BEGIN { gsub(/[^a-z0-9]/, "", wanted) } {
    name = tolower($0); sub(/.*\//, "", name); sub(/\.(png|svg)$/, "", name); gsub(/[^a-z0-9]/, "", name)
    if (wanted != "" && name == wanted) print
  }' <<< "$files"
}

while IFS= read -r name; do
  [[ $name == *[/@\$]* ]] && continue
  for end in '' icon logo; do
    first < <(called "${name,,}$end")
  done
done < <(names "$source")
for name in "$project" "${project}icon" "${project}logo" icon appicon logo; do
  first < <(called "$name")
done
exit 0
