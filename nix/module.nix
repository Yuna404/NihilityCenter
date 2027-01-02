{ self, open }:
{
  config,
  lib,
  options,
  pkgs,
  ...
}:

let
  cfg = config.programs.nihility-center;
  list = if builtins.pathExists cfg.list then lib.importJSON cfg.list else { };

  # The versions that this system is built with.
  lock = lib.foldl' (folder: _: dirOf folder) cfg.list (lib.splitString "/" cfg.listName) + "/flake.lock";

  # These need more than a package, NixOS has an option for them.
  modules = {
    steam = "steam";
    gamemode = "gamemode";
    gamescope = "gamescope";
    "kdePackages.kdeconnect-kde" = "kdeconnect";
  };
  # Flathub needs nix-flatpak, and Flatpak turned on. Nihility Center blocks it otherwise.
  flathub =
    if !(options ? services.flatpak.packages) then
      "no-nix-flatpak"
    else if !config.services.flatpak.enable then
      "no-flatpak"
    else
      "ready";

  wanted = list.nixpkgs or [ ];
  packages = builtins.filter (name: !(modules ? ${name})) wanted;

  # The other channels of the list, each at one exact version. Without a channel, a package uses this nixpkgs.
  channels = map (channel: {
    inherit (channel) apps;
    pkgs = import (builtins.getFlake "github:NixOS/nixpkgs/${channel.commit}").outPath {
      inherit (pkgs.stdenv.hostPlatform) system;
      inherit (config.nixpkgs) config;
    };
  }) (lib.attrValues (list.channels or { }));
  origin = name: (lib.findFirst (channel: builtins.elem name channel.apps) { inherit pkgs; } channels).pkgs;

  # A package that disappeared or is blocked is skipped, it must not stop an update.
  resolve = name: check name (lib.attrByPath (lib.splitString "." name) null (origin name));

  # "github:owner/project/commit#package": the commit never changes, so nothing goes in flake.nix.
  fromFlake =
    name:
    let
      parts = lib.splitString "#" name;
      flake = open (builtins.head parts) (list.settings.${name} or [ ]);
    in
    check name (flake.packages.${pkgs.stdenv.hostPlatform.system}.${lib.last parts} or null);

  # The others are modules, modules.nix loads them.
  fromFlakes = builtins.filter (
    name: builtins.match "[^#]+#(nixosModules|homeModules|homeManagerModules)[.].+" name == null
  ) (list.flakes or [ ]);
  # The hardware rules of a package, when the user accepted them.
  hardware = builtins.filter (
    name: lib.any (setting: setting.path == [ "udev" ] && setting.value) (list.settings.${name} or [ ])
  ) fromFlakes;

  # The services of a package that the user wants with the graphical session.
  started = lib.concatMap (
    name:
    map (setting: lib.last setting.path) (
      builtins.filter (setting: builtins.head setting.path == "start" && setting.value) (
        list.settings.${name} or [ ]
      )
    )
  ) fromFlakes;
  # What each package can start, read while building: Nihility Center shows it as boxes to tick.
  services = pkgs.runCommand "nihility-center-services.json" { nativeBuildInputs = [ pkgs.jq ]; } ''
    {
      : # Without a flake there is nothing else here, and Bash refuses empty braces.
      ${lib.concatMapStrings (
        name:
        lib.concatMapStrings (package: ''
          for unit in ${package}/share/systemd/user/*.service; do
            # Without WantedBy, or with an @, it is not made to be started like this.
            if [[ $unit != *@.service ]] && grep -qs ^WantedBy= "$unit"; then
              jq -n --arg key ${lib.escapeShellArg name} --arg name "$(basename "$unit")" \
                --arg text "$(sed -n 's/^Description=//p' "$unit" | head -n 1)" '{ $key, $name, $text }'
            fi
          done
        '') (fromFlake name)
      ) fromFlakes}
    } | jq -s 'group_by(.key) | map({ key: .[0].key, value: map({ name, text }) }) | from_entries' > $out
  '';

  # Their pictures, for the cards of the Flakes page.
  icons = pkgs.callPackage ./icons.nix { } (
    map (name: {
      key = name;
      # The whole project: outPath stops at the folder of flake.nix.
      source =
        (open (builtins.head (lib.splitString "#" name)) (list.settings.${name} or [ ])).sourceInfo.outPath;
      packages = lib.optionals (builtins.elem name fromFlakes) (fromFlake name);
      homepage = lib.concatMapStrings (
        package:
        let
          address = builtins.tryEval (package.meta.homepage or "");
        in
        if address.success && builtins.isString address.value then address.value else ""
      ) packages;
    }) (if cfg.modules then list.flakes or [ ] else fromFlakes)
  );

  # Tailscale, virtual machines, printers...
  background = import ./services.nix {
    inherit
      config
      lib
      options
      pkgs
      list
      ;
    inherit (cfg) user;
  };

  # The binary caches of the flakes, accepted one by one in Nihility Center.
  caches = lib.partition (lib.hasPrefix "https://") (
    lib.unique (lib.concatLists (lib.attrValues (list.caches or { })))
  );

  check =
    name: package:
    let
      usable = builtins.tryEval (lib.isDerivation package && package.drvPath != "");
    in
    if usable.success && usable.value then
      [ package ]
    else
      lib.warn "nihility-center: ${name} is not available, it is skipped" [ ];
in
{
  options.programs.nihility-center = {
    enable = lib.mkEnableOption "Nihility Center, which manages the applications and the system";

    package = lib.mkOption {
      type = lib.types.package;
      default = self.packages.${pkgs.stdenv.hostPlatform.system}.default;
      description = "The Nihility Center package.";
    };

    user = lib.mkOption {
      type = lib.types.str;
      example = "me";
      description = "The user who gets the applications. The system itself stays untouched.";
    };

    flake = lib.mkOption {
      type = lib.types.str;
      example = "/home/me/NixOS";
      description = "Folder of the NixOS configuration.";
    };

    host = lib.mkOption {
      type = lib.types.str;
      default = config.networking.hostName;
      defaultText = lib.literalExpression "config.networking.hostName";
      description = "Name of the configuration in nixosConfigurations.";
    };

    list = lib.mkOption {
      type = lib.types.path;
      example = lib.literalExpression "./nihility-center.json";
      description = "The list of applications, a file of the configuration that only Nihility Center writes.";
    };

    modules = lib.mkOption {
      type = lib.types.bool;
      default = false;
      internal = true;
      description = "Whether lib.fromList loads the modules of the flakes.";
    };

    appImages = lib.mkOption {
      type = lib.types.bool;
      default = true;
      description = "Whether this computer can run AppImages. It needs about 1.4 GB of libraries, most of them are often already there.";
    };

    listName = lib.mkOption {
      type = lib.types.str;
      default = "nihility-center.json";
      description = "Path of the same list, inside the folder of the configuration.";
    };
  };

  config = lib.mkIf cfg.enable (
    lib.mkMerge [
      {
        users.users.${cfg.user}.packages = [
          cfg.package
        ]
        ++ lib.concatMap resolve packages
        ++ lib.concatMap fromFlake fromFlakes;
        services.udev.packages = lib.concatMap fromFlake hardware;
        systemd.user.targets.graphical-session = lib.mkIf (started != [ ]) { wants = started; };

        # The user can choose how many generations stay: activate.sh starts it after a change, and the timer after a rebuild
        # by hand, once the computer has started again.
        systemd.services.nihility-center-old = {
          description = "Remove the oldest versions of the system";
          unitConfig.ConditionPathExists = "/var/lib/nihility-center/keep";
          serviceConfig = {
            Type = "oneshot";
            ExecStart = "${lib.getExe (pkgs.callPackage ./clean.nix { })} --old";
          };
        };
        systemd.timers.nihility-center-old = {
          wantedBy = [ "timers.target" ];
          timerConfig.OnBootSec = "2min";
        };

        # A message on the desktop when NihilityOS has an update: soon after the login, then four times a day.
        systemd.user.services.nihility-center-news = {
          description = "Look for an update of NihilityOS";
          unitConfig.ConditionUser = cfg.user;
          enableDefaultPath = false;
          environment = {
            # nix, git and systemd-run, like in the session.
            PATH = "/run/wrappers/bin:/etc/profiles/per-user/%u/bin:/run/current-system/sw/bin";
            LANG = config.i18n.defaultLocale;
          };
          serviceConfig = {
            Type = "oneshot";
            Nice = 19;
            ExecStart = "${lib.getExe cfg.package} --news";
          };
        };
        systemd.user.timers.nihility-center-news = {
          wantedBy = [ "timers.target" ];
          timerConfig = {
            OnStartupSec = "3min";
            OnUnitInactiveSec = "6h";
          };
        };

        # Yesterday's files: a copy of what changed in the folders that the user chose. Without the choice, nothing starts.
        systemd.user.services.nihility-center-files = {
          description = "Keep a copy of the files that changed";
          unitConfig = {
            ConditionUser = cfg.user;
            ConditionPathExists = "%E/nihility-center/files.ini";
          };
          serviceConfig = {
            Type = "oneshot";
            Nice = 19;
            IOSchedulingClass = "idle";
            ExecStart = "${lib.getExe cfg.package} --keep-files";
          };
        };
        systemd.user.timers.nihility-center-files = {
          wantedBy = [ "timers.target" ];
          timerConfig = {
            OnStartupSec = "5min";
            OnUnitInactiveSec = "30min";
          };
        };

        environment.etc."nihility-center/services.json".source = services;
        environment.etc."nihility-center/icons.json".source = "${icons}/index.json";
        # What the user meets at the start of the computer: a change must leave at least one of each.
        environment.etc."nihility-center/sessions".text = lib.concatLines (
          lib.optional (background.login != "") "login ${background.login}"
          ++ map (name: "desktop ${name}") (
            # These only run games: nobody can work there.
            lib.subtractLists [ "steam" "opengamepadui" ] (
              lib.unique (
                lib.concatMap (package: package.providedSessions) config.services.displayManager.sessionPackages
              )
            )
          )
        );

        # Going back to this generation puts these two back in the configuration.
        environment.etc."nihility-center/flake.lock" = lib.mkIf (builtins.pathExists lock) {
          text = builtins.readFile lock;
        };
        environment.etc."nihility-center/list.json" = lib.mkIf (builtins.pathExists cfg.list) {
          text = builtins.readFile cfg.list;
        };

        environment.etc."nihility-center/config.json".text = builtins.toJSON {
          inherit (cfg) flake host modules;
          home = options ? home-manager;
          inherit flathub;
          file = "${cfg.flake}/${cfg.listName}";
          caches = lib.subtractLists (caches.right ++ caches.wrong) (
            config.nix.settings.substituters ++ config.nix.settings.trusted-public-keys
          );
          # The options that the rest of the configuration already uses.
          provided =
            builtins.filter (name: config.programs.${modules.${name}}.enable && !(builtins.elem name wanted)) (
              builtins.attrNames modules
            )
            ++ map (id: "service:${id}") background.provided;
          # These always follow the system, whatever the channel.
          options = builtins.attrNames modules;
          # The services that this version of NixOS does not have.
          missing = background.missing;
        };

        nix.settings = {
          substituters = caches.right;
          trusted-public-keys = caches.wrong;
        };

        security.polkit.enable = true;

        programs.appimage = lib.mkIf cfg.appImages {
          enable = lib.mkDefault true;
          binfmt = lib.mkDefault true;
        };

        # After each switch. The menus do not see a new system, but they watch this folder:
        # a file that appears and disappears makes them read every application again.
        system.userActivationScripts.refreshMenus = ''
          menus="''${XDG_DATA_HOME:-$HOME/.local/share}/applications"
          mkdir -p "$menus"
          touch "$menus/.nihility-center"
          rm -f "$menus/.nihility-center"
        '';

        warnings =
          map (id: "nihility-center: the service ${id} is not available, it is skipped") background.skipped
          ++ map (
            id: "nihility-center: the login screen ${id} is skipped, ${background.login} is already there"
          ) background.refused
          ++
            lib.optional (list.flathub or [ ] != [ ] && flathub != "ready")
              "nihility-center: the Flathub applications are skipped, Flatpak is not installed";
      }
      {
        programs = lib.mapAttrs' (name: option: {
          name = option;
          value.enable = lib.mkIf (builtins.elem name wanted) true;
        }) modules;
      }
      background.config
      (lib.optionalAttrs (options ? services.flatpak.packages) {
        services.flatpak.packages = list.flathub or [ ];
      })
    ]
  );
}
