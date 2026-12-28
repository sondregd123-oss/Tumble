# Tumble: the LegacyEX modding framework

LegacyEX loads mods by itself. Tumble is a mod that adds to that: a Mods menu in the game, and tools, armour, ores
and more for other mods to use from Lua. Players of a mod that uses `tumble.` need Tumble installed too.

## Install Tumble

Unzip `Tumble.zip` into the game folder, next to `Minecraft.Client.exe`, and start the game. The starter mod comes with
it, turned off. Tumble has a DLL made for one version of the game (Windows only): if an update makes `latest.log` say
`native tumble: ... not loaded`, it needs building again (`tumble-mod/build.sh`).

**Help & Options > Mods** lists your mods and turns them on or off. A change counts after a restart. Turning a mod off
renames its `mod.json` to `mod.json.off`. Its blocks and items disappear from worlds you open without it.

## Joining other games

With only Tumble on, you can join games and servers that have no mods. A mod that changes gameplay (`side: "both"` with
scripts, a DLL or game data) has to be the same on both sides: turn it off to join a game without it. While such a mod
uses Tumble, Tumble has to be the same on both sides too. The Mods menu says which mods this goes for.

## Install a mod

A mod is a folder inside `Windows64/mods/` or `mods/`, next to where the game runs.

To try the starter mod, turn it on in **Help & Options > Mods**, restart the game and open a world. Its source is in
`tools/pc/lua-example/starter`. You get your position on screen (H hides it), `/pos`, `/kit`, and rotten flesh smelts into leather.

`print()` output and script errors go to `latest.log`. Restart the game after changing a mod.

Launch options: `--mods DIR` loads mods from another folder, `--no-mods` turns mods off,
`--no-native-mods` turns off native mods only.

## Folder layout

```
mymod/
  mod.json
  scripts/client.lua    each player's game
  scripts/host.lua      the host or dedicated server
  scripts/content.lua   blocks, items, recipes (side must be "both")
  textures/*.png        textures for your blocks and items
  assets/...            files that replace the game's own, by the same path
  native/win64.dll      native mod (Windows only)
```

All parts are optional except `mod.json`.

## mod.json

| Field | Meaning |
|---|---|
| `id` | Required. Lowercase letters, digits, `_`, `-`, `.`. Use it as the folder name. |
| `name`, `version`, `description`, `authors` | For people. |
| `side` | `both` (default), `client` or `server`. A `client` mod runs no host script; a `server` mod runs no client script. |
| `priority` | Higher loads first and wins when two mods replace the same file. |
| `api` | Lowest mod API the mod needs. Default 1. |

With `side: "both"`, scripts and gameplay files are fingerprinted, so players should have the same copy.

## Lua

Each script has its own sandbox: no file or program access, 64 MB of memory, and a handler that runs longer
than 200 ms is stopped. A script is disabled after 10 errors.

Available in `client.lua` and `host.lua`:

- `events.on(name, function)`
- `commands.register(name, function, help)`: return a string to reply. Do not use the same name on both sides,
  the client one wins.
- `timer.after(ticks, fn)`, `timer.every(ticks, fn)`, `timer.cancel(id)`: 20 ticks is one second.
- `require("util")` loads `scripts/util.lua`.
- `mod.id/name/version/side`, `game.version/api/side`, `print(...)`

### client.lua

| Event | Arguments | Return |
|---|---|---|
| `tick` | tick number | |
| `world_join`, `world_leave` | | |
| `hud` | width, height | |
| `chat` (a message about to be shown) | text | `false` hides it, a string replaces it |
| `key` | key name (`"h"`, `"f9"`, `"space"`) | |

Commands get `(arguments)`.

- `client.in_world()`, `client.player_name()`, `client.position()`, `client.dimension()`
- `client.message(text)` shows text to you only; `client.say(text)` sends chat
- `client.block(x, y, z)` returns name, data
- `client.key_down(name)`
- `hud.text(x, y, text, colour, shadow)`, `hud.rect(x1, y1, x2, y2, colour)`, `hud.text_width(text)`, `hud.size()`.
  Colours are `0xAARRGGBB`; alpha 0 counts as solid. Draw only inside a `hud` handler.

### host.lua

| Event | Arguments | Return |
|---|---|---|
| `server_start`, `server_stop` | | |
| `tick` | tick number | |
| `player_join`, `player_leave` | player | |
| `chat` | player, text | `false` blocks it, a string replaces it |
| `block_break`, `block_place` | player, x, y, z, block, data, dimension | `false` cancels |

Commands get `(player, arguments)` and any player can run them; check `player:is_operator()` if it matters.

- `server.players()`, `server.player(name)`, `server.broadcast(text)`, `server.dedicated()`
- `server.ticks()`, `server.time()`, `server.set_time(t)` (24000 is a day)
- `server.block(x, y, z, dimension)`, `server.set_block(x, y, z, name, data, dimension)`.
  Dimension: 0 overworld, -1 nether, 1 end. Only loaded chunks work.
- `player:name()`, `uid()`, `online()`, `position()`, `dimension()`, `health()`, `set_health(n)`, `kill()`
- `player:message(text)`, `teleport(x, y, z, yaw, pitch)`, `give(item, count, data)`, `kick()`,
  `is_host()`, `is_operator()`

### content.lua

```lua
content.block{id = "ruby_block", name = "Block of Ruby", texture = "ruby_block",  -- textures/ruby_block.png
              material = "metal", sound = "metal", hardness = 5, light = 0, tab = "building"}
content.item{id = "ruby", name = "Ruby", texture = "ruby", stack = 64, tab = "materials"}
content.item{id = "ruby_apple", texture = "ruby_apple", food = {hunger = 4, saturation = 0.6}}
content.recipe{result = "ruby_block", pattern = {"RRR", "RRR", "RRR"}, key = {R = "ruby"}}
content.recipe{result = "ruby", count = 9, ingredients = {"ruby_block"}}
content.smelt{input = "rotten_flesh", result = "leather", count = 1, xp = 0.1}
```

Blocks also take `side`, `top`, `bottom`, `description`, `resistance`, `drops` and `drop_count`.
A name without `:` means your mod's block or item if it has one, otherwise the game's.

### content.lua with Tumble

```lua
assert(tumble, "This mod needs Tumble")
content.block{id = "ruby_ore", name = "Ruby Ore", texture = "ruby_ore", hardness = 3, drops = "ruby"}
tumble.ore{block = "ruby_ore", dimension = "overworld", tries = 8, size = 5, min_y = 5, max_y = 40}
tumble.mining_level{block = "ruby_ore", level = 2}
tumble.material{id = "ruby", repair = "ruby", durability = 900, speed = 7, damage = 2.5}
tumble.gear{id = "ruby_sword", name = "Ruby Sword", kind = "sword", material = "ruby"}
tumble.upgrade{from = "iron_sword", with = "ruby", to = "ruby_sword"}
tumble.fireproof{"ruby", "ruby_sword"}
```

- `tumble.material`: `id`, `repair` (item), `level` (0 wood, 1 stone, 2 iron, 3 diamond), `durability`, `speed`,
  `damage`, `enchantability`, `armor_durability`, `toughness`,
  `armor = {helmet = 3, chestplate = 8, leggings = 6, boots = 3}`, `armor_texture`. What you leave out is diamond's.
- `armor_texture = "ruby"` is the picture of worn armour (64x32): put `ruby_1.png` (all but leggings) and `ruby_2.png`
  (leggings) in both `assets/Common/res/armor/` and `assets/Common/res/1_2_2/armor/`.
- `tumble.gear`: `kind` is `sword`, `shovel`, `pickaxe`, `axe`, `hoe`, `helmet`, `chestplate`, `leggings` or `boots`.
  `texture` is the id if you leave it out. It adds no recipe; use `content.recipe` or `tumble.upgrade`.
- `tumble.ore`: veins of up to `size` blocks, `tries` per chunk, in `overworld`, `nether` or `end`. `replaces` is the
  block they grow in. Only newly generated chunks get them.
- `tumble.mining_level`: the pickaxe a block needs to drop anything.
- `tumble.upgrade`: adds the recipe `from` + `with` = `to`, and the new item keeps enchantments, name and wear.
- `tumble.fireproof`: dropped items that do not burn and float in lava.

[netherite-mod](netherite-mod/scripts/content.lua) is a full example.

## Native mods

For new mobs, effects, enchantments, structures, saved data or changes to vanilla behaviour, write C++ against
[PcNativeMod.h](https://github.com/Xymifun/LegacyEX-PC/blob/main/source/platform/pc/PcNativeMod.h). Start from
[ExampleMod.cpp](https://github.com/Xymifun/LegacyEX-PC/blob/main/tools/pc/native-example/ExampleMod.cpp); its top comment has the build steps.
Native mods run with full access to your computer, so only install ones you trust.
