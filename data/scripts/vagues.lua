-- Vagues de couleur qui ondulent sur la hauteur du cube.
params = {
  vitesse = {type = "float", min = 0, max = 5, default = 1},
  amplitude = {type = "float", min = 0.5, max = 4, default = 2},
}

function voxel(x, y, z, t)
  local s = t * P.vitesse
  local h = 4.5 + P.amplitude * math.sin(x * 0.6 + s) * math.cos(y * 0.5 - s * 0.7)
  local d = math.abs(z - h)
  if d > 1.5 then return 0, 0, 0 end
  local r, g, b = hsv((x + y) / 20 + s * 0.05, 1, 1 - d / 1.5)
  return r, g, b
end
