-- The worst case of stage 1, the same each time: a bend over a hill, trees and
-- posts on both sides, the target with smoke, three cars, and the player's car
-- with smoke, at a speed that never changes. It writes the engine's variables
-- once a frame, by the names in the link map CHQ_MAP.
-- CHQ_WORST_AT is the time it starts, in seconds.
local from = tonumber(os.getenv("CHQ_WORST_AT") or "14")
local addr = {}
for l in io.lines(os.getenv("CHQ_MAP")) do
  local n, a = l:match("^_([%w_]+)%s*= %$(%x+) ; addr, public")
  if n then addr[n] = tonumber(a, 16) end
end
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local function b(n, i, v) mem:write_u8(addr[n] + i, v & 255) end
local function w(n, i, v) mem:write_u16(addr[n] + i, v & 0xFFFF) end

-- fields of car_t (game.h)
local CAR = 29
local function car(n, kind, dist, part, across, model)
  local at = n * CAR
  b("cars", at + 0, 1) b("cars", at + 1, kind) w("cars", at + 2, dist) b("cars", at + 4, part)
  b("cars", at + 5, across) b("cars", at + 6, across) b("cars", at + 8, n % 4 + 1) b("cars", at + 9, n % 4 + 1)
  b("cars", at + 10, n == 0 and 0xF0 or 0) b("cars", at + 12, model) w("cars", at + 13, 0) w("cars", at + 15, 0) b("cars", at + 17, 0)
end
chq_worst = emu.add_machine_frame_notifier(function()
  if manager.machine.time:as_double() < from then return end
  local at = mem:read_u8(addr.ring_at)
  for d = 0, 31 do
    local i = (at + d) % 32
    b("ring_curve", i, 4)
    b("ring_slope", i, d < 3 and 5 or d < 9 and -4 or 2)
    b("ring_lanes", i, 0)
    -- the map has an object at most every fourth segment on a side
    local id = i % 4 ~= 1 and 0 or (i % 16 == 13 and 6 or 4)
    b("ring_right", i, id) b("ring_left", i, id)
  end
  car(0, 0xFF, 2, 100, 148, 0)
  car(1, 0x80, 1, 40, 5, 2)
  car(2, 0x80, 1, 10, 216, 3)
  car(3, 0x80, 4, 0, 80, 1)
  b("sighted", 0, 1) b("smash_level", 0, 4) b("smoke", 0, 3) b("crashed", 0, 0)
  w("speed", 0, 330) w("road_pos", 0, 256 * 32) b("clock_left", 0, 0x55) b("jump_time", 0, 0)
end)

-- With no other probe, auto.lua writes auto.txt without touching the keys.
if os.getenv("CHQ_AUTO") == "none" then
  local dir = debug.getinfo(1, "S").source:match("^@(.*)/") or "."
  loadfile(dir .. "/auto.lua")(...)
end
