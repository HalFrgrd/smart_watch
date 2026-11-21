{
  description = "Zephyr / nRF Connect SDK environment for SmartWatch";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [ "x86_64-linux" "aarch64-linux" "x86_64-darwin" "aarch64-darwin" ];
      forEachSupportedSystem = f: nixpkgs.lib.genAttrs supportedSystems (system: f {
        pkgs = import nixpkgs { inherit system; };
      });
    in
    {
      devShells = forEachSupportedSystem ({ pkgs }:
        let
          pyEnv = pkgs.python3.withPackages (ps: with ps; [
            west
            pyelftools
            pyyaml
            pykwalify
            jsonschema
            requests
            canopen
            packaging
            progress
            psutil
            anytree
            kconfiglib
            pyparsing
            intelhex
            colorama
            tabulate
          ]);

          westWrapped = pkgs.writeShellScriptBin "west" ''
            exec ${pyEnv}/bin/python3 -m west.app.main "$@"
          '';

          cmakeWrapped = pkgs.writeShellScriptBin "cmake" ''
            is_config=1
            for arg in "$@"; do
              if [ "$arg" = "-E" ] || [ "$arg" = "--build" ] || [ "$arg" = "--version" ] || [ "$arg" = "--help" ] || [ "$arg" = "-P" ]; then
                is_config=0
                break
              fi
            done

            if [ "$is_config" -eq 1 ]; then
              exec ${pkgs.cmake}/bin/cmake \
                -DPython3_EXECUTABLE:FILEPATH="${pyEnv}/bin/python3" \
                -DPYTHON_EXECUTABLE:FILEPATH="${pyEnv}/bin/python3" \
                -DWEST_PYTHON:FILEPATH="${pyEnv}/bin/python3" \
                "$@"
            else
              exec ${pkgs.cmake}/bin/cmake "$@"
            fi
          '';
        in
        {
          default = pkgs.mkShell {
            packages = [
              westWrapped
              cmakeWrapped
              pyEnv
              pkgs.ninja
              pkgs.dtc
              pkgs.gcc-arm-embedded
              pkgs.git
              pkgs.probe-rs-tools
              pkgs.dfu-util
              pkgs.usbutils
              pkgs.pkg-config
              pkgs.SDL2
            ];

            env = {
              ZEPHYR_TOOLCHAIN_VARIANT = "gnuarmemb";
              GNUARMEMB_TOOLCHAIN_PATH = "${pkgs.gcc-arm-embedded}";
              Python3_ROOT_DIR = "${pyEnv}";
              Python3_EXECUTABLE = "${pyEnv}/bin/python3";
              PYTHON_EXECUTABLE = "${pyEnv}/bin/python3";
              ZEPHYR_PYTHON = "${pyEnv}/bin/python3";
              WEST_PYTHON = "${pyEnv}/bin/python3";
            };

            shellHook = ''
              export PATH="${pyEnv}/bin:$PATH"
              export ZEPHYR_TOOLCHAIN_VARIANT="gnuarmemb"
              export GNUARMEMB_TOOLCHAIN_PATH="${pkgs.gcc-arm-embedded}"
              export Python3_ROOT_DIR="${pyEnv}"
              export Python3_EXECUTABLE="${pyEnv}/bin/python3"
              export PYTHON_EXECUTABLE="${pyEnv}/bin/python3"
              export ZEPHYR_PYTHON="${pyEnv}/bin/python3"
              export WEST_PYTHON="${pyEnv}/bin/python3"
              echo "SmartWatch Zephyr/NCS build environment initialized."
            '';
          };
        }
      );
    };
}
