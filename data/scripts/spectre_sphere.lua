-- Sphères concentriques : les graves au centre, les aigus à l'extérieur.
params = {
  gain = {type = "float", min = 0.5, max = 4, default = 1.5},
  couleur = {type = "color", default = 0x30A0FF},
}

function voxel(x, y, z, t)
  local d = math.sqrt((x - 4.5)^2 + (y - 4.5)^2 + (z - 4.5)^2)   -- 0 .. 7.8
  local band = math.min(16, math.floor(d / 7.8 * 16) + 1)
  local v = math.min(1, audio.bands[band] * P.gain)
  local c = P.couleur
  local r = (c >> 16) & 255
  local g = (c >> 8) & 255
  local b = c & 255
  local k = v * v
  return r * k, g * k, b * k
end
