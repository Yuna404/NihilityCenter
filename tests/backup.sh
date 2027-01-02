#!/usr/bin/env bash
# A backup, damage, then a restore: the configuration comes back identical, with Git and without it.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export HOME=$work GIT_CONFIG_NOSYSTEM=1
tool() { bash -euo pipefail "$here/nix/backup.sh" "$work/config" "$@"; }
changes() { tool changes "$1" | sed "/\/\.\/$/d"; } # without the folder itself, whose rights are closed
same() { diff -r --exclude=.git --exclude='.backup-*' --exclude=result "$1" "$2"; }
fail() { echo "backup.sh: $1" >&2; exit 1; }

for git in yes ""; do
  rm -rf "$work/config" "$work/backups" "$work/first"
  mkdir -p "$work/config/modules/a b"
  cd "$work/config"
  echo '{ }' > flake.nix
  printf 'été\n' > "modules/a b/é.nix"
  echo secret > ignored.txt
  echo forced > forced.txt
  ln -s flake.nix link
  chmod +x flake.nix
  printf 'ignored.txt\nforced.txt\n' > .gitignore
  if [ -n "$git" ]; then
    git init -q
    git add -A
    git add -f forced.txt
  fi
  cp -a "$work/config" "$work/first"

  first=$(tool save "$work/backups" 'my/name: "1" ')
  [ "$first" = "$work/backups/my-name- -1-" ] || fail "strange name: $first"
  [ -z "$(changes "$first")" ] || fail "a new backup is already different"
  [ "$(tool save "$work/backups" 'my/name: "1" ')" = "$first (2)" ] || fail "a backup was replaced"

  # Damage: changed, deleted, added.
  echo broken > flake.nix
  rm -r modules
  echo new > new.nix
  [ "$(changes "$first" | wc -l)" -ge 4 ] || fail "the changes are not seen"

  tool prepare "$first" "$work/staging"
  grep -q broken flake.nix || fail "the configuration moved before the end"
  tool finish "$work/staging" "$work/backups" > /dev/null
  same "$work/first" "$work/config" || fail "the restore is not identical"
  [ -x flake.nix ] && [ -L link ] || fail "the rights or the links are lost"
  [ ! -e "$work/staging" ] || fail "the other folder stays"
  grep -q broken "$work/backups/before-restore/flake.nix" || fail "the one of before is not saved"
  if [ -n "$git" ]; then
    git ls-files --error-unmatch forced.txt "modules/a b/é.nix" > /dev/null || fail "Git does not follow a file anymore"
    ! git ls-files --error-unmatch ignored.txt 2> /dev/null || fail "Git follows an ignored file"
  fi

  # Nothing to finish: nothing is emptied.
  mkdir "$work/nothing"
  ! tool finish "$work/nothing" "$work/backups" 2> /dev/null || fail "an empty folder was put in the configuration"
  rmdir "$work/nothing"
  same "$work/first" "$work/config" || fail "the configuration was emptied"

  # Ten stay, and the pinned one is not counted.
  pinned=$(tool save "$work/backups" pinned pin)
  for number in $(seq 14); do tool save "$work/backups" "n$number" > /dev/null; done
  [ "$(find "$work/backups" -mindepth 1 -maxdepth 1 | wc -l)" = 11 ] && [ -d "$pinned" ] || fail "the wrong backups were deleted"
done
