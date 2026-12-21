-- Source/directory.lua
-- Directory overlay used to choose a host and dial it from the Playdate UI.
--
-- This screen is intentionally lightweight: it loads the saved directory entries,
-- lets the user scroll through them with the crank or D-pad, and then invokes
-- the host dial callback when the player presses A.

local graphics = playdate.graphics

DirectoryUI = {}
DirectoryUI.__index = DirectoryUI

function DirectoryUI.new()
    local self = setmetatable({}, DirectoryUI)
    self.visible = false
    self.selectedIndex = 1
    self.scrollOffset = 0
    self.entries = {}
    self.crankAccumulator = 0
    self:loadDirectory()
    return self
end

function DirectoryUI:loadDirectory()
    self.entries = {}

    -- Prefer JSON first because it is easier to maintain in a real project.
    -- Fallback to a plain-text host list for simple static directories.
    local jsonPaths = { "directory.json", "hosts.json" }
    for _, path in ipairs(jsonPaths) do
        if playdate.file.exists(path) then
            local data, err = json.decodeFile(path)
            if data and type(data) == "table" then
                for _, item in ipairs(data) do
                    if item.host then
                        table.insert(self.entries, {
                            name = item.name or item.host,
                            host = item.host,
                            port = tonumber(item.port) or 23,
                            mode = item.mode or "vt100"
                        })
                    end
                end
                if #self.entries > 0 then return end
            end
        end
    end

    -- 2. Try loading plain text format: hosts.txt or directory.txt (Name, Host, Port)
    local txtPaths = { "hosts.txt", "directory.txt" }
    for _, path in ipairs(txtPaths) do
        if playdate.file.exists(path) then
            local file = playdate.file.open(path, playdate.file.kFileRead)
            if file then
                while true do
                    local line = file:readline()
                    if not line then break end
                    -- Trim whitespace
                    line = line:match("^%s*(.-)%s*$")
                    if #line > 0 and not line:find("^#") then
                        -- Split by comma
                        local parts = {}
                        for part in line:gmatch("[^,]+") do
                            table.insert(parts, part:match("^%s*(.-)%s*$"))
                        end
                        if #parts >= 2 then
                            table.insert(self.entries, {
                                name = parts[1],
                                host = parts[2],
                                port = tonumber(parts[3]) or 23,
                                mode = parts[4] or "vt100"
                            })
                        end
                    end
                end
                file:close()
                if #self.entries > 0 then return end
            end
        end
    end

    -- 3. Fallback default directory entries
    self.entries = {
        { name = "Telehack BBS", host = "telehack.com", port = 23 },
        { name = "Local Echo Server", host = "127.0.0.1", port = 23 },
        { name = "Local VT100 Test", host = "127.0.0.1", port = 2323 }
    }
end

function DirectoryUI:toggle()
    self.visible = not self.visible
    if self.visible then
        self:loadDirectory()
    end
end

function DirectoryUI:show()
    self.visible = true
    self:loadDirectory()
end

-- Shortens text with an ellipsis so it never overlaps the host:port column.
function DirectoryUI:truncateToWidth(text, maxWidth)
    if graphics.getTextSize(text) <= maxWidth then
        return text
    end

    local truncated = text
    while #truncated > 1 and graphics.getTextSize(truncated .. "...") > maxWidth do
        truncated = truncated:sub(1, #truncated - 1)
    end
    return truncated .. "..."
end

function DirectoryUI:hide()
    self.visible = false
end

function DirectoryUI:update(onDial)
    if not self.visible then return end

    local count = #self.entries
    if count == 0 then return end

    -- Navigation using D-pad
    if playdate.buttonJustPressed(playdate.kButtonUp) then
        self.selectedIndex = self.selectedIndex - 1
        if self.selectedIndex < 1 then self.selectedIndex = count end
    elseif playdate.buttonJustPressed(playdate.kButtonDown) then
        self.selectedIndex = self.selectedIndex + 1
        if self.selectedIndex > count then self.selectedIndex = 1 end
    end

    -- Crank scrolling
    local change = playdate.getCrankChange()
    if math.abs(change) > 10 then
        self.crankAccumulator = self.crankAccumulator + change
        if self.crankAccumulator > 25 then
            self.selectedIndex = self.selectedIndex + 1
            if self.selectedIndex > count then self.selectedIndex = 1 end
            self.crankAccumulator = 0
        elseif self.crankAccumulator < -25 then
            self.selectedIndex = self.selectedIndex - 1
            if self.selectedIndex < 1 then self.selectedIndex = count end
            self.crankAccumulator = 0
        end
    end

    -- Dial connection on A button
    if playdate.buttonJustPressed(playdate.kButtonA) then
        local entry = self.entries[self.selectedIndex]
        if entry and onDial then
            self:hide()
            onDial(entry.host, entry.port, entry.name, entry.mode)
        end
    end

    -- Close on B button
    if playdate.buttonJustPressed(playdate.kButtonB) then
        self:hide()
    end
end

function DirectoryUI:draw()
    if not self.visible then return end

    local boxX = 20
    local boxY = 25
    local boxW = 360
    local boxH = 190

    -- Background frame
    graphics.setColor(graphics.kColorWhite)
    graphics.fillRect(boxX, boxY, boxW, boxH)
    graphics.setColor(graphics.kColorBlack)
    graphics.drawRect(boxX, boxY, boxW, boxH)
    graphics.drawRect(boxX + 2, boxY + 2, boxW - 4, boxH - 4)

    -- Header Title
    graphics.drawTextAligned("* DIRECTORY *", boxX + boxW / 2, boxY + 8, kTextAlignment.center)
    graphics.drawLine(boxX + 10, boxY + 26, boxX + boxW - 10, boxY + 26)

    local visibleRows = 5
    local startY = boxY + 32
    local rowHeight = 26

    -- Adjust scroll offset to keep selectedIndex in view
    if self.selectedIndex <= self.scrollOffset then
        self.scrollOffset = self.selectedIndex - 1
    elseif self.selectedIndex > self.scrollOffset + visibleRows then
        self.scrollOffset = self.selectedIndex - visibleRows
    end

    for i = 1, visibleRows do
        local idx = self.scrollOffset + i
        if idx <= #self.entries then
            local entry = self.entries[idx]
            local py = startY + (i - 1) * rowHeight
            local hostText = entry.host .. ":" .. tostring(entry.port)
            local hostW = graphics.getTextSize(hostText)
            local availableNameW = (boxX + boxW - 16) - (boxX + 16) - hostW - 10
            local nameText = self:truncateToWidth(entry.name, availableNameW)

            if idx == self.selectedIndex then
                -- Highlight row
                graphics.setColor(graphics.kColorBlack)
                graphics.fillRect(boxX + 8, py, boxW - 16, rowHeight - 2)
                graphics.setImageDrawMode(graphics.kDrawModeFillWhite)

                graphics.drawText("> " .. nameText, boxX + 12, py + 3)
                graphics.drawTextAligned(hostText, boxX + boxW - 16, py + 3, kTextAlignment.right)
                graphics.setImageDrawMode(graphics.kDrawModeCopy)
            else
                graphics.drawText(nameText, boxX + 16, py + 3)
                graphics.drawTextAligned(hostText, boxX + boxW - 16, py + 3, kTextAlignment.right)
            end
        end
    end

    -- Footer Help Text
    graphics.drawLine(boxX + 10, boxY + boxH - 24, boxX + boxW - 10, boxY + boxH - 24)
    graphics.drawTextAligned("(A: Dial | B: Close | Up/Down/Crank: Scroll)", boxX + boxW / 2, boxY + boxH - 20, kTextAlignment.center)
end
