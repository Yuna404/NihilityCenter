# The complete desktops and the login screens, in the same form as the services of services.nix.
{
  config,
  lib,
  pkgs,
  wanted,
}:

let
  isOn = option: lib.attrByPath (lib.splitString "." option) false config == true;

  # What the first settings of a desktop open. Without them, it starts on an empty screen.
  basics = box: packages: {
    environment.systemPackages = lib.mkIf (box "basics") (
      packages
      ++ [
        pkgs.brightnessctl
        pkgs.playerctl
      ]
    );
  };

  # Most desktops only know the keyboard of the system through these.
  keyboard = {
    environment.sessionVariables = lib.mapAttrs (_: lib.mkDefault) (
      lib.filterAttrs (_: value: value != "") {
        XKB_DEFAULT_LAYOUT = config.services.xserver.xkb.layout;
        XKB_DEFAULT_VARIANT = config.services.xserver.xkb.variant;
      }
    );
  };

  # Plasma disagrees with GNOME on the window for the passwords of SSH, and with Niri on the
  # session to propose first.
  plasmaAnd = other: lib.mkIf (isOn "services.desktopManager.plasma6.enable" && isOn other);
  together = [
    (plasmaAnd "services.desktopManager.gnome.enable" {
      programs.ssh.askPassword = lib.mkOverride 900 (lib.getExe pkgs.kdePackages.ksshaskpass);
    })
    (plasmaAnd "programs.niri.enable" {
      services.displayManager.defaultSession = lib.mkOverride 900 "plasma";
    })
  ];

  desktops = {
    # ---- Complete ---- #
    plasma = {
      option = "services.desktopManager.plasma6.enable";
      set = _: [ { services.desktopManager.plasma6.enable = true; } ] ++ together;
    };
    gnome = {
      option = "services.desktopManager.gnome.enable";
      set = _: [ { services.desktopManager.gnome.enable = true; } ] ++ together;
    };
    cosmic = {
      option = "services.desktopManager.cosmic.enable";
      set = _: [ { services.desktopManager.cosmic.enable = true; } ];
    };

    # ---- To Build ---- #
    hyprland = {
      option = "programs.hyprland.enable";
      set = box: [
        { programs.hyprland.enable = true; }
        (basics box [
          pkgs.kitty
          pkgs.hyprlauncher
        ])
      ];
    };
    niri = {
      option = "programs.niri.enable";
      set =
        box:
        together
        ++ [
          {
            programs.niri.enable = true;
            # Runs X11 applications, like Steam.
            environment.systemPackages = [ pkgs.xwayland-satellite ];
          }
          (basics box [
            pkgs.alacritty
            pkgs.fuzzel
            pkgs.swaylock
          ])
        ];
    };
    umbriel = {
      option = "programs.umbriel.enable";
      set = box: [
        {
          programs.umbriel.enable = true;
          environment.systemPackages = [ pkgs.xwayland-satellite ];
          # Umbriel asks for this priority to stay smooth when the processor is busy.
          systemd.services."user@".serviceConfig.LimitRTPRIO = lib.mkDefault 1;
        }
        (basics box [
          pkgs.kitty
          pkgs.fuzzel
        ])
        # Its first settings ask Noctalia for everything. Only read without ~/.config/umbriel.
        {
          environment.etc."xdg/umbriel/config.toml" =
            lib.mkIf (box "basics" && !isOn "programs.noctalia.enable")
              {
                source = lib.mkDefault (
                  pkgs.runCommand "umbriel-config.toml" { } ''
                    sed \
                      -e '/^# Media, volume and brightness keys/,/^# https/c # Media, volume and brightness keys, also when the session is locked.' \
                      -e 's|noctalia msg panel-toggle launcher|fuzzel|' \
                      -e 's|noctalia msg volume-up|wpctl set-volume -l 1 @DEFAULT_AUDIO_SINK@ 5%+|' \
                      -e 's|noctalia msg volume-down|wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-|' \
                      -e 's|noctalia msg volume-mute|wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle|' \
                      -e 's|noctalia msg media toggle|playerctl play-pause|' \
                      -e 's|noctalia msg media |playerctl |' \
                      -e 's|noctalia msg brightness-up|brightnessctl set 5%+|' \
                      -e 's|noctalia msg brightness-down|brightnessctl set 5%-|' \
                      ${config.programs.umbriel.package}/share/umbriel/config.toml > $out
                  ''
                );
              };
        }
      ];
    };
    sway = {
      option = "programs.sway.enable";
      # Comes with its terminal and its launcher.
      set = _: [
        {
          programs.sway.enable = true;
          # For the media keys.
          environment.systemPackages = [ pkgs.playerctl ];
          # Its first settings, without the bar.
          environment.etc."sway/config".source = lib.mkDefault (
            pkgs.runCommand "sway-config" { } ''
              sed -e '/^# Status Bar:/,/^}/d' ${config.programs.sway.package}/etc/sway/config > $out
            ''
          );
        }
      ];
    };
    labwc = {
      option = "programs.labwc.enable";
      set = box: [
        { programs.labwc.enable = true; }
        (basics box [
          pkgs.foot
          pkgs.fuzzel
        ])
        # It has no shortcut for a launcher. Only read without ~/.config/labwc.
        {
          environment.etc."xdg/labwc/rc.xml" = lib.mkIf (box "basics") {
            text = lib.mkDefault ''
              <?xml version="1.0"?>
              <labwc_config>
                <keyboard>
                  <default />
                  <keybind key="W-space"><action name="Execute" command="fuzzel" /></keybind>
                </keyboard>
              </labwc_config>
            '';
          };
        }
      ];
    };
    mango = {
      option = "programs.mango.enable";
      set = box: [
        { programs.mango.enable = true; }
        (basics box [
          pkgs.foot
          pkgs.rofi
        ])
      ];
    };
  };

  # ---- Login Screens ---- #
  # A place that never changes: the last choice is remembered, and a new desktop is seen at once.
  sessions = "/etc/nihility-center/desktops";

  screens = {
    tuigreet = {
      option = "services.greetd.enable";
      ready = active == "tuigreet";
      set = _: [
        {
          services.greetd = {
            enable = true;
            useTextGreeter = lib.mkDefault true;
            settings.default_session.command = lib.mkDefault (
              "${lib.getExe pkgs.tuigreet} --time --remember --remember-session --asterisks"
              + " --sessions ${sessions}/wayland-sessions --xsessions ${sessions}/xsessions"
            );
          };
          environment.etc."nihility-center/desktops".source =
            "${config.services.displayManager.sessionData.desktops}/share";
        }
      ];
    };
    regreet = {
      option = "services.displayManager.regreet.enable";
      set = _: [ { services.displayManager.regreet.enable = true; } ];
    };
    sddm = {
      option = "services.displayManager.sddm.enable";
      set = _: [
        {
          services.displayManager.sddm = {
            enable = true;
            # Otherwise it needs the old X server.
            wayland.enable = lib.mkIf (!config.services.xserver.enable) (lib.mkDefault true);
          };
        }
      ];
    };
    gdm = {
      option = "services.displayManager.gdm.enable";
      set = _: [ { services.displayManager.gdm.enable = true; } ];
    };
    cosmic-greeter = {
      option = "services.displayManager.cosmic-greeter.enable";
      set = _: [ { services.displayManager.cosmic-greeter.enable = true; } ];
    };
    ly = {
      option = "services.displayManager.ly.enable";
      set = _: [ { services.displayManager.ly.enable = true; } ];
    };
  };

  # The ones that Nihility Center does not offer, but that a configuration can have.
  onGreetd = {
    cosmic-greeter = "services.displayManager.cosmic-greeter.enable";
    regreet = "services.displayManager.regreet.enable";
    dms-greeter = "programs.dms-greeter.enable";
    dux-greeter = "services.displayManager.dux-greeter.enable";
    noctalia-greeter = "services.displayManager.noctalia-greeter.enable";
  };
  alone = {
    sddm = "services.displayManager.sddm.enable";
    gdm = "services.displayManager.gdm.enable";
    ly = "services.displayManager.ly.enable";
    lemurs = "services.displayManager.lemurs.enable";
    plasma-login-manager = "services.displayManager.plasma-login-manager.enable";
  };
  running = set: lib.attrNames (lib.filterAttrs (_: isOn) set);

  # The login screen that really runs, whoever turned it on. Empty without one.
  active = lib.head (
    running onGreetd
    ++ lib.optional (isOn "services.greetd.enable") (
      if lib.hasInfix "tuigreet" (config.services.greetd.settings.default_session.command or "") then
        "tuigreet"
      else
        "greetd"
    )
    ++ running alone
    ++ lib.optional (
      config.services.xserver.enable && isOn "services.xserver.displayManager.lightdm.enable"
    ) "lightdm"
    ++ [ "" ]
  );

  # Two of them would fight for the screen. The configuration wins, then the first of the list.
  # LightDM is not asked: it looks at the others itself, and that would turn in circles.
  first = lib.findFirst (id: screens ? ${id}) "" wanted;
  allowed =
    id:
    id == first
    && running (removeAttrs (onGreetd // alone) [ id ]) == [ ]
    && (onGreetd ? ${id} || id == "tuigreet" || !isOn "services.greetd.enable");
in
{
  inherit active;
  refused = builtins.filter (id: screens ? ${id} && !allowed id) wanted;

  known =
    lib.mapAttrs (_: desktop: desktop // { set = box: desktop.set box ++ [ keyboard ]; }) desktops
    // lib.mapAttrs (
      id: screen: screen // { set = box: map (lib.mkIf (allowed id)) (screen.set box ++ [ keyboard ]); }
    ) screens;
}
