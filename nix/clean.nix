{
  writeShellApplication,
  compsize,
  coreutils,
  gnugrep,
  nix,
  systemd,
  util-linux,
}:

writeShellApplication {
  name = "nihility-center-clean";
  runtimeInputs = [
    compsize
    coreutils
    gnugrep
    nix
    systemd
    util-linux
  ];
  text = builtins.readFile ./clean.sh;
}
