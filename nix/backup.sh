# Saves the folder of a configuration, and puts it back. Runs with the account of the user.
# A backup is a folder with a .backup-date file, and a .backup-pin file when it is pinned.
usage="usage: nihility-center-backup <config> save <backups> [name] [pin] | changes <backup> | prepare <backup> <folder> | finish <folder> <backups>"
config=${1:?$usage}
action=${2:?$usage}
target=${3:?$usage}
keep=10

[ -f "$config/flake.nix" ] || { echo "nihility-center-backup: no configuration in $config" >&2; exit 1; }

# What is never saved, replaced or deleted. "backups" can also be a folder that the configuration uses:
# it is ours when it holds backups or nothing at all.
skip=(--exclude=/.git --exclude=/result --exclude='/result-*' --exclude='/.backup-*')
ours=""
for file in "$config"/backups/*/.backup-date; do
  [ ! -f "$file" ] || ours=yes
done
for file in "$config"/backups/*; do
  [ -e "$file" ] || [ ! -d "$config/backups" ] || ours=yes
done
[ -z "$ours" ] || skip+=(--exclude=/backups)

is_backup() {
  [ -f "$1/.backup-date" ] && [ -f "$1/flake.nix" ] || { echo "nihility-center-backup: not a backup: $1" >&2; exit 1; }
}

# ---- Save ---- #
# Copied under a temporary name first, so a stopped backup never looks complete.
save() {
  local backups=$1 date name number=2
  date=$(date '+%Y-%m-%d %H:%M:%S')
  name=${2//[[:cntrl:]]/}
  # The others are refused on a Windows disk.
  name=${name//[\/\\:*?\"<>|]/-}
  name=${name:0:60}
  while [[ $name == [.[:space:]]* ]]; do name=${name:1}; done
  while [[ $name == *[.[:space:]] ]]; do name=${name%?}; done
  name=${name:-${date//:/-}}

  mkdir -p "$backups"
  partial=$(mktemp -d "$backups/.partial-XXXXXX")
  trap 'rm -rf "$partial"' EXIT
  # 24: an application replaced one of its files at the same moment, the rest is there all the same.
  rsync -rlpt "${skip[@]}" "$config/" "$partial/" || [ $? -eq 24 ]
  # It can hold private things. The folder around it can be one of the user: its rights do not move.
  chmod 700 "$partial"
  # Git can follow a file that it is told to ignore: a restore must follow it too. Without Git, every file counts.
  if git -C "$config" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    git -C "$config" ls-files -ci --exclude-standard -z > "$partial/.backup-forced"
  else
    touch "$partial/.backup-nogit"
  fi
  echo "$date" > "$partial/.backup-date"
  [ -z "${3:-}" ] || touch "$partial/.backup-pin"

  # A name already used becomes "name (2)", nothing is overwritten.
  local free=$name
  while [ -e "$backups/$free" ]; do
    free="$name ($number)"
    number=$((number + 1))
  done
  mv -T "$partial" "$backups/$free"
  echo "$backups/$free"
}

# Only the last backups stay. The pinned ones are never counted or removed.
clean() {
  local file folder
  for file in "$1"/*/.backup-date; do
    folder=${file%/*}
    [ -e "$folder/.backup-pin" ] || printf '%s\t%s\n' "$(< "$file")" "${folder##*/}"
  done | sort | head -n "-$keep" | cut -f2- | while read -r folder; do
    rm -rf "${1:?}/${folder:?}"
  done
}

# ---- Restore ---- #
# The backup becomes a whole flake in another folder: it is built from there, the configuration does not move yet.
prepare() {
  local staging=$2 name path lock
  rm -rf "$staging"
  mkdir -p "$staging"
  rsync -rlp "${skip[@]}" "$1/" "$staging/"
  chmod 700 "$staging"

  # An input that is a folder of this computer has no old version to go back to: Nix takes the one of today.
  lock=$staging/flake.lock
  if [ -f "$lock" ]; then
    jq -r '.nodes as $n | $n[.root].inputs // {} | to_entries[] | select(.value | type == "string")
      | [.key, ($n[.value].original | select(.type == "path") | .path)] | select(.[1]) | @tsv' "$lock" \
      | while IFS=$'\t' read -r name path; do
        [[ $path == /* && -d $path ]] || continue
        jq --arg name "$name" 'del(.nodes[.root].inputs[$name])' "$lock" > "$lock.new"
        mv "$lock.new" "$lock"
      done
  fi

  # With Git, the files that the configuration ignores stay out of the Nix store.
  git -C "$staging" init -q
  if [ -e "$1/.backup-nogit" ]; then
    git -C "$staging" add -Af
  else
    git -C "$staging" add -A
  fi
  if [ -f "$1/.backup-forced" ]; then
    while IFS= read -r -d '' name; do
      [ ! -e "$staging/$name" ] || git -C "$staging" add -f -- "$name"
    done < "$1/.backup-forced"
  fi
}

# The new system runs: the configuration becomes identical to it. The one of before is saved first.
finish() {
  local staging=$1 paths=(.)
  # Nothing to copy: the configuration would be emptied.
  [ -f "$staging/flake.nix" ] || { echo "nihility-center-backup: nothing to finish in $staging" >&2; exit 1; }
  save "$2" before-restore
  chmod --reference="$config" "$staging"
  rsync -rlpc --delete "${skip[@]}" "$staging/" "$config/"
  # A flake only sees the files that git knows.
  if git -C "$config" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    # Git refuses to leave out a folder that it already ignores.
    [ -z "$ours" ] || git -C "$config" check-ignore -q backups || paths+=(':!backups')
    git -C "$config" add -AN -- "${paths[@]}"
    git -C "$staging" ls-files -ci --exclude-standard -z | while IFS= read -r -d '' name; do
      git -C "$config" add -fN -- "$name"
    done
  fi
  # Under another name first: with a power cut, half of it never comes back in the configuration.
  rm -rf "$staging.done"
  mv -T "$staging" "$staging.done"
  rm -rf "$staging.done"
}

# ---- Actions ---- #
case $action in
  save)
    save "$target" "${4:-}" "${5:-}"
    clean "$target"
    ;;
  # One line per file: what rsync would do, a slash, and its name.
  changes)
    is_backup "$target"
    rsync -rlpc -8 --delete --dry-run --out-format='%i/%n' "${skip[@]}" "$target/" "$config/"
    ;;
  prepare)
    is_backup "$target"
    prepare "$target" "${4:?$usage}"
    ;;
  finish) finish "$target" "${4:?$usage}" ;;
  *) echo "$usage" >&2; exit 1 ;;
esac
