{
  writeShellApplication,
  compsize,
  coreutils,
  nix,
  systemd,
  util-linux,
}:

writeShellApplication {
  name = "nihility-center-clean";
  runtimeInputs = [
    compsize
    coreutils
    nix
    systemd
    util-linux
  ];
  text = builtins.readFile ./clean.sh;
}
