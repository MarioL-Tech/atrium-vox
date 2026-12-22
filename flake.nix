{
  description = "Atrium-Vox Linux simulator and offline host checks";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.05";

  outputs = { nixpkgs, ... }:
    let
      each = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
      targets = each (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          inherit (pkgs) lib;
          files = lib.splitString "\n" (lib.removeSuffix "\n" (builtins.readFile ./nix/sources));
          source = lib.fileset.toSource {
            root = ./.;
            fileset = lib.fileset.unions (map (name:
              let file = ./. + "/${name}";
              in assert builtins.readFileType file == "regular"; file) files);
          };
          host = name: program: inputs: commands: pkgs.stdenv.mkDerivation {
            pname = "atrium-vox-${name}";
            version = "0.1-dev";
            src = source;
            strictDeps = true;
            nativeBuildInputs = [ pkgs.pkg-config ];
            buildInputs = inputs;
            dontConfigure = true;
            buildPhase = commands;
            meta = lib.optionalAttrs (program != null) { mainProgram = program; };
            installPhase = if program != null then ''
              install -Dm755 build/${program} "$out/bin/${program}"
            '' else "touch $out";
          };
          contracts = [ pkgs.nlohmann_json pkgs.mbedtls ];
          desktop = contracts ++ [ pkgs.SDL2 pkgs.espeak-ng pkgs.libsamplerate ];
          simulator = host "simulator" "vox" [ pkgs.SDL2 ] "bash build.sh sim";
          virtual = host "virtual" "virtual-vox" desktop ''
            bash build.sh virtual
            SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/virtual-display
          '';
        in {
          packages = { inherit simulator virtual; default = simulator; };
          checks = {
            inherit simulator virtual;
            core = host "core" null [] "bash build.sh test";
            voice = host "voice" null contracts ''
              bash build.sh relay
              bash build.sh voice-contract
            '';
          };
          shell = pkgs.mkShell {
            nativeBuildInputs = [ pkgs.pkg-config ];
            buildInputs = desktop;
          };
          talkShell = pkgs.mkShell {
            nativeBuildInputs = [ pkgs.pkg-config pkgs.python3 pkgs.fontconfig ];
            buildInputs = desktop ++ [ pkgs.SDL2_ttf pkgs.whisper-cpp ];
          };
        });
    in {
      packages = each (s: targets.${s}.packages);
      checks = each (s: targets.${s}.checks);
      devShells = each (s: {
        default = targets.${s}.shell;
        talk = targets.${s}.talkShell;
      });
    };
}
