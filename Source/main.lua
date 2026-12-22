-- Playdate Terminal: VT100/ANSI and Viewdata client.
--
-- The C engine (term_* functions, see src/main.c) does the networking,
-- emulation and screen drawing. Lua looks after menus, input and overlays.

import "CoreLibs/graphics"
import "CoreLibs/keyboard"
import "CoreLibs/crank"
import "keyboard"
import "directory"
import "modem_anim"
import "dtmf"

local gfx <const> = playdate.graphics

-- The dialling screen stays up at least this long, for the look of the thing.
-- Pressing A skips it.
local DIAL_SCREEN_MIN_MS <const> = 5000
local BLINK_MS <const> = 530
local CHEER_MS <const> = 1500 -- and long enough to see Modem-kun celebrate
local TOAST_MS <const> = 4000
local SPLASH_MS <const> = 2000

local VIEW_LABELS = { "80 col", "50 col", "Viewdata" }
local VIEW_FOR_LABEL = { ["80 col"] = "80", ["50 col"] = "50", ["Viewdata"] = "viewdata" }
local LABEL_FOR_VIEW = { ["80"] = "80 col", ["50"] = "50 col", ["viewdata"] = "Viewdata" }

local keyboardUI = VirtualKeyboard.new()
local directoryUI = DirectoryUI.new()
local modem = ModemMascot.new()
local dialTones = DialTones.new()
local toastFont = gfx.font.new("/System/Fonts/Roobert-11-Medium") or gfx.getSystemFont()

local settings = playdate.datastore.read("settings") or {}
if settings.textView ~= "50" then settings.textView = "80" end

local view = settings.textView
local viewMenuItem = nil
local target = nil        -- the entry last called
local dialling = false    -- the dialling screen is up
local tonesDue = false    -- waiting for permission before dialling aloud
local dialStart = 0
local connectedAt = 0
local lastState = "idle"
local toastText, toastUntil = nil, 0
local aDownAt = nil       -- when A was pressed, to tell a tap from a hold
local backspaces = 0      -- typed on the system keyboard but not yet sent
local askPrompt = nil     -- what the system keyboard is filling in, if anything
local askOKLabel = nil    -- and what OK will do with it

local HOLD_MS <const> = 400

local function toast(text)
    toastText = text
    toastUntil = playdate.getCurrentTimeMilliseconds() + TOAST_MS
end

local function hideKeyboards()
    keyboardUI:hide()
    playdate.keyboard.hide()
end

local function setView(newView)
    if view ~= newView then hideKeyboards() end
    view = newView
    term_setView(newView)
    if newView ~= "viewdata" and settings.textView ~= newView then
        settings.textView = newView
        playdate.datastore.write(settings, "settings")
    end
end

local function send(text)
    if view == "viewdata" then
        text = text:gsub("#", "_") -- Viewdata's # key is ASCII 5F
        if text == "\r" then text = "_" end
    end
    term_send(text)
end

-- Crank movement builds up until it is read, and would otherwise all be passed
-- to the keyboard as it opens, spinning it away from where it should start.
local function showSystemKeyboard(text)
    playdate.getCrankChange()
    playdate.keyboard.show(text)
end

-- Playdate's own keyboard, sending each letter as it is typed. OK is Enter.
local function openKeyboard(ctrl)
    local kb = playdate.keyboard
    backspaces = 0
    askPrompt = nil
    kb.setCapitalizationBehavior(kb.kCapitalizationNormal)
    kb.textChangedCallback = function()
        local text = kb.text
        kb.text = "" -- nothing is stored up, so an empty text means a deletion
        if text == "" then
            -- Cancel looks the same at first, so wait a moment before sending.
            backspaces += 1
            return
        end
        local code = text:upper():byte()
        if ctrl and code >= 64 and code <= 95 then text = string.char(code - 64) end
        ctrl = false
        if text ~= "\0" then send(text) end
    end
    kb.keyboardWillHideCallback = function(ok)
        backspaces = 0
        if ok then send("\r") end
    end
    showSystemKeyboard("")
end

local function dial(entry)
    target = entry
    directoryUI:hide()
    hideKeyboards()
    aDownAt = nil
    toastText = nil
    setView((entry.mode == "teletext" or entry.mode == "viewdata") and "viewdata" or settings.textView)
    viewMenuItem:setValue(LABEL_FOR_VIEW[view])
    dialling = true
    dialStart = playdate.getCurrentTimeMilliseconds()
    lastState = "idle"
    tonesDue = true
    term_connect(entry.host, entry.port)
end

local function hangUp()
    term_hangUp()
    dialTones:stop()
    dialling = false
    lastState = "idle"
    hideKeyboards()
    directoryUI:show()
end

-- Playdate's keyboard again, this time to fill in a box. onOK gets the text.
local function ask(prompt, text, capitals, onOK, okLabel)
    local kb = playdate.keyboard
    askPrompt = prompt
    askOKLabel = okLabel or "save"
    kb.setCapitalizationBehavior(capitals and kb.kCapitalizationWords or kb.kCapitalizationNormal)
    kb.textChangedCallback = nil
    kb.keyboardWillHideCallback = function(ok)
        if ok then onOK(kb.text) end
    end
    showSystemKeyboard(text)
end

local function askForAddress()
    ask("Address to dial", settings.lastAddress or "", false, function(text)
        local host, port = DirectoryUI.parseAddress(text)
        if not host then return end
        settings.lastAddress = host .. ":" .. port
        playdate.datastore.write(settings, "settings")
        dial({ name = host, host = host, port = port })
    end, "call")
end

local function setupMenu()
    -- Playdate allows three items at most.
    local menu = playdate.getSystemMenu()
    menu:addMenuItem("Directory", function()
        hideKeyboards()
        directoryUI:show()
    end)
    menu:addMenuItem("Hang up", hangUp)
    viewMenuItem = menu:addOptionsMenuItem("View", VIEW_LABELS, LABEL_FOR_VIEW[view], function(label)
        setView(VIEW_FOR_LABEL[label])
    end)
end

local function updateTerminal(now)
    -- Tap A to type; hold it for Esc, Ctrl and so on.
    if playdate.buttonJustPressed(playdate.kButtonA) then
        aDownAt = now
    elseif aDownAt and playdate.buttonJustReleased(playdate.kButtonA) then
        aDownAt = nil
        if view == "viewdata" then keyboardUI:show("pad", openKeyboard) else openKeyboard() end
        return
    elseif aDownAt and now - aDownAt > HOLD_MS and view ~= "viewdata" then
        aDownAt = nil
        keyboardUI:show("keys", openKeyboard)
        return
    end
    if playdate.buttonJustPressed(playdate.kButtonB) then send("\r") end
    if view == "viewdata" then return end

    if playdate.buttonJustPressed(playdate.kButtonUp) then term_sendArrow("A") end
    if playdate.buttonJustPressed(playdate.kButtonDown) then term_sendArrow("B") end
    if playdate.buttonJustPressed(playdate.kButtonRight) then term_sendArrow("C") end
    if playdate.buttonJustPressed(playdate.kButtonLeft) then term_sendArrow("D") end

    local ticks = playdate.getCrankTicks(45)
    if ticks ~= 0 then term_scroll(-ticks) end
end

local function updateDialling(state, now)
    local a = playdate.buttonJustPressed(playdate.kButtonA)
    if tonesDue and state ~= "asking" then
        tonesDue = false
        if state ~= "failed" then dialTones:start(target.host, target.port) end
    end
    if state == "failed" then dialTones:stop() end
    dialTones:update()

    if playdate.buttonJustPressed(playdate.kButtonB) then
        hangUp()
    elseif state == "failed" then
        if a then dial(target) end
    elseif state == "connected" or state == "closed" then
        local shown = now - dialStart >= DIAL_SCREEN_MIN_MS and now - connectedAt >= CHEER_MS
        if a or shown then
            dialling = false
            dialTones:stop()
        end
    end
end

local function drawToast(now)
    if not toastText then return end
    if now > toastUntil then
        toastText = nil
        return
    end
    local w = toastFont:getTextWidth(toastText) + 20
    local x = (400 - w) // 2
    gfx.setColor(gfx.kColorWhite)
    gfx.fillRoundRect(x, 6, w, 26, 5)
    gfx.setColor(gfx.kColorBlack)
    gfx.drawRoundRect(x + 1, 7, w - 2, 24, 4)
    toastFont:drawText(toastText, x + 10, 11)
end

-- Keeps the launch picture up for a moment. Any button skips it.
local splash = gfx.image.new("launcher/launchImage")
local splashUntil = nil

local function updateSplash(now)
    splashUntil = splashUntil or now + SPLASH_MS
    local _, pressed = playdate.getButtonState()
    if now >= splashUntil or pressed ~= 0 then
        splash = nil
    else
        splash:draw(0, 0)
    end
end

function playdate.update()
    local now = playdate.getCurrentTimeMilliseconds()
    if splash then
        updateSplash(now)
        return
    end
    term_poll()

    local state, errorText = term_state()
    if state ~= lastState then
        -- Locking the Playdate drops Wi-Fi, so stay awake during a call.
        playdate.setAutoLockDisabled(state == "connected")
        if state == "connected" then connectedAt = now end
        if state == "closed" then
            hideKeyboards()
            toast("Call ended. Press B for the directory.")
        end
        lastState = state
    end

    if playdate.keyboard.isVisible() then
        -- The system keyboard has the buttons; just keep drawing beside it.
        while backspaces > 0 do
            backspaces -= 1
            send("\b")
        end
    elseif directoryUI.visible then
        directoryUI:update({
            dial = dial, dialAddress = askForAddress, ask = ask,
            back = function()
                if state == "connected" or state == "closed" then directoryUI:hide() end
            end,
        })
    elseif dialling then
        updateDialling(state, now)
    elseif keyboardUI.visible then
        keyboardUI:update(send)
    elseif state == "connected" then
        updateTerminal(now)
    elseif playdate.buttonJustPressed(playdate.kButtonB) then
        directoryUI:show()
    end

    if directoryUI.visible then
        directoryUI:draw(state == "connected" or state == "closed")
        if askPrompt and playdate.keyboard.isVisible() then
            directoryUI:drawTyping(askPrompt, askOKLabel, playdate.keyboard.text, playdate.keyboard.left())
        end
        keyboardUI.dirty = true
    elseif dialling then
        modem:draw(target.host, target.port, state, errorText)
        keyboardUI.dirty = true
    else
        local typingWidth = playdate.keyboard.isVisible() and playdate.keyboard.left() or 400
        term_draw(keyboardUI.visible and VirtualKeyboard.TOP or 240, typingWidth, (now // BLINK_MS) % 2 == 0)
        keyboardUI:draw()
        drawToast(now)
    end
end

setupMenu()
term_setView(view)
directoryUI:show()
