{
  writeShellApplication,
  coreutils,
  gnugrep,
  nix,
  systemd,
  util-linux,
}:

writeShellApplication {
  name = "nihility-center-activate";
  runtimeInputs = [
    coreutils
    gnugrep
    nix
    systemd
    util-linux
  ];
  text = builtins.readFile ./activate.sh;
}
