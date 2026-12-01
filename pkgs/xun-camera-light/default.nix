{
  lib,
  stdenv,
  pkg-config,
  libcamera,
}:

stdenv.mkDerivation {
  pname = "xun-camera-light";
  version = "0.1";
  src = ./sample.cpp;
  dontUnpack = true;
  nativeBuildInputs = [ pkg-config ];
  buildInputs = [ libcamera ];

  buildPhase = ''
    runHook preBuild
    $CXX -std=c++20 -O2 -Wall -Wextra -pthread -x c++ "$src" \
      $(pkg-config --cflags --libs libcamera) -o xun-camera-light
    runHook postBuild
  '';

  installPhase = ''
    runHook preInstall
    install -Dm755 xun-camera-light "$out/bin/xun-camera-light"
    install -Dm644 ${../../LICENSE} "$out/share/licenses/xun-camera-light/COPYING"
    runHook postInstall
  '';

  meta = {
    license = lib.licenses.gpl2Only;
    mainProgram = "xun-camera-light";
  };
}
