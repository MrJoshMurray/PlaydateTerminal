-- Source/modem_anim.lua
-- Animated "Modem-kun" dialling screen shown while a connection is being made.
--
-- The style is intentionally playful: a small instruction-box panel with a
-- cartoon modem and a faux manual callout, like a toy assembly guide.

local gfx <const> = playdate.graphics

ModemMascot = {}
ModemMascot.__index = ModemMascot

function ModemMascot.new()
    local self = setmetatable({}, ModemMascot)
    self.animFrame = 1
    self.timer = 0
    self.dots = ""
    self.dotTimer = 0
    self.font = gfx.font.new("/System/Fonts/Roobert-11-Medium") or gfx.getSystemFont()
    return self
end

function ModemMascot:update()
    self.timer = self.timer + 1
    if self.timer >= 8 then
        self.animFrame = (self.animFrame % 4) + 1
        self.timer = 0
    end

    self.dotTimer = self.dotTimer + 1
    if self.dotTimer >= 15 then
        local numDots = (#self.dots % 3) + 1
        self.dots = string.rep(".", numDots)
        self.dotTimer = 0
    end
end

-- Draws a tiny 4-point sparkle/star at (cx, cy) with the given arm length.
function ModemMascot:drawStar(cx, cy, r)
    gfx.drawLine(cx - r, cy, cx + r, cy)
    gfx.drawLine(cx, cy - r, cx, cy + r)
    gfx.drawLine(cx - r / 2, cy - r / 2, cx + r / 2, cy + r / 2)
    gfx.drawLine(cx - r / 2, cy + r / 2, cx + r / 2, cy - r / 2)
end

-- Shortens text with an ellipsis so it never spills out of a fixed-width box.
function ModemMascot:truncateToWidth(text, maxWidth)
    if gfx.getTextSize(text) <= maxWidth then
        return text
    end

    local truncated = text
    while #truncated > 1 and gfx.getTextSize(truncated .. "...") > maxWidth do
        truncated = truncated:sub(1, #truncated - 1)
    end
    return truncated .. "..."
end

local STATUS = { asking = "Asking", connecting = "Dialling", connected = "Connected!", closed = "Call ended" }

function ModemMascot:draw(targetHost, targetPort, state, errorText)
    local failed = state == "failed"
    if not failed then self:update() end

    gfx.setColor(gfx.kColorBlack)
    gfx.fillRect(0, 0, 400, 240)
    gfx.setFont(self.font)

    local x, y = 20, 30
    local width = 360
    local height = 180

    -- Frame background (Tamiya style instruction box)
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(x, y, width, height)
    gfx.setColor(gfx.kColorBlack)
    gfx.drawRect(x, y, width, height)
    gfx.drawRect(x + 3, y + 3, width - 6, height - 6)

    -- Header banner
    gfx.fillRect(x + 3, y + 3, width - 6, 22)
    gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    gfx.drawTextAligned("DIALLING PROCEDURE", x + width / 2, y + 6, kTextAlignment.center)
    gfx.setImageDrawMode(gfx.kDrawModeCopy)

    -- Draw Tamiya Mascot Character ("Modem-kun"), kawaii chibi style
    local mx = x + 8
    local my = y + 40
    local bounce = (self.animFrame == 2 or self.animFrame == 4) and 2 or 0

    -- Body bounds, sized generously so the tummy text has room to breathe
    local bodyX = mx + 10
    local bodyY = my + 30 + bounce
    local bodyW = 100
    local bodyH = 80
    local bodyCX = bodyX + bodyW / 2

    -- Rounded body (soft, plush look instead of a sharp box)
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRoundRect(bodyX, bodyY, bodyW, bodyH, 18)
    gfx.setColor(gfx.kColorBlack)
    gfx.drawRoundRect(bodyX, bodyY, bodyW, bodyH, 18)

    -- Stubby little arms
    gfx.fillCircleAtPoint(bodyX - 4, bodyY + 36, 7)
    gfx.fillCircleAtPoint(bodyX + bodyW + 4, bodyY + 36, 7)
    gfx.drawCircleAtPoint(bodyX - 4, bodyY + 36, 7)
    gfx.drawCircleAtPoint(bodyX + bodyW + 4, bodyY + 36, 7)

    -- Little stub feet
    gfx.fillCircleAtPoint(bodyX + 24, bodyY + bodyH + 4, 7)
    gfx.fillCircleAtPoint(bodyX + bodyW - 24, bodyY + bodyH + 4, 7)
    gfx.drawCircleAtPoint(bodyX + 24, bodyY + bodyH + 4, 7)
    gfx.drawCircleAtPoint(bodyX + bodyW - 24, bodyY + bodyH + 4, 7)

    -- Antenna topped with a twinkling star
    gfx.drawLine(bodyCX, bodyY, bodyCX, bodyY - 18)
    if self.animFrame == 1 or self.animFrame == 3 then
        gfx.drawCircleAtPoint(bodyCX, bodyY - 20, 7)
        gfx.drawCircleAtPoint(bodyCX, bodyY - 20, 12)
    elseif self.animFrame == 2 then
        gfx.drawCircleAtPoint(bodyCX, bodyY - 20, 16)
    end
    self:drawStar(bodyCX, bodyY - 22, 4)

    -- Big kawaii dot eyes with sparkle highlight
    local eyeY = bodyY + 22
    if self.animFrame == 3 then
        -- Blink
        gfx.drawLine(bodyCX - 20, eyeY, bodyCX - 12, eyeY)
        gfx.drawLine(bodyCX + 12, eyeY, bodyCX + 20, eyeY)
    else
        gfx.fillCircleAtPoint(bodyCX - 16, eyeY, 5)
        gfx.fillCircleAtPoint(bodyCX + 16, eyeY, 5)
        gfx.setColor(gfx.kColorWhite)
        gfx.fillCircleAtPoint(bodyCX - 15, eyeY - 2, 1)
        gfx.fillCircleAtPoint(bodyCX + 17, eyeY - 2, 1)
        gfx.setColor(gfx.kColorBlack)
    end

    -- Rosy blush cheeks
    gfx.drawCircleAtPoint(bodyCX - 25, eyeY + 10, 3)
    gfx.drawCircleAtPoint(bodyCX + 25, eyeY + 10, 3)

    -- Tiny smiling mouth
    gfx.drawArc(bodyCX, eyeY + 8, 5, 110, 250)

    -- LED Indicator Lights (TX/RX Blinking) on the tummy
    local txOn = (self.animFrame == 1 or self.animFrame == 2)
    local rxOn = (self.animFrame == 2 or self.animFrame == 4)

    local ledY = bodyY + bodyH - 26
    gfx.drawText("TX", bodyX + 12, ledY)
    if txOn then
        gfx.fillCircleAtPoint(bodyX + 38, ledY + 9, 3)
    else
        gfx.drawCircleAtPoint(bodyX + 38, ledY + 9, 3)
    end

    gfx.drawText("RX", bodyX + 56, ledY)
    if rxOn then
        gfx.fillCircleAtPoint(bodyX + 84, ledY + 9, 3)
    else
        gfx.drawCircleAtPoint(bodyX + 84, ledY + 9, 3)
    end

    -- Speech Bubble / Manual Callout Box
    local bx = x + 130
    local by = y + 38
    local bw = 210
    local bh = 95

    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(bx, by, bw, bh)
    gfx.setColor(gfx.kColorBlack)
    gfx.drawRect(bx, by, bw, bh)

    -- Tail pointing to Modem-kun
    gfx.fillTriangle(bx, by + 30, bx, by + 45, bx - 10, by + 38)

    -- Japanese Tamiya Model Manual Style Assembly Callouts
    gfx.drawText(failed and "STEP 1: TRY AGAIN" or "STEP 1: CONNECTING", bx + 8, by + 3)
    gfx.drawLine(bx + 8, by + 22, bx + bw - 8, by + 22)

    -- Long names are shortened so that they stay inside the box
    local status = failed and errorText or (STATUS[state] or "Dialling")
    if state == "asking" or state == "connecting" then status = status .. self.dots end
    gfx.drawText(self:truncateToWidth(targetHost, bw - 16), bx + 8, by + 30)
    gfx.drawText("Port " .. targetPort, bx + 8, by + 50)
    gfx.drawText(self:truncateToWidth(status, bw - 16), bx + 8, by + 70)

    -- Bottom Manual Diagram Line & Footer
    gfx.drawLine(x + 10, y + height - 28, x + width - 10, y + height - 28)
    gfx.drawTextAligned(failed and "A: redial    B: directory" or "B: cancel", x + width / 2, y + height - 22, kTextAlignment.center)
end
