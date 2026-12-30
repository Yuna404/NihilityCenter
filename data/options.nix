# Lists the options that a module of a flake adds, for the window that asks about them.
# Runs without any access to the computer, before the user trusts the flake.
{
  flake, # already opened
  kind, # "nixosModules", or the ones of Home Manager
  name,
  nixpkgs, # the locked versions of the configuration
  homeManager ? null,
  system,
  defaults ? true, # some defaults cannot be read alone
}:

let
  source = builtins.fetchTree nixpkgs;
  lib = import (source + "/lib");
  module = flake.${kind}.${name};
  home = builtins.fetchTree homeManager;
  forNixos = kind == "nixosModules";

  options =
    if forNixos then
      (import (source + "/nixos/lib/eval-config.nix") {
        inherit system;
        modules = [
          module
          { system.stateVersion = lib.trivial.release; }
        ];
      }).options
    else
      (import (home + "/modules") {
        pkgs = import source { inherit system; };
        configuration = {
          imports = [ module ];
          home = {
            username = "me";
            homeDirectory = "/home/me";
            stateVersion = lib.trivial.release;
          };
        };
      }).options;

  # The ones of NixOS and Home Manager are left out.
  known = map toString ([ source ] ++ lib.optional (!forNixos) home);
  added =
    option:
    !(lib.any (file: lib.any (path: lib.hasPrefix path (toString file)) known) option.declarations);

  shown =
    option:
    !(option.internal or false)
    && !(option.readOnly or false)
    && (option.visible or true) != false
    && added option;

  collect =
    set:
    lib.concatMap (
      name:
      let
        value = set.${name};
      in
      if name == "_module" || !(lib.isAttrs value) then
        [ ]
      else if lib.isOption value then
        if !shown value then
          [ ]
        # A group of options, like the plugins of an application. Its description is better than the one of its "enable".
        else if value.type.name == "submodule" then
          map (
            option:
            if option.loc == value.loc ++ [ "enable" ] && value ? description then
              option // { inherit (value) description; }
            else
              option
          ) (collect (value.type.getSubOptions value.loc))
        else
          [ value ]
      else
        collect value
    ) (lib.attrNames set);

  # What a simple window can ask. The others are written by hand.
  simple =
    type:
    let
      inner = simple type.nestedTypes.elemType;
    in
    if type.name == "bool" then
      { type = "bool"; }
    else if type.name == "enum" then
      {
        type = "choice";
        values = lib.filter (value: lib.isString value || lib.isInt value) (
          type.functor.payload.values or type.functor.payload
        );
      }
    else if type.name == "nullOr" then
      inner // { empty = true; }
    else if
      lib.elem type.name [
        "str"
        "singleLineStr"
        "nonEmptyStr"
        "separatedString"
      ]
      || lib.hasPrefix "strMatching" type.name
    then
      { type = "text"; }
    else if
      lib.elem type.name [
        "int"
        "intBetween"
        "positiveInt"
        "unsignedInt"
      ]
      || lib.hasPrefix "unsignedInt" type.name
      || lib.hasPrefix "signedInt" type.name
    then
      { type = "number"; }
    else
      { type = "other"; };

  text = value: if lib.isString value then value else value.text or "";
  plain = value: lib.isBool value || lib.isString value || lib.isInt value;
in
map (
  option:
  let
    value = builtins.tryEval option.default;
    readable =
      defaults && option ? default && !(option ? defaultText) && value.success && plain value.value;
  in
  simple option.type
  // {
    path = option.loc;
    description = builtins.unsafeDiscardStringContext (text (option.description or ""));
    # Some modules fill their own options.
    required = !(option ? default) && !(option ? defaultText) && !(defaults && option.isDefined);
  }
  // lib.optionalAttrs readable { default = value.value; }
  // lib.optionalAttrs (option ? defaultText) {
    defaultText = builtins.unsafeDiscardStringContext (text option.defaultText);
  }
) (collect options)
