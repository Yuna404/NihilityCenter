#!/bin/sh
cd "$FAKE_DMS" || exit 1
shift 2
default() { case $1 in currentThemeName) echo purple;; currentThemeCategory) echo generic;; matugenScheme) echo scheme-tonal-spot;; iconThemeDark) echo "System Default";; *) ;; esac; }
dump() { printf '{"configVersion":"1"'; for f in "$1".*; do [ -e "$f" ] && printf ',"%s":"%s"' "${f#*.}" "$(cat "$f")"; done; echo '}'; }
case "$1 $2" in
  "settings dump") dump set ;;
  "settings dumpSession") dump ses ;;
  "settings get") if [ -e "set.$3" ]; then printf '"%s"\n' "$(cat "set.$3")"; else printf '"%s"\n' "$(default "$3")"; fi ;;
  "settings set") echo "$4" > "set.$3"; echo SETTINGS_SET_SUCCESS ;;
  "wallpaper set") echo "$3" > ses.wallpaperPath; echo "SUCCESS: set" ;;
  "theme getMode") echo dark ;;
esac
