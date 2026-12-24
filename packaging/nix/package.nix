{ lib
, stdenv
, cmake
, ninja
, qt6
, ffmpeg
, nix-gitignore
, fetchFromGitHub
}:

let
  # The UI kit. The build would download it, and a Nix build has no network. The same
  # commit as `quilt_commit` in cmake/Quilt.cmake: change the two together. From source
  # and not the compiled release, which only fits one exact Qt.
  quilt = fetchFromGitHub {
    owner = "KromaKobra";
    repo = "quilt";
    rev = "0fc0da32c2e6676c1e32fe8d0a6f6ce28efb425a"; # v1.1.0
    hash = "sha256-iXq1xSpz4z+0TlHuh5sKcBv1bGesW3oWRow0/vaxhZE=";
  };

  # What wrapQtAppsHook gives the installed app and the tests, which run before that,
  # have to be told: tst_ui loads the whole interface.
  testModules = [ qt6.qtbase qt6.qtdeclarative qt6.qtmultimedia ];
in
stdenv.mkDerivation (finalAttrs: {
  pname = "krave";
  version = "0.0.0";

  src = nix-gitignore.gitignoreSource [ "packaging/nix/" "flake.nix" "flake.lock" ] ../..;

  nativeBuildInputs = [
    cmake
    ninja
    qt6.wrapQtAppsHook
    # qsb, invoked by qt_add_shaders() for the blend-mode fragment shaders.
    qt6.qtshadertools
  ];

  buildInputs = [
    qt6.qtbase
    qt6.qtdeclarative # Quick, QuickControls2, Particles, Shapes
    qt6.qtmultimedia
    qt6.qtshadertools
    # Not referenced by the build, but it carries the Wayland platform plugin;
    # without it in the wrap the app can only start under XWayland.
    qt6.qtwayland
  ];

  cmakeFlags = [
    (lib.cmakeBool "MV_BUILD_TESTS" finalAttrs.finalPackage.doCheck)
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_QUILT" "${quilt}")
  ];

  doCheck = true;

  # tests/CMakeLists.txt pins QT_QPA_PLATFORM=offscreen on the ones that need a
  # platform, which is what makes this work with no display in the sandbox.
  checkPhase = ''
    runHook preCheck
    export QT_PLUGIN_PATH="${lib.makeSearchPathOutput "out" qt6.qtbase.qtPluginPrefix testModules}"
    export QML2_IMPORT_PATH="${lib.makeSearchPathOutput "out" qt6.qtbase.qtQmlPrefix testModules}"
    ctest --output-on-failure
    runHook postCheck
  '';

  # ffmpeg is the decoder as well as the encoder, and is looked up via
  # QStandardPaths::findExecutable. Put it on the wrapped app's PATH so the
  # binary works without ffmpeg installed system-wide; MV_FFMPEG still
  # overrides it at runtime.
  qtWrapperArgs = [
    "--suffix PATH : ${lib.makeBinPath [ ffmpeg ]}"
  ];

  meta = {
    description = "Layered, frequency-reactive music visualizer with ffmpeg video export";
    homepage = "https://github.com/KromaKobra/eq_visualizer";
    # No LICENSE file in the repo yet - add one and set this when you pick one.
    mainProgram = "krave";
    platforms = lib.platforms.linux;
  };
})
