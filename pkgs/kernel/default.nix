{
  buildLinux,
  callPackage,
  fetchurl,
  lib,
  llvmPackages,
  ...
}@args:
let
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
  boardFiles = callPackage ./board { };
  boardPatches = [
    { name = "xun-board-files"; patch = boardFiles; }
  ] ++ map namedPatch [
    ./patches/audio.patch
    ./patches/board-integration.patch
    ./patches/camera.patch
    ./patches/charger.patch
    ./patches/clocks.patch
    ./patches/display.patch
    ./patches/fastrpc-suspend.patch
    ./patches/iris-sm6225.patch
    ./patches/platform.patch
    ./patches/poweroff.patch
    ./patches/sc2150.patch
    ./patches/wcn3990-beacon-hints.patch
    ./patches/wcn3990-bluetooth.patch
  ];

  kernelArgs = removeAttrs args [ "buildLinux" "callPackage" "fetchurl" "lib" "llvmPackages" ];
in
buildLinux ({
  inherit (llvmPackages) stdenv;
  inherit src version;
  pname = "linux-xun";
  modDirVersion = "${lib.versions.pad 3 version}-xun";
  defconfig = "xun_defconfig";
  enableCommonConfig = false;
  autoModules = false;

  extraMeta.platforms = [ "aarch64-linux" ];
} // kernelArgs // {
  kernelPatches = boardPatches ++ (kernelArgs.kernelPatches or [ ]);
})
