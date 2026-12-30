# The flakes that need more than a package: their module brings the services, the hardware rules and the settings.
# Outside of the main module, because "imports" cannot read the configuration.
{ open }:
path:
{
  config,
  lib,
  options,
  ...
}:

let
  list = if builtins.pathExists path then builtins.fromJSON (builtins.readFile path) else { };

  # What reads the Flathub part of the list. Downloaded only when Flatpak is chosen, always this version.
  flatpak = "github:gmodena/nix-flatpak/02656785ab214fa1c9655f1beaaf0269eeeec2ca";

  # "github:owner/project/commit?dir=folder#nixosModules.default"
  read =
    name:
    let
      parts = builtins.match "([^#]+)#(nixosModules|homeModules|homeManagerModules)[.](.+)" name;
      part = builtins.elemAt parts;
      wanted = list.settings.${name} or [ ];
      module = (open (part 0) wanted).${part 1}.${part 2} or null;
    in
    if parts == null then
      [ ]
    else if module == null then
      lib.warn "nihility-center: ${name} is not available, it is skipped" [ ]
    else
      lib.singleton {
        system = part 1 == "nixosModules";
        inherit module;
        # Only what was changed in the window.
        settings = map (setting: setting // { inherit name; }) (
          builtins.filter (setting: setting.path != [ "follow" ]) wanted
        );
      };
  found = lib.partition (one: one.system) (lib.concatMap read (list.flakes or [ ]));

  # Whether an option is still there. Inside free values, everything is accepted.
  exists =
    set: path:
    if path == [ ] then
      true
    else if lib.isOption set then
      set.type.name != "submodule"
      || (
        let
          inner = set.type.getSubOptions set.loc;
        in
        inner ? _freeformOptions || exists inner path
      )
    else
      set ? ${builtins.head path} && exists set.${builtins.head path} (builtins.tail path);

  # A setting that a new version dropped is skipped with a warning, it must not stop the rebuild.
  apply =
    options: modules:
    let
      settings = lib.concatMap (one: one.settings) modules;
    in
    map (
      setting: lib.optionalAttrs (exists options setting.path) (lib.setAttrByPath setting.path setting.value)
    ) settings
    ++ [
      {
        warnings = map (
          setting:
          "nihility-center: ${setting.name} has no option ${lib.concatStringsSep "." setting.path} anymore, it is skipped"
        ) (builtins.filter (setting: !(exists options setting.path)) settings);
      }
    ];
in
{
  imports =
    map (one: one.module) found.right
    ++ lib.optional (
      builtins.elem "flatpak" (list.services or [ ])
      # "own": the configuration already had nix-flatpak, only turned off. Twice would stop the build.
      && !builtins.any (setting: setting.path == [ "own" ] && setting.value) (list.settings.flatpak or [ ])
    ) (open flatpak [ ]).nixosModules.nix-flatpak;

  config = lib.mkMerge (
    [
      {
        programs.nihility-center = {
          list = lib.mkDefault path;
          modules = true;
        };
      }
      (lib.optionalAttrs (options ? home-manager && found.wrong != [ ]) {
        home-manager.users.${config.programs.nihility-center.user} =
          { options, ... }:
          {
            imports = map (one: one.module) found.wrong;
            config = lib.mkMerge (apply options found.wrong);
          };
      })
    ]
    ++ apply options found.right
  );
}
