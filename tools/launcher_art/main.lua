-- Draws the picture shown while the app opens, using Modem-kun's own code.
-- Run tools/launcher_art/make.sh to regenerate Source/launcher/.

import "CoreLibs/graphics"
import "modem_anim"

local gfx <const> = playdate.graphics

function playdate.update()
    local modem = ModemMascot.new()
    local titleFont = gfx.font.new("/System/Fonts/Roobert-24-Medium")
    modem.frame = 6 -- mid-jump

    gfx.clear(gfx.kColorWhite)
    gfx.setDrawOffset(97, -26)
    modem:drawCharacter("happy")
    gfx.setDrawOffset(0, 0)
    titleFont:drawTextAligned("Playdate Terminal", 200, 176, kTextAlignment.center)
    modem.font:drawTextAligned("モデムくん", 200, 210, kTextAlignment.center)

    playdate.simulator.writeToFile(gfx.getWorkingImage(), playdate.argv[2])
    playdate.simulator.exit()
end
