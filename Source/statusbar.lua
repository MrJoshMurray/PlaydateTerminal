-- Source/statusbar.lua
-- Small status header shown at the top of the terminal view.
--
-- It shows the active host and port, plus whether the connection is offline,
-- connecting or connected. The display is intentionally compact so it does not
-- crowd the terminal content.

local graphics = playdate.graphics

StatusBar = {}
StatusBar.__index = StatusBar

function StatusBar.new()
    local self = setmetatable({}, StatusBar)
    self.host = "127.0.0.1"
    self.port = 23
    self.connected = false
    self.connecting = false
    return self
end

function StatusBar:setTarget(host, port)
    self.host = host or "127.0.0.1"
    self.port = port or 23
end

function StatusBar:setConnected(state)
    self.connected = state
end

function StatusBar:draw()
    local width = 400
    local height = 20

    -- Compact header with a strong contrast, leaving the terminal area itself to
    -- carry the main content without feeling cramped.
    graphics.setColor(graphics.kColorBlack)
    graphics.fillRect(0, 0, width, height)
    graphics.setColor(graphics.kColorWhite)
    graphics.drawLine(0, height, width, height)

    graphics.setImageDrawMode(graphics.kDrawModeFillWhite)

    local statusText = "OFFLINE"
    if self.connected then
        statusText = "CONNECTED"
    elseif self.connecting then
        statusText = "CONNECTING..."
    end

    local title = string.format("TERM %s:%d [%s]", self.host, self.port, statusText)
    graphics.drawText(title, 5, 3)

    local hint = "MENU"
    graphics.drawTextAligned(hint, width - 8, 3, kTextAlignment.right)

    graphics.setImageDrawMode(graphics.kDrawModeCopy)
end
