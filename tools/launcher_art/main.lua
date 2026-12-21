-- Draws the launch picture, home screen card and icon using Modem-kun's own
-- code. Run tools/launcher_art/make.sh to regenerate Source/launcher/.

import "CoreLibs/graphics"
import "modem_anim"

local gfx <const> = playdate.graphics

local CARD_FRAMES <const> = 16

local modem = ModemMascot.new()
local titleFont = gfx.font.new("/System/Fonts/Roobert-24-Medium")
local out = playdate.argv[2] .. "/"

local function save(name, w, h, draw)
    local image = gfx.image.new(w, h, gfx.kColorWhite)
    gfx.pushContext(image)
    draw()
    gfx.popContext()
    playdate.simulator.writeToFile(image, out .. name .. ".png")
end

local function character(frame, mood, dx, dy)
    modem.frame = frame
    gfx.setDrawOffset(dx, dy)
    modem:drawCharacter(mood)
    gfx.setDrawOffset(0, 0)
end

local function card(frame)
    return function()
        character(frame, "busy", 4, -46)
        titleFont:drawText("Playdate", 206, 32)
        titleFont:drawText("Terminal", 206, 62)
        gfx.setColor(gfx.kColorBlack)
        gfx.fillRoundRect(206, 98, 106, 26, 6)
        gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
        modem.font:drawTextAligned("モデムくん", 259, 103, kTextAlignment.center)
        gfx.setImageDrawMode(gfx.kDrawModeCopy)
    end
end

-- Too small for the real drawing code, so this is done pixel by pixel.
local ICON <const> = {
    "................................",
    "........################........",
    ".....######################.....",
    "...##########################...",
    "..############################..",
    "..#########..........#########..",
    "..########............########..",
    ".##########..........##########.",
    ".##############################.",
    "................................",
    ".##########..........##########.",
    ".##########..........##########.",
    "....##....................##....",
    "....##....................##....",
    "....##...####......####...##....",
    "....##...#..#......#..#...##....",
    "....##...#..#......#..#...##....",
    "....##...####......####...##....",
    "....##...####......####...##....",
    "....##...####......####...##....",
    "....##....................##....",
    "....##.#.#...#....#...#.#.##....",
    "....##..#.#...####...#.#..##....",
    "....##....................##....",
    "....##....................##....",
    "....###..................###....",
    ".....###................###.....",
    "......####################......",
    "........################........",
    "........####........####........",
    ".........##..........##.........",
    "................................",
}

local function icon()
    gfx.setColor(gfx.kColorBlack)
    for y, row in ipairs(ICON) do
        for x = 1, #row do
            if row:sub(x, x) == "#" then gfx.drawPixel(x - 1, y - 1) end
        end
    end
end

function playdate.update()
    save("launchImage", 400, 240, function()
        character(6, "happy", 97, -26) -- mid-jump
        titleFont:drawTextAligned("Playdate Terminal", 200, 176, kTextAlignment.center)
        modem.font:drawTextAligned("モデムくん", 200, 210, kTextAlignment.center)
    end)
    save("card", 350, 155, card(100))
    for i = 1, CARD_FRAMES do save("card-highlighted/" .. i, 350, 155, card(97 + i * 3)) end
    save("icon", 32, 32, icon)
    playdate.simulator.exit()
end
