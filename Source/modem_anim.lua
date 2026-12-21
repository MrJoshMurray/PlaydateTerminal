-- Modem-kun (モデムくん), who places your calls. He sings the dial tones while
-- dialling, cheers when the call connects and gets upset when it doesn't.

local gfx <const> = playdate.graphics

ModemMascot = {}
ModemMascot.__index = ModemMascot

local CX <const> = 103 -- centre of the character
local W <const>, H <const> = 116, 84

local LINES = {
    asking = { "いいですか?", "Asking" },
    connecting = { "ピポパポ...", "Dialling" },
    connected = { "つながった!", "Connected!" },
    closed = { "またね!", "Call ended" },
    failed = { "ごめんね...", "Could not connect" },
}

function ModemMascot.new()
    local self = setmetatable({}, ModemMascot)
    -- The extended font has kana; the ordinary one doesn't.
    self.font = gfx.font.new("/System/Fonts/Roobert-11-Medium-extended") or gfx.getSystemFont()
    self.bigFont = gfx.font.new("/System/Fonts/Roobert-20-Medium-extended") or self.font
    self.frame = 0
    return self
end

local function ink() gfx.setColor(gfx.kColorBlack) end
local function paper() gfx.setColor(gfx.kColorWhite) end
local function tone(alpha)
    ink()
    gfx.setDitherPattern(alpha, gfx.image.kDitherTypeBayer4x4)
end

-- Outlined stubby limb with a round end.
local function limb(x1, y1, x2, y2)
    gfx.setLineCapStyle(gfx.kLineCapStyleRound)
    ink()
    gfx.setLineWidth(15)
    gfx.drawLine(x1, y1, x2, y2)
    paper()
    gfx.setLineWidth(9)
    gfx.drawLine(x1, y1, x2, y2)
    gfx.setLineWidth(1)
    gfx.setLineCapStyle(gfx.kLineCapStyleButt)
end

local function heart(x, y, r)
    gfx.fillCircleAtPoint(x - r * 0.5, y, r * 0.6)
    gfx.fillCircleAtPoint(x + r * 0.5, y, r * 0.6)
    gfx.fillTriangle(x - r * 1.05, y + r * 0.25, x + r * 1.05, y + r * 0.25, x, y + r * 1.4)
end

local function sparkle(x, y, r)
    local s = r * 0.25
    gfx.fillPolygon(x, y - r, x + s, y - s, x + r, y, x + s, y + s, x, y + r, x - s, y + s, x - r, y, x - s, y - s)
end

local function note(x, y)
    gfx.fillEllipseInRect(x, y + 11, 8, 6)
    gfx.fillRect(x + 6, y, 2, 14)
    gfx.fillTriangle(x + 7, y, x + 13, y + 6, x + 7, y + 5)
end

function ModemMascot:drawEyes(mood, y)
    for side = -1, 1, 2 do
        local x = CX + side * 24
        ink()
        if mood == "happy" then -- ^ ^
            gfx.setLineWidth(3)
            gfx.drawArc(x, y + 5, 9, 285, 435)
        elseif mood == "sad" then -- > <
            gfx.setLineWidth(3)
            gfx.drawLine(x + side * 7, y - 7, x - side * 6, y)
            gfx.drawLine(x - side * 6, y, x + side * 7, y + 7)
        elseif self.frame % 90 < 4 then -- blink
            gfx.setLineWidth(3)
            gfx.drawLine(x - 7, y + 2, x + 7, y + 2)
        else
            gfx.fillEllipseInRect(x - 8, y - 11, 16, 22)
            paper()
            gfx.fillEllipseInRect(x - 5, y - 8, 7, 8)
            gfx.fillCircleAtPoint(x + 3, y + 5, 2)
        end
        gfx.setLineWidth(1)
        tone(0.5)
        gfx.fillEllipseInRect(CX + side * 42 - 8, y + 8, 16, 9)
    end
end

function ModemMascot:drawMouth(mood, y)
    ink()
    if mood == "sad" then
        gfx.setLineWidth(2)
        gfx.drawArc(CX, y + 9, 6, 300, 420)
    elseif mood == "happy" or (self.frame // 5) % 2 == 0 then -- singing or cheering
        local h = mood == "happy" and 13 or 9
        gfx.fillRoundRect(CX - 7, y, 14, h, 6)
        gfx.fillRect(CX - 7, y, 14, 4)
        paper()
        gfx.fillEllipseInRect(CX - 4, y + h - 5, 8, 4)
    else -- a little cat mouth
        gfx.setLineWidth(2)
        gfx.drawArc(CX - 4, y + 1, 4, 90, 270)
        gfx.drawArc(CX + 4, y + 1, 4, 90, 270)
    end
    gfx.setLineWidth(1)
end

-- An old-fashioned telephone receiver, balanced on his head.
function ModemMascot:drawHandset(left, right, top)
    ink()
    gfx.setLineWidth(15)
    gfx.drawArc(CX, top + 126, 146, 338, 382) -- the gently curved handle
    gfx.setLineWidth(1)
    for _, x in ipairs({ left + 8, right - 8 }) do
        ink()
        gfx.fillCircleAtPoint(x, top - 10, 11) -- shoulder
        gfx.fillPolygon(x - 11, top - 10, x + 11, top - 10, x + 16, top + 5, x - 16, top + 5)
        paper()
        gfx.fillRect(x - 18, top + 5, 36, 10)
        ink()
        gfx.fillRoundRect(x - 18, top + 6, 36, 9, 4) -- the screw-on cap
    end
    paper()
    gfx.setLineWidth(2)
    gfx.drawArc(CX, top + 126, 149, 344, 356) -- shine
    gfx.setLineWidth(1)
end

-- Curly cord, hanging from the receiver down to the floor behind him.
function ModemMascot:drawCord(left, top)
    ink()
    gfx.setLineWidth(2)
    local x1, y1, x2, y2 = left - 8, top + 14, 16, 186
    for i = 0, 11 do
        local t = i / 11
        local x = x1 + (x2 - x1) * t - math.sin(t * math.pi) * 10
        gfx.drawEllipseInRect(x - 6, y1 + (y2 - y1) * t - 5, 12, 10)
    end
    gfx.setLineWidth(1)
end

function ModemMascot:drawCharacter(mood)
    local f = self.frame
    local bounce = 0
    if mood == "happy" then
        bounce = -math.floor(math.abs(math.sin(f * 0.25)) * 10)
    elseif mood == "busy" then
        bounce = (f // 8) % 2 * 2
    end
    local top = 88 + bounce
    local left, right, bottom = CX - W // 2, CX + W // 2, top + H

    -- Shadow, which shrinks as he jumps
    tone(0.5)
    gfx.fillEllipseInRect(CX - 48 - bounce, 184, 96 + bounce * 2, 10)

    self:drawCord(left, top)

    -- Feet
    for side = -1, 1, 2 do
        ink()
        gfx.fillEllipseInRect(CX + side * 26 - 15, bottom - 7, 30, 18)
        paper()
        gfx.fillEllipseInRect(CX + side * 26 - 12, bottom - 4, 24, 12)
    end

    -- Arms
    if mood == "happy" then
        limb(left + 6, top + 50, left - 13, top + 28)
        limb(right - 6, top + 50, right + 13, top + 28)
    elseif mood == "sad" then
        limb(left + 4, top + 54, left - 7, top + 70)
        limb(right - 4, top + 54, right + 7, top + 70)
    else
        local wave = math.sin(f * 0.35) * 5
        limb(left + 4, top + 54, left - 10, top + 62)
        limb(right - 6, top + 52, right + 12, math.floor(top + 34 + wave))
    end

    -- Body
    paper()
    gfx.fillRoundRect(left, top, W, H, 28)
    ink()
    gfx.setLineWidth(3)
    gfx.drawRoundRect(left, top, W, H, 28)

    self:drawHandset(left, right, top)

    self:drawEyes(mood, top + 32)
    self:drawMouth(mood, top + 41)

    -- Modem lights across his tummy
    ink()
    gfx.fillRoundRect(CX - 32, top + 61, 64, 14, 7)
    paper()
    for i = 0, 4 do
        local on
        if mood == "happy" then on = true
        elseif mood == "sad" then on = i == 0
        else on = (f // 4 + i * 3) % 5 < 2 end
        local x = CX - 22 + i * 11
        if on then gfx.fillCircleAtPoint(x, top + 68, 4)
        else gfx.drawCircleAtPoint(x, top + 68, 3) end
    end

    -- What's in the air around him
    ink()
    if mood == "happy" then
        local pulse = (f // 6) % 2
        heart(18, 62 - pulse * 2, 8 + pulse)
        heart(182, 74 + pulse * 2, 6 + pulse)
        sparkle(186, 152, 6 + pulse * 3)
        sparkle(186, 46, 9 - pulse * 3)
    elseif mood == "sad" then
        local drip = (f // 3) % 12
        gfx.fillCircleAtPoint(182, 78 + drip, 5)
        gfx.fillTriangle(177, 77 + drip, 187, 77 + drip, 182, 66 + drip)
    else
        local drift = (f // 2) % 24
        note(12, 74 - drift)
        note(176, 66 - (drift + 12) % 24)
    end
end

-- Shortens text with an ellipsis so that it fits the speech bubble.
function ModemMascot:fit(text, maxWidth)
    if self.font:getTextWidth(text) <= maxWidth then return text end
    while #text > 1 and self.font:getTextWidth(text .. "...") > maxWidth do text = text:sub(1, -2) end
    return text .. "..."
end

function ModemMascot:draw(host, port, state, errorText)
    self.frame += 1
    local mood = "busy"
    if state == "connected" then mood = "happy" elseif state == "failed" then mood = "sad" end
    local lines = LINES[state] or LINES.connecting

    paper()
    gfx.fillRect(0, 0, 400, 240)
    ink()
    gfx.fillRect(0, 0, 400, 28)
    gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    self.font:drawText("モデムくん", 12, 6)
    self.font:drawTextAligned("MODEM-KUN", 388, 6, kTextAlignment.right)
    gfx.setImageDrawMode(gfx.kDrawModeCopy)

    self:drawCharacter(mood)

    -- Speech bubble
    local bx, by, bw, bh = 210, 48, 178, 122
    ink()
    gfx.setLineWidth(2)
    gfx.drawRoundRect(bx, by, bw, bh, 14)
    paper()
    gfx.fillTriangle(bx + 2, by + 62, bx + 2, by + 80, bx - 14, by + 76)
    ink()
    gfx.drawLine(bx + 1, by + 62, bx - 14, by + 76)
    gfx.drawLine(bx - 14, by + 76, bx + 1, by + 80)
    gfx.setLineWidth(1)

    self.bigFont:drawTextAligned(lines[1], bx + bw // 2, by + 11, kTextAlignment.center)
    tone(0.5)
    gfx.fillRect(bx + 12, by + 42, bw - 24, 2)
    ink()
    local status = state == "failed" and errorText ~= "" and errorText or lines[2]
    if mood == "busy" and state ~= "closed" then status = status .. string.rep(".", self.frame // 12 % 4) end
    if state == "failed" then -- reasons can need two lines
        gfx.setFont(self.font)
        gfx.drawTextInRect(status, bx + 12, by + 50, bw - 24, 46)
        self.font:drawText(self:fit(host, bw - 24), bx + 12, by + 94)
    else
        self.font:drawText(self:fit(status, bw - 24), bx + 12, by + 50)
        self.font:drawText(self:fit(host, bw - 24), bx + 12, by + 72)
        self.font:drawText("Port " .. port, bx + 12, by + 94)
    end

    gfx.drawLine(12, 211, 388, 211)
    local help = "B: cancel"
    if state == "failed" then help = "A: redial    B: directory"
    elseif state == "connected" then help = "A: continue    B: hang up" end
    self.font:drawText(help, 14, 216)
end
