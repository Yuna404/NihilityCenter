# Frees space in the Nix store.
#   --optimise          identical files are kept only once
#   --compression       what btrfs compression spares on the disk of the store, in bytes (as root: only root can read it)
#   --keep <3-99|all> [generation...]   from now on, this many versions of the system stay. The ones given go away.
#   --old               the ones beyond that number go away, without cleaning the store. Nothing without a number.
#   [generation...]     these versions of the system go away (as root, through pkexec), then all that nothing uses
# Ends with 1 when nothing was removed, and with 3 when only the end failed.
profile=${NIHILITY_CENTER_PROFILE:-/nix/var/nix/profiles/system}
# "keep": the number chosen by the user. "before": the version that ran before the last change, written by activate.sh.
state=${NIHILITY_CENTER_STATE:-/var/lib/nihility-center}
run=${NIHILITY_CENTER_RUN:-/run}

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

# One at a time: the start menu cannot be written twice at once, and a version must not leave under the feet of the other.
if [ "$EUID" -eq 0 ]; then
  exec 9> "$run/nihility-center-clean.lock"
  flock -w 120 9 || { echo "nihility-center-clean: another clean-up is still running" >&2; exit 1; }
fi

# ---- Number To Keep ---- #
keep=""
if [ "${1:-}" = --keep ]; then
  keep=${2:-}
  if [[ ! $keep =~ ^([3-9]|[1-9][0-9]|all)$ ]]; then
    echo "nihility-center-clean: not a number to keep: $keep" >&2
    exit 1
  fi
  shift 2
fi

old=""
if [ "${1:-}" = --old ]; then
  old=yes
  limit=$(cat "$state/keep" 2>/dev/null || true)
  [[ $limit =~ ^([3-9]|[1-9][0-9])$ ]] || exit 0
  before=$(cat "$state/before" 2>/dev/null || true)
  # The ones in use and the one of before always stay, they are part of the number. Then the newest ones.
  # src/storage.cpp says the same to the user.
  used=()
  others=()
  mapfile -t numbers < <(for link in "$profile"-*-link; do
    number=${link#"$profile-"}
    echo "${number%-link}"
  done | grep -xE '[0-9]{1,9}' | sort -rn)
  for number in "${numbers[@]}"; do
    target=$(readlink -f "$profile-$number-link")
    if [ "$target" = "$(readlink -f "$profile")" ] || [ "$target" = "$(readlink -f "$run/current-system")" ] \
      || [ "$target" = "$(readlink -f "$run/booted-system")" ] || [ "$number" = "$before" ]; then
      used+=("$number")
    else
      others+=("$number")
    fi
  done
  room=$((limit > ${#used[@]} ? limit - ${#used[@]} : 0))
  set -- "${others[@]:$room}"
  [ $# -gt 0 ] || exit 0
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
  for used in "$run/current-system" "$run/booted-system"; do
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

if [ $# -gt 0 ] || [ -n "$keep" ]; then
  [ "$EUID" -eq 0 ] || { echo "nihility-center-clean: must run as root" >&2; exit 1; }
  # Nihility Center waits for this line: it means that the password was right.
  echo "nihility-center-activate: start"
fi
if [ $# -gt 0 ]; then
  nix-env -p "$profile" --delete-generations "$@" || undo
  # The start menu must not offer a version whose files are gone.
  systemd-run --quiet --collect --wait --pipe --service-type=exec --unit="nihility-center-clean-$$" \
    --setenv=LOCALE_ARCHIVE="${LOCALE_ARCHIVE:-}" --setenv=NIXOS_INSTALL_BOOTLOADER=0 \
    "$(readlink -f "$profile")/bin/switch-to-configuration" boot 2>&1 || undo
fi

if [ -n "$keep" ]; then
  mkdir -p "$state"
  echo "$keep" > "$state/keep"
fi
if [ -n "$old" ] || { [ -n "$keep" ] && [ $# -eq 0 ]; }; then
  exit 0
fi

# ---- Store ---- #
[ "$EUID" -ne 0 ] || exec 9>&-
nix-store --gc || exit 3
