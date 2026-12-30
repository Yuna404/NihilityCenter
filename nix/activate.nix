{
  writeShellApplication,
  coreutils,
  gnugrep,
  nix,
  systemd,
}:

writeShellApplication {
  name = "nihility-center-activate";
  runtimeInputs = [
    coreutils
    gnugrep
    nix
    systemd
  ];
  text = builtins.readFile ./activate.sh;
}
