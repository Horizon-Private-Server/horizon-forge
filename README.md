# Horizon Forge
A map editor for Ratchet: Deadlocked and Ratchet & Clank 3/UYA Multiplayer (PS2).

## Overview

Forge is a tool to make custom maps for Ratchet: Deadlocked and Ratchet & Clank 3/UYA Multiplayer (PS2).

https://github.com/Horizon-Private-Server/horizon-forge/assets/2020854/c6561f28-258b-4f94-ac1a-32418d37458f

Forge consists of
- Modified fork of [wrench](https://github.com/Dnawrkshp/wrench/tree/forge)
- Commandline packing tool (not yet open source)
- Unity Editor scripts to facilitate the importing, editing, and exporting of map data.

## Usage

Please refer to our [Wiki](https://github.com/Horizon-Private-Server/horizon-forge/wiki/Setup-Guide) for information on how to install and use Forge.

## Contributing

We welcome contributions to Forge! Please use our [issues](https://github.com/Horizon-Private-Server/horizon-forge/issues) board to begin discussion. PRs are welcome.

### PVar Overlays

PVar overlay definitions live in `pvars/`:

- `uya.json`: UYA pvars.
- `dl.json`: Deadlocked pvars.
- `dl_custom_mobys.json`: Shared Deadlocked custom moby pvars, including those with legacy Raids names.
- `dl_raids.json`: Raids-specific pvars.
- `dl_survival.json`: Survival-specific pvars.
- `common.json`: Pvars shared by both games, such as ambient sounds.

Forge loads all `*.json` files in this folder in filename order. Each file contains an array of overlay definitions. Use `Forge > Utilities > Refresh PVar Overlays` after editing them.

### Project Setup

Setting up the project with git is nearly the same as following the [setup guide](https://github.com/Horizon-Private-Server/horizon-forge/wiki/Setup-Guide). The only difference is that you will clone the repo down instead of using the [latest release zip](https://github.com/Horizon-Private-Server/horizon-forge/releases/latest).

1. Clone with git `git clone https://github.com/Horizon-Private-Server/horizon-forge.git`
2. Install [dependencies](https://github.com/Horizon-Private-Server/horizon-forge/wiki/Setup-Guide#dependencies).
3. Download the [latest tools package](https://github.com/Horizon-Private-Server/horizon-forge/releases/latest) for your OS. Place the contents of the zip into your `horizon-forge` directory.
   ![image](https://github.com/Horizon-Private-Server/horizon-forge/assets/2020854/e39bae40-8dc8-4544-bf5f-2e074f4cd28e).
4. Open the project in Unity.
5. Complete the Startup window and `Import Assets`

For more info on how to use Forge, please refer to our [wiki](https://github.com/Horizon-Private-Server/horizon-forge/wiki/Getting-Started).
