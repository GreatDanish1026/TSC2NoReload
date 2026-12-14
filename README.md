# TSC2 No Reload 2.0.0

The Sinking City 2: firing never lowers the ammo loaded in your weapon. An empty weapon still has
to be loaded once. Reloading, pickups and your ammo reserve work as normal.

2.0.0 drops UE4SS. The 1.x bundle loaded through UE4SS, and UE4SS crashes the updated game at
startup. This version is a single `version.dll`, and it finds the game code by its bytes instead
of fixed addresses, so small game patches shouldn't break it.

## Install
1. Close the game.
2. If you had 1.x installed, delete `dwmapi.dll` and the `ue4ss` folder from
   `PlayGround\Binaries\Win64` (unless other mods use UE4SS).
3. Copy this archive's `PlayGround` folder into the game's main folder (Steam: Properties >
   Installed Files > Browse). You should end up with
   `PlayGround\Binaries\Win64\version.dll` and `TSC2NoReload.ini`.

## Check it's working
After you reach the main menu, open `PlayGround\Binaries\Win64\TSC2NoReload.log`. It should say
`Hook active`. After your first shot it also says `First shot intercepted`, and the loaded ammo
count before and after should be the same.

If the log says `Ammo function not found` or `Expected 1 call`, the game changed too much (or
another mod changed the same code). Nothing in the game is changed in that case.

## Turn off / remove
- Off: set `Enabled=0` in `TSC2NoReload.ini` and restart the game.
- Remove: delete `version.dll`, `TSC2NoReload.ini` and `TSC2NoReload.log`.

## Conflicts
Another mod that is also named `version.dll` (some loaders, e.g. OptiScaler setups) would
overwrite this one. Use only one.

## How it works
The game has a single function that takes ammo out of the loaded clip, and only the fire code
calls it. The mod redirects that one call so it asks for 0 rounds, then runs the game's own
function as usual. The exe on disk isn't changed and no save files are touched.

Author: GreatDanish
