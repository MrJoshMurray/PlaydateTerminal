-- Phone book: choose a service to call, edit the list, or type in an address.
--
-- Entries come from directory.json (or hosts.txt). Once the list has been
-- edited on the Playdate, the whole of it lives in EDITED in the Data folder.

local gfx <const> = playdate.graphics

DirectoryUI = {}
DirectoryUI.__index = DirectoryUI

local VISIBLE_ROWS <const> = 6
local ROW_H <const> = 28
local LIST_Y <const> = 38
local EDITED <const> = "my-directory.json"
local EDIT_ROWS <const> = { "Name", "Address", "View", "Position", "Delete" }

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

-- An entry's mode is "teletext" (or "viewdata"), "50", or nothing for 80 columns.
local VIEWS <const> = { "80", "50", "viewdata" }
local VIEW_NAMES <const> = { ["80"] = "80 columns", ["50"] = "50 columns", viewdata = "Viewdata" }
local MODE_FOR_VIEW <const> = { ["50"] = "50", viewdata = "teletext" }

function DirectoryUI.viewFor(entry)
    local mode = tostring(entry.mode)
    if mode == "teletext" or mode == "viewdata" then return "viewdata" end
    return mode == "50" and "50" or "80"
end

local function readJSON(path)
    local entries = {}
    local data = playdate.file.exists(path) and json.decodeFile(path)
    if type(data) ~= "table" then return nil end
    for _, item in ipairs(data) do
        if type(item) == "table" and item.host then
            entries[#entries + 1] = {
                name = item.name or item.host, host = item.host,
                port = tonumber(item.port) or 23, mode = item.mode,
            }
        end
    end
    return entries
end

-- One per line: Name, Host, Port, Mode. Lines starting with # are comments.
local function readText(path)
    local entries = {}
    local file = playdate.file.exists(path) and playdate.file.open(path, playdate.file.kFileRead)
    if not file then return nil end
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
    self.edited = true
    self.entries = readJSON(EDITED)
    if not self.entries then
        self.edited = false
        for _, source in ipairs({
            { readJSON, "directory.json" }, { readJSON, "hosts.json" },
            { readText, "hosts.txt" }, { readText, "directory.txt" },
        }) do
            self.entries = source[1](source[2])
            if self.entries and #self.entries > 0 then break end
        end
        self.entries = self.entries or {}
    end
    self:buildRows()
end

function DirectoryUI:buildRows()
    self.rows = {}
    for i, entry in ipairs(self.entries) do self.rows[i] = { name = entry.name, entry = entry } end
    self.rows[#self.rows + 1] = { name = "Add a service...", action = "add" }
    self.rows[#self.rows + 1] = { name = "Dial an address...", action = "dial" }
    if self.edited then
        self.rows[#self.rows + 1] = { name = "Restore the original list...", action = "restore" }
    end
    self.selected = math.max(1, math.min(self.selected, #self.rows))
end

function DirectoryUI:save()
    json.encodeToFile(EDITED, true, self.entries)
    self.edited = true
    self:buildRows()
end

function DirectoryUI:show()
    self:load()
    self.editing = nil
    self.confirming = false
    self.message = nil
    self.visible = true
    playdate.getCrankTicks(12)
end

function DirectoryUI:hide()
    self.visible = false
end

-- "host" or "host:port"
function DirectoryUI.parseAddress(text)
    local host, port = text:match("^%s*([^%s:]+):?(%d*)%s*$")
    if not host or #host > 120 then return nil end
    port = tonumber(port) or 23
    if port < 1 or port > 65535 then return nil end
    return host, port
end

-- Moves a selection by crank or D-pad, wrapping round.
function DirectoryUI:move(current, count)
    local step = playdate.getCrankTicks(12)
    if self.typed then
        step = 0 -- that was the crank being used to type
        self.typed = false
    end
    if playdate.buttonJustPressed(playdate.kButtonUp) then step -= 1 end
    if playdate.buttonJustPressed(playdate.kButtonDown) then step += 1 end
    if step ~= 0 then self.confirming = false end
    return (current - 1 + step) % count + 1
end

-- handlers: dial(entry), dialAddress(), back(), ask(prompt, text, capitals, onOK)
function DirectoryUI:update(handlers)
    local _, pressed = playdate.getButtonState()
    if pressed ~= 0 then self.message = nil end
    if self.editing then
        self:updateEditor(handlers)
        return
    end

    self.selected = self:move(self.selected, #self.rows)
    local row = self.rows[self.selected]
    if playdate.buttonJustPressed(playdate.kButtonA) then
        if row.entry then handlers.dial(row.entry)
        elseif row.action == "add" then self:add(handlers)
        elseif row.action == "dial" then handlers.dialAddress()
        elseif self.confirming then
            playdate.file.delete(EDITED)
            self:show()
            self.selected = 1
            self.message = "Original list restored"
        else self.confirming = true end
    elseif playdate.buttonJustPressed(playdate.kButtonRight) and row.entry then
        self.editing = row.entry
        self.editRow = 1
        self.confirming = false
    elseif playdate.buttonJustPressed(playdate.kButtonB) then
        if self.confirming then self.confirming = false else handlers.back() end
    end
end

function DirectoryUI:add(handlers)
    self.typed = true
    handlers.ask("Address, such as telehack.com:23", "", false, function(text)
        local host, port = DirectoryUI.parseAddress(text)
        if not host then
            self.message = "That address isn't valid"
            return
        end
        local entry = { name = host, host = host, port = port }
        self.entries[#self.entries + 1] = entry
        self.selected = #self.entries
        self:save()
        self.editing = entry
        self.editRow = 1
    end)
end

function DirectoryUI:updateEditor(handlers)
    self.editRow = self:move(self.editRow, #EDIT_ROWS)
    local entry, row = self.editing, EDIT_ROWS[self.editRow]
    local a = playdate.buttonJustPressed(playdate.kButtonA)
    local side = 0
    if playdate.buttonJustPressed(playdate.kButtonLeft) then side = -1 end
    if playdate.buttonJustPressed(playdate.kButtonRight) then side = 1 end

    if playdate.buttonJustPressed(playdate.kButtonB) then
        if self.confirming then self.confirming = false else self.editing = nil end
    elseif row == "Name" and a then
        self.typed = true
        handlers.ask("Name", entry.name, true, function(text)
            text = text:match("^%s*(.-)%s*$")
            if text == "" then return end
            entry.name = text
            self:save()
        end)
    elseif row == "Address" and a then
        self.typed = true
        handlers.ask("Address", entry.host .. ":" .. entry.port, false, function(text)
            local host, port = DirectoryUI.parseAddress(text)
            if not host then
                self.message = "That address isn't valid"
                return
            end
            entry.host, entry.port = host, port
            self:save()
        end)
    elseif row == "View" and (a or side ~= 0) then
        local at = table.indexOfElement(VIEWS, DirectoryUI.viewFor(entry)) - 1
        entry.mode = MODE_FOR_VIEW[VIEWS[(at + (a and 1 or side)) % #VIEWS + 1]]
        self:save()
    elseif row == "Position" and side ~= 0 then
        local to = self.selected + side
        if to >= 1 and to <= #self.entries then
            table.remove(self.entries, self.selected)
            table.insert(self.entries, to, entry)
            self.selected = to
            self:save()
        end
    elseif row == "Delete" and a then
        if self.confirming then
            table.remove(self.entries, self.selected)
            self.editing = nil
            self.confirming = false
            self:save()
            self.message = "Deleted"
        else
            self.confirming = true
        end
    end
end

local function drawFrame(self, title, footer)
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(0, 0, 400, 240)
    gfx.setColor(gfx.kColorBlack)
    gfx.fillRect(0, 0, 400, 30)
    gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    gfx.setFont(self.titleFont)
    gfx.drawTextInRect(title, 12, 7, 376, 24, nil, "...")
    gfx.setImageDrawMode(gfx.kDrawModeCopy)
    gfx.drawLine(12, 211, 388, 211)
    self.font:drawText(self.message or footer, 14, 216)
end

-- One line of a list: a bold label, with a value on the right.
local function drawRow(self, i, selected, label, value)
    local y = LIST_Y + (i - 1) * ROW_H
    if selected then
        gfx.setColor(gfx.kColorBlack)
        gfx.fillRoundRect(6, y, 388, ROW_H - 2, 4)
        gfx.setImageDrawMode(gfx.kDrawModeFillWhite)
    end
    -- The value gets the room it needs, and the label has the rest.
    local valueW = math.min(self.font:getTextWidth(value) + 2, self.editing and 280 or 240)
    gfx.setFont(self.titleFont)
    gfx.drawTextInRect(label, 14, y + 4, 364 - valueW, 22, nil, "...")
    gfx.setFont(self.font)
    gfx.drawTextInRect(value, 386 - valueW, y + 4, valueW, 22, nil, "...", kTextAlignment.right)
    gfx.setImageDrawMode(gfx.kDrawModeCopy)
end

function DirectoryUI:drawEditor()
    local entry, row = self.editing, EDIT_ROWS[self.editRow]
    local footer = "A: change    B: done"
    if row == "Position" then footer = "Left or right: move    B: done"
    elseif row == "Delete" then footer = self.confirming and "A: yes, delete it    B: no" or "A: delete    B: done" end
    drawFrame(self, "Edit " .. entry.name, footer)

    local values = {
        Name = entry.name,
        Address = entry.host .. ":" .. entry.port,
        View = VIEW_NAMES[DirectoryUI.viewFor(entry)],
        Position = self.selected .. " of " .. #self.entries,
        Delete = self.confirming and "Are you sure?" or "",
    }
    for i, label in ipairs(EDIT_ROWS) do drawRow(self, i, i == self.editRow, label, values[label]) end
end

function DirectoryUI:draw(canGoBack)
    if not self.visible then return end
    if self.editing then
        self:drawEditor()
        return
    end

    local current = self.rows[self.selected]
    local footer = current.entry and "A: call    Right: edit" or "A: choose"
    if self.confirming then footer = "Lose your changes?  A: yes    B: no"
    elseif canGoBack then footer = footer .. "    B: back to call" end
    drawFrame(self, "Directory", footer)

    if self.selected <= self.scroll then
        self.scroll = self.selected - 1
    elseif self.selected > self.scroll + VISIBLE_ROWS then
        self.scroll = self.selected - VISIBLE_ROWS
    end
    self.scroll = math.max(0, math.min(self.scroll, #self.rows - VISIBLE_ROWS))

    for i = 1, math.min(VISIBLE_ROWS, #self.rows - self.scroll) do
        local index = self.scroll + i
        local entry = self.rows[index].entry
        drawRow(self, i, index == self.selected, self.rows[index].name,
            entry and (entry.host .. ":" .. entry.port) or "")
    end
end

-- What is being typed, drawn in the space beside Playdate's keyboard.
function DirectoryUI:drawTyping(prompt, okLabel, text, width)
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRect(0, 0, width, 240)
    gfx.setFont(self.titleFont)
    gfx.drawTextInRect(prompt, 12, 12, width - 24, 60)

    -- Wrapped by letter, as addresses have no spaces to break at.
    local lines, line = {}, ""
    for i = 1, #text do
        local ch = text:sub(i, i)
        if self.font:getTextWidth(line .. ch) > width - 48 then
            lines[#lines + 1] = line
            line = ""
        end
        line = line .. ch
    end
    lines[#lines + 1] = line
    gfx.setColor(gfx.kColorBlack)
    gfx.drawRoundRect(10, 70, width - 20, 116, 4)
    local first = math.max(1, #lines - 4)
    for i = first, #lines do
        local y = 77 + (i - first) * 21
        self.font:drawText(lines[i], 18, y)
        if i == #lines then gfx.fillRect(20 + self.font:getTextWidth(lines[i]), y, 2, 18) end
    end
    self.font:drawText("OK: " .. okLabel, 14, 196)
    self.font:drawText("cancel: go back", 14, 216)
end
