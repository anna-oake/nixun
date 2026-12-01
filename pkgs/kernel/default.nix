{ pkgs, tapas, xun }:
let
  inherit (pkgs) buildLinux callPackage fetchurl lib llvmPackages;
  version = "7.4-rc5";
  src = fetchurl {
    name = "linux-${version}.tar.gz";
    url = "https://codeload.github.com/torvalds/linux/tar.gz/refs/tags/v${version}";
    hash = "sha256-8FccG4w9RWq6OCx4s+eX/1hlMgdPBqRlC/SlNHxJCJk=";
  };

  namedPatch = patch: {
    name = lib.removeSuffix ".patch" (baseNameOf (toString patch));
    inherit patch;
  };
  boardFiles = callPackage ./board-files.patch.nix { inherit src xun tapas; };
in
buildLinux {
  inherit (llvmPackages) stdenv;
  inherit src version;
  pname = "linux-xun";
  modDirVersion = "${lib.versions.pad 3 version}-xun";
  defconfig = "xun_defconfig";
  enableCommonConfig = false;
  autoModules = false;

  kernelPatches = map namedPatch [
    ./sm6225/platform.patch
    ./sm6225/clocks.patch
    ./sm6225/display.patch
    ./sm6225/audio.patch
    ./sm6225/camera.patch
    ./sm6225/charger.patch
    ./trion-pll-legacy-mode.patch
  ] ++ [
    { name = "xun-board-files"; patch = boardFiles; }
  ] ++ map namedPatch [
    ./board-integration.patch
    ./board-hardware.patch
    ./panel-m84-36-backlight.patch
    ./fastrpc-suspend.patch
    ./fs1815-dapm.patch
    ./wcd937x-capture-runtime-pm.patch
    ./iris-sm6225.patch
    ./wcn3990-beacon-hints.patch
    ./cameras.patch
    ./poweroff.patch
    "${xun}/build/patches/bq2589x-id.patch"
    "${xun}/build/patches/bq2589x-quickcharge.patch"
    ./wcn3990-bluetooth.patch
    "${xun}/build/patches/wusb3801-typec-psy.patch"
  ];
  extraMeta.platforms = [ "aarch64-linux" ];
}
