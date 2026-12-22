-- Small key pads: numbers for Viewdata services, and the keys that Playdate's
-- own keyboard (used for all other typing, see main.lua) doesn't have.
-- D-pad or crank to move, A to press, B for backspace, hold B to close.

local gfx <const> = playdate.graphics

VirtualKeyboard = {}
VirtualKeyboard.__index = VirtualKeyboard

VirtualKeyboard.TOP = 138 -- the terminal keeps everything above this line

local HOLD_MS <const> = 500

local LAYOUTS = {
    keys = {
        { "ESC", "TAB", "CTRL", "DEL" },
        { "LEFT", "DOWN", "UP", "RIGHT" },
        { "HOME", "END", "BACK", "ENTER" },
        { "ABC", "CLOSE" },
    },
    pad = {
        { "1", "2", "3", "BACK" },
        { "4", "5", "6", "REVEAL" },
        { "7", "8", "9", "ABC" },
        { "*", "0", "#", "CLOSE" },
    },
}

local SEQUENCES = {
    BACK = "\b", ENTER = "\r", ESC = "\27", TAB = "\t",
    HOME = "\27[H", END = "\27[F", DEL = "\27[3~",
}
local ARROWS = { UP = "A", DOWN = "B", RIGHT = "C", LEFT = "D" }

function VirtualKeyboard.new()
    local self = setmetatable({}, VirtualKeyboard)
    self.font = gfx.font.new("/System/Fonts/Roobert-11-Medium") or gfx.getSystemFont()
    self.visible = false
    self.keys = {}
    self:setLayout("keys")
    return self
end

-- Works out where each key goes so that every row fills the screen width.
function VirtualKeyboard:setLayout(name)
    self.layout = name
    self.rows = {}
    self.rowH = 100 // #LAYOUTS[name]
    for r, labels in ipairs(LAYOUTS[name]) do
        local total = 0
        local function weight(label)
            return (name == "pad" and #label > 1) and 2 or 1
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

-- onABC(ctrl) opens the letter keyboard; ctrl means the next letter is a Ctrl key.
function VirtualKeyboard:show(layout, onABC)
    if self.layout ~= layout then self:setLayout(layout) end
    self.onABC = onABC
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
    if label == "CLOSE" then
        self:hide()
    elseif label == "ABC" or label == "CTRL" then
        self:hide()
        self.onABC(label == "CTRL")
    elseif label == "REVEAL" then
        term_reveal()
    elseif ARROWS[label] then
        term_sendArrow(ARROWS[label])
    else
        onSend(SEQUENCES[label] or label)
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
            local selected = r == self.row and c == self.col

            gfx.setColor(gfx.kColorBlack)
            if selected then
                gfx.fillRoundRect(key.x + 1, key.y, key.w - 2, rowH - 2, 3)
                gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
            else
                gfx.drawRoundRect(key.x + 1, key.y, key.w - 2, rowH - 2, 3)
            end
            local w = self.font:getTextWidth(label)
            self.font:drawText(label, key.x + (key.w - w) // 2, key.y + (rowH - 2 - self.font:getHeight()) // 2 + 1)
            gfx.setImageDrawMode(gfx.kDrawModeCopy)
        end
    end
end
