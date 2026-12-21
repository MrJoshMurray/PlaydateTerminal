-- Source/modem_anim.lua
-- Animated "Modem-kun" dialling screen shown while a connection is being made.
--
-- The style is intentionally playful: a small instruction-box panel with a
-- cartoon modem and a faux manual callout, like a toy assembly guide.

local graphics = playdate.graphics

ModemMascot = {}
ModemMascot.__index = ModemMascot

function ModemMascot.new()
    local self = setmetatable({}, ModemMascot)
    self.animFrame = 1
    self.timer = 0
    self.dots = ""
    self.dotTimer = 0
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
    graphics.drawLine(cx - r, cy, cx + r, cy)
    graphics.drawLine(cx, cy - r, cx, cy + r)
    graphics.drawLine(cx - r / 2, cy - r / 2, cx + r / 2, cy + r / 2)
    graphics.drawLine(cx - r / 2, cy + r / 2, cx + r / 2, cy - r / 2)
end

-- Shortens text with an ellipsis so it never spills out of a fixed-width box.
function ModemMascot:truncateToWidth(text, maxWidth)
    if graphics.getTextSize(text) <= maxWidth then
        return text
    end

    local truncated = text
    while #truncated > 1 and graphics.getTextSize(truncated .. "...") > maxWidth do
        truncated = truncated:sub(1, #truncated - 1)
    end
    return truncated .. "..."
end

function ModemMascot:draw(x, y, targetHost, targetPort)
    self:update()

    local width = 360
    local height = 180

    -- Frame background (Tamiya style instruction box)
    graphics.setColor(graphics.kColorWhite)
    graphics.fillRect(x, y, width, height)
    graphics.setColor(graphics.kColorBlack)
    graphics.drawRect(x, y, width, height)
    graphics.drawRect(x + 3, y + 3, width - 6, height - 6)

    -- Header banner
    graphics.fillRect(x + 3, y + 3, width - 6, 22)
    graphics.setImageDrawMode(graphics.kDrawModeFillWhite)
    graphics.drawTextAligned("* モデムくん DIALING PROCEDURE *", x + width / 2, y + 6, kTextAlignment.center)
    graphics.setImageDrawMode(graphics.kDrawModeCopy)

    -- Draw Tamiya Mascot Character ("Modem-kun"), kawaii chibi style
    local mx = x + 20
    local my = y + 40
    local bounce = (self.animFrame == 2 or self.animFrame == 4) and 2 or 0

    -- Body bounds, sized generously so the tummy text has room to breathe
    local bodyX = mx + 10
    local bodyY = my + 30 + bounce
    local bodyW = 100
    local bodyH = 80
    local bodyCX = bodyX + bodyW / 2

    -- Rounded body (soft, plush look instead of a sharp box)
    graphics.setColor(graphics.kColorWhite)
    graphics.fillRoundRect(bodyX, bodyY, bodyW, bodyH, 18)
    graphics.setColor(graphics.kColorBlack)
    graphics.drawRoundRect(bodyX, bodyY, bodyW, bodyH, 18)

    -- Stubby little arms
    graphics.fillCircleAtPoint(bodyX - 4, bodyY + 36, 7)
    graphics.fillCircleAtPoint(bodyX + bodyW + 4, bodyY + 36, 7)
    graphics.drawCircleAtPoint(bodyX - 4, bodyY + 36, 7)
    graphics.drawCircleAtPoint(bodyX + bodyW + 4, bodyY + 36, 7)

    -- Little stub feet
    graphics.fillCircleAtPoint(bodyX + 24, bodyY + bodyH + 4, 7)
    graphics.fillCircleAtPoint(bodyX + bodyW - 24, bodyY + bodyH + 4, 7)
    graphics.drawCircleAtPoint(bodyX + 24, bodyY + bodyH + 4, 7)
    graphics.drawCircleAtPoint(bodyX + bodyW - 24, bodyY + bodyH + 4, 7)

    -- Antenna topped with a twinkling star
    graphics.drawLine(bodyCX, bodyY, bodyCX, bodyY - 18)
    if self.animFrame == 1 or self.animFrame == 3 then
        graphics.drawCircleAtPoint(bodyCX, bodyY - 20, 7)
        graphics.drawCircleAtPoint(bodyCX, bodyY - 20, 12)
    elseif self.animFrame == 2 then
        graphics.drawCircleAtPoint(bodyCX, bodyY - 20, 16)
    end
    self:drawStar(bodyCX, bodyY - 22, 4)

    -- Big kawaii dot eyes with sparkle highlight
    local eyeY = bodyY + 22
    if self.animFrame == 3 then
        -- Blink
        graphics.drawLine(bodyCX - 20, eyeY, bodyCX - 12, eyeY)
        graphics.drawLine(bodyCX + 12, eyeY, bodyCX + 20, eyeY)
    else
        graphics.fillCircleAtPoint(bodyCX - 16, eyeY, 5)
        graphics.fillCircleAtPoint(bodyCX + 16, eyeY, 5)
        graphics.setColor(graphics.kColorWhite)
        graphics.fillCircleAtPoint(bodyCX - 15, eyeY - 2, 1)
        graphics.fillCircleAtPoint(bodyCX + 17, eyeY - 2, 1)
        graphics.setColor(graphics.kColorBlack)
    end

    -- Rosy blush cheeks
    graphics.drawCircleAtPoint(bodyCX - 25, eyeY + 10, 3)
    graphics.drawCircleAtPoint(bodyCX + 25, eyeY + 10, 3)

    -- Tiny smiling mouth
    graphics.drawArc(bodyCX, eyeY + 10, 5, 20, 160)

    -- LED Indicator Lights (TX/RX Blinking) on the tummy
    local txOn = (self.animFrame == 1 or self.animFrame == 2)
    local rxOn = (self.animFrame == 2 or self.animFrame == 4)

    local ledY = bodyY + bodyH - 22
    graphics.drawText("TX", bodyX + 12, ledY)
    if txOn then
        graphics.fillCircleAtPoint(bodyX + 34, ledY + 6, 3)
    else
        graphics.drawCircleAtPoint(bodyX + 34, ledY + 6, 3)
    end

    graphics.drawText("RX", bodyX + 54, ledY)
    if rxOn then
        graphics.fillCircleAtPoint(bodyX + 76, ledY + 6, 3)
    else
        graphics.drawCircleAtPoint(bodyX + 76, ledY + 6, 3)
    end

    -- Speech Bubble / Manual Callout Box
    local bx = x + 130
    local by = y + 38
    local bw = 210
    local bh = 95

    graphics.setColor(graphics.kColorWhite)
    graphics.fillRect(bx, by, bw, bh)
    graphics.setColor(graphics.kColorBlack)
    graphics.drawRect(bx, by, bw, bh)

    -- Tail pointing to Modem-kun
    graphics.fillTriangle(bx, by + 30, bx, by + 45, bx - 10, by + 38)

    -- Japanese Tamiya Model Manual Style Assembly Callouts
    graphics.drawText("[STEP 1: CONNECTING]", bx + 8, by + 6)
    graphics.drawLine(bx + 8, by + 22, bx + bw - 8, by + 22)

    -- Host is shown on its own line (and truncated) so long names can't spill out
    local hostText = self:truncateToWidth(tostring(targetHost), bw - 24)
    graphics.drawText("Target:", bx + 8, by + 28)
    graphics.drawText(hostText, bx + 16, by + 42)
    graphics.drawText("Port  : " .. tostring(targetPort), bx + 8, by + 58)
    graphics.drawText("Status: Dialing" .. self.dots, bx + 8, by + 76)

    -- Bottom Manual Diagram Line & Footer
    graphics.drawLine(x + 10, y + height - 28, x + width - 10, y + height - 28)
    graphics.drawTextAligned("ツウシン チウー... (B: Cancel Connection)", x + width / 2, y + height - 22, kTextAlignment.center)
end
