{
  runCommand,
  m4,
  alsa-utils,
  xun,
  audioreach,
}:
runCommand "xun-audioreach-firmware"
  {
    nativeBuildInputs = [
      m4
      alsa-utils
    ];
    passthru.compressFirmware = false;
  }
  ''
    install -Dm644 ${audioreach}/LICENSE.BSD-3-Clause \
      "$out/share/licenses/xun-audioreach-firmware/LICENSE.BSD-3-Clause"
    fw="$out/lib/firmware"
    mkdir -p "$fw/qcom/sm4250"
    m4 -I ${audioreach} ${xun}/build/topology/SM6225-Xun.m4 > SM6225-Xun.conf
    alsatplg -c SM6225-Xun.conf -o "$fw/qcom/sm4250/SM6225-Xun-tplg.bin" ||
      test -s "$fw/qcom/sm4250/SM6225-Xun-tplg.bin"
  ''
