-- Runs in each player's own game: screen, keys and local commands.
local show = true

events.on("key", function(key)
    if key == "h" then
        show = not show
    end
end)

events.on("hud", function()
    if not show then return end
    local x, y, z = client.position()
    if not x then return end
    local text = string.format("XYZ %d %d %d", math.floor(x), math.floor(y), math.floor(z))
    hud.rect(4, 4, 8 + hud.text_width(text), 16, 0x80000000)
    hud.text(6, 6, text, 0xFFFFFF)
end)

commands.register("pos", function()
    local x, y, z = client.position()
    if x then
        return string.format("You are at %.1f %.1f %.1f", x, y, z)
    end
end, "show your position")
