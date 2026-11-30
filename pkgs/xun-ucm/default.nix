{ alsa-ucm-conf, xun }:

alsa-ucm-conf.overrideAttrs (old: {
  prePatch = (old.prePatch or "") + ''
    cp -R ${xun}/build/ucm2/. ucm2/
    chmod -R u+w ucm2/Qualcomm/sm6225/xun
  '';
  patches = (old.patches or [ ]) ++ [ ./audio-routing.patch ];
})
