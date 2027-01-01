{
  description = "modules = [ } in a text, and ${"{"}";
  # inputs = { nothing = true; };
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs"; /* } */
  };
  outputs = { nixpkgs, ... }:
    let
      text = ''
        nixosSystem { modules = [ ''${ ]; }
      '';
    in {
      nixosConfigurations = {
        other = nixpkgs.lib.nixosSystem { modules = [ ./other.nix ]; };
        pc = nixpkgs.lib.nixosSystem {
          modules = [
            ./configuration.nix # ]
            { networking.hostName = "pc"; }
          ];
        };
      };
    };
}
