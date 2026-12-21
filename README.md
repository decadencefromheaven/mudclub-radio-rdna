# Thrillbilly Mud Club Radio Unlock for GTA VI (VODKA RDNA)

This is an **unofficial standalone port of [Project Scorpion Radio Stations](https://github.com/therealencryptedstudios/project-scorpion-radio-stations)**, originally developed by [therealencryptedstudios](https://github.com/therealencryptedstudios). The original native-radio unlock is their work. This port adapts the Mud Club portion to VODKA RDNA's DLL mod loader and uses VODKA RDNA's existing hook design.

Experimental native Windows x64 plugin for VODKA RDNA 1.5.0-pre.2, targeting the Xbox Series GTA VI executable 1.0.2.1. It adds Thrillbilly Mud Club Radio to the vehicle radio wheel and prevents the game from re-locking that station. The plugin uses only the title's own assets.

## In-game test

![Thrillbilly Mud Club Radio selected outside the club, playing Blood and Thunder by Mastodon](screenshot.png)

Confirmed in-game at the motel in Chapter 2 on Windows 11 with a Radeon RX 7800 XT, VODKA RDNA 1.5.0-pre.2 and GTA VI Xbox Series build 1.0.2.1. The station appeared in the vehicle radio wheel, displayed its original track metadata, and played audio outside the Mud Club. Other versions remain untested.

Version 0.1.0 could lose the station after leaving certain areas. Version 0.1.1 additionally intercepts the game's separate station visibility setter. The fix passed isolated hook and setter tests and an in-game drive through the previously affected area. The station remained visible and continued playing after moving to another region and switching vehicles. Full-map coverage has yet to be verified.

## Installation

1. Close the game.
2. Download `mudclub-rdna.dll` from the [v0.1.1 release page](https://github.com/decadencefromheaven/mudclub-radio-rdna/releases/tag/v0.1.1).
3. In the VODKA RDNA installation directory (the directory with `vodka.exe`), create a folder called `mods` if it does not exist. Put the DLL there.
4. Start the game normally and select Thrillbilly Mud Club Radio in a vehicle.

The resulting path should be `VODKA-RDNA\mods\mudclub-rdna.dll`. The loader picks up DLL mods automatically. No launcher changes are necessary.

For a separate mod profile, set `LARP_MODS_DIR` to a directory containing the DLL. To disable the mod, close the game and remove the DLL from the mod directory, or launch without that separate profile.

The plugin intercepts VODKA's synchronous image mapping call and verifies the mapped PE's size, expected instructions, and uninitialized radio manager before installing its native hooks. It logs its status to stderr with the prefix `[mudclub-rdna]`. It does not write to the game executable or save files.

## Build and verification

Run `build.ps1` from Windows with MSVC x64 Build Tools installed. It builds the DLL and two local smoke tests and runs the synthetic station test.

`check_mapping.exe mudclub-rdna.dll <path-to-VODKA-prepared-larp-image.dll>` validates the hook bridge in a separate process against a prepared image with no title entry point. The image is mapped read-only on disk; patches are confined to the test process. It does not run the game or include any game assets.

The smoke tests are not a substitute for in-game verification of the radio wheel and playback.

## Attribution and license

GPL-3.0-only. Includes adaptations of the native station functionality in [Project Scorpion Radio Stations](https://github.com/therealencryptedstudios/project-scorpion-radio-stations/tree/1a88bb61e179addeb843c65eb7fc13829306964b) by therealencryptedstudios and the hook thunk implementation in [VODKA RDNA](https://github.com/VGLALALA/vodka-rdna/tree/bcc6cc1b38b45ac727ff074632a1eade11641b05), itself derived from Darner. This project is independent and is not affiliated with Rockstar Games, VODKA, or Project Scorpion.
