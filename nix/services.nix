# What installing a package is not enough for: a part that runs in the background, a group, a port, a kernel module.
# The names, the boxes and their usual state are in data/services.json, shared with the window.
{
  config,
  lib,
  options,
  pkgs,
  user,
  list,
}:

let
  person = config.users.users.${user};
  declarative = options ? services.flatpak.packages;

  # Off: it stays installed, and the window starts it when it is wanted.
  autostart = box: units: {
    systemd.services = lib.genAttrs units (_: {
      wantedBy = lib.mkIf (!box "autostart") (lib.mkForce [ ]);
    });
  };

  # The desktops and the login screens.
  desktops = import ./desktops.nix {
    inherit
      config
      lib
      options
      pkgs
      wanted
      ;
  };

  # "option" tells whether NixOS knows the service, and whether another file of the configuration already turns it on.
  known = desktops.known // {
    # ---- Applications ---- #
    # Flathub also needs nix-flatpak: modules.nix brings it with this choice, and only then.
    flatpak = {
      option = "services.flatpak.enable";
      # Flatpak alone does not install what is in the list.
      ready = declarative && config.services.flatpak.enable;
      offered = declarative || config.programs.nihility-center.modules;
      set = box: [
        {
          services.flatpak.enable = true;
          # Flatpak refuses to start without a portal.
          xdg.portal = {
            enable = lib.mkDefault true;
            extraPortals = lib.mkDefault [ pkgs.xdg-desktop-portal-gtk ];
          };
        }
        (lib.optionalAttrs declarative {
          services.flatpak = {
            update.auto.enable = lib.mkDefault (box "update");
            # What only served an application leaves with it.
            uninstallUnused = lib.mkDefault true;
          };
        })
      ];
    };

    # ---- Network ---- #
    tailscale = {
      option = "services.tailscale.enable";
      set = box: [
        (autostart box [ "tailscaled" ])
        {
          services.tailscale = {
            enable = true;
            openFirewall = lib.mkDefault true;
            useRoutingFeatures = lib.mkIf (box "exit") (lib.mkDefault "client");
            # Without it, connecting would need the terminal and "sudo".
            extraSetFlags = [ "--operator=${user}" ];
          };
          networking.firewall.trustedInterfaces = lib.mkIf (box "reach") [
            config.services.tailscale.interfaceName
          ];
        }
      ];
    };

    mullvad = {
      option = "services.mullvad-vpn.enable";
      set = _: [
        { services.mullvad-vpn.enable = true; }
        (lib.optionalAttrs (options.services.mullvad-vpn ? gui) {
          services.mullvad-vpn.gui.enable = lib.mkDefault true;
        })
      ];
    };

    ssh = {
      option = "services.openssh.enable";
      set = box: [
        (autostart box [ "sshd" ])
        {
          services.openssh = {
            enable = true;
            settings = {
              PasswordAuthentication = lib.mkDefault (box "password");
              KbdInteractiveAuthentication = lib.mkDefault (box "password");
              PermitRootLogin = lib.mkDefault "no";
            };
          };
        }
      ];
    };

    syncthing = {
      option = "services.syncthing.enable";
      set = box: [
        (autostart box [ "syncthing" ])
        {
          services.syncthing = {
            enable = true;
            user = lib.mkDefault user;
            group = lib.mkDefault person.group;
            dataDir = lib.mkDefault person.home;
            openDefaultPorts = lib.mkDefault true;
          };
        }
      ];
    };

    localsend = {
      option = "programs.localsend.enable";
      set = _: [ { programs.localsend.enable = true; } ];
    };

    # ---- Machines ---- #
    vms = {
      option = "virtualisation.libvirtd.enable";
      set = box: [
        {
          virtualisation.libvirtd = {
            enable = true;
            qemu.swtpm.enable = lib.mkDefault true; # Windows 11 asks for a TPM
            onBoot = lib.mkDefault "ignore";
            onShutdown = lib.mkDefault "shutdown";
          };
          programs.virt-manager.enable = lib.mkDefault true;
          virtualisation.spiceUSBRedirection.enable = lib.mkIf (box "usb") true;
          users.users.${user}.extraGroups = [ "libvirtd" ];

          # The machines get their address from this computer, the firewall must let them ask.
          networking.firewall.interfaces.virbr0 = {
            allowedTCPPorts = [ 53 ];
            allowedUDPPorts = [
              53
              67
            ];
          };
          # Libvirt brings a network, but leaves it off: a new machine would have no Internet.
          systemd.services.nihility-center-vms = {
            description = "Network of the virtual machines";
            wantedBy = [ "multi-user.target" ];
            requires = [ "libvirtd.service" ];
            after = [ "libvirtd.service" ];
            path = [ config.virtualisation.libvirtd.package ];
            serviceConfig.Type = "oneshot";
            script = ''
              export LIBVIRT_DEFAULT_URI=qemu:///system
              virsh net-info default > /dev/null || exit 0
              virsh net-autostart default
              virsh net-list --name | grep -qx default || virsh net-start default
            '';
          };
          # The disc of drivers that the setup of Windows asks for, where virt-manager looks first.
          systemd.tmpfiles.rules = lib.mkIf (box "windows") [
            "L+ /var/lib/libvirt/images/virtio-win.iso - - - - ${pkgs.virtio-win.src}"
          ];
        }
      ];
    };

    docker = {
      option = "virtualisation.docker.enable";
      set = box: [
        {
          virtualisation.docker = {
            enable = true;
            enableOnBoot = lib.mkDefault (box "autostart");
            # Docker blocks what other programs forward: the virtual machines and Android would lose the Internet.
            daemon.settings = lib.mkIf (
              config.virtualisation.libvirtd.enable || config.virtualisation.waydroid.enable
            ) { ip-forward-no-drop = lib.mkDefault true; };
          };
          environment.systemPackages = [ pkgs.docker-compose ];
          users.users.${user}.extraGroups = lib.mkIf (box "group") [ "docker" ];
        }
      ];
    };

    podman = {
      option = "virtualisation.podman.enable";
      set = box: [
        {
          virtualisation.podman = {
            enable = true;
            # Only one of the two can answer to "docker".
            dockerCompat = lib.mkIf (box "docker" && !config.virtualisation.docker.enable) (lib.mkDefault true);
            defaultNetwork.settings.dns_enabled = lib.mkDefault true;
          };
          environment.systemPackages = lib.mkIf (box "distrobox") [
            pkgs.distrobox
            pkgs.boxbuddy
          ];
        }
      ];
    };

    waydroid = {
      option = "virtualisation.waydroid.enable";
      set = box: [
        (autostart box [ "waydroid-container" ])
        { virtualisation.waydroid.enable = true; }
      ];
    };

    # ---- Hardware ---- #
    printing = {
      option = "services.printing.enable";
      set = box: [
        {
          services.printing = {
            enable = true;
            drivers = [ pkgs.gutenprint ] ++ lib.optional (box "hp") pkgs.hplip;
          };
          # Finds the printers of the network.
          services.avahi = {
            enable = lib.mkDefault true;
            nssmdns4 = lib.mkDefault true;
            openFirewall = lib.mkDefault true;
          };
          hardware.sane = lib.mkIf (box "scanner") {
            enable = true;
            extraBackends = [ pkgs.sane-airscan ] ++ lib.optional (box "hp") pkgs.hplip;
          };
          environment.systemPackages = lib.mkIf (box "scanner") [ pkgs.simple-scan ];
          users.users.${user}.extraGroups = lib.mkIf (box "scanner") [
            "scanner"
            "lp"
          ];
        }
      ];
    };

    bluetooth = {
      option = "hardware.bluetooth.enable";
      set = _: [
        {
          hardware.bluetooth.enable = true;
          services.blueman.enable = lib.mkDefault true;
        }
      ];
    };

    openrgb = {
      option = "services.hardware.openrgb.enable";
      set = _: [ { services.hardware.openrgb.enable = true; } ];
    };

    tablet = {
      option = "hardware.opentabletdriver.enable";
      set = box: [
        {
          hardware.opentabletdriver.enable = true;
          systemd.user.services.opentabletdriver.wantedBy = lib.mkIf (!box "autostart") (lib.mkForce [ ]);
        }
      ];
    };

    mouse = {
      option = "services.ratbagd.enable";
      set = _: [
        {
          services.ratbagd.enable = true;
          environment.systemPackages = [ pkgs.piper ];
        }
      ];
    };

    cooling = {
      option = "programs.coolercontrol.enable";
      set = _: [ { programs.coolercontrol.enable = true; } ];
    };

    firmware = {
      option = "services.fwupd.enable";
      set = _: [
        {
          services.fwupd.enable = true;
          environment.systemPackages = [ pkgs.gnome-firmware ];
        }
      ];
    };

    # ---- At home ---- #
    sunshine = {
      option = "services.sunshine.enable";
      set = box: [
        {
          services.sunshine = {
            enable = true;
            autoStart = lib.mkDefault (box "autostart");
            openFirewall = lib.mkDefault true;
            capSysAdmin = lib.mkDefault true; # needed to film a Wayland screen
          };
        }
      ];
    };

    jellyfin = {
      option = "services.jellyfin.enable";
      set = box: [
        (autostart box [ "jellyfin" ])
        {
          services.jellyfin = {
            enable = true;
            # Its own account could not open the videos of the home folder.
            user = lib.mkDefault user;
            group = lib.mkDefault person.group;
            openFirewall = lib.mkDefault (box "network");
          };
        }
      ];
    };

    ollama = {
      option = "services.ollama.enable";
      set = box: [
        (autostart box [ "ollama" ])
        {
          services.ollama = {
            enable = true;
            package = lib.mkIf (box "gpu" && pkgs ? ollama-vulkan) (lib.mkDefault pkgs.ollama-vulkan);
          };
        }
      ];
    };
  };

  described = lib.listToAttrs (
    map (item: lib.nameValuePair item.id item) (lib.importJSON ../data/services.json)
  );
  # An older NixOS may not have all of them.
  usable = lib.filterAttrs (
    id: service: described ? ${id} && lib.hasAttrByPath (lib.splitString "." service.option) options
  ) known;

  wanted = list.services or [ ];
  chosen = id: builtins.elem id wanted;
  isOn = id: usable.${id}.ready or (lib.getAttrFromPath (lib.splitString "." usable.${id}.option) config);

  # A box that was not touched keeps its usual state.
  box =
    id: name:
    let
      found = builtins.filter (setting: setting.path == [ name ]) (list.settings.${id} or [ ]);
    in
    if found == [ ] then
      (lib.findFirst (one: one.name == name) null described.${id}.boxes).on
    else
      (lib.last found).value == true;
in
{
  missing = builtins.filter (
    id: !(usable ? ${id}) || !(chosen id || isOn id || usable.${id}.offered or true)
  ) (lib.attrNames described);
  skipped = lib.subtractLists (lib.attrNames usable) wanted;
  inherit (desktops) refused;
  # The login screen that runs, from this list or from the configuration.
  login = desktops.active;

  # Turned on by another file of the configuration.
  provided = builtins.filter (
    id: !(chosen id) && isOn id
  ) (lib.attrNames usable);

  config = lib.mkMerge (
    lib.mapAttrsToList (id: service: lib.mkIf (chosen id) (lib.mkMerge (service.set (box id)))) usable
  );
}
