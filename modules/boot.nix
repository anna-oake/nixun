{ config, lib, modulesPath, pkgs, ... }:

let
  cfg = config.hardware.redmi-pad-se;
  dt = config.hardware.deviceTree;
  inherit (pkgs.callPackage ../pkgs/sources.nix { }) tapas;
  fallbackMacBytes = radio:
    let
      hash = builtins.hashString "sha256" "xun:${config.networking.hostName}:${radio}";
    in
    [ "02" ] ++ map (offset: builtins.substring offset 2 hash) [ 0 2 4 6 8 ];
  wifiBytes = lib.concatStringsSep " " (fallbackMacBytes "wifi");
  bluetoothBytes = lib.concatStringsSep " " (lib.reverseList (fallbackMacBytes "bluetooth"));
in
{
  config = lib.mkIf cfg.enable {
    boot = {
      loader.timeout = lib.mkDefault 1;
      loader.generic-extlinux-compatible.enable = true;
      # XF86PowerOff is the XKB symbol for the tablet's power key.
      plymouth.extraConfig = lib.mkIf config.boot.plymouth.enable ''
        XkbExtraEscButton=0x1008ff2a
      '';
      # Plymouth needs the XKB rules in the initrd to read input events.
      initrd.systemd.storePaths = lib.mkIf config.boot.plymouth.enable [ pkgs.xkeyboard-config ];
      kernelParams = [
        # Keep firmware-enabled regulator supplies on during boot.
        "regulator_ignore_unused"
        (if cfg.useFirmwareFramebuffer then "fbcon=rotate:2" else "video=DSI-1:panel_orientation=left_side_up")
      ];
    };

    hardware.deviceTree = {
      enable = true;
      name = "qcom/sm6225-xiaomi-xun.dtb";
      filter = "sm6225-xiaomi-xun.dtb";
      overlays = [
        {
          name = "xun-hardware";
          dtsText = ''
            /dts-v1/;
            /plugin/;
            #include <dt-bindings/interrupt-controller/irq.h>

            / { compatible = "xiaomi,xun"; };

            ${if cfg.useFirmwareFramebuffer then ''
              &mdss { status = "disabled"; };
              &panel { status = "disabled"; };
              &dispcc { status = "disabled"; };
            '' else ''
              &framebuffer0 { status = "disabled"; };
            ''}

            ${lib.optionalString (cfg.panelVariant != null) ''
              &panel { compatible = "xiaomi,${cfg.panelVariant}"; };
            ''}

            ${lib.optionalString (cfg.touchscreenVariant == "novatek-nt36532") ''
              &touchscreen {
                compatible = "novatek,nt36532-xun";
                firmware-name = "novatek/nt36532-xun.bin";
                interrupts = <80 IRQ_TYPE_EDGE_RISING>;
              };
            ''}

            &wifi {
              local-mac-address = [${wifiBytes}];
            };

            &uart3 {
              bluetooth { local-bd-address = [${bluetoothBytes}]; };
            };
          '';
        }
      ];
    };

    system.build.xunBootImage = pkgs.callPackage ../pkgs/boot-image {
      inherit tapas;
      uboot = pkgs.callPackage ../pkgs/uboot { };
      deviceTree = "${dt.dtbSource}/${dt.name}";
    };

    system.build.xunSparseRootImage = pkgs.callPackage "${modulesPath}/../lib/make-disk-image.nix" {
      inherit config pkgs;
      name = "xun-userdata-sparse";
      partitionTableType = "none";
      label = "NIXOS_XUN";
      baseName = "userdata";
      copyChannel = false;
      postVM = ''
        ${pkgs.android-tools}/bin/img2simg "$diskImage" "$diskImage.sparse"
        mv "$diskImage.sparse" "$diskImage"
        echo "file android-sparse-image $diskImage" > "$out/nix-support/hydra-build-products"
      '';
    };
  };
}
