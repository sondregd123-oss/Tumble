-- Runs only on the host (or dedicated server): players and the world.
local used = {}

events.on("player_join", function(player)
    timer.after(40, function()
        player:message("Welcome, " .. player:name() .. "! Type /kit for bread.")
    end)
end)

-- /kit once per player each time the world is started.
commands.register("kit", function(player)
    if used[player:uid()] then
        return "You already had your kit."
    end
    used[player:uid()] = true
    player:give("minecraft:bread", 8)
    return "Enjoy!"
end, "get some bread")

events.on("block_break", function(player, x, y, z, block)
    if block == "minecraft:diamond_ore" then
        server.broadcast(player:name() .. " found diamonds!")
    end
    -- return false here to stop the block from breaking
end)
