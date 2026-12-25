# Cube LED 10×10×10 — firmware ESP32

Firmware ESP-IDF (C++, sans Arduino) pour le cube de 1000 WS2812B piloté par un ESP32-WROOM :
8 sorties en parallèle par DMA, animations C++ / Lua / frames enregistrées, réaction au son (INMP441)
et au mouvement (MPU6050), interface web et mise à jour OTA.

- Conception : [docs/superpowers/specs/2026-12-23-ledcube-firmware-design.md](docs/superpowers/specs/2026-12-23-ledcube-firmware-design.md)
- Plan d'implémentation : [docs/superpowers/plans/2026-12-23-ledcube-firmware.md](docs/superpowers/plans/2026-12-23-ledcube-firmware.md)

## Câblage (par défaut, modifiable dans la config)

| Fonction | GPIO |
|---|---|
| Données LED sorties 0 à 3 (une par carte, A+B chaînées) | 16, 17, 18, 19 |
| Sorties 4 à 7 (seulement en mode 8 sections) | 23, 25, 26, 27 |
| WR et DC du bus I2S (internes, **ne rien brancher**) | 4, 13 |
| INMP441 SCK / WS / SD (L/R du micro à GND) | 32 / 33 / 35 |
| MPU6050 SDA / SCL | 21 / 22 |
| LED d'état (clignote lentement = point d'accès, fixe = connecté) | 2 |
| Bouton BOOT : appui 5 s = point d'accès | 0 |

Chaque carte colonne a un connecteur 4 broches : 1 = données A, 2 = GND, 3 = données B, 4 = GND.

**Câblage par défaut : A et B chaînées (R2 soudée, R1 retirée).** La section B (brins 13-25) suit la
section A (brins 1-12) : chaque carte est une seule chaîne de 250 LEDs pilotée par la broche 1 du
connecteur ; la broche 3 reste libre.

| Carte (vue de face) | Broche 1 → ESP32 | Broches 2 et 4 |
|---|---|---|
| arrière gauche | GPIO 16 (sortie 0) | GND |
| arrière droite | GPIO 17 (sortie 1) | GND |
| avant gauche | GPIO 18 (sortie 2) | GND |
| avant droite | GPIO 19 (sortie 3) | GND |

> Ne jamais avoir R1 **et** R2 soudées sur une même carte : l'entrée du brin 13 serait pilotée à la fois
> par le 74HCT14 et par la dernière LED du brin 12.

Mode 8 sections (R1 soudée, R2 absente) : décochez « A+B chaînées » pour chaque carte dans l'onglet
**Mapping** et attribuez les sorties A/B (par exemple 0/1, 2/3, 4/5, 6/7). Dans tous les cas, si le câblage
réel diffère, on le corrige dans l'onglet Mapping, sans recompiler.

Repère logique utilisé partout : `x` 0→9 de gauche à droite (vu de face), `y` 0→9 de l'avant vers
l'arrière, `z` 0→9 de bas en haut.

## Compiler et flasher

Prérequis : VS Code + PlatformIO (déjà installé sur ce PC).

```sh
pio run -e esp32                    # compile (ESP-IDF 6.1, téléchargé au premier build)
pio run -e esp32 -t upload          # premier flash par USB
pio device monitor                  # journal série (115200)
pio test -e native                  # tests de la logique sur PC (nécessite gcc)
python -m pytest tools/tests -q     # tests de l'outil Python
```

> Sur ce PC, le disque C: étant plein, les compilations ont été faites avec le cache PlatformIO
> sur H: (`PLATFORMIO_CORE_DIR=H:\PlatformIO-core`, `TMP`/`TEMP` sur `H:\PlatformIO-core\tmp`).
> Les tests sur PC utilisent le gcc WinLibs installé via winget (à ajouter au `PATH` si besoin :
> `%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_...\mingw64\bin`).

## Premier démarrage

1. Sans WiFi configuré, le cube ouvre un point d'accès **LedCube-XXXX** (ouvert). Connectez-vous :
   la page s'ouvre toute seule (portail captif), sinon allez sur http://192.168.4.1.
2. Onglet **Réglages** → WiFi : saisissez votre réseau ; le cube redémarre et s'y connecte.
3. Ensuite : http://ledcube.local (ou l'adresse IP affichée dans le journal série).

En cas d'échec de connexion pendant 15 s, ou en maintenant BOOT 5 s, le point d'accès revient.

## Procédure de validation sur le cube

Le firmware a été testé sur PC (logique) et compilé, mais pas encore sur le vrai cube. À faire dans
l'ordre, avec une luminosité basse (64 par défaut) :

1. **Premières LEDs.** Onglet Mapping → « Couleurs par sortie ». Chaque section doit être d'une seule
   couleur (0 rouge, 1 vert, 2 bleu, 3 jaune ; en mode 8 sections aussi 4 cyan, 5 magenta, 6 blanc,
   7 orange), sans scintillement.
   - Couleurs mélangées ou fausses sur toutes les sorties : Réglages → cocher « Inverser les octets par
     paires », enregistrer, redémarrer.
   - Rouge et vert inversés : Réglages → ordre des couleurs `RGB`.
   - Notez quelle couleur apparaît sur quelle carte/section : cela donne l'affectation des câbles.
2. **Mapping.** Corrigez dans l'onglet Mapping les sorties A/B et le quadrant de chaque carte, puis
   « Origine et axes » : le voxel blanc doit être **en bas, devant, à gauche**, la ligne rouge vers la
   droite, la verte vers l'arrière, la bleue vers le haut. Sinon ajustez rotation, miroir, inversions.
   Le **balayage brut** allume une seule LED d'une sortie (index 0 à 249) pour suivre un brin.
3. **WiFi et OTA.** `python tools/cubeframes.py ota --host ledcube.local .pio/build/esp32/firmware.bin`
   → le cube redémarre sur le nouveau firmware. Un faux fichier doit être refusé sans que le cube s'arrête.
4. **Son.** Lancez `spectrum` puis `beat_sphere` avec de la musique : les barres suivent les graves/aigus,
   la sphère pulse sur le temps. Onglet Capteurs pour le gain et la sensibilité. Micro débranché : le cube
   continue de tourner.
5. **Mouvement.** Lancez `sand` et inclinez le cube : le sable coule vers le bas réel. Sinon, corrigez
   l'orientation du capteur (`axisMap`, ex. `-y+x+z`) dans l'onglet Capteurs. Secouez : animation suivante.
6. **Lua.** Envoyez les scripts de `data/scripts/` (`python tools/cubeframes.py upload --host ledcube.local data/scripts/*.lua`),
   relevez les fps affichés (objectif ≥ 30), puis exécutez `function frame() while true do end end` dans
   l'éditeur : le cube passe sur `plasma` et l'erreur s'affiche.
7. **Endurance.** 30 min de playlist avec musique, interface ouverte avec l'aperçu 3D : pas de scintillement,
   courant affiché ≤ plafond, le compteur « Démarrages » (onglet Système) ne bouge pas.

Si l'I2S parallèle ne fonctionne pas du tout à l'étape 1, signalez-le : le plan prévoit un repli sur le
périphérique RMT (non implémenté pour l'instant).

## Consommation

Le firmware estime le courant à chaque frame (1 mA par LED au repos + 20 mA par canal à 255) et réduit
toute l'image pour rester sous le plafond : **30 A par défaut**, réglable de 1 à 60 A (onglet Réglages).
La luminosité globale (0-255) s'applique avant.

## Micro et bruit de fond

L'analyse audio apprend le bruit de fond de chaque bande (maximum sur 325 ms, plancher qui remonte en ~1 min)
et ne garde que ce qui le dépasse : le silence reste noir, avec ou sans gain automatique. Sur le montage
actuel, le micro capte un parasite électrique à chaque balise du point d'accès WiFi ; le point d'accès émet donc
une balise toutes les 307 ms au lieu de 102 ms. Une fois le cube connecté à la box, ce parasite devrait changer.

Diagnostic : envoyer « R » sur le port série fait enregistrer 5 s de son brut au cube, transmis à 921 600 bauds
en base64 (lignes `B64:` entre `REC BEGIN` et `REC END`), pour l'analyser sur PC en WAV.

## Animations

- **Intégrées** : `rainbow`, `plasma`, `rain`, `beat_sphere`, `spectrum`, `sand` (gravité), `fireworks`,
  `test` (mires).
- **Lua** : fichiers `.lua` dans `/fs/scripts`, envoyés par l'onglet Lua ou Fichiers, sans recompiler.
- **Frames** : fichiers `.cube` dans `/fs/frames`.
- **Playlist** : enchaînement automatique (ordre ou aléatoire), avec paramètres par élément.
- **Secousse** : rien / animation suivante / au hasard / flash (onglet Capteurs).

### Écrire une animation Lua

```lua
params = {
  vitesse = {type = "float", min = 0, max = 5, default = 1},
  couleur = {type = "color", default = 0xFF8000},
}

-- Soit par voxel (appelé pour les 1000 voxels à chaque frame) :
function voxel(x, y, z, t)
  local h = 4.5 + 3 * math.sin(x * 0.6 + t * P.vitesse)
  if math.abs(z - h) > 1 then return 0, 0, 0 end
  return hsv((x + y) / 20, 1, 1)
end

-- Soit dessin libre (garde l'image précédente, avec état entre frames) :
-- function frame(t, dt) cube.fade(40) cube.set(math.random(0,9), math.random(0,9), 9, 0, 80, 255) end
```

API : `cube.set/get/fill/clear/fade`, `cube.line`, `cube.box`, `cube.sphere(cx,cy,cz,r, r,g,b [,plein])`,
`cube.plane("x"|"y"|"z", pos, r,g,b)`, `hsv(h,s,v)` (0..1 → 0..255), `rgb(r,g,b)`, `noise(x,y,z)` (−1..1),
`audio.level`, `audio.bands[1..16]`, `audio.beat`, `imu.gx/gy/gz` (gravité unitaire, (0,0,−1) au repos),
`imu.shake`, `imu.temp`, `P.<nom>` (valeur des paramètres ; `choice` vaut 1..n), `setup()` optionnel.
Types de paramètres : `float`, `int`, `bool`, `color`, `choice` (`choices = {...}`).
Limites : 64 Ko de mémoire, 1 000 000 d'instructions par frame ; bibliothèques `math`, `string`, `table`
seulement (pas d'`io`, `os`, `load`, `require`). Un script en erreur est remplacé par `plasma` et
l'erreur s'affiche en haut de l'interface.

### Frames enregistrées (outil PC)

```sh
python tools/cubeframes.py demo vague.cube
python tools/cubeframes.py upload --host ledcube.local vague.cube
```

En Python :

```python
import sys; sys.path.insert(0, "tools")
import cubeframes as cf
frames = cf.from_function(lambda x, y, z, t: (x * 25, y * 25, z * 25), n_frames=60, frame_ms=50)
cf.write_cube("degrade.cube", frames, frame_ms=50, loop=True)
```

Format `.cube` : en-tête de 16 octets (`CUBE`, version 1, drapeau boucle, nombre de frames, durée d'une
frame en ms) puis 3000 octets RGB par frame dans l'ordre `x + 10·y + 100·z`.

## Interface web

Onglets Animations (avec aperçu 3D), Playlist, Lua, Fichiers, Capteurs, Mapping, Réglages, Système
(OTA, sauvegarde/restauration de la config, redémarrage). L'interface est embarquée dans le firmware ;
une version plus récente peut être poussée sans OTA : `python tools/cubeframes.py push-www`.

Pour travailler l'interface sans le cube : `python tools/mock_server.py` puis http://localhost:8080.

## API HTTP

`GET /api/info`, `/api/state`, `/api/status`, `/api/preview`, `/api/animations` ·
`GET|POST /api/config` (JSON complet ou partiel) · `POST /api/animation {id, params}` ·
`POST /api/params {nom: valeur}` · `GET|PUT|DELETE /api/files/{scripts|frames|www}/<nom>` ·
`POST /api/lua/run` (corps = script) · `POST /api/test {lane, index}` · `GET|POST /api/wifi` ·
`POST /api/ota` (corps = firmware.bin) · `POST /api/reboot` · websocket `/ws`.

## Organisation du code

- `lib/cubecore/` : logique pure, testée sur PC (mapping, pipeline couleur et limiteur, encodeur DMA,
  config JSON, moteur et animations, audio, mouvement, Lua, format `.cube`).
- `lib/lua/` : Lua 5.4.7 (lua.org), en flottants 32 bits.
- `src/` : matériel et réseau (pilote LED I2S, tâche de rendu, micro, IMU, WiFi, serveur web, OTA).
- `data/www/` : interface web ; `data/scripts/` : scripts Lua d'exemple ; `tools/` : outils PC.
