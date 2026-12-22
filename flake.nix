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
          host = name: inputs: commands: pkgs.stdenv.mkDerivation {
            pname = "atrium-vox-${name}";
            version = "0.1-dev";
            src = source;
            strictDeps = true;
            nativeBuildInputs = [ pkgs.pkg-config ];
            buildInputs = inputs;
            dontConfigure = true;
            buildPhase = commands;
            installPhase = if name == "simulator" then ''
              install -Dm755 build/vox "$out/bin/vox"
            '' else "touch $out";
          };
          contracts = [ pkgs.nlohmann_json pkgs.mbedtls ];
          simulator = host "simulator" [ pkgs.SDL2 ] "bash build.sh sim";
        in {
          packages = { inherit simulator; default = simulator; };
          checks = {
            inherit simulator;
            core = host "core" [] "bash build.sh test";
            voice = host "voice" contracts ''
              bash build.sh relay
              bash build.sh voice-contract
            '';
          };
          shell = pkgs.mkShell {
            nativeBuildInputs = [ pkgs.pkg-config ];
            buildInputs = contracts ++ [ pkgs.SDL2 pkgs.espeak-ng pkgs.libsamplerate ];
          };
        });
    in {
      packages = each (s: targets.${s}.packages);
      checks = each (s: targets.${s}.checks);
      devShells = each (s: { default = targets.${s}.shell; });
    };
}
