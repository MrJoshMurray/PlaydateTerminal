-- A short burst of touch-tone dialling. Each service gets its own "number",
-- made from its address, so it always plays the same little tune.

local ON_MS <const>, STEP_MS <const> = 80, 140
local DIGITS <const> = 8

local LOW <const> = { 697, 770, 852, 941 }
local HIGH <const> = { 1209, 1336, 1477 }

DialTones = {}
DialTones.__index = DialTones

function DialTones.new()
    local self = setmetatable({}, DialTones)
    self.low = playdate.sound.synth.new(playdate.sound.kWaveSine)
    self.high = playdate.sound.synth.new(playdate.sound.kWaveSine)
    for _, synth in ipairs({ self.low, self.high }) do
        synth:setADSR(0.004, 0, 1, 0.008) -- soft edges, so that it doesn't click
    end
    return self
end

function DialTones:start(host, port)
    local hash = port
    for i = 1, #host do hash = (hash * 31 + host:byte(i)) % 100000007 end
    self.number = {}
    for i = 1, DIGITS do
        hash = (hash * 48271 + 11) % 100000007
        self.number[i] = hash // 7 % 10
    end
    self.startedAt = playdate.getCurrentTimeMilliseconds()
    self.played = 0
end

function DialTones:update()
    if not self.number then return end
    local due = (playdate.getCurrentTimeMilliseconds() - self.startedAt) // STEP_MS + 1
    if due <= self.played then return end
    self.played += 1
    local digit = self.number[self.played]
    if not digit then
        self.number = nil
        return
    end
    -- Keypad position: 1-9 fill the first three rows, and 0 is bottom middle.
    local row, col = 4, 2
    if digit > 0 then row, col = (digit - 1) // 3 + 1, (digit - 1) % 3 + 1 end
    self.low:playNote(LOW[row], 0.25, ON_MS / 1000)
    self.high:playNote(HIGH[col], 0.25, ON_MS / 1000)
end

function DialTones:stop()
    if not self.number then return end
    self.number = nil
    self.low:noteOff()
    self.high:noteOff()
end
