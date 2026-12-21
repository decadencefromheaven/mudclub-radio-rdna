# Mud Club Radio for VODKA RDNA

Experimental native Windows x64 plugin for VODKA RDNA 1.5.0-pre.2, targeting the Xbox Series GTA VI executable 1.0.2.1. It adds Thrillbilly Mud Club Radio to the vehicle radio wheel and prevents the game from re-locking that station. The plugin uses only the title's own assets.

## Installation

- Close the game.
- Put `mudclub-rdna.dll` in a dedicated directory and set `LARP_MODS_DIR` to that directory in your existing VODKA launcher script.
- Start the game and check the radio wheel in a vehicle. Use the existing game's radio controls.
- To disable, restart without that environment variable or remove the DLL from that dedicated directory.

The plugin intercepts VODKA's synchronous image mapping call and verifies the mapped PE's size, expected instructions, and uninitialized radio manager before installing the two native hooks. It logs its status to stderr with the prefix `[mudclub-rdna]`. It does not write to the game executable or save files.

## Build and verification

Run `build.ps1` from Windows with MSVC x64 Build Tools installed. It builds the DLL and two local smoke tests and runs the synthetic station test.

`check_mapping.exe mudclub-rdna.dll <path-to-VODKA-prepared-larp-image.dll>` validates the hook bridge in a separate process against a prepared image with no title entry point. The image is mapped read-only on disk; patches are confined to the test process. It does not run the game or include any game assets.

The smoke tests are not a substitute for in-game verification of the radio wheel and playback.

## Attribution and license

GPL-3.0-only. Includes adaptations of the native station functionality in [Project Scorpion Radio Stations](https://github.com/therealencryptedstudios/project-scorpion-radio-stations/tree/1a88bb61e179addeb843c65eb7fc13829306964b) by therealencryptedstudios and the hook thunk implementation in [VODKA RDNA](https://github.com/VGLALALA/vodka-rdna/tree/bcc6cc1b38b45ac727ff074632a1eade11641b05), itself derived from Darner. This project is independent and is not affiliated with Rockstar Games, VODKA, or Project Scorpion.
