# Tumble

A modding framework for [LegacyEX](https://github.com/Xymifun/LegacyEX-PC) on Windows. It installs on an unmodified copy
of the game: no game files are replaced.

LegacyEX already loads mods by itself. Tumble adds:

- **A Mods menu in the game** (Help & Options > Mods) that lists your mods and turns them on or off.
- **More for mod makers, from Lua only:** tools, armour, ores, required pickaxe levels, fireproof items, and upgrades
  that keep enchantments.

This is an unofficial fan project. It is not made by the LegacyEX developers, Mojang or Microsoft, and has nothing to do
with the Tumble minigame.

## Install

1. Download `Tumble.zip` from [Releases](../../releases/latest).
2. Close the game and unzip it into the game folder, next to `Minecraft.Client.exe`. You should end up with
   `Windows64/mods/tumble`.
3. Start the game and open **Help & Options > Mods**.

To add another mod, put its folder in `Windows64/mods` and restart. To remove one, turn it off in the menu or delete its
folder. Its blocks and items disappear from worlds you open without it, so back up your worlds first.

Tumble contains a DLL, and Lua mods can come with DLLs of their own. Only install mods from people you trust.

## Which game version

| Tumble | LegacyEX |
|---|---|
| 1.1.1 | The `v0.1.2` release as updated on 27 December 2026 (content version `27f5a6a254fd9736`) |

The DLL only loads in the game version it was built for. After a game update it may need building again.

## Joining servers

| Mods turned on | Games without mods | Games with the same mods |
|---|---|---|
| Tumble only | Yes | Yes |
| Tumble and a mod that changes gameplay | No | Yes, with the same versions |

This check has been tried on one PC. Playing on an online server has not been tested yet.

## Make a mod

A mod is a folder with a `mod.json` and some Lua:

```lua
-- Windows64/mods/ruby/scripts/content.lua
assert(tumble, "This mod needs Tumble")
content.item{id = "ruby", name = "Ruby", texture = "ruby", tab = "materials"}
tumble.material{id = "ruby", repair = "ruby", durability = 900, speed = 7, damage = 2.5}
tumble.gear{id = "ruby_sword", name = "Ruby Sword", kind = "sword", material = "ruby"}
content.recipe{result = "ruby_sword", pattern = {"R", "R", "S"}, key = {R = "ruby", S = "stick"}}
```

**[MODDING.md](MODDING.md) is the full documentation**: folder layout, `mod.json`, every event and function, and native
mods. Two examples to copy from:

- [Starter mod](tools/pc/lua-example/starter): on-screen text, commands and a smelting recipe. It comes with
  `Tumble.zip`, turned off.
- [Netherite](netherite-mod/scripts/content.lua): an ore, tools, armour and upgrades. Its pictures are not included.

## If something goes wrong

Look in `latest.log`, next to `Minecraft.Client.exe`.

| What you see | What to do |
|---|---|
| No Mods button, and `native tumble: ... not loaded` | This Tumble was built for another game version. Get a matching one. |
| `This mod needs Tumble` | Install Tumble, or turn it back on by renaming its `mod.json.off` to `mod.json`. |
| `the host has other gameplay mods` | Turn off the mods it names and restart, or use the same mods as the host. |
| A script error with a line number | A mistake in that mod. Other mods keep working. |

## Build it yourself

You need the Android NDK's clang, a MinGW-w64 GCC, and the LegacyEX source and native SDK of the exact game version.
Tumble 1.1.1 was built from LegacyEX commit `b58942f`.

```sh
SDK=<native SDK folder> SRC=<LegacyEX source> OUT=out sh tumble-mod/build.sh
python tumble-mod/pack.py out .
```

## License

[GPL-3.0](LICENSE), the same as LegacyEX.
