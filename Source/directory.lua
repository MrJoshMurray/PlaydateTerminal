-- Phone book: choose a service to call, or type in an address.
--
-- Entries come from directory.json (or hosts.txt). A copy in the game's Data
-- folder takes priority over the one built in.

local gfx <const> = playdate.graphics

DirectoryUI = {}
DirectoryUI.__index = DirectoryUI

local VISIBLE_ROWS <const> = 6
local ROW_H <const> = 28
local LIST_Y <const> = 38

function DirectoryUI.new()
    local self = setmetatable({}, DirectoryUI)
    self.titleFont = gfx.font.new("/System/Fonts/Roobert-11-Bold") or gfx.getSystemFont()
    self.font = gfx.font.new("/System/Fonts/Roobert-11-Medium") or gfx.getSystemFont()
    self.visible = false
    self.selected = 1
    self.scroll = 0
    self:load()
    return self
end

local function readJSON(path)
    local entries = {}
    local data = playdate.file.exists(path) and json.decodeFile(path)
    if type(data) == "table" then
        for _, item in ipairs(data) do
            if type(item) == "table" and item.host then
                entries[#entries + 1] = {
                    name = item.name or item.host, host = item.host,
                    port = tonumber(item.port) or 23, mode = item.mode,
                }
            end
        end
    end
    return entries
end

-- One per line: Name, Host, Port, Mode. Lines starting with # are comments.
local function readText(path)
    local entries = {}
    local file = playdate.file.exists(path) and playdate.file.open(path, playdate.file.kFileRead)
    if not file then return entries end
    local line = file:readline()
    while line do
        if not line:find("^%s*#") then
            local parts = {}
            for part in line:gmatch("[^,]+") do parts[#parts + 1] = part:match("^%s*(.-)%s*$") end
            if #parts >= 2 then
                entries[#entries + 1] = {
                    name = parts[1], host = parts[2], port = tonumber(parts[3]) or 23, mode = parts[4],
                }
            end
        end
        line = file:readline()
    end
    file:close()
    return entries
end

function DirectoryUI:load()
    self.entries = {}
    for _, source in ipairs({
        { readJSON, "directory.json" }, { readJSON, "hosts.json" },
        { readText, "hosts.txt" }, { readText, "directory.txt" },
    }) do
        self.entries = source[1](source[2])
        if #self.entries > 0 then break end
    end
    self.entries[#self.entries + 1] = { name = "Dial an address...", manual = true }
end

function DirectoryUI:show()
    self:load()
    self.selected = math.min(self.selected, #self.entries)
    self.visible = true
    playdate.getCrankTicks(12)
end

function DirectoryUI:hide()
    self.visible = false
end

-- onDial(entry), onManual(), onBack()
function DirectoryUI:update(onDial, onManual, onBack)
    local step = playdate.getCrankTicks(12)
    if playdate.buttonJustPressed(playdate.kButtonUp) then step -= 1 end
    if playdate.buttonJustPressed(playdate.kButtonDown) then step += 1 end
    self.selected = (self.selected - 1 + step) % #self.entries + 1

    if playdate.buttonJustPressed(playdate.kButtonA) then
        local entry = self.entries[self.selected]
        if entry.manual then onManual() else onDial(entry) end
    elseif playdate.buttonJustPressed(playdate.kButtonB) then
        onBack()
    end
end

function DirectoryUI:draw(canGoBack)
    if not self.visible then return end

    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(0, 0, 400, 240)
    gfx.setColor(gfx.kColorBlack)
    gfx.fillRect(0, 0, 400, 30)
    gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    self.titleFont:drawText("Directory", 12, 7)
    gfx.setImageDrawMode(gfx.kDrawModeCopy)

    if self.selected <= self.scroll then
        self.scroll = self.selected - 1
    elseif self.selected > self.scroll + VISIBLE_ROWS then
        self.scroll = self.selected - VISIBLE_ROWS
    end

    for i = 1, math.min(VISIBLE_ROWS, #self.entries - self.scroll) do
        local index = self.scroll + i
        local entry = self.entries[index]
        local y = LIST_Y + (i - 1) * ROW_H
        if index == self.selected then
            gfx.setColor(gfx.kColorBlack)
            gfx.fillRoundRect(6, y, 388, ROW_H - 2, 4)
            gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
        end
        -- The address gets the room it needs, and the name has the rest.
        local address = entry.host and (entry.host .. ":" .. entry.port) or ""
        local addressW = math.min(self.font:getTextWidth(address) + 2, 240)
        gfx.setFont(self.titleFont)
        gfx.drawTextInRect(entry.name, 14, y + 4, 364 - addressW, 22, nil, "...")
        gfx.setFont(self.font)
        gfx.drawTextInRect(address, 386 - addressW, y + 4, addressW, 22, nil, "...", kTextAlignment.right)
        gfx.setImageDrawMode(gfx.kDrawModeCopy)
    end

    gfx.setColor(gfx.kColorBlack)
    gfx.drawLine(12, 211, 388, 211)
    self.font:drawText(canGoBack and "A: call    B: back to terminal" or "A: call    Crank or D-pad: choose", 14, 216)
end
