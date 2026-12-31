{
  description = "Nihility Store, Center and Customisation, manage NihilityOS and any NixOS without a terminal";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      # Where the first start tells other configurations to download Nihility Center.
      address = "github:Yuna404/NihilityCenter";

      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      open = import ./nix/open.nix { inherit nixpkgs; };
      forAll = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAll (
        pkgs:
        let
          nihility-center-activate = pkgs.callPackage ./nix/activate.nix { };
        in
        {
          inherit nihility-center-activate;
          default = pkgs.callPackage ./nix/package.nix { inherit nihility-center-activate address; };
        }
      );

      nixosModules.default = import ./nix/module.nix { inherit self open; };

      # Reads the list, and loads the modules of its flakes: (inputs.nihility-center.lib.fromList ./nihility-center.json)
      lib.fromList = import ./nix/modules.nix { inherit open; };
    };
}
