-- Source/terminal_ui.lua
-- Terminal rendering layer for both VT100 and Teletext modes.
--
-- The native C layer owns the real terminal state, while this Lua module simply
-- asks for the current grid and draws it into a Playdate-friendly layout.

local graphics = playdate.graphics

TerminalUI = {}
TerminalUI.__index = TerminalUI

function TerminalUI.new()
    local self = setmetatable({}, TerminalUI)

    -- Standard VT100 terminal size: 80 columns x 24 rows. The system font is
    -- much larger than the pixels this leaves per cell, so glyphs are
    -- pre-rendered once and scaled down to fit, then cached and reused.
    -- cellWidth/cellHeight are sized against the full screen (not the inset
    -- offsetX) so the scale factor stays a clean ratio and glyphs stay crisp;
    -- offsetX just nudges the grid a few px off the border to avoid crowding it.
    self.cols = 80
    self.rows = 24
    self.offsetX = 2
    self.offsetY = 20
    self.cellWidth = math.floor(400 / self.cols)
    self.cellHeight = math.floor(220 / self.rows)
    self.blinkTimer = 0
    self.cursorBlinkState = true

    -- Viewdata/Teletext (IA5, ISO 646) pages are authored for a fixed
    -- 40-column x 25-row frame, distinct from the VT100 grid above, so they
    -- need their own cell geometry and scaled glyph cache.
    self.ttCols = 40
    self.ttRows = 25
    self.ttCellW = 10
    self.ttCellH = math.floor((240 - self.offsetY) / self.ttRows)
    self.ttStartY = self.offsetY

    self.glyphsWhite, self.glyphsBlack = self:buildScaledGlyphs(self.cellWidth, self.cellHeight)
    self.ttGlyphsWhite, self.ttGlyphsBlack = self:buildScaledGlyphs(self.ttCellW, self.ttCellH)

    self.scrollOffset = 0
    self.crankAccum = 0

    return self
end

-- Renders every printable ASCII character once at native font size, then
-- scales it down to fit inside a cell of the given size. Both a "white ink"
-- (normal) and "black ink" (inverse/cursor) version are returned for fast
-- per-frame reuse.
function TerminalUI:buildScaledGlyphs(cellW, cellH)
    local font = graphics.font.new("/System/Fonts/Roobert-10-Bold") or graphics.getSystemFont()
    local previousFont = graphics.getFont()
    graphics.setFont(font)

    local nativeW = graphics.getTextSize("M")
    local nativeH = font:getHeight()
    local scaleX = cellW / nativeW
    local scaleY = cellH / nativeH

    local whiteGlyphs = {}
    local blackGlyphs = {}

    for code = 32, 126 do
        local ch = string.char(code)

        local temp = graphics.image.new(nativeW + 2, nativeH + 2)
        graphics.pushContext(temp)
            graphics.setImageDrawMode(graphics.kDrawModeFillWhite)
            graphics.drawText(ch, 1, 0)
        graphics.popContext()
        whiteGlyphs[ch] = temp:scaledImage(scaleX, scaleY)

        local temp2 = graphics.image.new(nativeW + 2, nativeH + 2)
        graphics.pushContext(temp2)
            graphics.setImageDrawMode(graphics.kDrawModeCopy)
            graphics.drawText(ch, 1, 0)
        graphics.popContext()
        blackGlyphs[ch] = temp2:scaledImage(scaleX, scaleY)
    end

    graphics.setImageDrawMode(graphics.kDrawModeCopy)
    graphics.setFont(previousFont)

    self:addBoxDrawingGlyphs(whiteGlyphs, blackGlyphs, cellW, cellH)

    return whiteGlyphs, blackGlyphs
end

-- CP437 box-drawing/line codes (used heavily by classic ANSI BBS art for
-- borders) aren't in the system font, so they're vector-drawn directly at
-- cell size instead of relying on drawText. UP/DOWN/LEFT/RIGHT describe
-- which edges of the cell each line character connects to; "double" draws
-- two parallel lines instead of one, matching the CP437 double-line set.
local UP, DOWN, LEFT, RIGHT = 1, 2, 4, 8
local BOX_LINE_CODES = {
    [0xC4] = { LEFT | RIGHT, false }, -- ─
    [0xB3] = { UP | DOWN, false },    -- │
    [0xDA] = { DOWN | RIGHT, false }, -- ┌
    [0xBF] = { DOWN | LEFT, false },  -- ┐
    [0xC0] = { UP | RIGHT, false },   -- └
    [0xD9] = { UP | LEFT, false },    -- ┘
    [0xC3] = { UP | DOWN | RIGHT, false }, -- ├
    [0xB4] = { UP | DOWN | LEFT, false },  -- ┤
    [0xC2] = { DOWN | LEFT | RIGHT, false }, -- ┬
    [0xC1] = { UP | LEFT | RIGHT, false },   -- ┴
    [0xC5] = { UP | DOWN | LEFT | RIGHT, false }, -- ┼
    [0xCD] = { LEFT | RIGHT, true },  -- ═
    [0xBA] = { UP | DOWN, true },     -- ║
    [0xC9] = { DOWN | RIGHT, true },  -- ╔
    [0xBB] = { DOWN | LEFT, true },   -- ╗
    [0xC8] = { UP | RIGHT, true },    -- ╚
    [0xBC] = { UP | LEFT, true },     -- ╝
    [0xCC] = { UP | DOWN | RIGHT, true }, -- ╠
    [0xB9] = { UP | DOWN | LEFT, true },  -- ╣
    [0xCB] = { DOWN | LEFT | RIGHT, true }, -- ╦
    [0xCA] = { UP | LEFT | RIGHT, true },   -- ╩
    [0xCE] = { UP | DOWN | LEFT | RIGHT, true }, -- ╬
}

function TerminalUI:addBoxDrawingGlyphs(whiteGlyphs, blackGlyphs, cellW, cellH)
    local midX = math.floor(cellW / 2)
    local midY = math.floor(cellH / 2)

    for code, spec in pairs(BOX_LINE_CODES) do
        local edges, double = spec[1], spec[2]
        local ch = string.char(code)

        local img = graphics.image.new(cellW, cellH)
        graphics.pushContext(img)
            graphics.setColor(graphics.kColorWhite)
            if not double then
                if (edges & UP) ~= 0 then graphics.drawLine(midX, 0, midX, midY) end
                if (edges & DOWN) ~= 0 then graphics.drawLine(midX, midY, midX, cellH) end
                if (edges & LEFT) ~= 0 then graphics.drawLine(0, midY, midX, midY) end
                if (edges & RIGHT) ~= 0 then graphics.drawLine(midX, midY, cellW, midY) end
            else
                -- Double line: draw the same edges twice, offset by 1px either
                -- side of center, which reads fine at this small cell size.
                for _, offset in ipairs({ -1, 1 }) do
                    if (edges & UP) ~= 0 then graphics.drawLine(midX + offset, 0, midX + offset, midY) end
                    if (edges & DOWN) ~= 0 then graphics.drawLine(midX + offset, midY, midX + offset, cellH) end
                    if (edges & LEFT) ~= 0 then graphics.drawLine(0, midY + offset, midX, midY + offset) end
                    if (edges & RIGHT) ~= 0 then graphics.drawLine(midX, midY + offset, cellW, midY + offset) end
                end
            end
        graphics.popContext()
        whiteGlyphs[ch] = img

        local imgBlack = graphics.image.new(cellW, cellH)
        graphics.pushContext(imgBlack)
            graphics.setColor(graphics.kColorBlack)
            if not double then
                if (edges & UP) ~= 0 then graphics.drawLine(midX, 0, midX, midY) end
                if (edges & DOWN) ~= 0 then graphics.drawLine(midX, midY, midX, cellH) end
                if (edges & LEFT) ~= 0 then graphics.drawLine(0, midY, midX, midY) end
                if (edges & RIGHT) ~= 0 then graphics.drawLine(midX, midY, cellW, midY) end
            else
                for _, offset in ipairs({ -1, 1 }) do
                    if (edges & UP) ~= 0 then graphics.drawLine(midX + offset, 0, midX + offset, midY) end
                    if (edges & DOWN) ~= 0 then graphics.drawLine(midX + offset, midY, midX + offset, cellH) end
                    if (edges & LEFT) ~= 0 then graphics.drawLine(0, midY + offset, midX, midY + offset) end
                    if (edges & RIGHT) ~= 0 then graphics.drawLine(midX, midY + offset, cellW, midY + offset) end
                end
            end
        graphics.popContext()
        blackGlyphs[ch] = imgBlack
    end

    -- Block/shade characters: 0xB0-0xB2 shade, 0xDB full block, 0xDC/0xDF
    -- lower/upper half blocks, 0xDD/0xDE left/right half blocks.
    local function fillPattern(density)
        local img = graphics.image.new(cellW, cellH)
        graphics.pushContext(img)
            graphics.setColor(graphics.kColorWhite)
            for y = 0, cellH - 1 do
                for x = 0, cellW - 1 do
                    if (x + y * 2) % density == 0 then
                        graphics.drawPixel(x, y)
                    end
                end
            end
        graphics.popContext()
        return img
    end

    whiteGlyphs[string.char(0xB0)] = fillPattern(4) -- light shade
    whiteGlyphs[string.char(0xB1)] = fillPattern(2) -- medium shade
    whiteGlyphs[string.char(0xB2)] = fillPattern(1) -- dark shade (solid)
    blackGlyphs[string.char(0xB0)] = fillPattern(4)
    blackGlyphs[string.char(0xB1)] = fillPattern(2)
    blackGlyphs[string.char(0xB2)] = fillPattern(1)

    local function halfBlock(x, y, w, h)
        local img = graphics.image.new(cellW, cellH)
        graphics.pushContext(img)
            graphics.setColor(graphics.kColorWhite)
            graphics.fillRect(x, y, w, h)
        graphics.popContext()
        return img
    end

    local full = halfBlock(0, 0, cellW, cellH)
    local lower = halfBlock(0, midY, cellW, cellH - midY)
    local upper = halfBlock(0, 0, cellW, midY)
    local left = halfBlock(0, 0, midX, cellH)
    local right = halfBlock(midX, 0, cellW - midX, cellH)

    for _, glyphs in ipairs({ whiteGlyphs, blackGlyphs }) do
        glyphs[string.char(0xDB)] = full
        glyphs[string.char(0xDC)] = lower
        glyphs[string.char(0xDF)] = upper
        glyphs[string.char(0xDD)] = left
        glyphs[string.char(0xDE)] = right
    end
end

-- Tells the native VT100 engine how many rows/cols actually fit on screen
-- given the real font metrics, so lines don't get cut off or overlap.
function TerminalUI:applyGridSize()
    if telnet_setDimensions then
        telnet_setDimensions(self.cols, self.rows)
    end
end

-- Snaps the view back to the live bottom of the terminal, e.g. when dialing
-- a new host or sending fresh input.
function TerminalUI:resetScroll()
    self.scrollOffset = 0
    self.crankAccum = 0
    if telnet_setScrollOffset then
        telnet_setScrollOffset(0)
    end
end

-- Lets the crank scroll back through terminal history (VT100 mode only;
-- Viewdata pages are a fixed frame with no scrollback concept).
function TerminalUI:handleCrankScroll()
    if not telnet_setScrollOffset or not telnet_getHistoryCount then return end

    local change = playdate.getCrankChange()
    if math.abs(change) < 1 then return end

    self.crankAccum = self.crankAccum + change
    local degreesPerLine = 8

    while self.crankAccum <= -degreesPerLine do
        self.scrollOffset = self.scrollOffset + 1
        self.crankAccum = self.crankAccum + degreesPerLine
    end
    while self.crankAccum >= degreesPerLine do
        self.scrollOffset = math.max(0, self.scrollOffset - 1)
        self.crankAccum = self.crankAccum - degreesPerLine
    end

    local maxOffset = telnet_getHistoryCount()
    if self.scrollOffset > maxOffset then self.scrollOffset = maxOffset end

    telnet_setScrollOffset(self.scrollOffset)
end

function TerminalUI:update()
    self.blinkTimer = self.blinkTimer + 1
    if self.blinkTimer >= 20 then
        self.cursorBlinkState = not self.cursorBlinkState
        self.blinkTimer = 0
    end
end

function TerminalUI:draw()
    local mode = telnet_getMode and telnet_getMode() or "vt100"

    if mode == "teletext" then
        self:drawTeletextMode()
    else
        self:drawVT100Mode()
    end
end

function TerminalUI:drawVT100Mode()
    if not telnet_getDimensions or not telnet_getCell then
        graphics.setColor(graphics.kColorWhite)
        graphics.drawText("Playdate Terminal C engine loading...", 10, 30)
        return
    end

    local screenX = 0
    local screenY = 20
    local screenW = 400
    local screenH = 220

    graphics.setColor(graphics.kColorBlack)
    graphics.fillRect(screenX, screenY, screenW, screenH)
    graphics.setColor(graphics.kColorWhite)
    graphics.drawRect(screenX, screenY, screenW, screenH)

    local cols, rows = telnet_getDimensions()
    local cursorX, cursorY, cursorVisible = telnet_getCursor()

    for r = 1, rows do
        local py = self.offsetY + (r - 1) * self.cellHeight
        for c = 1, cols do
            local px = self.offsetX + (c - 1) * self.cellWidth
            local ch, bold, inverse, underline = telnet_getCell(r, c)

            if ch then
                local isCursor = (r == cursorY) and (c == cursorX) and cursorVisible and self.cursorBlinkState
                local showInverted = inverse or isCursor

                if showInverted then
                    -- Inverse/cursor cells: white background, black glyph
                    graphics.setColor(graphics.kColorWhite)
                    graphics.fillRect(px, py, self.cellWidth, self.cellHeight)
                    if ch ~= " " and self.glyphsBlack[ch] then
                        self.glyphsBlack[ch]:draw(px, py)
                        if bold then self.glyphsBlack[ch]:draw(px + 1, py) end
                    end
                else
                    -- Normal cells: black background already painted, so the glyph is white ink
                    if ch ~= " " and self.glyphsWhite[ch] then
                        self.glyphsWhite[ch]:draw(px, py)
                        if bold then self.glyphsWhite[ch]:draw(px + 1, py) end
                    end
                end

                if underline then
                    graphics.setColor(showInverted and graphics.kColorBlack or graphics.kColorWhite)
                    graphics.drawLine(px, py + self.cellHeight - 1, px + self.cellWidth - 1, py + self.cellHeight - 1)
                end
            end
        end
    end
end

function TerminalUI:drawTeletextMode()
    if not teletext_getCell then return end

    local cols = self.ttCols
    local rows = self.ttRows
    local cellW = self.ttCellW
    local cellH = self.ttCellH
    local startY = self.ttStartY
    local halfW = math.floor(cellW / 2)
    -- Distribute the 3 mosaic sub-rows as whole pixels (fractional heights
    -- like cellH/3 would leave gaps/overlaps between sub-blocks).
    local thirdH1 = math.floor(cellH / 3)
    local thirdH2 = math.floor(cellH / 3)
    local thirdH3 = cellH - thirdH1 - thirdH2
    local thirdY1 = 0
    local thirdY2 = thirdH1
    local thirdY3 = thirdH1 + thirdH2

    -- Double-height rows span into the row below (the source data for that
    -- row is not meant to be shown separately), so track which columns of
    -- the NEXT row have already been covered by the current row's stretch.
    local skipNextRow = {}

    for r = 1, rows do
        local py = startY + (r - 1) * cellH
        local skipThisRow = skipNextRow
        skipNextRow = {}
        for c = 1, cols do
            if skipThisRow[c] then goto continueCol end

            local px = (c - 1) * cellW
            local ch, isMosaic, mosaicMask, fg, bg, separated, flash, doubleHeight = teletext_getCell(r, c)

            if ch then
                -- Background: a colored/highlighted bg is rendered as a white
                -- square (the black bg case needs no fill; the frame is
                -- already black-cleared for the whole screen each frame).
                local hasBg = bg and bg > 0
                local h = doubleHeight and (cellH * 2) or cellH
                if doubleHeight then skipNextRow[c] = true end
                if hasBg then
                    graphics.setColor(graphics.kColorWhite)
                    graphics.fillRect(px, py, cellW, h)
                end

                -- Render Mosaic (2x3 Block Graphics), sized to the actual cell.
                -- Playdate is monochrome, so a mosaic block must be drawn in
                -- whichever color contrasts with the actual background,
                -- otherwise e.g. a white-on-white "Alphagraphics" logo (white
                -- mosaic over a bg also mapped to white) would be invisible.
                if isMosaic and mosaicMask and mosaicMask > 0 then
                    local scaleY = doubleHeight and 2 or 1
                    local subW = separated and (halfW - 1) or halfW
                    local gap = separated and 1 or 0
                    graphics.setColor(hasBg and graphics.kColorBlack or graphics.kColorWhite)

                    -- Sub-block 0: Top-Left (bit 0)
                    if (mosaicMask & 0x01) ~= 0 then
                        graphics.fillRect(px, py + thirdY1 * scaleY, subW, thirdH1 * scaleY - gap)
                    end
                    -- Sub-block 1: Top-Right (bit 1)
                    if (mosaicMask & 0x02) ~= 0 then
                        graphics.fillRect(px + halfW, py + thirdY1 * scaleY, subW, thirdH1 * scaleY - gap)
                    end
                    -- Sub-block 2: Mid-Left (bit 2)
                    if (mosaicMask & 0x04) ~= 0 then
                        graphics.fillRect(px, py + thirdY2 * scaleY, subW, thirdH2 * scaleY - gap)
                    end
                    -- Sub-block 3: Mid-Right (bit 3)
                    if (mosaicMask & 0x08) ~= 0 then
                        graphics.fillRect(px + halfW, py + thirdY2 * scaleY, subW, thirdH2 * scaleY - gap)
                    end
                    -- Sub-block 4: Bot-Left (bit 4)
                    if (mosaicMask & 0x10) ~= 0 then
                        graphics.fillRect(px, py + thirdY3 * scaleY, subW, thirdH3 * scaleY - gap)
                    end
                    -- Sub-block 5: Bot-Right (bit 5)
                    if (mosaicMask & 0x20) ~= 0 then
                        graphics.fillRect(px + halfW, py + thirdY3 * scaleY, subW, thirdH3 * scaleY - gap)
                    end
                elseif ch and ch ~= " " then
                    -- Use the pre-scaled glyph cache sized for this grid's
                    -- cell size, rather than raw drawText which is sized for
                    -- the full font and would overlap adjacent rows.
                    local glyphs = hasBg and self.ttGlyphsBlack or self.ttGlyphsWhite
                    if glyphs[ch] then
                        if doubleHeight then
                            glyphs[ch]:drawScaled(px, py, 1, 2)
                        else
                            glyphs[ch]:draw(px, py)
                        end
                    end
                end
            end

            ::continueCol::
        end
    end
end

