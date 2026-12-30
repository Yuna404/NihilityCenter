{
  lib,
  stdenv,
  cmake,
  ninja,
  pkg-config,
  qt6,
  desktop-file-utils,
  zlib,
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
    "--suffix PATH : ${lib.makeBinPath [ desktop-file-utils ]}"
  ];

  meta = {
    description = "Manages NihilityOS and any NixOS from one window";
    mainProgram = "nihility-center";
    license = lib.licenses.gpl3Plus;
    platforms = lib.platforms.linux;
  };
}
