{
  writeShellApplication,
  coreutils,
  gitMinimal,
  jq,
  rsync,
}:

writeShellApplication {
  name = "nihility-center-backup";
  runtimeInputs = [
    coreutils
    gitMinimal
    jq
    rsync
  ];
  text = builtins.readFile ./backup.sh;
}
