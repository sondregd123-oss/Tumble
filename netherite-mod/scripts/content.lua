assert(tumble, "Netherite needs the Tumble mod")

content.block{id = "ancient_debris", name = "Ancient Debris", side = "ancient_debris_side",
              top = "ancient_debris_top", bottom = "ancient_debris_top", material = "stone", hardness = 30,
              resistance = 1200, tab = "building"}
content.block{id = "netherite_block", name = "Block of Netherite", texture = "netherite_block", material = "stone",
              hardness = 50, resistance = 1200, tab = "building"}
content.item{id = "netherite_scrap", name = "Netherite Scrap", texture = "netherite_scrap", tab = "materials"}
content.item{id = "netherite_ingot", name = "Netherite Ingot", texture = "netherite_ingot", tab = "materials"}

tumble.mining_level{block = "ancient_debris", level = 3}
tumble.mining_level{block = "netherite_block", level = 3}
tumble.ore{block = "ancient_debris", dimension = "nether", tries = 2, size = 1, min_y = 8, max_y = 22}

content.smelt{input = "ancient_debris", result = "netherite_scrap", xp = 2}
content.recipe{result = "netherite_ingot",
               ingredients = {"netherite_scrap", "netherite_scrap", "netherite_scrap", "netherite_scrap",
                              "gold_ingot", "gold_ingot", "gold_ingot", "gold_ingot"}}
local ingot = "netherite_ingot"
content.recipe{result = "netherite_block",
               ingredients = {ingot, ingot, ingot, ingot, ingot, ingot, ingot, ingot, ingot}}
content.recipe{result = ingot, count = 9, ingredients = {"netherite_block"}}

tumble.material{id = "netherite", repair = ingot, level = 3, durability = 2031, speed = 9, damage = 4,
                enchantability = 15, armor_durability = 37, toughness = 3, armor_texture = "netherite",
                armor = {helmet = 3, chestplate = 8, leggings = 6, boots = 3}}

tumble.fireproof{"ancient_debris", "netherite_block", "netherite_scrap", "netherite_ingot"}
for _, kind in ipairs{"sword", "shovel", "pickaxe", "axe", "hoe", "helmet", "chestplate", "leggings", "boots"} do
    local id = "netherite_" .. kind
    tumble.gear{id = id, name = "Netherite " .. kind:sub(1, 1):upper() .. kind:sub(2), kind = kind,
                material = "netherite"}
    tumble.fireproof{id}
    tumble.upgrade{from = "diamond_" .. kind, with = ingot, to = id}
end
