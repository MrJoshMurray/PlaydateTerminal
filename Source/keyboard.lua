-- On-screen keyboard: D-pad or crank to move, A to press, B for backspace,
-- hold B to close. Viewdata services get a number pad instead of letters.

local gfx <const> = playdate.graphics

VirtualKeyboard = {}
VirtualKeyboard.__index = VirtualKeyboard

VirtualKeyboard.TOP = 138 -- the terminal keeps everything above this line

local HOLD_MS <const> = 500

local LAYOUTS = {
    abc = {
        { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=" },
        { "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "BACK" },
        { "a", "s", "d", "f", "g", "h", "j", "k", "l", "'", "ENTER" },
        { "SHIFT", "z", "x", "c", "v", "b", "n", "m", ",", ".", "/" },
        { "SYM", "CTRL", "ESC", "TAB", "SPACE", "CLOSE" },
    },
    sym = {
        { "!", "\"", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+" },
        { "~", "`", "{", "}", "[", "]", "|", "\\", ":", ";", "BACK" },
        { "<", ">", "?", "@", "'", "-", "=", "/", "ENTER" },
        { "LEFT", "DOWN", "UP", "RIGHT", "HOME", "END", "DEL" },
        { "ABC", "CTRL", "ESC", "TAB", "SPACE", "CLOSE" },
    },
    pad = {
        { "1", "2", "3", "BACK" },
        { "4", "5", "6", "REVEAL" },
        { "7", "8", "9", "ABC" },
        { "*", "0", "#", "CLOSE" },
    },
}

-- Key widths relative to a letter key; anything not listed is 1.
local WEIGHTS = {
    BACK = 2, ENTER = 2, SHIFT = 2, SPACE = 4, SYM = 1.5, ABC = 1.5, PAD = 1.5, CTRL = 1.5,
    ESC = 1.5, TAB = 1.5, CLOSE = 2, REVEAL = 2,
}

local SEQUENCES = {
    SPACE = " ", BACK = "\b", ENTER = "\r", ESC = "\27", TAB = "\t",
    HOME = "\27[H", END = "\27[F", DEL = "\27[3~",
}
local ARROWS = { UP = "A", DOWN = "B", RIGHT = "C", LEFT = "D" }

function VirtualKeyboard.new()
    local self = setmetatable({}, VirtualKeyboard)
    self.font = gfx.font.new("/System/Fonts/Roobert-11-Medium") or gfx.getSystemFont()
    self.visible = false
    self.keys = {}
    self:setLayout("abc")
    return self
end

-- Works out where each key goes so that every row fills the screen width.
function VirtualKeyboard:setLayout(name)
    self.layout = name
    self.shift, self.ctrl = false, false
    self.rows = {}
    self.rowH = 100 // #LAYOUTS[name]
    for r, labels in ipairs(LAYOUTS[name]) do
        local total = 0
        local function weight(label)
            return (name == "pad" and #label > 1) and 2 or WEIGHTS[label] or 1
        end
        for _, label in ipairs(labels) do total += weight(label) end
        local row, used = {}, 0
        for _, label in ipairs(labels) do
            local x1 = 2 + math.floor(396 * used / total)
            used += weight(label)
            local x2 = 2 + math.floor(396 * used / total)
            row[#row + 1] = { label = label, x = x1, w = x2 - x1, y = VirtualKeyboard.TOP + 2 + (r - 1) * self.rowH }
        end
        self.rows[r] = row
    end
    self.row, self.col = 1, 1
    self.dirty = true
end

function VirtualKeyboard:show(viewdata)
    if self.viewdata ~= viewdata or not self.shownBefore then
        self:setLayout(viewdata and "pad" or "abc")
        if not viewdata then self.row = 2 end
    end
    self.shownBefore = true
    self.viewdata = viewdata
    self.visible = true
    self.dirty = true
    self.bDownAt = nil
    playdate.getCrankTicks(18) -- discard any turning done beforehand
end

function VirtualKeyboard:hide()
    self.visible = false
end

function VirtualKeyboard:moveRow(step)
    local key = self.rows[self.row][self.col]
    local centre = key.x + key.w / 2
    self.row = (self.row - 1 + step) % #self.rows + 1
    local best = math.huge
    for c, k in ipairs(self.rows[self.row]) do
        local distance = math.abs(k.x + k.w / 2 - centre)
        if distance < best then best, self.col = distance, c end
    end
end

-- The crank runs through every key in reading order.
function VirtualKeyboard:moveAlong(step)
    self.col += step
    if self.col > #self.rows[self.row] then
        self.row = self.row % #self.rows + 1
        self.col = 1
    elseif self.col < 1 then
        self.row = (self.row - 2) % #self.rows + 1
        self.col = #self.rows[self.row]
    end
end

function VirtualKeyboard:update(onSend)
    local row, col = self.row, self.col
    if playdate.buttonJustPressed(playdate.kButtonUp) then self:moveRow(-1) end
    if playdate.buttonJustPressed(playdate.kButtonDown) then self:moveRow(1) end
    local count = #self.rows[self.row]
    if playdate.buttonJustPressed(playdate.kButtonLeft) then self.col = (self.col - 2) % count + 1 end
    if playdate.buttonJustPressed(playdate.kButtonRight) then self.col = self.col % count + 1 end

    local ticks = playdate.getCrankTicks(18)
    for _ = 1, math.abs(ticks) do self:moveAlong(ticks > 0 and 1 or -1) end
    if row ~= self.row or col ~= self.col then self.dirty = true end

    if playdate.buttonJustPressed(playdate.kButtonA) then
        self:press(self.rows[self.row][self.col].label, onSend)
    end

    -- A tap of B is backspace; holding it closes the keyboard.
    local now = playdate.getCurrentTimeMilliseconds()
    if playdate.buttonJustPressed(playdate.kButtonB) then
        self.bDownAt = now
    elseif self.bDownAt and playdate.buttonJustReleased(playdate.kButtonB) then
        self.bDownAt = nil
        onSend("\b")
    elseif self.bDownAt and now - self.bDownAt > HOLD_MS then
        self:hide()
    end
end

function VirtualKeyboard:press(label, onSend)
    self.dirty = true
    if label == "CLOSE" then
        self:hide()
    elseif label == "SYM" then
        self:setLayout("sym")
    elseif label == "ABC" then
        self:setLayout("abc")
    elseif label == "PAD" then
        self:setLayout("pad")
    elseif label == "SHIFT" then
        self.shift = not self.shift
    elseif label == "CTRL" then
        self.ctrl = not self.ctrl
    elseif label == "TAB" and self.viewdata then
        self:setLayout("pad") -- shown as PAD: Viewdata has no use for Tab
    elseif label == "REVEAL" then
        term_reveal()
    elseif ARROWS[label] then
        if not self.viewdata then term_sendArrow(ARROWS[label]) end
    elseif SEQUENCES[label] then
        onSend(SEQUENCES[label])
    else
        local ch = self.shift and label:upper() or label
        if self.ctrl then
            local code = label:upper():byte()
            ch = (code >= 65 and code <= 95) and string.char(code - 64) or ch
        end
        self.shift, self.ctrl = false, false
        onSend(ch)
    end
end

function VirtualKeyboard:draw()
    if not self.visible or not self.dirty then return end
    self.dirty = false

    local top, rowH = VirtualKeyboard.TOP, self.rowH
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(0, top, 400, 240 - top)
    gfx.setFont(self.font)
    for r, row in ipairs(self.rows) do
        for c, key in ipairs(row) do
            local label = key.label
            if self.viewdata and label == "TAB" then label = "PAD" end
            if self.shift and #label == 1 then label = label:upper() end
            local selected = r == self.row and c == self.col
            local latched = (label == "SHIFT" and self.shift) or (label == "CTRL" and self.ctrl)

            gfx.setColor(gfx.kColorBlack)
            if selected then
                gfx.fillRoundRect(key.x + 1, key.y, key.w - 2, rowH - 2, 3)
                gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
            else
                gfx.drawRoundRect(key.x + 1, key.y, key.w - 2, rowH - 2, 3)
                if latched then gfx.fillRect(key.x + 4, key.y + rowH - 6, key.w - 8, 2) end
            end
            local w = self.font:getTextWidth(label)
            self.font:drawText(label, key.x + (key.w - w) // 2, key.y + (rowH - 2 - self.font:getHeight()) // 2 + 1)
            gfx.setImageDrawMode(gfx.kDrawModeCopy)
        end
    end
end
