# Opens a flake of the list. "follow" gives it the nixpkgs of the configuration instead of its own:
# the libraries are shared, which takes much less space.
{ nixpkgs }:
name: settings:

let
  # The same commit, asked to git. Forge::opened of the window does the same.
  # "submodules=1" is needed even when the flake asks for them: after its archive, Nix would reuse that one.
  part = builtins.elemAt (
    builtins.match "(github|gitlab|codeberg):([^/]+/[^/]+)/([0-9a-f]{40})([?]dir=(.+))?" name
  );
  folder = if part 4 == null then "" else "&dir=${part 4}";
  site = if part 0 == "codeberg" then "codeberg.org" else "${part 0}.com";
  git = builtins.getFlake "git+https://${site}/${part 1}?rev=${part 2}&shallow=1&submodules=1${folder}";

  # Codeberg is not known by Nix. The archives of the others are faster, but they never have the submodules.
  archive = builtins.getFlake name;
  submodules = (import (archive.outPath + "/flake.nix")).inputs.self.submodules or false;
  flake = if part 0 == "codeberg" || submodules then git else archive;
  follow = builtins.any (setting: setting.path == [ "follow" ] && setting.value) settings;

  # The same thing Nix does to open a flake, with another nixpkgs.
  inputs = flake.inputs // {
    inherit nixpkgs;
  };
  outputs = (import (flake.outPath + "/flake.nix")).outputs (inputs // { self = shared; });
  shared =
    outputs
    // flake.sourceInfo
    // {
      inherit (flake) outPath sourceInfo;
      inherit inputs outputs;
      _type = "flake";
    };
in
if follow && flake.inputs ? nixpkgs then shared else flake
