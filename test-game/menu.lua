-- Chooses the controls in the title's menu by key presses, as a player does, and
-- then tries each control in the game. Nothing is written to memory. It writes
-- menu.txt:
--   control NAME KEY WANT GOT    IN_* of game.h, while KEY is held
--   pause stood|went N           pictures in a second of pause, and after it
--   quit END                     stage_end after the quit key
--   codes ...                    the eight codes that the menu has left
-- CHQ_MENU is own (eight new keys), keys (the program's own), sinclair, cursor,
-- kempston or md. Variables come from the link map CHQ_MAP.
local how = os.getenv("CHQ_MENU")
local machine = manager.machine
local ports = machine.ioport.ports
local mem = machine.devices[":maincpu"].spaces["program"]
local z80_io = machine.devices[":maincpu"].spaces["io"]
local out = io.open("menu.txt", "w")

local addr = {}
for l in io.lines(os.getenv("CHQ_MAP")) do
  local n, a = l:match("^([%w_]+)%s*= %$(%x+) ; addr")
  if n then addr[n] = tonumber(a, 16) end
end
local function byte(name, i) return mem:read_u8(addr[name] + (i or 0)) end

local ROWS = { { "CAPS", "Z", "X", "C", "V" }, { "A", "S", "D", "F", "G" }, { "Q", "W", "E", "R", "T" },
  { "1", "2", "3", "4", "5" }, { "0", "9", "8", "7", "6" }, { "P", "O", "I", "U", "Y" },
  { "ENTER", "L", "K", "J", "H" }, { "SPACE", "SYM", "M", "N", "B" } }
local PAD = { RIGHT = 1, LEFT = 2, DOWN = 4, UP = 8, B = 16, C = 32, A = 64, START = 128 }
local function field(name)
  local pad = name:match("^PAD(%w+)$")
  if pad then
    for _, f in pairs(ports[":JOY_LEFT"].fields) do
      if f.mask == PAD[pad] then return f end
    end
  end
  for r, row in ipairs(ROWS) do
    for b, k in ipairs(row) do
      if k == name then
        for _, f in pairs(ports[":LINE" .. (r - 1)].fields) do
          if f.mask == 1 << (b - 1) then return f end
        end
      end
    end
  end
  error("no key " .. name)
end

-- the keys of the menu, and then the controls: right, left, brake, gas, gear,
-- turbo, pause, quit
local ORIGINAL = { "L", "K", "Z", "A", "N", "SPACE", "P", "Q" }
local function with(first) return { first[1], first[2], first[3], first[4], first[5], "SPACE", "P", "Q" } end
local CASES = {
  -- the menu asks for gear, gas, brake, left, right, quit, pause, turbo
  own = { { "ENTER", "5", "T", "Y", "H", "F", "G", "X", "C", "V", "4" }, { "G", "F", "H", "Y", "T", "V", "C", "X" } },
  keys = { { "ENTER", "4" }, ORIGINAL },
  sinclair = { { "ENTER", "1" }, with { "7", "6", "8", "9", "0" } },
  cursor = { { "ENTER", "2" }, with { "8", "5", "6", "7", "0" } },
  kempston = { { "ENTER", "3" }, with { "PADRIGHT", "PADLEFT", "PADDOWN", "PADUP", "PADB" } },
  md = { { "ENTER", "3" }, { "PADRIGHT", "PADLEFT", "PADDOWN", "PADUP", "PADB", "PADC", "PADSTART", "Q" } },
}
local menu, controls = CASES[how][1], CASES[how][2]
local NAMES = { "right", "left", "brake", "gas", "gear", "turbo", "pause", "quit" }
local BITS = { 1, 2, 4, 8, 16, 32, 64, 128 }

local pictures = 0
menu_flip = mem:install_write_tap(addr.run_c__frames_shown, addr.run_c__frames_shown, "menu_flip",
  function() pictures = pictures + 1 end)

local function press(key, seconds)
  field(key):set_value(1)
  emu.wait(seconds)
  field(key):clear_value()
end

menu_run = coroutine.create(function()
  emu.wait(21)
  if how == "kempston" or how == "md" then
    -- the left port is a Kempston joystick or a Mega Drive pad (NextReg 5)
    z80_io:write_u8(0x243B, 5)
    z80_io:write_u8(0x253B, z80_io:read_u8(0x253B) & 0x37 | (how == "md" and 0x48 or 0x40))
  end
  for _, key in ipairs(menu) do
    press(key, 0.2)
    emu.wait(0.9)
  end
  -- the gear key starts the game and goes on from the briefing
  local tries, before = 0, pictures
  repeat
    before = pictures
    press(controls[5], 0.2)
    emu.wait(0.6)
    tries = tries + 1
  until pictures - before > 20 or tries > 60
  emu.wait(1)
  local codes = {}
  for i = 0, 7 do codes[#codes + 1] = string.format("%02X", byte("_controls", i)) end
  out:write("codes " .. table.concat(codes, " ") .. "\n")
  local list = {}
  for i = 1, 8 do list[#list + 1] = { i, controls[i] } end
  if how == "md" then table.insert(list, 7, { 6, "PADA" }) end
  for _, c in ipairs(list) do
    local i, key = c[1], c[2]
    field(key):set_value(1)
    emu.wait(0.2)
    out:write(string.format("control %s %s %02X %02X\n", NAMES[i], key, BITS[i], byte("_input_raw")))
    emu.wait(0.1)
    field(key):clear_value()
    emu.wait(0.3)
    if NAMES[i] == "pause" then
      local n = pictures
      emu.wait(1)
      out:write(string.format("pause stood %d\n", pictures - n))
      press(controls[4], 0.3)
      n = pictures
      emu.wait(1)
      out:write(string.format("pause went %d\n", pictures - n))
    elseif NAMES[i] == "quit" then
      out:write(string.format("quit %d\n", byte("_stage_end")))
    end
    out:flush()
  end
  emu.wait(0.5)
  out:close()
  machine:exit()
end)
coroutine.resume(menu_run)
