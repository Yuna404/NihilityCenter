# Frees space in the Nix store.
#   --optimise          identical files are kept only once
#   --compression       what btrfs compression spares on the disk of the store, in bytes (as root: only root can read it)
#   [generation...]     these versions of the system go away (as root, through pkexec), then all that nothing uses
# Ends with 1 when nothing was removed, and with 3 when only the end failed.
profile=${NIHILITY_CENTER_PROFILE:-/nix/var/nix/profiles/system}

if [ "${1:-}" = --optimise ]; then
  exec nix-store --optimise -v
fi

if [ "${1:-}" = --compression ]; then
  [ "$EUID" -eq 0 ] || { echo "nihility-center-clean: must run as root" >&2; exit 1; }
  # Nihility Center waits for this line: it means that the password was right.
  echo "nihility-center-activate: start"
  disk=$(findmnt -vrno SOURCE -T /nix/store | tail -n 1)
  # Every folder where this disk is mounted. compsize counts what they share only once.
  places=()
  while read -r source place; do
    if [ "$source" = "$disk" ]; then
      places+=("$(printf %b "$place")")
    fi
  done < <(findmnt -vrno SOURCE,TARGET -t btrfs)
  [ ${#places[@]} -gt 0 ] || { echo "nihility-center-clean: not btrfs" >&2; exit 1; }
  exec nice -n 19 compsize -b -x "${places[@]}"
fi

# ---- Checks ---- #
# Everything is checked before the first one goes away.
current=$(readlink "$profile" || true)
declare -A targets dates
for number in "$@"; do
  link=$profile-$number-link
  if [[ ! $number =~ ^[0-9]{1,9}$ ]] || [ ! -L "$link" ]; then
    echo "nihility-center-clean: not a generation: $number" >&2
    exit 1
  fi
  targets[$number]=$(readlink "$link")
  dates[$number]=$(stat -c %Y "$link")
  for used in /run/current-system /run/booted-system; do
    if [ "${link##*/}" = "${current##*/}" ] || [ "$(readlink -f "$link")" = "$(readlink -f "$used")" ]; then
      echo "nihility-center-clean: in use: $number" >&2
      exit 1
    fi
  done
done

# ---- Generations ---- #
# Nothing is really gone before the store is cleaned: the links can come back.
undo() {
  local number
  for number in "${!targets[@]}"; do
    [ -L "$profile-$number-link" ] || [ ! -e "${targets[$number]}" ] || ln -s "${targets[$number]}" "$profile-$number-link"
    touch -h -d "@${dates[$number]}" "$profile-$number-link" || true
  done
  echo "nihility-center-clean: the generations are back" >&2
  exit 1
}

if [ $# -gt 0 ]; then
  [ "$EUID" -eq 0 ] || { echo "nihility-center-clean: must run as root" >&2; exit 1; }
  # Nihility Center waits for this line: it means that the password was right.
  echo "nihility-center-activate: start"
  nix-env -p "$profile" --delete-generations "$@" || undo
  # The start menu must not offer a version whose files are gone.
  systemd-run --quiet --collect --wait --pipe --service-type=exec --unit="nihility-center-clean-$$" \
    --setenv=LOCALE_ARCHIVE="${LOCALE_ARCHIVE:-}" --setenv=NIXOS_INSTALL_BOOTLOADER=0 \
    "$(readlink -f "$profile")/bin/switch-to-configuration" boot 2>&1 || undo
fi

# ---- Store ---- #
nix-store --gc || exit 3
