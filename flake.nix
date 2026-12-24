{
  description = "PulseClick – Qt 6 Wayland autoclicker for Linux";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      inherit (nixpkgs) lib;
      forLinux = lib.genAttrs [
        "x86_64-linux"
        "aarch64-linux"
      ];
    in
    {
      packages = forLinux (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          inherit (pkgs) qt6 llvmPackages;
          # Xmake locates Qt headers, libraries, moc and qmltyperegistrar via one qmake.
          qtSdk = qt6.env "pulseclick-qt" [ qt6.qtdeclarative ];
          qtModules = [
            qt6.qtbase
            qt6.qtdeclarative
            qt6.qtsvg
            qt6.qtwayland
            pkgs.kdePackages.layer-shell-qt
          ];
        in
        {
          default = self.packages.${system}.pulseclick;
          pulseclick = pkgs.clangStdenv.mkDerivation {
            pname = "pulseclick";
            version = builtins.head (
              builtins.match ''.*local version = "([^"]+)".*'' (builtins.readFile ./xmake.lua)
            );

            src = lib.fileset.toSource {
              root = ./.;
              fileset = lib.fileset.unions [
                ./LICENSE
                ./xmake.lua
                ./xmake
                ./src
                ./qml
                ./packaging/install.qrc
                ./packaging/io.github.pulseclick.PulseClick.desktop
                ./tests
              ];
            };

            strictDeps = true;
            nativeBuildInputs = [
              pkgs.xmake
              pkgs.pkg-config
              llvmPackages.clang-tools
              (lib.getBin llvmPackages.llvm)
              qtSdk
              qt6.wrapQtAppsHook
              pkgs.dbus
            ];
            buildInputs = qtModules ++ [ pkgs.wayland ];

            # Tests and xmake run execute before wrapQtAppsHook wraps the installed binary.
            QT_PLUGIN_PATH = lib.makeSearchPath qt6.qtbase.qtPluginPrefix qtModules;

            configurePhase = ''
              runHook preConfigure
              export HOME="$TMPDIR" LC_ALL=C.UTF-8
              xmake f -m release --qt=${qtSdk} --test_bus=y
              runHook postConfigure
            '';

            buildPhase = ''
              runHook preBuild
              xmake -j "$NIX_BUILD_CORES" pulseclick
              runHook postBuild
            '';

            doCheck = true;
            checkPhase = ''
              runHook preCheck
              export FONTCONFIG_FILE=${pkgs.makeFontsConf { fontDirectories = [ pkgs.noto-fonts-cjk-sans ]; }}
              xmake test -j "$NIX_BUILD_CORES" --output-on-failure
              runHook postCheck
            '';

            installPhase = ''
              runHook preInstall
              xmake install -o "$out" pulseclick

              # Drop the SDK path Xmake prepends to the runtime library paths.
              rpath=$(patchelf --print-rpath "$out/bin/pulseclick")
              patchelf --set-rpath "''${rpath#${qtSdk}/lib:}" "$out/bin/pulseclick"
              runHook postInstall
            '';

            meta = {
              license = lib.licenses.mit;
              mainProgram = "pulseclick";
            };
          };
        }
      );

      apps = forLinux (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          tools = lib.makeBinPath [
            pkgs.xmake
            pkgs.patchelf
            pkgs.desktop-file-utils
          ];
        in
        {
          package = {
            type = "app";
            program = toString (pkgs.writeShellScript "pulseclick-package" ''
              export PATH="${tools}:$PATH"
              exec ${pkgs.bash}/bin/bash ${self}/packaging/package.sh "$@"
            '');
            meta.description = "Build native PulseClick distribution packages";
          };
        }
      );

      checks = forLinux (system: {
        inherit (self.packages.${system}) pulseclick;
      });

      devShells = forLinux (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          inherit (self.packages.${system}) pulseclick;
        in
        {
          default = (pkgs.mkShell.override { stdenv = pkgs.clangStdenv; }) {
            inputsFrom = [ pulseclick ];
            inherit (pulseclick) QT_PLUGIN_PATH;
          };
        }
      );
    };
}
