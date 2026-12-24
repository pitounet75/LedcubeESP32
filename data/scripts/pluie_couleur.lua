-- Pluie de gouttes colorées ; un beat fait tomber une averse.
params = {
  densite = {type = "float", min = 0, max = 1, default = 0.3},
  trainee = {type = "int", min = 0, max = 200, default = 60},
}

local gouttes = {}

function frame(t, dt)
  cube.fade(255 - P.trainee)
  local n = P.densite * 2
  if audio.beat then n = n + 15 end
  while n > 0 do
    if #gouttes < 250 and (n >= 1 or math.random() < n) then
      gouttes[#gouttes + 1] = {x = math.random(0, 9), y = math.random(0, 9), z = 9.9, h = math.random()}
    end
    n = n - 1
  end
  local i = 1
  while i <= #gouttes do
    local g = gouttes[i]
    g.z = g.z - dt * 8
    if g.z < 0 then
      table.remove(gouttes, i)
    else
      cube.set(g.x, g.y, g.z, hsv(g.h, 0.8, 1))
      i = i + 1
    end
  end
end
