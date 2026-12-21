-- Source/main.lua
-- Main Playdate app bootstrap and high-level application flow.
--
-- This file wires together the UI overlays, status bar, dialler, and the native
-- C extension that handles Telnet networking and terminal emulation.

import "CoreLibs/graphics"
import "CoreLibs/keyboard"

-- Load the in-game subsystems using Playdate's Lua module system.
import "keyboard"
import "statusbar"
import "terminal_ui"
import "directory"
import "modem_anim"

local graphics = playdate.graphics

-- In-memory runtime state.
local keyboardUI = VirtualKeyboard.new()
local statusBar = StatusBar.new()
local terminalUI = TerminalUI.new()
local directoryUI = DirectoryUI.new()
local modemMascot = ModemMascot.new()

local targetHost = "127.0.0.1"
local targetPort = 23
local dialStartTime = nil
local DIAL_SCREEN_MIN_MS = 5000
local hasBeenConnected = false

-- Forward plain text from the virtual keyboard to the native Telnet layer.
local function handleSendText(text)
    if telnet_send then
        telnet_send(text)
    end
    terminalUI:resetScroll()
end

-- Attempt a dial to the selected host and update the status bar.
local function dialHost(host, port, name, mode)
    targetHost = host or "127.0.0.1"
    targetPort = port or 23
    statusBar:setTarget(targetHost, targetPort)
    dialStartTime = playdate.getCurrentTimeMilliseconds()
    hasBeenConnected = false
    terminalUI:resetScroll()

    if telnet_disconnect then
        telnet_disconnect()
    end

    if telnet_setMode then
        telnet_setMode(mode == "teletext" and "teletext" or "vt100")
        if mode ~= "teletext" then
            -- Re-apply our on-screen row/col fit for VT100; Viewdata uses its own fixed grid.
            terminalUI:applyGridSize()
        end
    end

    if telnet_connect then
        telnet_connect(targetHost, targetPort)
    end
end

local function setupSystemMenu()
    local menu = playdate.getSystemMenu()
    menu:removeAllMenuItems()

    menu:addMenuItem("Directory", function()
        directoryUI:show()
    end)

    menu:addMenuItem("Keyboard", function()
        keyboardUI:toggle()
    end)

    menu:addOptionsMenuItem("Emulation", { "VT100", "Viewdata" }, "VT100", function(val)
        if telnet_setMode then
            if val == "Viewdata" then
                telnet_setMode("teletext")
            else
                telnet_setMode("vt100")
                -- Re-apply our on-screen row/col fit, since native mode switch
                -- resets dimensions to its own default.
                terminalUI:applyGridSize()
            end
        end
    end)

    menu:addMenuItem("Manual Dial", function()
        if playdate.keyboard and playdate.keyboard.show then
            playdate.keyboard.show(targetHost, function(text)
                if text and text ~= "" then
                    dialHost(text, targetPort)
                end
            end)
        else
            dialHost(targetHost, targetPort)
        end
    end)

    menu:addMenuItem("Disconnect", function()
        if telnet_disconnect then
            telnet_disconnect()
        end
    end)
end

function playdate.init()
    setupSystemMenu()
    statusBar:setTarget(targetHost, targetPort)
    terminalUI:applyGridSize()

    -- Launch into the directory UI so the user chooses a target instead of
    -- immediately connecting to a default local host on startup.
    directoryUI:show()
end

playdate.init()

function playdate.update()
    -- 1. Poll Network C engine
    if telnet_poll then
        telnet_poll()
    end

    -- 2. Update state & status
    local isConnected = false
    if telnet_isConnected then
        isConnected = telnet_isConnected()
        statusBar:setConnected(isConnected)
    end

    if isConnected then
        hasBeenConnected = true
    elseif hasBeenConnected then
        -- The remote end dropped an established connection; go back to the
        -- directory rather than re-showing the dialing screen.
        hasBeenConnected = false
        directoryUI:show()
    end

    terminalUI:update()

    -- Keep the modem dialing screen up for a minimum duration, purely for
    -- retro flavor, even if the connection actually succeeds instantly.
    local dialElapsed = dialStartTime and (playdate.getCurrentTimeMilliseconds() - dialStartTime) or math.huge
    local isDialing = not isConnected or dialElapsed < DIAL_SCREEN_MIN_MS

    -- 3. Input Handling
    if directoryUI.visible then
        directoryUI:update(dialHost)
    elseif keyboardUI.visible then
        keyboardUI:update(handleSendText)
    elseif isDialing then
        -- Cancel dialing with B button
        if playdate.buttonJustPressed(playdate.kButtonB) then
            if telnet_disconnect then telnet_disconnect() end
            directoryUI:show()
        end
    else
        -- Crank scrolls back through terminal history when the drawers are closed
        terminalUI:handleCrankScroll()

        -- Direct button shortcuts when drawers are closed
        if playdate.buttonJustPressed(playdate.kButtonUp) then
            handleSendText(string.char(27) .. "[A")
        elseif playdate.buttonJustPressed(playdate.kButtonDown) then
            handleSendText(string.char(27) .. "[B")
        elseif playdate.buttonJustPressed(playdate.kButtonLeft) then
            handleSendText(string.char(27) .. "[D")
        elseif playdate.buttonJustPressed(playdate.kButtonRight) then
            handleSendText(string.char(27) .. "[C")
        elseif playdate.buttonJustPressed(playdate.kButtonA) then
            keyboardUI:show()
        elseif playdate.buttonJustPressed(playdate.kButtonB) then
            handleSendText("\r")
        end
    end

    -- 4. Render frame
    graphics.clear(graphics.kColorBlack)
    statusBar:draw()
    terminalUI:draw()

    -- Show Modem-kun animation overlay while dialing, keeping it up for a
    -- minimum duration so it doesn't flash away on a near-instant connect.
    if not directoryUI.visible and isDialing then
        modemMascot:draw(20, 35, targetHost, targetPort)
    end

    keyboardUI:draw()
    directoryUI:draw()

    playdate.drawFPS(380, 225)
end
