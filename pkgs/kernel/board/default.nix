{ runCommand }:

runCommand "xun-board-files.patch" { } ''
  add_file() {
    diff -u --label /dev/null --label "b/$2" /dev/null "$1" || test "$?" -eq 1
  }

  {
    add_file ${./xun_defconfig} arch/arm64/configs/xun_defconfig
    add_file ${./sm6225-xiaomi-xun.dts} arch/arm64/boot/dts/qcom/sm6225-xiaomi-xun.dts
    add_file ${./panel-xiaomi-m84-36-02-0a.c} drivers/gpu/drm/panel/panel-xiaomi-m84-36-02-0a.c
    add_file ${./sh366101.c} drivers/power/supply/sh366101.c
    add_file ${./fs1815.c} sound/soc/codecs/fs1815.c
  } > "$out"
''
