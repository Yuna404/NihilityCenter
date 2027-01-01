# The pictures of the installed flakes, taken from what they build, else from their files.
# { "github:owner/project/commit#package": { "icon": "/nix/store/...", "terminal": true, "name": "...", "homepage": "...", "package": "/nix/store/..." } }
{
  lib,
  runCommand,
  jq,
}:
flakes:

runCommand "nihility-center-icons" { nativeBuildInputs = [ jq ]; } ''
  mkdir $out
  {
    : # Without a flake there is nothing else here, and Bash refuses empty braces.
    ${lib.concatStrings (
      lib.imap0 (
        index:
        {
          key,
          source,
          packages,
          homepage,
        }:
        let
          project = lib.elemAt (lib.splitString "/" key) 1;
        in
        ''
          picture=$(bash ${./icons.sh} ${lib.escapeShellArgs ([ project source ] ++ packages)} || true)
          icon=
          if [[ -n $picture ]]; then
            extension=''${picture##*.}
            icon=$out/${toString index}.''${extension,,}
            cp -L "$picture" "$icon"
          fi
          terminal=false
          name=
          ${lib.optionalString (packages != [ ]) ''
            if [[ ! -e ${lib.head packages}/share/applications ]]; then
              terminal=true
            fi
            # The name of the menu, nicer than the one of the package. The shortest file is the application itself.
            name=$(grep -Ls '^NoDisplay=true' ${lib.head packages}/share/applications/*.desktop | awk '{ print length, $0 }' | sort -n | cut -d ' ' -f 2- | head -n 1 | xargs -r -d '\n' sed -n '/^\[Desktop Entry\]/,/^\[Desktop Action/s/^Name=//p' | head -n 1 || true)
          ''}
          jq -n --arg key ${lib.escapeShellArg key} --arg icon "$icon" --argjson terminal "$terminal" --arg name "$name" --arg homepage ${lib.escapeShellArg homepage} \
            --arg package ${lib.escapeShellArg (if packages == [ ] then "" else "${lib.head packages}")} \
            '{ $key, value: { $icon, $terminal, $name, $homepage, $package } }'
        ''
      ) flakes
    )}
  } | jq -s 'from_entries' > $out/index.json
''
