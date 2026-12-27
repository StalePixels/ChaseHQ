-- Drives the front's test program (front.c here). When it waits in run_wait, the
-- script writes which screen to run, holds keys at given times, and writes a
-- line for each fiftieth to front.txt.
--   FRONT_RUN    1 title, 2 briefing, 3 game over, 4 ending; several, as "3 1",
--                run one after the other
--   FRONT_ARG    the stage, or 0 to leave it
--   FRONT_KEYS   "3.0:ENTER 4.5:N:0.3": seconds from the start of the screen,
--                the key, and how long it is held (0.1 when left out)
--   FRONT_SNAPS  "1 2.5": seconds at which to save the screen
--   FRONT_FILM   "1-2.5": saves every frame between two times as film-T.png
--   FRONT_DUMPS  the same, to save all RAM as ram-TTT.TT.bin, from page 0
--   FRONT_WATCH  names of variables to write, from the link map CHQ_MAP, as
--                name, name+offset, or either with /2 for two bytes
--   FRONT_POKES  "score=11:22:33:44": bytes to write before the screen starts
local pinesy = ...
local machine = manager.machine
local ports = machine.ioport.ports
local mem = machine.devices[":maincpu"].spaces["program"]
local out = io.open("front.txt", "w")

local addr = {}
for l in io.lines(os.getenv("CHQ_MAP")) do
  local n, a = l:match("^_([%w_]+)%s*= %$(%x+) ; addr, public")
  if not n then n, a = l:match("^%w+_c__([%w_]+)%s*= %$(%x+) ; addr, local") end
  if n and not addr[n] then addr[n] = tonumber(a, 16) end
end

local ROWS = { { "CAPS", "Z", "X", "C", "V" }, { "A", "S", "D", "F", "G" }, { "Q", "W", "E", "R", "T" },
  { "1", "2", "3", "4", "5" }, { "0", "9", "8", "7", "6" }, { "P", "O", "I", "U", "Y" },
  { "ENTER", "L", "K", "J", "H" }, { "SPACE", "SYM", "M", "N", "B" } }
local function key(name)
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

local keys, snaps = {}, {}
for w in (os.getenv("FRONT_KEYS") or ""):gmatch("%S+") do
  local t, k, d = w:match("^([%d.]+):(%w+):?([%d.]*)$")
  keys[#keys + 1] = { at = tonumber(t), field = key(k), till = tonumber(t) + (tonumber(d) or 0.1) }
end
for w in (os.getenv("FRONT_SNAPS") or ""):gmatch("%S+") do snaps[#snaps + 1] = tonumber(w) end
local dumps = {}
for w in (os.getenv("FRONT_DUMPS") or ""):gmatch("%S+") do dumps[#dumps + 1] = tonumber(w) end
local film_from, film_to = (os.getenv("FRONT_FILM") or "9999-0"):match("([%d.]+)-([%d.]+)")
film_from, film_to = tonumber(film_from), tonumber(film_to)
local watch = {}
for w in (os.getenv("FRONT_WATCH") or ""):gmatch("%S+") do
  local n, o, k = w:match("^([%w_]+)%+?(%d*)/?(%d*)$")
  watch[#watch + 1] = { w, (addr[n] or error("no variable " .. n)) + (tonumber(o) or 0), tonumber(k) or 1 }
end

local ready = false
local runs = {}
for w in os.getenv("FRONT_RUN"):gmatch("%d") do runs[#runs + 1] = tonumber(w) end
local base, start = addr.front_test, nil
-- the first instruction of run_wait: the program is ready
front_ready = machine.devices[":maincpu"].spaces["opcodes"]:install_read_tap(addr.run_wait, addr.run_wait, "front_ready",
  function() ready = true end)
local begun = 0
front_notifier = emu.add_machine_frame_notifier(function()
  local t = machine.time:as_double()
  if not start then
    if t < 8 then return end
    if not ready then return end
    front_ready:remove()
    start = t
    for n, bytes in (os.getenv("FRONT_POKES") or ""):gmatch("([%w_]+)=([%x:]+)") do
      local i = 0
      for b in bytes:gmatch("%x+") do mem:write_u8(addr[n] + i, tonumber(b, 16)) i = i + 1 end
    end
    mem:write_u8(base + 1, tonumber(os.getenv("FRONT_ARG") or "0"))
  end
  if runs[begun + 1] and mem:read_u8(base + 2) == begun then
    begun = begun + 1
    mem:write_u8(base, runs[begun])
  end
  t = t - start
  for _, k in ipairs(keys) do
    if not k.down and t >= k.at then k.down = true k.field:set_value(1) end
    if k.down and not k.up and t >= k.till then k.up = true k.field:clear_value() end
  end
  if snaps[1] and t >= snaps[1] then
    machine.screens[":screen"]:snapshot(string.format("front-%06.2f.png", snaps[1]))
    table.remove(snaps, 1)
  end
  out:write(string.format("%.2f runs=%d", t, mem:read_u8(base + 2)))
  for _, w in ipairs(watch) do
    out:write(string.format(" %s=%d", w[1], w[3] == 2 and mem:read_u16(w[2]) or mem:read_u8(w[2])))
  end
  if t >= film_from and t < film_to then
    machine.screens[":screen"]:snapshot(string.format("film-%07.2f.png", t))
  end
  if dumps[1] and t >= dumps[1] then
    local f = io.open(string.format("ram-%06.2f.bin", dumps[1]), "wb")
    f:write(pinesy.ram_read(0x40000, 224 * 0x2000))
    f:close()
    table.remove(dumps, 1)
  end
  out:write("\n")
end)
