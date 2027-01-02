<p align="center"><img src="data/nihility-center-app.svg" width="112" alt=""></p>

# Nihility Center

Five applications to manage NixOS without a terminal. They come together, share their settings and colors, and open each other.
They were made for NihilityOS, and work on any NixOS configuration that uses flakes. In English and French.

| Application | What it does |
| --- | --- |
| **Nihility Store** | Finds and installs: applications, flakes, AppImages, services, desktops |
| **Nihility Center** | The health of the system: updates of NihilityOS, backups, disk space |
| **Nihility Customisation** | The settings of the compositor, in a session of Niri or Umbriel |
| **Nihility Gaming** | The Protons, ready-made settings for your graphics card, and the variables of games in plain words |
| **Nihility Hello** | The first start: your main keys, and a short tour to try them |

- **Applications**: search nixpkgs and Flathub, press *Install*. From NixOS stable or unstable, chosen for each one. *Try* opens one without installing it.
- **Flakes**: paste a GitHub, GitLab or Codeberg link. The options of a module become boxes to tick.
- **AppImages**: from a file or a link, without a rebuild.
- **Services**: Tailscale, Docker, virtual machines, printers, Sunshine...
- **Desktops**: add another one, remove the old one, choose the login screen.
- **Niri and Umbriel**: look, blur, window rules, shortcuts, startup and screens, without opening a file.
- **Proton**: download Proton Wineland, CachyOS, GE and others for Steam, Heroic and Lutris.
- **Games**: a preset and a limit of FPS for each one or for all, a main screen, and your year on Steam in one picture.
- **Backups**: a copy of the configuration before a change, and the way back.
- **Storage**: what fills the disk, old generations, clean-up.
- **Default apps**: what opens each kind of file, down to each extension.

After the first start, your `.nix` files are never edited. Everything you choose is in one file, `nihility-center.json`, next to your `flake.nix`.
Each change is built first: when the build fails, nothing has changed.

The [guide](docs/GUIDE.md) explains every page.

## Before You Start

- Your configuration must be a flake, in a folder that you can write to. `/etc/nixos` belongs to root: Nihility Center gives you the commands to move it.
- Commit or copy your configuration first. This is a young project (0.1), mostly used on one computer.

## Install

```bash
nix --extra-experimental-features "nix-command flakes" run github:Yuna404/NihilityCenter
```

It is compiled on your computer, there is no binary cache. Nihility Center opens, finds your configuration, shows the lines it wants to add, then builds and installs the five applications.
A copy of your files stays in `~/.local/state/nihility-center/before-setup`, and a failure puts everything back.
When it does not understand your `flake.nix`, it changes nothing and gives you the lines to copy.

<details>
<summary>By hand</summary>

`flake.nix`:

```nix
{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    nihility-center = {
      url = "github:Yuna404/NihilityCenter";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    { nixpkgs, nihility-center, ... }:
    {
      nixosConfigurations.my-pc = nixpkgs.lib.nixosSystem {
        modules = [
          ./configuration.nix
          nihility-center.nixosModules.default
          (nihility-center.lib.fromList ./nihility-center.json) # loads the modules of the flakes
        ];
      };
    };
}
```

`configuration.nix`:

```nix
programs.nihility-center = {
  enable = true;
  user = "me"; # the applications go in the profile of this user
  flake = "/home/me/nixos"; # the folder of the configuration
  host = "my-pc"; # its name in nixosConfigurations, the host name when it is left out
};
```

Then rebuild. The file `nihility-center.json` is created by the window.

</details>

## Update

On NihilityOS, the Updates page of Nihility Center does it. Elsewhere, the applications do not update themselves. Your `flake.lock` keeps its version until you ask for a newer one:

```bash
nix flake update nihility-center
sudo nixos-rebuild switch --flake .
```

## Not Tested Yet

- `aarch64-linux`: it should build, nobody tried.
- Sessions of Plasma, GNOME, COSMIC, Niri, Sway, Mango and labwc installed from the *Desktops* page. Only Umbriel and Hyprland were opened, in a virtual machine.
- The login screens other than tuigreet and SDDM.
- The pages of Niri and Umbriel in a real Umbriel session. Every setting was checked by both compositors, and the pages were used in Niri.

## License

[GPL-3.0-or-later](LICENSE), except the logos in `data/desktops`: see [their sources](data/desktops/README.md).
The picture `data/acheron.png` is not covered either: Acheron and Honkai: Star Rail belong to HoYoverse. This is an unofficial fan project, not affiliated with HoYoverse.
Nihility Center is not affiliated with NixOS or with the projects it can install.
