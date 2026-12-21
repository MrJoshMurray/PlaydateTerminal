-- Source/keyboard.lua
-- On-screen keyboard and crank-based character helper for terminal input.
--
-- The keyboard is intentionally compact and Playdate-specific: it uses a small
-- set of buttons, supports symbol mode, and allows the crank to act as a very
-- quick character selector when needed.

local graphics = playdate.graphics

VirtualKeyboard = {}
VirtualKeyboard.__index = VirtualKeyboard

-- Layouts are stored as rows of key labels. Each row is rendered as a mini
-- keyboard strip, with the selected item highlighted.
local QWERTY_KEYS = {
    { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=" },
    { "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "ESC" },
    { "a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "ENTER" },
    { "z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "TAB" },
    { "SPACE", "BACK", "SYM", "CRANK", "CLOSE" }
}

local SYMBOL_KEYS = {
    { "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+" },
    { "~", "`", "{", "}", "[", "]", "|", "\\", ":", "\"", "ESC" },
    { "<", ">", "?", "/", "=", "-", "_", ";", "'", "ENTER" },
    { "UP", "DOWN", "LEFT", "RIGHT", "TAB", "CTRL-C" },
    { "SPACE", "BACK", "ABC", "CRANK", "CLOSE" }
}

function VirtualKeyboard.new()
    local self = setmetatable({}, VirtualKeyboard)
    self.visible = false
    self.mode = "QWERTY" -- "QWERTY" or "SYMBOL"
    self.row = 2
    self.col = 1
    self.crank_char_idx = 1
    self.crank_chars = "abcdefghijklmnopqrstuvwxyz0123456789. -:/_#@!"
    self.crank_accumulator = 0
    self.visible_y = 122
    -- Small system font so key labels fit within the compact key rectangles
    self.keyFont = graphics.font.new("/System/Fonts/Roobert-10-Bold")
    return self
end

function VirtualKeyboard:toggle()
    self.visible = not self.visible
end

function VirtualKeyboard:show()
    self.visible = true
end

function VirtualKeyboard:hide()
    self.visible = false
end

function VirtualKeyboard:getCurrentLayout()
    if self.mode == "SYMBOL" then
        return SYMBOL_KEYS
    else
        return QWERTY_KEYS
    end
end

function VirtualKeyboard:handleDPad()
    local layout = self:getCurrentLayout()
    if playdate.buttonJustPressed(playdate.kButtonUp) then
        self.row = self.row - 1
        if self.row < 1 then self.row = #layout end
    elseif playdate.buttonJustPressed(playdate.kButtonDown) then
        self.row = self.row + 1
        if self.row > #layout then self.row = 1 end
    end

    local currentRow = layout[self.row]
    if self.col > #currentRow then
        self.col = #currentRow
    end

    if playdate.buttonJustPressed(playdate.kButtonLeft) then
        self.col = self.col - 1
        if self.col < 1 then self.col = #currentRow end
    elseif playdate.buttonJustPressed(playdate.kButtonRight) then
        self.col = self.col + 1
        if self.col > #currentRow then self.col = 1 end
    end
end

function VirtualKeyboard:handleCrank()
    local change, acceleratedChange = playdate.getCrankChange()
    if math.abs(change) > 5 then
        self.crank_accumulator = self.crank_accumulator + change
        if self.crank_accumulator > 15 then
            self.crank_char_idx = self.crank_char_idx + 1
            if self.crank_char_idx > #self.crank_chars then self.crank_char_idx = 1 end
            self.crank_accumulator = 0
        elseif self.crank_accumulator < -15 then
            self.crank_char_idx = self.crank_char_idx - 1
            if self.crank_char_idx < 1 then self.crank_char_idx = #self.crank_chars end
            self.crank_accumulator = 0
        end
    end
end

function VirtualKeyboard:update(onKeyPress)
    if not self.visible then return end

    self:handleDPad()
    self:handleCrank()

    -- Button A triggers key selection
    if playdate.buttonJustPressed(playdate.kButtonA) then
        local layout = self:getCurrentLayout()
        local key = layout[self.row][self.col]
        self:triggerKey(key, onKeyPress)
    end

    -- Button B sends backspace or hides keyboard on long press
    if playdate.buttonJustPressed(playdate.kButtonB) then
        if onKeyPress then onKeyPress("\b") end
    end
end

function VirtualKeyboard:triggerKey(key, onKeyPress)
    if not onKeyPress then return end

    if key == "SPACE" then
        onKeyPress(" ")
    elseif key == "BACK" then
        onKeyPress("\b")
    elseif key == "ENTER" then
        onKeyPress("\r")
    elseif key == "ESC" then
        onKeyPress(string.char(27))
    elseif key == "TAB" then
        onKeyPress("\t")
    elseif key == "UP" then
        onKeyPress(string.char(27) .. "[A")
    elseif key == "DOWN" then
        onKeyPress(string.char(27) .. "[B")
    elseif key == "LEFT" then
        onKeyPress(string.char(27) .. "[D")
    elseif key == "RIGHT" then
        onKeyPress(string.char(27) .. "[C")
    elseif key == "CTRL-C" then
        onKeyPress(string.char(3))
    elseif key == "SYM" then
        self.mode = "SYMBOL"
    elseif key == "ABC" then
        self.mode = "QWERTY"
    elseif key == "CLOSE" then
        self:hide()
    elseif key == "CRANK" then
        local currentChar = string.sub(self.crank_chars, self.crank_char_idx, self.crank_char_idx)
        onKeyPress(currentChar)
    else
        onKeyPress(key)
    end
end

function VirtualKeyboard:draw()
    if not self.visible then return end

    local layout = self:getCurrentLayout()
    local boxX = 5
    local boxY = self.visible_y
    local boxW = 390
    local boxH = 113

    -- Background frame
    graphics.setColor(graphics.kColorWhite)
    graphics.fillRect(boxX, boxY, boxW, boxH)
    graphics.setColor(graphics.kColorBlack)
    graphics.drawRect(boxX, boxY, boxW, boxH)
    graphics.drawRect(boxX + 2, boxY + 2, boxW - 4, boxH - 4)

    -- Draw Crank Selector Wheel Bar
    local crankChar = string.sub(self.crank_chars, self.crank_char_idx, self.crank_char_idx)
    graphics.drawText("Crank input: [ " .. crankChar .. " ]", boxX + 10, boxY + 6)

    -- Draw Virtual Keys using a smaller font so labels fit within the keys
    local previousFont = graphics.getFont()
    if self.keyFont then
        graphics.setFont(self.keyFont)
    end

    local startY = boxY + 24
    local keyH = 16
    for r, keyRow in ipairs(layout) do
        local startX = boxX + 8
        for c, key in ipairs(keyRow) do
            local keyW = math.max(22, string.len(key) * 7 + 8)

            if r == self.row and c == self.col then
                -- Highlight focused key
                graphics.fillRect(startX, startY, keyW, keyH)
                graphics.setImageDrawMode(graphics.kDrawModeFillWhite)
                graphics.drawTextAligned(key, startX + keyW / 2, startY + 2, kTextAlignment.center)
                graphics.setImageDrawMode(graphics.kDrawModeCopy)
            else
                graphics.drawRect(startX, startY, keyW, keyH)
                graphics.drawTextAligned(key, startX + keyW / 2, startY + 2, kTextAlignment.center)
            end

            startX = startX + keyW + 3
        end
        startY = startY + keyH + 1
    end

    graphics.setFont(previousFont)
end
