# Mewgenics co-op mod pack

A Windows installer that sets up the same 22 Mewgenics mods on two PCs, so they can be played together with [FFB Co-op](https://ffbcoop.com). FFB Co-op refuses players whose mods differ, so every file is checked against a fixed list.

**The mods are not in this repository.** They belong to their authors. The installer opens each mod's Nexus page, waits for you to download it, and checks it before installing.

## Install

You need **Mewgenics 1.1.21239** on Steam. Other versions are refused. The installer isn't code-signed, so Windows may warn about an unknown publisher.

**If you were given the mod files:** download `Mewgenics-Coop-Modpack-Installer.exe` from [Releases](../../releases/latest), put it in the same folder as the files, run it and press **Install**. If FFB Co-op is among the files, it is set up too.

**Otherwise:**

1. Install **FFB Co-op v142.1** from [ffbcoop.com](https://ffbcoop.com) and start it once.
2. Log in to [nexusmods.com](https://www.nexusmods.com) in your browser.
3. Run the installer and press **Install**. The Nexus pages open one at a time (22 downloads). If one doesn't start by itself, press *Manual* or *Slow download* on the page.

The fixed Bigger Wallet and Furniture Sale builds aren't on Nexus, so this way the installer offers to leave them out. Both players must then leave out the same ones.

Your saves are copied to `Documents\Mewgenics save backup <date>` first. Files it replaces are moved to `Replaced by mod pack <date>` in the game folder.

## Play

- **Co-op:** run `Play Co-op (modded).bat` in the game folder. Both players need to start this way.
- **Solo:** open `Mewtator\Mewtator.exe` and launch from there. Leave *Co-op Compat* off.

Starting from Steam does not load most of the mods.

### Connecting (relay off)

The installer turns off FFB Co-op's relay (`"relay": false` in `FFB Co-op\mewcoop.json`). The relay server is in Helsinki, which added about 110 ms from the US; joining directly over [Tailscale](https://tailscale.com) measured about 65 ms. With the relay off there are no room codes: the joiner connects to the host's IP address on port 27600.

1. Both players install Tailscale. The host shares their PC with the joiner: in the Tailscale admin console, *Machines* → the host's PC → *…* → *Share*. Don't share accounts; a share only reaches that one PC.
2. The host presses **Host** as usual. Their Tailscale address is the `100.x.x.x` one shown by `tailscale ip -4`.
3. The joiner presses **Join** and enters that address.

To use room codes again, set `"relay": true` in `mewcoop.json` on both PCs.

## Status

Tested: the game starts with all 22 mods in solo and in co-op, and two PCs connect directly over Tailscale (about 65 ms). **Not tested yet: a full two-player run.** From reading the code:

| Mod | In co-op |
|---|---|
| Quick-Cleanup | Let the host donate dead cats |
| Furniture Sale | In a shared house, only the host should sell |
| Collar Menu Extender | Avoid CAMPAIGN mode; it changes class unlocks in the save |
| Solo Leveling | The level 18 reroll and level 25 item choice are the least certain |
| Bigger Wallet | Earning more than 99 coins in a real run is not tested yet, solo or co-op |

Let neither Mewgenics nor FFB Co-op update without testing again. The pack is tied to these versions.

## Co-op Compat

Five of the mods hook game functions that FFB Co-op also needs. `payload/Mewtator/mods/Co-op Compat` is a small DLL (source included) that holds those hooks back until FFB Co-op has finished, then attaches them behind its own.

It also makes FFB Co-op's "same mods" check skip four files that the mods write while running (`SoloLeveling.log`, `CollarMenuExtender_State.ini`, `cat_part_ranges.tsv`, `item_frame_ranges.tsv`), because they never match between two PCs. Everything else is still compared.

## Undo

Delete `version.dll`, `chainloader.ini`, `Play Co-op (modded).bat` and the `Mewtator` folder from the game folder, then move anything from `Replaced by mod pack <date>` back. A save that already contains modded cats or items may need your save backup.

## Downloads used

| Mod | Nexus file ID |
|---|---|
| [Mewtator](https://www.nexusmods.com/mewgenics/mods/1) | 1876 |
| [Mewjector](https://www.nexusmods.com/mewgenics/mods/218) | 1738 |
| [Improved Inventory](https://www.nexusmods.com/mewgenics/mods/526) | 1731 |
| [Quick-Cleanup](https://www.nexusmods.com/mewgenics/mods/341) | 1582 |
| [Trailblazer](https://www.nexusmods.com/mewgenics/mods/378) | 1584 |
| [Furniture Sale](https://www.nexusmods.com/mewgenics/mods/421) | fixed build, comes with the mod files |
| [Mewlinks](https://www.nexusmods.com/mewgenics/mods/512) | 1616 |
| [Show Set Bonuses - Indicators](https://www.nexusmods.com/mewgenics/mods/44) | 1861 |
| [Event Compendium](https://www.nexusmods.com/mewgenics/mods/350) | 1478 |
| [Collar Menu Extender](https://www.nexusmods.com/mewgenics/mods/544) | 1718 |
| [Commander Class V2 - Full Colour](https://www.nexusmods.com/mewgenics/mods/240) | 1758 |
| [Tactician Collar](https://www.nexusmods.com/mewgenics/mods/456) | 1642 |
| [New Disorders](https://www.nexusmods.com/mewgenics/mods/136) | 1835 |
| [Less Cats (half)](https://www.nexusmods.com/mewgenics/mods/24) | 42 |
| [Bigger Storage Early](https://www.nexusmods.com/mewgenics/mods/9) | 355 |
| [Better Furniture](https://www.nexusmods.com/mewgenics/mods/34) | 54 |
| [No Breaking Items](https://www.nexusmods.com/mewgenics/mods/19) | 518 |
| [Guaranteed Boss Loot](https://www.nexusmods.com/mewgenics/mods/536) | 1683 |
| [Better Loot](https://www.nexusmods.com/mewgenics/mods/161) | 501 |
| [Easier Sets](https://www.nexusmods.com/mewgenics/mods/78) | 212 |
| [Reroll Level ups x3](https://www.nexusmods.com/mewgenics/mods/31) | 826 |
| [Solo Leveling](https://www.nexusmods.com/mewgenics/mods/448) | 1730 |
| [MewCatPartFramework](https://www.nexusmods.com/mewgenics/mods/489) | 1606 |

Bigger Wallet is a modified build of [Pseudonym_Tim's mod](https://github.com/Pseudonym-Tim/mewgenics-bigger-wallet) (MIT). It comes with the mod files, not from Nexus.

Furniture Sale is a modified build of [Pseudonym_Tim's mod](https://github.com/Pseudonym-Tim/mewgenics-sell-furniture) (MIT). After co-op reloads the house it read the old house, which is being cleared away, and that crashed the game. It now reads the newest one. It comes with the mod files, not from Nexus.

## Build

`installer/build.ps1` uses the C# compiler that ships with Windows. `installer/make_files_list.py` rebuilds `files.txt` from an installed game and the downloads.

Not affiliated with the Mewgenics developers, FFB Co-op or the mod authors.
