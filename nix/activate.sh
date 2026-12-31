# Switches to a system that is already built. Runs as root, through pkexec.
#   <system> [generation]   with a number, this generation is used again: no new one is made
# Ends with 100 when the new system waits for a restart.
system=${1:-}
number=${2:-}
profile=/nix/var/nix/profiles/system

# ---- Checks ---- #
# Only a NixOS system that is in the store.
if [[ ! $system =~ ^/nix/store/[a-z0-9]{32}-nixos-system-[A-Za-z0-9.+_-]+$ ]] \
  || [ ! -x "$system/bin/switch-to-configuration" ] || ! nix-store --check-validity "$system"; then
  echo "nihility-center-activate: not a NixOS system: $system" >&2
  exit 2
fi
if [ -n "$number" ] && { [[ ! $number =~ ^[0-9]{1,9}$ ]] || [ "$(readlink -f "$profile-$number-link")" != "$system" ]; }; then
  echo "nihility-center-activate: not this generation: $number" >&2
  exit 2
fi
[ "$EUID" -eq 0 ] || { echo "nihility-center-activate: must run as root" >&2; exit 2; }

# Nihility Center can be closed or crash: what is written to it must not stop the change halfway.
trap '' PIPE
# Held until the end: a Nihility Center that opens meanwhile waits before it repairs anything (helperRuns in src/store.cpp).
exec 8> /run/nihility-center-activate.lock
flock -w 60 8 || true

# Nihility Center waits for this line: it means that the password was right.
echo "nihility-center-activate: start"

# ---- Switch ---- #
# In its own service, so it finishes even when Nihility Center is closed.
run() {
  systemd-run --quiet --collect --wait --pipe --service-type=exec --unit="nihility-center-$1-$$" \
    --setenv=LOCALE_ARCHIVE="${LOCALE_ARCHIVE:-}" --setenv=NIXOS_INSTALL_BOOTLOADER=0 \
    "$system/bin/switch-to-configuration" "$1" 2>&1
}

# Without the restart, the open session would close: its desktop or its login screen leaves.
sessions=/etc/nihility-center/sessions
action=switch
if [ -r "$sessions" ] && [ -r "$system$sessions" ] \
  && { grep -qvxFf "$system$sessions" "$sessions" || grep "^login " "$system$sessions" | grep -qvxFf "$sessions"; }; then
  action=boot
fi

# The old versions of the last change are still leaving: the start menu cannot be written twice at once.
for _ in {1..60}; do
  [ "$(systemctl show -P ActiveState nihility-center-old.service)" = activating ] || break
  sleep 1
done

# The user can have chosen how many versions stay, see clean.sh. The one of before is not lost.
tidy() {
  local now
  now=$(readlink "$profile")
  if [ -n "$before" ] && [ "$now" != "${profile##*/}-$before-link" ]; then
    mkdir -p /var/lib/nihility-center && echo "$before" > /var/lib/nihility-center/before
  fi
  systemctl start nihility-center-old.service 2>/dev/null || true
}

previous=$(readlink -f "$profile")
before=$(readlink "$profile" || true)
if [[ $before =~ system-([0-9]+)-link$ ]]; then before=${BASH_REMATCH[1]}; else before=""; fi
log=$(mktemp)
trap 'rm -f "$log"' EXIT

if [ -n "$number" ]; then
  nix-env -p "$profile" --switch-generation "$number"
else
  nix-env -p "$profile" --set "$system"
fi
code=0
run "$action" | tee -p "$log" || code=$?
if [ "$code" -eq 0 ] && [ "$action" = boot ]; then
  tidy
  exit 100
fi

# 4: the system is in place but a service did not start, 100: it asks for a restart.
case $code in
  0 | 4)
    tidy
    exit 0
    ;;
  100)
    tidy
    exit 100
    ;;
esac

# A new kernel cannot replace the running one: the system is ready for the next start.
if grep -qi "pre-switch check" "$log"; then
  if run boot | tee -p -a "$log"; then
    tidy
    exit 100
  fi
fi

echo "nihility-center-activate: going back to the previous system" >&2 || true
if [ -n "$number" ] && [ -n "$before" ]; then
  nix-env -p "$profile" --switch-generation "$before"
else
  nix-env -p "$profile" --set "$previous"
fi
system=$previous
run switch | tee -p -a "$log" || true
exit 1
