-- A driver for the scenarios. Once a frame it reads the engine's variables, by
-- their names in the link map CHQ_MAP, holds the keys that a player would hold,
-- and writes a line for each new picture to auto.txt.
--   CHQ_AUTO    "road" (the default) drives past everything, "hit" also goes for
--               the target, "none" leaves the keys alone once the car can drive, "idle" lets the car
--               stand, "input" holds one control after the other and writes
--               "input NAME WANT GOT" lines, without pause and quit
--   CHQ_BRANCH  "left" or "right" at a fork; the target's way without it
--   CHQ_POKES   lua code that runs at each frame. It has P (the variables that
--               auto.txt has), t (the time), and poke(name, offset, byte) for a
--               variable of the engine
--   CHQ_UNTIL   a lua expression of P: the run ends two seconds after it is true
--   CHQ_SNAP    a lua expression of P: a snapshot, at most each half second, while
--               it is true
--   CHQ_INPUT   "keys" (the default), "kempston" or "md": what the driver holds. With
--               "md" the left port is a Mega Drive pad
--   CHQ_HZ      60 sets the machine to 60 Hz before the program starts
--   CHQ_PAUSE   seconds at which it taps pause, with a space between them
--   CHQ_WAIT    frames without a new picture before it taps the gear key, 12 without it
--   CHQ_PALETTES the folder of the palette files: checks Layer 2's colours
-- It also looks for sprites that show another tile than their own ("bad" in
-- auto.txt) and for wrong Layer 2 colours ("colours").
local pinesy = ...
local mode = os.getenv("CHQ_AUTO") or "road"
local branch = os.getenv("CHQ_BRANCH")
local machine = manager.machine
local ports = machine.ioport.ports
local mem = machine.devices[":maincpu"].spaces["program"]
local out = io.open("auto.txt", "w")

local addr = {}
for l in io.lines(os.getenv("CHQ_MAP")) do
  local n, a = l:match("^([%w_]+)%s*= %$(%x+) ; addr")
  if n then addr[n] = tonumber(a, 16) end
end

local function key(line, mask)
  for _, f in pairs(ports[":LINE" .. line].fields) do
    if f.mask == mask then return f end
  end
end
local K = { left = key(5, 2), right = key(5, 1), gas = key(2, 1), gear = key(7, 1), turbo = key(7, 4), brake = key(1, 1), pause = key(6, 16) }
local device = os.getenv("CHQ_INPUT") or "keys"
if device ~= "keys" then
  local masks = { right = 1, left = 2, brake = 4, gas = 8, gear = 16, turbo = device == "md" and 64 or 32, pause = device == "md" and 128 or nil }
  for name, mask in pairs(masks) do
    for _, f in pairs(ports[":JOY_LEFT"].fields) do
      if f.mask == mask then K[name] = f end
    end
  end
end

-- Sets bits of NextReg 5, and leaves the register that the program has selected.
local z80_io = machine.devices[":maincpu"].spaces["io"]
local function mode_set(clear, set)
  local was = z80_io:read_u8(0x243B)
  z80_io:write_u8(0x243B, 5)
  z80_io:write_u8(0x253B, z80_io:read_u8(0x253B) & ~clear | set)
  z80_io:write_u8(0x243B, was)
end
local function hold(name, on) K[name]:set_value(on and 1 or 0) end

local function byte(name, i) return mem:read_u8((addr["_" .. name] or addr[name]) + (i or 0)) end
local function word(name, i) return byte(name, i) + 256 * byte(name, (i or 0) + 1) end
local function signed(name, i)
  local v = word(name, i)
  return v > 32767 and v - 65536 or v
end

local function signed_byte(name, i)
  local v = byte(name, i)
  return v > 127 and v - 256 or v
end

-- a variable of bank game, which is not always at its address
local function game_signed(name)
  local a = 44 * 0x2000 + 0x40000 + addr["_" .. name] - 0xC000
  local s = pinesy.ram_read(a, 2)
  local v = s:byte(1) + 256 * s:byte(2)
  return v > 32767 and v - 65536 or v
end

-- What the script counts and times itself.
local pictures = { n = 0, late = 0, lines = 0, segments = 0, dropped = 0 }

local CAR = 29                          -- bytes of car_t
local function read()
  local P = {
    frames = pictures.n, ticks = word("run_c__frames_shown"), slow = pictures.late, lines = pictures.lines,
    stage = byte("stage"), caught = byte("caught"), clock_state = byte("clock_state"), clock_left = byte("clock_left"),
    speed = word("speed"), gear = byte("gear"), road_pos = signed("road_pos"), segments = pictures.segments,
    road_frac = byte("road_frac"), smashes = byte("smashes"), sighted = byte("sighted"), turbos = byte("turbos"),
    turbo_time = byte("turbo_time"), target_dist = word("cars", 2), crashed = byte("crashed"), off_road = byte("off_road"),
    stage_end = byte("stage_end"), retries = byte("retries"), dropped = pictures.dropped, arrow = byte("arrow"),
    fork_seen = byte("fork_seen"), fork_right = byte("fork_right"), fork_started = byte("fork_started"),
    helicopter = byte("helicopter"), say = word("say_block"),
    left = signed("proj_left", 2), right = signed("proj_right", 2)
  }
  P.target_x = byte("cars", CAR - 1) ~= 0 and signed("cars", CAR - 7) or -999
  P.middle = (P.left + P.right) // 2
  P.score = string.format("%02X%02X%02X%02X", byte("score", 3), byte("score", 2), byte("score", 1), byte("score"))
  return P
end

-- --- the picture ------------------------------------------------------------

local sprites = machine.devices[":sprites"]
local items = {}
for name, id in pairs(sprites.items) do items[name:match("[%w_]+$")] = emu.item(id) end
local function page(p, at, n) return pinesy.ram_read(0x40000 + p * 0x2000 + at, n) end
local GVIEW = 46                        -- the first page of bank gview
local IMAGES = 24

local function gview_byte(name) return page(GVIEW, addr[name] - 0xC000, 1):byte() end

-- show_picture runs when a picture is ready, and then waits for the beam to flip
-- to it. So one runs at most once a frame. A picture's work is from the flip
-- before it to there, in video lines of 1/312 of a frame.
local FRAME = os.getenv("CHQ_HZ") == "60" and 1 / 60 or 1 / 50
local flipped, ready = 0, false
chq_ready = machine.devices[":maincpu"].spaces["opcodes"]:install_read_tap(addr.run_c__show_picture, addr.run_c__show_picture, "chq_ready",
  function()
    -- its loop starts at the same instruction: only the first time counts
    if ready then return end
    ready = true
    pictures.lines = math.floor(math.min((machine.time:as_double() - flipped) / FRAME * 312, 9999))
    -- a sprite in use that is hidden had no room for its tile
    local n = gview_byte("_sprite_n")
    local s = page(GVIEW, addr._attributes - 0xC000, 128 * 5)
    pictures.dropped = 0
    for i = 0, math.min(n, 128) - 1 do
      if s:byte(i * 5 + 4) == 0x40 then pictures.dropped = pictures.dropped + 1 end
    end
  end)
chq_flip = mem:install_write_tap(addr.run_c__frames_shown, addr.run_c__frames_shown, "chq_flip",
  function()
    local now = machine.time:as_double()
    if now - flipped > FRAME * 1.5 then pictures.late = pictures.late + 1 end
    flipped = now
    ready = false
    pictures.n = pictures.n + 1
  end)

-- Sprites with a pattern that is not their tile's. Between the drawing of a
-- picture and its show the engine's table is ahead of the sprites, so only the
-- ones that stay for three pictures count.
local seen_bad = {}
local function sprites_bad()
  local now = {}
  local function gview(a, n) return page(GVIEW, a - 0xC000, n) end
  local s = gview(addr.things_c__slots, 2)
  local owners = gview(s:byte(1) + 256 * s:byte(2) + 256, 512)
  local attr = items.attr_ram:read_block(0, 1024)
  local patterns = items.pattern_ram:read_block(0, 16384)
  local bad = 0
  for i = 0, 127 do
    local a3, a4 = attr:byte(i * 8 + 4), attr:byte(i * 8 + 5)
    if a3 & 0x80 ~= 0 then
      local narrow = a4 & 0x80 ~= 0
      local slot = (a3 & 63) * 2 + (narrow and (a4 >> 6) & 1 or 0)
      local tile = owners:byte(slot + 1) + 256 * owners:byte(slot + 257)
      if tile >= 0x6000 then            -- a cut tile has no owner
        local t = page(IMAGES, tile - 0x6000, 4)
        local n = narrow and 128 or 256
        if page(t:byte(2), t:byte(3) * 128, n) ~= patterns:sub(slot * 128 + 1, slot * 128 + n) then
          local name = slot .. ":" .. tile
          now[name] = (seen_bad[name] or 0) + 1
          if now[name] == 3 then bad = bad + 1 end
        end
      end
    end
  end
  seen_bad = now
  return bad
end

local pens
for _, p in pairs(machine.palettes) do pens = p end
local files = os.getenv("CHQ_PALETTES")
local function colours_bad(stage)
  if not files then return 0 end
  local bad = 0
  for _, part in ipairs { { "common", 0, 128 }, { "stage" .. stage, 128, 96 } } do
    local f = io.open(files .. "/" .. part[1] .. ".nxp", "rb")
    local d = f:read("a")
    f:close()
    for i = 0, part[3] - 1 do
      local v = d:byte(2 * i + 1) * 2 + (d:byte(2 * i + 2) & 1)
      local pen = pens:pen_color(0x400 + part[2] + i)
      local n = part[2] + i
      -- the engine lights these two itself
      if n ~= 38 and n ~= 94 then
        for shift, rgb in pairs { [6] = 16, [3] = 8, [0] = 0 } do
          if math.abs(((v >> shift) & 7) * 255 // 7 - ((pen >> rgb) & 255)) > 3 then
            bad = bad + 1
            break
          end
        end
      end
    end
  end
  return bad
end

-- --- the driver -------------------------------------------------------------

-- Places on the road go from 0, the left edge of four lanes, to 255. Returns how
-- far to the right the car should go, in pixels.
local PUSH = { 224, 224, 230, 240, 246, 234, 218, 186 } -- by speed / 64, 1/32 pixel a segment
local WIDTH = 295                       -- of four lanes beside the car, pixels
local function closed(lanes)
  -- the lanes in use, as places
  if lanes & 0xE1 == 0x41 then return 0, 191 end
  local edge = lanes & 3
  if edge == 0 or lanes & 0x40 ~= 0 then return 0, 255 end
  local left = (edge - 1) * 64
  return left, left + (lanes & 0x80 ~= 0 and 191 or 127)
end
local function drive(P)
  local here = (128 - P.road_pos / 32 + WIDTH) * 255 / WIDTH
  local at = byte("ring_at")
  local low, high = 0, 255
  for n = 0, 7 do
    local l, h = closed(byte("ring_lanes", (at + n) & 31))
    low, high = math.max(low, l), math.min(high, h)
  end
  if high - low < 100 then low, high = closed(byte("ring_lanes", (at + 1) & 31)) end
  local way = branch or P.arrow == 2 and "right" or P.arrow == 1 and "left"
  if P.fork_started ~= 0 then
    -- each road has two of the four lanes
    if P.fork_right ~= 0 then low = 128 else high = 127 end
  elseif way and (P.fork_seen ~= 0 or P.arrow ~= 0) then
    if way == "right" then low = 128 else high = 127 end
  end
  local goal
  if mode == "hit" and P.sighted == 1 and P.target_dist < 14 then
    -- a little to its right: that hit counts twice
    goal = byte("cars", P.target_dist > 3 and 6 or 5) + 27
  end
  local best, cost = (low + high) / 2, 1e9
  for place = low + 34, high - 34, 6 do
    local c = math.abs(place - here) * 0.4 + math.abs(place - (goal or (low + high) / 2)) * (goal and 3 or 0.3)
    for i = goal and 1 or 0, 5 do
      local o = i * CAR
      if byte("cars", o) ~= 0 and word("cars", o + 2) < 12 then
        -- cars have their left edge there
        local car, far = byte("cars", o + 5) + 20, word("cars", o + 2)
        local gap = math.abs(place - car)
        if gap < 66 then c = c + (80 - gap) * (goal and 45 or 30) / (far + 3) end
        -- one beside the car, on the way there
        if far < 3 and (car - here) * (car - place) < 0 then c = c + 500 end
      end
    end
    if c < cost then best, cost = place, c end
  end
  -- a bend pushes the car outwards; steering is worth 18 pixels a pass
  local d, side = (best - here) * WIDTH / 255, P.fork_started ~= 0 and P.fork_right ~= 0 and -1 or 1
  local x, far, speed = 0, 0, math.max(P.speed, 60)
  local push = PUSH[(speed >> 6) + 1]
  local slow = false
  for n = 0, 13 do
    local k = signed_byte("ring_curve", (at + n) & 31) // 2 * side
    local out, steer = -k * push / 32, 18 * 256 / speed
    x = x + out
    if x > steer then x = x - steer elseif x < -steer then x = x + steer else x = 0 end
    local place = here + x * 255 / WIDTH
    if place < low + 8 or place > high - 8 then
      if math.abs(x) > 12 then slow = true end
    end
  end
  -- the wheel that moves the car there in some passes, against the bend: in its
  -- own units, left is +, ten to a pixel a pass
  local bend = signed_byte("ring_curve", at) // 2 * side * push * P.speed / 8192
  local want = 10 * (-d / 4 - bend)
  local steer = game_signed("steer")
  chq_drive = string.format("here=%.0f best=%.0f low=%d high=%d d=%.0f lanes=%02X curve=%d steer=%d want=%.0f lift=%s fork=%d,%d,%d,%d", here, best, low, high, d,
    byte("ring_lanes", (at + 1) & 31), signed_byte("ring_curve", at), steer, want, tostring(slow), P.fork_seen, P.fork_started, P.fork_right, P.arrow)
  return steer - math.max(-180, math.min(180, want)), slow, d
end

local pokes = os.getenv("CHQ_POKES")
local env = setmetatable({}, { __index = _G })
if pokes then
  env.poke = function(name, offset, value) mem:write_u8(addr["_" .. name] + offset, value) end
  pokes = assert(load(pokes, "CHQ_POKES", "t", env))
end

-- The front's screens: the driver chooses its keys as the menu would, and taps the
-- gear key until the car can drive.
local KEYS = { 0x17, 0x01, 0x10, 0x20, 0x25, 0x26, 0x1A, 0x22 } -- X H M SPACE Q A O P
local patience = tonumber(os.getenv("CHQ_WAIT") or "12")
local still = 0                         -- frames with no new picture
local function front(P)
  still = P.frames == chq_frames and still + 1 or 0
  chq_frames = P.frames
  if still < patience then return false end
  if os.getenv("CHQ_MENU") == nil and byte("controls_chosen") == 0 then
    for i, code in ipairs(KEYS) do mem:write_u8(addr._controls + i - 1, code) end
    mem:write_u8(addr._controls_joystick, device == "keys" and 0 or 1)
    mem:write_u8(addr._controls_chosen, 1)
    if device ~= "keys" then mode_set(0xC8, device == "md" and 0x48 or 0x40) end
  end
  for name in pairs(K) do hold(name, name == "gear" and still % 20 < 6) end
  return true
end

local over = os.getenv("CHQ_UNTIL")
local over_at
over = over and assert(load("return " .. over, "CHQ_UNTIL", "t", env))

local snap, snapped = os.getenv("CHQ_SNAP"), 0
snap = snap and assert(load("return " .. snap, "CHQ_SNAP", "t", env))
env.byte = byte
-- how far ahead object `id` of the left side is, up to n segments, or nil
function env.left(id, n)
  for d = 1, n do
    if byte("ring_left", (byte("ring_at") + d - 1) & 31) == id then return d end
  end
end

-- Segments of road since the stage began, by the place in the engine's ring.
local ring_was, waiting = 0, true
local function road_count(in_front)
  local at = byte("ring_at")
  if in_front then
    waiting = true
  else
    pictures.segments = waiting and 0 or pictures.segments + ((at - ring_was) & 31)
    waiting = false
  end
  ring_was = at
end

local before, gear_down, turbo_down, checked, bad, colours = nil, false, false, 0, 0, 0
-- One control after the other: IN_* of game.h.
local BITS = { right = 1, left = 2, brake = 4, gas = 8, gear = 16, turbo = 32 }
local ORDER = { "right", "left", "brake", "gas", "gear", "turbo" }
local function input_check(t)
  local n = math.floor(t * 2) % (#ORDER * 2)
  local name, part = ORDER[n // 2 + 1], (t * 2) % 1
  for _, other in ipairs(ORDER) do hold(other, other == name and n % 2 == 0) end
  if n % 2 == 0 and part > 0.8 and name ~= input_done then
    input_done = name
    out:write(string.format("input %s %02X %02X\n", name, BITS[name], byte("input_raw")))
  end
end

local pauses, inputs, slower = {}, 0, os.getenv("CHQ_HZ") == "60"
for at in (os.getenv("CHQ_PAUSE") or ""):gmatch("%S+") do pauses[#pauses + 1] = tonumber(at) end
chq_auto = emu.add_machine_frame_notifier(function()
  local t = machine.time:as_double()
  if slower and t > 5 then
    slower = false
    mode_set(0, 4)
  end
  if t < 8 then return end
  local P = read()
  if over then
    env.P, env.t = P, t
    if not over_at and over() then over_at = t + 2 end
    if over_at and t > over_at then
      out:close()
      machine:exit()
      over = nil
      return
    end
  end
  if snap and t > snapped + 0.5 then
    env.P, env.t = P, t
    if snap() then
      machine.screens[":screen"]:snapshot(string.format("snap-%06.1f.png", t))
      snapped = t
    end
  end
  inputs = inputs | byte("input_raw")
  local tap = false
  for _, at in ipairs(pauses) do tap = tap or t >= at and t < at + 0.15 end
  hold("pause", tap)
  if #pauses > 0 and t >= pauses[1] and t < pauses[#pauses] then return end
  local in_front = front(P)
  road_count(in_front)
  if in_front or P.frames == 0 then return end
  P.segments = pictures.segments
  if pokes then
    env.P, env.t = P, t
    pokes()
  end
  if P.frames ~= before then
    before = P.frames
    checked = checked + 1
    if checked % 25 < 3 and P.stage_end == 0 then bad = sprites_bad() elseif checked % 25 == 3 then seen_bad = {} end
    if checked % 25 == 0 and P.stage_end == 0 then
      colours = colours_bad(P.stage)
    end
    out:write(string.format("%.2f frame=%d tick=%d slow=%d lines=%d stage=%d seg=%d frac=%d pos=%d speed=%d gear=%d dist=%d x=%d smash=%d caught=%d clock=%02X state=%d score=%s crash=%d off=%d end=%d drop=%d bad=%d colours=%d heli=%d in=%02X sprites=%d sent=%d %s\n",
      t, P.frames, P.ticks, P.slow, P.lines, P.stage, P.segments, P.road_frac, P.road_pos // 32, P.speed, P.gear,
      P.target_dist, P.target_x, P.smashes, P.caught, P.clock_left, P.clock_state, P.score, P.crashed, P.off_road,
      P.stage_end, P.dropped, bad, colours, P.helicopter, inputs, gview_byte("_sprite_n"), gview_byte("things_c__send_n"), chq_drive or ""))
  end
  if mode == "none" then return end
  if mode == "input" then return input_check(t) end
  if mode == "idle" then hold("gas", false) return end
  local turn, slow, d = drive(P)
  hold("gas", not slow)
  hold("right", turn > 12)
  hold("left", turn < -12)
  -- a turbo for each clear stretch, and for the last way to the target
  local clear = (mode ~= "hit" or P.sighted == 1) and not slow and math.abs(d) < 25 and P.speed > 250 and P.turbos > 0 and P.turbo_time == 0 and P.crashed == 0
  turbo_down = clear and (P.target_dist > 12 or mode == "hit") and not turbo_down
  hold("turbo", turbo_down)
  local up = (P.speed >= 200) ~= (P.gear == 1) or P.clock_state == 3  -- and to continue
  gear_down = up and not gear_down
  hold("gear", gear_down)
end)
