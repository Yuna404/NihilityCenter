# Guide

Every page of the five applications, and what it writes:

| Application | Pages |
| --- | --- |
| Nihility Store | Search nixpkgs and Flathub, press *Install*, done. Flakes. AppImages, from a file or a link. Services: Tailscale, virtual machines, printers. Desktops: install another one, remove the old one, choose the login screen |
| Nihility Center | Overview: the version, the generation, the space left, or if a restart is needed. Default apps: what opens each kind of file. Updates of NihilityOS. Backup and restore: copies of the configuration, and the way back. Yesterday's files: a deleted or overwritten file comes back. Storage: what uses the disk, old generations, clean-up |
| Nihility Customisation | Only in a session of Niri or Umbriel: look, windows, window rules, keyboard and mouse, shortcuts, startup, screens, and all the other settings |
| Nihility Gaming | Proton: download, update and delete them. Presets: what we recommend for each graphics card, the limit of FPS, the main screen and the performance mode. Games: a preset and a limit of FPS for one of them, and why it crashes. Variables: what each one does, for one game or for all. Graphics cache: its size, and how to empty it |
| Nihility Hello | The first start of the desktop: the main keys, then a tour to try them |

## One Program, Five Names

- `nihility-store`, `nihility-customisation`, `nihility-gaming` and `nihility-hello` are links to the program `nihility-center`, that looks at the name it was started with (`src/suite.h`). The code, the list, `~/.config/nihility-center` and the file of matugen are the same for all.
- Only one of them changes the system or copies the configuration at a time: `~/.local/state/nihility-center/change.lock`. The others say so and keep their waiting changes. A change made by one shows up in the others by itself.
- Nihility Center stays in the tray and tells the news of the flakes. The others leave with their window, except when a change is running or waits to be applied: their icon is in the tray meanwhile.
- The button near the top of the menu folds it to its drawings, and opens it again. The choice is kept and is the same in the four applications that have a menu.
- During an installation, the computer does not go to sleep by itself. A message tells the end when the window is closed, or when another window has the focus.
- `--open` and the name of a page opens it: `nihility-store --open services`.
- The first start is always in Nihility Center.
- To add an application: a line in `src/suite.h`, its name in `CMakeLists.txt`, its pages in `qml/Main.qml`, and `data/<name>.desktop` with `data/<name>-app.svg`.

## The Store

- The applications are in one small list that your configuration reads. After the first start, your `.nix` files are never edited.
- The applications go in your user profile, not in the system. Only the few that need a NixOS option, like Steam, use it.
- The new system is built first. If the build fails, the list goes back and nothing has changed.
- *Rebuild the system*, at the top right of Nihility Store and Nihility Center, builds and starts your configuration as it is, with what you edited by hand. It replaces `nixos-rebuild switch`: nothing is updated. The changes that wait in the window go in too.
- Under the name of the window, choose where new applications come from: the stable NixOS of the moment (26.11, then 27.05 the day it is out) or `unstable`. The choice is remembered, and the stable one is the default. It never changes the system itself.
- When your configuration already follows the chosen channel, its own nixpkgs is used. Otherwise the exact version of the channel is written in `nihility-center.json`, and `flake.lock` is not touched. Your overlays do not apply to these packages.
- The page of an application has the same choice, for that one alone. An installed application keeps its channel until you change it there, and stays where it is when the other channel does not have it. *Installed* tells when a channel has a newer version. Steam, GameMode, Gamescope and KDE Connect always follow the system.
- *Open* starts an installed application, also at the end of its installation. When an installation fails, *Try again* starts it once more, and the services that did not start are named. The question about a backup can be turned off for the applications, in the gear menu.
- An application has one card, whatever its sources. When nixpkgs and Flathub both have it, its page recommends one and says why: nixpkgs, except when it cannot be installed from there, or when its authors ask for Flathub (`flathubFirst` in `src/catalog.cpp`).
- The special editions of nixpkgs (`firefox-esr`, `firefox-beta-bin`...) are in the page of the usual one, under *Other editions*, and come in a search that names them. `editionOf` in `src/catalog.cpp` recognises them: the end of the name and the description must both agree.
- *Try* opens an application of nixpkgs without installing it: no rebuild, no password, and nothing written in the configuration. Nix removes it at its next cleanup.
- An installed Flathub application shows its permissions: files, devices, sound. They are the ones of `flatpak override --user`, so they are used at once, but they are not in `nihility-center.json`.
- *Installed* has a *Select* button: tick some applications or all of them, then move them to the other channel or remove them together. The ones that cannot move are listed, the others go on.
- *Installed* can export the list to a file, and import one. The settings of the flakes are only exported when asked: they can hold private things. In an imported list, the flakes, their modules, settings and binary caches, and the AppImages each wait for their own tick.
- Two themes, Acheron dark and Acheron light, or the colors of matugen.

## When A Change Fails

- The window says why in simple words, and what to do: `src/nixerror.cpp` recognises the usual errors of Nix, `er-` in `qml/Tr.qml` has the words. A mistake in a file of the configuration comes with its name and its line. An error that is not in the list is said to be unknown.
- *Details* still shows everything Nix wrote.
- *Copy the report* puts in the clipboard: the error, the versions, the graphics card, the free space and the useful part of the log. Nothing is sent. The names of the person and of the computer, the home folder, the addresses and the passwords it recognises are taken out.

## Flakes

Give a GitHub, GitLab or Codeberg link, or search GitHub by name. Nihility Store reads the flake with Nix, without building anything, and shows its packages.

- The choice is written in `nihility-center.json` as `github:owner/project/commit#package` (or `gitlab:`, `codeberg:`). `flake.nix` and `flake.lock` are not touched, and another computer gets the same version.
- A flake that asks for its git submodules (`inputs.self.submodules = true;`) is downloaded with git, the archives of GitHub do not have them.
- Each flake uses its own versions of its dependencies, the ones its author tested. It takes more space: *Settings* can make one share the nixpkgs of your configuration instead.
- A flake that needs more than a package (services, hardware rules, settings) has a *Configure* button. It loads its NixOS or Home Manager module, and shows its options as a list to tick. Only the changed ones are written in `nihility-center.json`. Lists, files and packages are still written by hand.
- The services that an installed package brings are listed in its *Settings*: a tick starts them with the graphical session.
- A module can change the whole system: nothing is installed before "I trust the author" is ticked.
- `flake.nix` can be in a folder of the project, it is found alone.
- *Installed* shows a card for each flake, with its picture: the one of the built application, else a logo found in the files of the project. The rebuild collects them (`nix/icons.nix`). A flake that brings none is searched once on the web: the logo of its README, the icons of [Lobe](https://github.com/lobehub/lobe-icons) and [Dashboard Icons](https://github.com/homarr-labs/dashboard-icons), its site, then the picture of its author. The result stays in `~/.cache/nihility-center/flakes`. The results of a search get theirs the same way, without their site. So do the applications of nixpkgs: the icon of the installed one first, then the same places.
- "Update" on a card looks at that flake alone. To update or remove several, press *Select*, tick them (or *Select all*), then *Continue*: a summary comes before anything changes. A card says "new changes" only when Nix confirms that the application itself changes, not only its project. It follows the branch or the version chosen at the installation.
- Each update has its box. A module or hardware rules are not ticked: they run with full rights, and are trusted again for each version.
- An update that cannot be built is left out, the others still go in.
- While Nihility Center is in the tray, a message with a snowflake says when your flakes have updates, or when one cannot be found anymore. A click opens the Flakes page. It is turned off from the message itself, or from the gear of Nihility Store and Nihility Center.
- A setting that a new version dropped is skipped with a warning. A project that was deleted can still stop a rebuild on a new computer: remove its lines from `nihility-center.json`.
- When a flake offers a binary cache, a window asks before it is used. Accepted caches are written in `nihility-center.json`, trusted by the whole system, and leave with the flake. Without one, the application is compiled.

## The Year Of A Player

*My year* (*Ma rétro*) of Nihility Gaming draws one picture of the time spent on Steam, to keep or to show.

- *Since the beginning* comes from what Steam keeps on the computer (`userdata/*/config/localconfig.vdf` and the banners). Nothing is sent.
- The hours of a year are only in Steam Replay. They are asked after a click: only the number of the Steam account is sent, to Steam. The Replay must be public, the page says how. They go from January to the middle of December, without what was played offline.
- It is about the year before until the end of February.

## Services

For what a package cannot do alone: a part that runs in the background, a group, a port, a kernel module.

| Group | Services |
| --- | --- |
| Network | Tailscale, Mullvad VPN, SSH, Syncthing, LocalSend |
| Machines | Virtual machines (libvirt and virt-manager), Docker, Podman and Distrobox, Waydroid |
| Hardware | Drawing tablets, Printers and scanners, Bluetooth, OpenRGB, Piper, CoolerControl, fwupd |
| Home | Sunshine, Jellyfin, Ollama |

- *Add* says what it opens or allows, and shows its boxes. The ones that open something more are never ticked in advance.
- The choice is in `nihility-center.json`: its name in `services`, and only the changed boxes in `settings`.
- What `nix/services.nix` writes gives way to your own configuration (`mkDefault`). A service that another file already turns on is shown, but its settings stay there.
- *Start* and *Stop* act at once, until the next start of the computer. *Start with the computer* is the lasting choice.
- *Connect* opens the page of Tailscale, no terminal needed.
- In the store, an application that needs one of these services shows the way to it.

To add one: its name and boxes in `data/services.json`, what it turns on in `nix/services.nix`, its texts in `qml/Tr.qml`.

## Desktops

| Group | Content |
| --- | --- |
| Complete | KDE Plasma, GNOME, COSMIC |
| To build yourself | Hyprland, Niri, Umbriel, Sway, Mango, labwc |
| Login screen | tuigreet, ReGreet, SDDM, GDM, COSMIC Greeter, Ly |

- A desktop comes with its session, its portals and, for the light ones, what its first shortcuts open (a box to untick). They are in `services`, like the rest of this page: `"services": ["tuigreet", "umbriel"]`.
- The last desktop cannot be removed. The new system is also read before it starts: without a desktop or a login screen, whatever removed it, nothing is installed.
- Only one login screen runs. Choosing another one replaces it, and the one of your configuration always wins.
- Removing a desktop or changing the login screen waits for the next start, so the open session never closes.
- A desktop of your configuration or of a flake is shown, but it is not removed from here.

## Niri And Umbriel

This category has the name of the compositor that is running, and shows only what it can do.

- *Look*, *Cursors*, *Windows* and *Keyboard and mouse* hold the common settings, with a drawing of the result. The rarer ones are only in the files, and stay as they are. The themes of the pointer are the ones in `~/.icons`, the `icons` folders of the system and `XCURSOR_PATH`.
- A zip or a folder of Windows cursors (`.ani`, `.cur`, `install.inf`) is converted in `~/.icons`, in five sizes, and used at once. Nothing in it runs, a zip is only read in memory, and a theme that we did not make is never replaced.
- *Window rules*: choose one or several applications, then what they do: blur, opacity, size, workspace... The rules for windows that are not in the menu are under *Special rules*. A condition that cannot be shown is kept, and an expression that was not touched is written back as it was.
- *Animations*: the speed and the style of all the movements, or of one of them. With Umbriel the speed of a spring is its stiffness, so this is what changes; Niri has one speed for everything.
- *Folders* (*Dossiers*): the theme of the icons of the whole computer, with what each one looks like. With DankMaterialShell it is a setting of the shell, that gives it to GTK and Qt. Otherwise the files of GTK, of qt5ct, qt6ct, KDE and qtengine are written, all of them or none. With Noctalia, the box for the colors of the wallpaper adds `~/.config/noctalia/nihility_folders.toml`: Noctalia then calls `nihility-center --paint-folders` at each change of color, which makes a small theme `<name>-nihility-<number>` on top of the real one in `~/.local/share/icons`. The colors to replace in each pack (`src/folderpaint.cpp`) come from DankMaterialShell (MIT License, Copyright 2025 Avenge Media LLC); a pack that is not in the list keeps its own. The themes to install are in `data/iconthemes.json`; their pictures in `data/folders` come from these themes, under their own licenses (GPL-3 or public domain).
- *Full looks* (*Looks complets*): wallpaper, colors, folders, cursor, spaces and animations under one name, in `~/.local/share/nihility-center/looks`. What was there before the last one is in `before.json`, for the way back. The colors of the borders are left out: they follow the wallpaper.
  - Shared as one `.nihility-look` file, a JSON with the picture inside. It never has a command, a path, the screens, the shortcuts or the applications. The picture is drawn again when it is sent and when it is received, so nothing hidden travels with it (place, date), and everything that is not a known kind of value is left out.
  - With the other shell, a palette is replaced by the colors of the wallpaper. With the other compositor, the settings it does not have are left out.
- *Shortcuts* are sorted by subject. The commands of DankMaterialShell, Noctalia and the usual tools are said in words, from the `commands` of `data/compositor.json`. *Startup* has the applications that open with the session, and the environment variables, read at the next login. In *Startup*, an orange line is for a program that is not on the computer anymore.
- A change is written at once, only this value, where it already is, included files too. Comments and other settings stay. A file made by a theme is not touched: the value goes in the main file, which wins.
- *Search a setting*, at the top of the menu, looks in every page (Ctrl+F).
- Niri or Umbriel checks the files after each change. With an error, they go back to what they were. *Undo the change*, or Ctrl+Z, takes back the last ones, until the window is closed.
- With NihilityOS, the switch under the name goes from DMS to Noctalia and back. The command `nihilityos-shell` brings the settings that are missing in `config/` and changes `shell` in `vars.nix`, then the system is built. The settings of both shells stay. A failure puts `vars.nix` back.
- *Look* offers a blur behind the Nihility applications when no rule gives it.
- *Main screen* (Umbriel, with two screens) writes `general.xwayland_primary_output`, and `default_output` in the window rule of the notifications of Steam: Umbriel does not read the place that Steam asks for them.
- *Size of Steam and its notifications* changes `steamScale` in `vars.nix` of NihilityOS, so it builds the system. Automatic follows the scale of the screen.
- A file that NixOS writes itself (a link to the Nix store) cannot be changed from here.

## Colors Of Applications

The *Matugen* page of Nihility Customisation, shown with DankMaterialShell or Noctalia. A template gives an application the colors of the wallpaper.

- The templates come from the repositories in `data/templates.json`, downloaded when the page is opened. Nothing of them is in this repository. To add one, add an entry: `id`, `project` (GitHub), `commit` (without it, the newest is used) `native` (a shell that already has these templates itself) and `looks` (for an application without an icon: a name of icon, or its site). They have the format of Noctalia: a folder for each application, with a `template.toml`.
- With DankMaterialShell, templates are converted for matugen and get their own file in `~/.config/matugen/dms/configs/`. With Noctalia, the file is `~/.config/noctalia/nihility-*.toml`. Your own `config.toml` is never touched. Noctalia has the community templates itself: the page changes `theme.templates.community_ids` with `noctalia msg config-set`, the same list as in its settings, so nothing is applied twice.
- matugen tries a template alone before it is turned on: one with an error would stop all the others.
- Some templates run a script of their author at each change of colors. The page says so first, and shows the script.
- A replaced file is kept, and comes back when the template is turned off. What a script changed in an application stays.
- `TEMPLATES=/path/to/repository build/test-templates` puts every template of a repository in place, in an empty home folder.

## Screens

Only shown when the session is Niri or Umbriel.

- The resolution, the refresh rate, the scale (from 50 %), the rotation, VRR, and the place of each screen, by dragging it. HDR too, in Umbriel.
- *Try* changes the screens without writing anything. Without an answer after 15 seconds, the old settings come back: a black screen repairs itself.
- *Keep* writes the changed values, and only them, where the settings of this screen already are, included files too. Comments and other settings stay. A screen without settings gets its own section.
- The file is checked by Niri or Umbriel. With an error, it goes back to what it was.
- A file that NixOS writes itself (a link to the Nix store) cannot be changed from here: the page says so before the try.

## AppImages

For what is neither in nixpkgs nor in Flathub. Give a file, the link of a file, or the page of a GitHub project.

- They are unpacked in `~/.local/share/nihility-center/appimages`, without a rebuild or a password. They can never stop an update of the system.
- The exact link and the hash of each file are written in `nihility-center.json`. On a new computer, Nihility Store downloads the same files again when it opens, and refuses one that changed.
- The version only changes with the *Update* button. One that came from a local file has to be added again by hand.
- Nobody checks these files: only take them from the official site of the application.

`programs.nihility-center.appImages = false;` removes the libraries that they need.

## Removing An Application

*Remove* asks first, and can delete what the application wrote in your home folder. The box is never ticked beforehand, and the list shows each folder with its size.

- Flatpak: `~/.var/app/<id>` and its permissions. Removing Flatpak itself offers the folders of all its applications.
- Nix, flakes and AppImages: no package says where its data is, so the folders are found by name (package, menu entry, command) in `~/.config`, `~/.local/share`, `~/.local/state`, `~/.cache` and the hidden folders of the home. A folder that only looks alike is shown, but not ticked.
- Left alone: links and folders written by the configuration, folders that another installed application shares, the keys and what the whole session uses. Mail, passwords and wallets are shown, but not ticked.
- The data only leaves once the new system runs. After a cancel or a failure, nothing is deleted. There is no trash: it is final.

## Updates Of NihilityOS

This page only exists on NihilityOS: a configuration whose `flake.lock` has an input named `nihilityos`. The name of the system does not count.

- It downloads the newest commit of that input and shows its `CHANGELOG.md`. Each `## ` starts a version, each `- ` is a point. `CHANGELOG.en.md` holds the English text: the same `## ` title as in `CHANGELOG.md`, then the English title after `### `. A version that is missing in one language is shown in the other. The versions that this computer does not have yet are marked as new.
- *Update* runs `nix flake update nihilityos`, builds the system, then switches to it. The rest comes in the versions that NihilityOS was tested with. The list of applications and the files of the user do not change.
- An old CachyOS kernel can leave the internet. When NihilityOS has an older kernel than this computer, or when the system cannot be built with it, the update takes the newest one instead (`nix flake update nihilityos/nix-cachyos-kernel`).
- A version that cannot be built, a refused password, *Cancel* or a power cut puts `flake.lock` back.
- The percentage counts the downloads and the builds that Nix announced. Before that, Nix has no number to give and the gauge only moves.
- The console has the colors of the terminal: `~/.config/underterm/colors` or `~/.config/ghostty/themes/dankcolors`, when matugen writes one of them and the theme is Matugen. Otherwise it takes the closest ones of the theme.
- *Download in advance*, in the gear, gets the next version before the click: never during a game, up to 10 GB until the update is installed. NihilityOS does it alone every 3 hours (`prepare-update`). It is off at first.
- A message on the desktop tells once that a new version is there (`nihility-center --news`, started by a timer of the session: soon after the login, then every 6 hours). A click opens this page. It is turned off from the message itself, or from the gear.

## The Health Of The Computer

The top of *Overview* says if the computer is fine, or what to look at, each with the button that helps. It reads, without a password and without changing anything (`src/health.cpp`):

- the room left on the disks; what the disks say of themselves (SMART, by UDisks2); the errors btrfs counted;
- the services that stopped with an error, of the system and of the person; the applications that crashed three times in a week;
- the wear of the battery, a restart that waits, an update of NihilityOS, and whether the configuration has a backup.

*I know* hides one of them until it gets worse. What cannot be read is not shown, never said to be fine.

## Versions Of The System

The box *Versions* of that page lists the generations, and *See all* also deletes the old ones. On any other NixOS, the window opens from *Storage*.

- Each generation holds the `flake.lock` and the list it was built with, in `/etc/nihility-center`. Going back to one puts both back in the configuration, so the next change starts from there. The rest of the configuration does not change.
- A generation from before this has none of them: the system goes back, but the next change brings the newer versions again. The window says it first.
- Nothing is built and no new generation is made: the profile points to the old one again. A failure or a refused password leaves everything as it was.
- *Keep at most* limits their number (`/var/lib/nihility-center/keep`). After each change by the application, the oldest ones beyond it leave by themselves; after a rebuild by hand, two minutes after the next start of the computer. The ones in use and the one of before always stay, and count in the number. The store itself is only cleaned when the number is chosen, or from *Storage*.
- *Restart to finish* means that the computer still runs another version, or an older kernel.
- The one in use, the next one and the one that the computer started with cannot be deleted. The start menu is written again before anything leaves the store. When that fails, the generations come back.

## Default Apps

- A card for each kind of file (`data/filetypes.json`): one application for all of it, then each extension. The search finds any other extension that the computer knows.
- Extensions that are the same type, like `.jpg` and `.jpeg`, always change together.
- For a whole kind, only the types that the application says it opens change. The others stay as they are.
- A choice is written at once in `~/.config/mimeapps.list`, through its link when it is one, and only on its own lines. A `<desktop>-mimeapps.list` next to it wins over that file, so its line follows. *Undo the change* takes back the last one.
- A grey name is automatic: nobody chose, and this is the first application that knows the type.
- A file that NixOS writes itself (`xdg.mimeApps`, a link to the Nix store) cannot be changed from here: the page says so.

## Backup And Restore

A backup is a copy of the whole folder of the configuration, with its versions (`flake.lock`) and its list of applications. Personal files are not in it.

- Before each change, a window offers to make one, with a name and a pin.
- The last 10 are kept. A pinned one always stays, does not count, and cannot be deleted before it is unpinned.
- The page compares the chosen backup with the configuration of now: applications and files that come back, change or go away.
- *Restore* builds the system from a copy of the backup first. The configuration is only replaced once the new system runs, and the one of before is saved as `before-restore`. The files that Git ignores come back too.
- An input that is a folder of this computer (`path:/...`) has no old version: the one of today is used.
- They are in `~/.local/state/nihility-center/backups`, or in the folder chosen on the page. After a change of folder, the ones of before stay where they are and stay in the list.
- The backups in `backups` inside the configuration (folders with a `.backup-date` file) are in the list too.

The windows to choose a file or a folder are the ones of the desktop (`xdg-desktop-portal`). When the session sets `QT_QPA_PLATFORMTHEME`, that theme decides: with qtengine, set `misc.dialogTheme` to `xdgdesktopportal`.

## Yesterday's Files

Off until the person turns it on. Then a timer starts `nihility-center --keep-files` every 30 minutes, and the page does the same when it opens.

- It looks at the chosen folders (Documents, Desktop and Pictures at first) and keeps a version of each file that changed, in `~/.local/share/nihility-center/files`, which only this person can read. A version is a clone (`FICLONE`): it shares its content with the file, and takes no place until the file changes or leaves. This needs btrfs or XFS, on the same disk.
- A replaced or deleted file stays 30 days: all its versions for one day, then one a day. All together they take 10 GB at most, the oldest ones leave first. With less than 5 GB free, nothing new is kept.
- Left out: hidden files and folders, files over 200 MB, `node_modules` and the like, folders with a `CACHEDIR.TAG`, downloads that are not finished.
- A file that is moved between these folders keeps its versions. *Bring it back* keeps what is there first, and never writes over a folder that took the name.
- It is not a backup: the copies are on the same disk. The choice is in `~/.config/nihility-center/files.ini`.
- The checks need such a disk: `KEEP_FILES_TEST=/a/folder/on/btrfs ctest -R keeper`.

## Storage

- The bar shows the disk of the system: the Nix store, the files of the user, Flatpak and the rest. The sizes come from `du` and are kept in `~/.cache/nihility-center/storage.json`. On a disk that compresses, they are brought back to the real use.
- Cleaning the store (`nix-store --gc`) and optimising it (`nix-store --optimise`) need no password. Deleting generations does.
- Nothing is ticked in advance, and nothing is deleted without a box to tick.
- Compression: whether btrfs compresses the disk of the system is read from its mount options. The space spared is measured with `compsize`, which needs a password and changes nothing. It counts what is on the disk now, even files written before the compression was turned on.
- Residues: the folders of the home folder whose name is the one of an application of an older generation, of an older list or of a Flatpak, when nothing in the running system has this name. What is only possible (the configuration still speaks of it, a name that is almost the same, a folder of a company, an unknown folder of more than 1 MB) is listed apart. Links, keys, wallets and shared folders are never listed. The data of services in `/var/lib` is not looked at.

## Setup

The first start finds your configuration, shows the lines it wants to add to `flake.nix`, then builds and installs.
A copy of your files is kept in `~/.local/state/nihility-center/before-setup`, and a failure puts everything back.
Your configuration must be a flake, in a folder that you can write to.
When `flake.nix` is written in a way it does not know, nothing is changed and it gives you the lines to copy.

`nihility-center --setup <folder>` only prints these lines.

If the list is not next to `flake.nix`, set `listName` too, for example `"apps/nihility-center.json"`.

Flatpak is optional. Without it, the applications that only exist on Flathub are hidden, and the first page proposes to add it (*Do not show again* hides this).
It is added from there, from *Services* or from the gear: Nihility Store then loads [nix-flatpak](https://github.com/gmodena/nix-flatpak) at a fixed commit, nothing goes in `flake.nix`.
It is removed from the gear, or from its card with the installed flakes: a window first says what becomes of the Flathub applications.
A configuration that already has nix-flatpak and `services.flatpak.enable = true;` keeps its own.

The password is asked by the window of your desktop (a polkit agent). Without one, the application asks for it and gives it to `sudo`.

To start it in the tray with your session, run `nihility-center --hidden`. Closing the window keeps the tray icon, *Ctrl+Q* quits everything.

The gear at the bottom of the window sets the theme, the transparency of the background and the language, and adds or removes Flatpak.
The blur behind it comes from your compositor.
Cards, popups and menus follow this transparency too, but let at most 18 % of the wallpaper through, so that the text stays readable.

## Nihility Gaming

It changes nothing in the system: no rebuild, no password.

- **Proton** puts each one in `compatibilitytools.d`, in the folder of Steam, where Heroic and Lutris look too. Steam must have been opened once. The list comes from the project of each author (`data/protons.json`) and is kept for an hour: GitHub answers 60 times an hour without an account.
- A file must come from the releases of its author. Its size and its sum are checked before it is unpacked. A project that gives no sum is only checked by its size.
- The builds for ARM and the "native" ones are left out, and v3 only shows on a processor that can run it. A version that its author calls bugged or broken is never the one of the big button.
- The big button takes the latest version of the chosen channel and build, and keeps it so: `proton-wineland-latest-v3`, whose folder and name never change, so Steam stays set on it. When Nihility Gaming opens, it asks for new versions of these (at most every 5 minutes) and installs them. If a game runs with one, it waits for the next time. The versions of the list never move.
- With TwintailLauncher, each Proton installed here also gets a link in `~/.local/share/twintaillauncher/compatibility/runners`, removed with it. Its own downloads stay as they are. Its Flatpak and a folder that was moved in its settings are not covered.
- A Proton that another application installed there shows up as well. Before one is deleted, the window tells how many games of Steam are set on it.
- **Presets** and the *All games* side of **Variables** write in the `[global]` part of `~/.config/proton/config.ini`, that only Proton Wineland reads. The other lines and your comments stay. The launch options of a game win over this file.
- **Games** writes in the `[steam:NUMBER]` part of the same file, which wins over `[global]`. The launch options of Steam are not touched. A limit of `-1` is no limit, even with one for every game. The banners come from the folder of Steam (`appcache/librarycache`, or the picture chosen by hand): nothing is downloaded. *Play* asks Steam to start the game; the last ones played come first.
- The limit of FPS is `PROTON_FRAME_RATE`, the main screen is `WAYLANDDRV_PRIMARY_MONITOR`.
- **Performance mode** (in Presets) only shows when the system has the user service `game-performance`: NihilityOS, not on a laptop. *Only in game* writes `game` in `~/.config/nihilityos/performance`; *Always* removes the file. The service reads it, sees games by `wineserver` or the `reaper SteamLaunch` of Steam, and works with the application closed. A game that uses neither (a native game started outside Steam) is not seen.
- **Graphics cache** shows the cache of the driver (`mesa_shader_cache*`, `nvidia/GLCache`) and the one of Steam for each game (`steamapps/shadercache`, on every disk of Steam). Emptying keeps the folders themselves, and the videos that Steam puts beside the shaders. Nothing is deleted while a game runs.
- To add a variable: a line in `data/variables.json`, with the Protons that know it, and its texts `gv-` and `gvText-` in `qml/Tr.qml`.

## Nihility Hello

- It has its own window, `qml/Hello.qml`, without a menu. *Your main keys* changes the same files as the *Shortcuts* page of Nihility Customisation.
- The tour shows the keys of the person, not fixed ones: a step whose keys do not exist is left out. It sees by itself when a window opened or closed, and when the person left and came back.
- `nihility-hello --first` is for the startup of the session: it does nothing once the window was closed (`~/.local/state/nihility-center/greeted`). Without `--first`, it always opens.
- On another desktop than Niri or Umbriel, it only presents the applications.

## Matugen

```toml
[templates.nihility-center]
input_path = "matugen/nihility-center.json" # from this repository
output_path = "~/.config/nihility-center/theme.json"
```

## Files

| Path | Content |
| --- | --- |
| `src/catalog.cpp` | The list of applications, from nixpkgs and Flathub |
| `src/channels.cpp` | The stable and unstable channels, and the choice between them |
| `src/store.cpp` | The list, the build and the way back |
| `src/nixlog.cpp` | Reads the output of Nix: the text and the progress |
| `src/updates.cpp` | The newest NihilityOS and its changelog |
| `src/wizard.cpp` | The first start: finds the configuration and shows the changes |
| `src/flakefile.cpp` | Adds Nihility Center to the text of a `flake.nix` |
| `src/flakes.cpp` | The flakes: search on GitHub and reading |
| `src/services.cpp` | The services: what runs, start and stop, Tailscale |
| `src/screens.cpp` | The screens: talks to Niri or Umbriel, the try and the way back |
| `src/compositor.cpp` | The other settings of Niri and Umbriel: writes, checks, takes back |
| `src/compositorfile.cpp` | Changes settings, rules and shortcuts in the files of Niri and Umbriel |
| `src/configtext.cpp` | Finds these files, and reads KDL and TOML |
| `src/iconthemes.cpp` | The Folders page: finds the themes of icons, and puts one everywhere |
| `src/pointers.cpp` | Converts the cursors of Windows |
| `src/folderpaint.cpp` | The folders in the colors of the wallpaper with Noctalia |
| `src/looks.cpp` | The Full looks page: keeps, puts on, sends and receives a look. `clean()` decides what a file of somebody else can hold |
| `src/templates.cpp` | The Matugen page: downloads the templates, turns them on and off |
| `src/templatefile.cpp` | Reads a template of Noctalia and writes it for matugen |
| `src/protons.cpp` | The Protons: versions, download, check and deletion |
| `src/gaming.cpp` | The graphics card, and the variables for every game |
| `src/crash.cpp` | Why a game crashes: the log of Proton, the logs of the system, the launch options of Steam. The words are `cr-` in `qml/Tr.qml` |
| `src/shaders.cpp` | The shader caches: size and deletion |
| `src/screenfile.cpp` | Changes the settings of a screen in the files of Niri and Umbriel |
| `src/pictures.cpp` | Searches the picture of a flake or of an application |
| `src/leftovers.cpp` | What a removed application leaves in the home folder |
| `src/appimages.cpp` | The AppImages: download, unpacking and menu |
| `src/backups.cpp` | The backups: list, pins, comparison |
| `src/storage.cpp` | The disks, the sizes, the generations, the trash |
| `src/defaults.cpp` | The default apps: reads and writes `mimeapps.list` |
| `src/computer.cpp` | What the system page shows |
| `src/ansitext.cpp` | The colors of the console, from the files of the terminals |
| `src/theme.cpp` | The colors, the language and the folded categories |
| `src/app.cpp` | The window and the tray |
| `nix/module.nix` | The NixOS module |
| `nix/icons.sh` | Finds the picture of a flake |
| `nix/activate.sh` | Switches to the new system, as root |
| `nix/clean.sh` | Deletes generations, as root, and cleans the Nix store |
| `nix/backup.sh` | Copies the configuration, and puts it back |
| `nix/services.nix` | What each service turns on |
| `nix/desktops.nix` | What each desktop and each login screen turns on |
| `data/compositor.json` | The settings, effects and actions of Niri and Umbriel, and their pages |
| `data/protons.json` | Where each Proton comes from |
| `data/variables.json` | The variables of games, by subject |
| `data/services.json` | The services, the desktops, the login screens and their boxes |
| `data/desktops/` | The logos of the desktops, from their own projects and from Simple Icons |
| `data/matches.json` | Flathub applications linked by hand to nixpkgs |
| `data/featured.json` | The first page |
