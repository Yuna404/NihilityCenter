{
  lib,
  stdenv,
  cmake,
  ninja,
  pkg-config,
  qt6,
  dconf,
  desktop-file-utils,
  zlib,
  matugen,
  gnutar,
  gzip,
  xz,
  zstd,
  wl-clipboard,
  callPackage,
  nihility-center-activate,
  nihility-center-backup ? callPackage ./backup.nix { },
  nihility-center-clean ? callPackage ./clean.nix { },
  address ? "",
}:

stdenv.mkDerivation {
  pname = "nihility-center";
  version = "0.1.0";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../src
      ../qml
      ../data
      ../matugen
    ];
  };

  nativeBuildInputs = [
    cmake
    ninja
    pkg-config
    qt6.qtshadertools
    qt6.wrapQtAppsHook
  ];
  buildInputs = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtsvg
    qt6.qtwayland
    zlib
  ];

  cmakeFlags = [ (lib.cmakeFeature "NIHILITY_CENTER_ADDRESS" address) ];

  # nix, git, flatpak and pkexec come from the system.
  qtWrapperArgs = [
    "--set-default NIHILITY_CENTER_ACTIVATE ${nihility-center-activate}/bin/nihility-center-activate"
    "--set-default NIHILITY_CENTER_BACKUP ${nihility-center-backup}/bin/nihility-center-backup"
    "--set-default NIHILITY_CENTER_CLEAN ${nihility-center-clean}/bin/nihility-center-clean"
    "--suffix PATH : ${lib.makeBinPath [
      # The theme of the icons, for the open applications.
      dconf
      desktop-file-utils
      matugen
      # The archives of the Protons.
      gnutar
      gzip
      xz
      zstd
      # What was copied stays after the window.
      wl-clipboard
    ]}"
  ];

  # The rest of the family is the same program, started under another name: after the wrapper, not around it.
  postFixup = ''
    for name in "$out"/share/applications/nihility-*.desktop; do
      name=$(basename "$name" .desktop)
      [ "$name" = nihility-center ] || ln -sf nihility-center "$out/bin/$name"
    done
  '';

  meta = {
    description = "Manages NihilityOS and any NixOS without a terminal";
    mainProgram = "nihility-center";
    license = lib.licenses.gpl3Plus;
    platforms = lib.platforms.linux;
  };
}
