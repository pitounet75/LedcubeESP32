# Firmware cube LED 10×10×10 — Plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** firmware ESP‑IDF pour ESP32‑WROOM qui pilote 1000 WS2812B sur 8 sorties, avec
animations C++/Lua/frames, réactivité son et mouvement, interface web et OTA.

**Architecture :** toute la logique pure (mapping, pipeline couleur, encodeur DMA, config,
animations, audio, mouvement, Lua, format `.cube`) vit dans `lib/cubecore` et `lib/lua`, sans
dépendance IDF, testée sur PC. `src/` ne contient que le code matériel et réseau : pilote I2S
parallèle, tâches FreeRTOS, capteurs, WiFi, HTTP et OTA. Les requêtes web ne touchent jamais le
moteur directement : elles passent par une file de commandes que la tâche de rendu consomme en
début de frame.

**Tech Stack :** PlatformIO, framework `espidf` (ESP‑IDF ≥ 5.3), C++17, ArduinoJson 7
(header‑only, sans Arduino), Lua 5.4.7 (sources vendorisées), Unity (tests natifs),
Python 3 + numpy (outil PC), HTML/JS natif (UI).

**Spec :** `docs/superpowers/specs/2026-12-23-ledcube-firmware-design.md`

## Global Constraints

- ESP32‑WROOM sans PSRAM, flash 4 Mo supposée. Pas d'Arduino. ESP‑IDF ≥ 5.3, C++17.
- 8 sorties : section A = 120 LEDs (brins 1→12), section B = 130 LEDs (brins 13→25).
- Repère logique : x 0→9 gauche→droite, y 0→9 avant→arrière, z 0→9 bas→haut.
  Index linéaire partout = `x + 10*y + 100*z`.
- Ordre couleur par défaut GRB. WS2812 : 3 tranches/bit à 2,4 MHz.
- Plafond courant : défaut 30 A, plage 1–60 A. fps cible : défaut 60, plage 10–120.
  Luminosité : défaut 64, plage 0–255 (valeur par défaut choisie par Claude).
- Brochage par défaut : LED 16, 17, 18, 19, 23, 25, 26, 27 ; WR 4 ; micro SCK 32 / WS 33 / SD 35 ;
  I2C SDA 21 / SCL 22 ; LED d'état 2 ; BOOT 0 (appui long 5 s = mode AP).
- Partitions : nvs, otadata, phy, ota_0 1,5 Mo, ota_1 1,5 Mo, LittleFS ~960 Ko.
- Tas Lua plafonné à 64 Ko ; garde de 1 000 000 instructions Lua par frame.
- Animation de repli : `plasma`.
- UI : textes en français, aucun CDN, fonctionne hors‑ligne.
- Le cube n'est visible que par l'utilisateur : chaque tâche matérielle se termine par un
  **point de contrôle** (procédure courte + ce qu'il faut observer), et on attend son retour.

## Review Focus

1. **Config de mapping incohérente envoyée par le web** (deux cartes sur la même sortie, rotation
   45°) → refusée avec message clair, l'ancien mapping reste actif. Tests : Task 2
   `test_rejects_output_collision`, Task 6 `test_bad_mapping_keeps_previous`.
2. **Plafond de courant inférieur à la consommation au repos** (ex. 0,5 A alors que 1000 LEDs
   consomment ~1 A éteintes) → frame noire, pas de NaN ni de valeur négative. Test : Task 3
   `test_limit_below_idle_gives_black`.
3. **Script Lua qui plante en cours d'animation, boucle à l'infini ou mange la mémoire** → le
   cube continue sur `plasma` et l'erreur s'affiche. Tests : Task 11 `test_infinite_loop_aborts`,
   `test_memory_bomb_errors`, Task 7 `test_render_error_falls_back`.
4. **Fichier `.cube` tronqué ou d'un autre format, ou FS plein pendant un upload** → erreur,
   aucun crash, fichiers existants intacts. Tests : Task 12 `test_truncated_rejected`,
   `test_bad_magic_rejected` ; Task 8 : `PUT` refuse avec 507 si `Content-Length` > espace libre.
5. **Micro ou IMU débranché** → valeurs neutres (gravité (0,0,−1), niveau 0, `present=false`),
   pas de boucle de reboot. Tests : Task 9 `test_silence_is_neutral`, Task 10
   `test_no_samples_is_neutral`.

---

## Structure des fichiers

```
platformio.ini            envs esp32 (espidf) et native (tests)
partitions.csv  sdkconfig.defaults  CMakeLists.txt  src/CMakeLists.txt
lib/cubecore/             logique pure, testée sur PC
  cube_types.h            Rgb, constantes, Frame
  mapping.h/.cpp          config cartes → table voxel→(sortie,index)
  pipeline.h/.cpp         luminosité, gamma, limiteur, rangement en lanes
  ws_encoder.h/.cpp       encodage parallèle 8 lignes → octets DMA
  config.h/.cpp           CubeConfig <-> JSON (ArduinoJson)
  animation.h             Animation, RenderCtx, ParamDef, AudioState, ImuState
  anim_manager.h/.cpp     registre, sélection, paramètres, repli, playlist, secousse
  anims/*.cpp             animations C++ intégrées
  audio_analyzer.h/.cpp   FFT, bandes, beat, AGC
  motion.h/.cpp           gravité, secousse, axisMap
  lua_anim.h/.cpp         animation Lua (bac à sable + API)
  cube_file.h/.cpp        format .cube + FramePlayer
lib/lua/                  Lua 5.4.7 (sans lua.c/luac.c)
src/                      code matériel et réseau (ESP32 seulement)
  main.cpp  led_driver.*  render_task.*  storage.*  audio_task.*  imu_mpu6050.*
  net/wifi.*  net/web.*  net/ota.*  www_embedded/ (UI gzip embarquée)
data/www/                 sources UI (index.html, app.js, preview.js, style.css)
tools/cubeframes.py  tools/mock_server.py  tools/tests/
test/test_*/              tests Unity natifs
```

---

### Task 1 : Squelette du projet et chaînes d'outils

**Files :**
- Create : `platformio.ini`, `partitions.csv`, `sdkconfig.defaults`, `CMakeLists.txt`,
  `src/CMakeLists.txt`, `src/main.cpp`, `lib/cubecore/cube_types.h`,
  `test/test_smoke/test_main.cpp`, `.gitignore`

**Interfaces :**
- Produces : `struct Rgb { uint8_t r, g, b; }` ; `constexpr int N = 10, NVOX = 1000,
  NLANES = 8, LANE_MAX_LEDS = 130;` ; `inline int vidx(int x,int y,int z)` → `x + 10*y + 100*z` ;
  `struct Frame { Rgb px[NVOX]; Rgb& at(int x,int y,int z); void clear(); void fade(uint8_t amount); }`
  (`fade(a)` multiplie chaque canal par `(255-a)/255`).

- [ ] **Step 1 :** `git init`. Le `.gitignore` contient `.pio/`, `sdkconfig.esp32`, `__pycache__/`.
- [ ] **Step 2 :** Avec l'accord de l'utilisateur, installer un gcc hôte pour les tests natifs :
  `winget install BrechtSanders.WinLibs.POSIX.UCRT`, puis vérifier que `gcc --version` répond.
- [ ] **Step 3 :** Prendre la dernière version de `platformio/espressif32` qui embarque
  ESP‑IDF ≥ 5.3 (`pio pkg show platformio/espressif32`) et l'épingler dans `platformio.ini`.
  `[env:esp32]` : `board = esp32dev`, `framework = espidf`,
  `board_build.partitions = partitions.csv`, `board_build.filesystem = littlefs`,
  `lib_deps = bblanchon/ArduinoJson@^7`, `build_unflags = -std=gnu++11`,
  `build_flags = -std=gnu++17`.
  `[env:native]` : `platform = native`, `test_framework = unity`, mêmes `lib_deps` et `build_flags`.
- [ ] **Step 4 :** Dans `sdkconfig.defaults` : `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`,
  `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y`, `CONFIG_PARTITION_TABLE_CUSTOM=y`,
  `CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192`, `CONFIG_HTTPD_WS_SUPPORT=y`, `CONFIG_FREERTOS_HZ=1000`.
  Composant LittleFS : `joltwallet/littlefs`, déclaré dans `src/idf_component.yml`.
- [ ] **Step 5 :** Écrire le test `test_smoke` : `vidx(9,9,9) == 999`, `vidx(1,2,3) == 321`,
  `Frame::fade(255)` donne du noir.
- [ ] **Step 6 :** `pio test -e native -f test_smoke` → PASS. `pio run -e esp32` → SUCCESS.
  `app_main` affiche dans le log `ledcube boot`, la taille de la flash et le tas libre.
- [ ] **Step 7 :** Commit `chore: squelette PlatformIO/ESP-IDF + tests natifs`.

### Task 2 : Mapping

**Files :** Create `lib/cubecore/mapping.h/.cpp`, Test `test/test_mapping/test_main.cpp`

**Interfaces :**
- Produces :
  ```cpp
  enum class Quadrant : uint8_t { RL, RR, FL, FR };          // arrière-gauche, arrière-droite, avant-gauche, avant-droite
  struct BoardCfg { Quadrant quad; uint16_t rotation; uint8_t outA, outB; bool mirror; };
  struct MappingCfg { BoardCfg boards[4]; bool strandStartsBottom = true;
                      bool flipX = false, flipY = false, flipZ = false; uint16_t rotateZ = 0; };
  struct VoxelAddr { uint8_t out; uint8_t idx; };
  MappingCfg defaultMapping();   // RL(0,1) RR(2,3) FL(4,5) FR(6,7), rotation 0, pas de miroir
  bool buildMap(const MappingCfg&, VoxelAddr out[NVOX], std::string& err);
  void laneLengths(const VoxelAddr map[NVOX], uint16_t lenLeds[NLANES]);
  ```

Règles (à implémenter telles quelles) :
- Logique → physique : appliquer flipX/Y/Z (`x → 9-x`…), puis `rotateZ` (90 = horaire vu de
  dessus : `x' = y, y' = 9 - x`, répété), puis le quadrant (RL : x0=0, y0=5 ; RR : 5,5 ; FL : 0,0 ;
  FR : 5,0), qx = x - x0, qy = y - y0.
- Quadrant → carte, rotation horaire vue de dessus (0 = connecteur à l'arrière) :
  0 : `lx=qx, ly=qy` ; 90 : `lx=4-qy, ly=qx` ; 180 : `lx=4-qx, ly=4-qy` ; 270 : `lx=qy, ly=4-qx`.
  Puis si `mirror` : `lx = 4 - lx`.
- Carte : `c = lx`, `r = 4 - ly` (r = 0 côté connecteur). Brin :
  `c=0 : 1+r`, `c=1 : 10-r`, `c=2 : 11+r`, `c=3 : 20-r`, `c=4 : 21+r`.
- Brin s ≤ 12 → sortie outA, base (s-1)*10 ; sinon outB, base (s-13)*10.
  k = z si s impair (monte), 9-z si pair ; inversé si `!strandStartsBottom`. idx = base + k.
- Erreurs : rotation ∉ {0,90,180,270}, sortie > 7, deux cartes sur le même quadrant, sortie
  utilisée deux fois. Après construction, vérifier que les 1000 adresses sont uniques.

- [ ] **Step 1 : Tests qui échouent.** Avec `defaultMapping()` :
  ```cpp
  test_default_corners:  map[vidx(0,9,0)] == {0,0};  map[vidx(0,9,9)] == {0,9};
                         map[vidx(0,8,0)] == {0,19}; map[vidx(2,7,0)] == {1,0};
                         map[vidx(2,8,5)] == {0,114}; map[vidx(4,5,9)] == {1,129};
                         map[vidx(5,4,0)] == {6,0}
  test_all_unique:       1000 couples (out,idx) distincts ; laneLengths == {120,130,120,130,120,130,120,130}
  test_rotation_90:      carte RL rot 90 → map[vidx(4,9,0)] == {0,0}
  test_strand_top_start: strandStartsBottom=false → map[vidx(0,9,0)] == {0,9}
  test_rejects_output_collision: boards[1].outA = 0 → false, err non vide
  test_rejects_bad_rotation:     rotation 45 → false
  ```
- [ ] **Step 2 :** `pio test -e native -f test_mapping` → FAIL (symboles absents).
- [ ] **Step 3 :** Implémenter selon les règles ci‑dessus.
- [ ] **Step 4 :** `pio test -e native -f test_mapping` → PASS.
- [ ] **Step 5 :** Commit `feat(mapping): table voxel -> sortie/index configurable`.

### Task 3 : Pipeline couleur et limiteur de courant

**Files :** Create `lib/cubecore/pipeline.h/.cpp`, Test `test/test_pipeline/test_main.cpp`

**Interfaces :**
- Consumes : `Frame`, `VoxelAddr`, `laneLengths` (Task 2).
- Produces :
  ```cpp
  enum class ColorOrder : uint8_t { GRB, RGB, BRG, RBG, GBR, BGR };
  struct PipelineCfg { uint8_t brightness = 64; float gamma = 2.2f; uint32_t maxmA = 30000; ColorOrder order = ColorOrder::GRB; };
  struct Lanes { uint8_t data[NLANES][LANE_MAX_LEDS * 3]; uint16_t lenBytes[NLANES]; };
  struct PipelineStats { uint32_t estimatedmA; float limitScale; };
  uint32_t estimateCurrentmA(const Rgb* px, int n);          // n*1 + Σ(r+g+b)*20/255
  float    applyPowerLimit(Rgb* px, int n, uint32_t maxmA);   // renvoie l'échelle appliquée (0..1)
  void     pipelineProcess(const Frame& in, const PipelineCfg&, const VoxelAddr map[NVOX], Lanes& out, PipelineStats& st);
  ```
  Ordre : luminosité → gamma (table 256 recalculée quand gamma change) → limiteur → rangement
  dans les lanes selon `order`.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_estimate_black: 1000 LEDs noires → 1000
  test_estimate_white: 1000 LEDs (255,255,255) → 61000
  test_limit_white_30A: blanc, maxmA 30000 → estimateCurrentmA(après) <= 30000 et >= 29000
  test_limit_below_idle_gives_black: maxmA 500 → toutes les LEDs (0,0,0), échelle 0, pas de NaN
  test_grb_order: voxel (0,9,0) = (10,20,30), luminosité 255, gamma 1.0 → lane0[0..2] == {20,10,30}
  test_lane_len: lenBytes == {360,390,360,390,360,390,360,390}
  ```
- [ ] **Step 2 :** `pio test -e native -f test_pipeline` → FAIL.
- [ ] **Step 3 :** Implémenter. Le limiteur ne réduit que la partie dynamique :
  `scale = clamp((maxmA - n) / (est - n), 0, 1)`.
- [ ] **Step 4 :** → PASS.
- [ ] **Step 5 :** Commit `feat(pipeline): luminosité, gamma, limiteur de courant`.

### Task 4 : Encodeur parallèle WS2812

**Files :** Create `lib/cubecore/ws_encoder.h/.cpp`, Test `test/test_encoder/test_main.cpp`

**Interfaces :**
- Consumes : `Lanes` (Task 3).
- Produces :
  ```cpp
  constexpr size_t WS_RESET_BYTES = 720;                                  // 300 µs à 2,4 MHz
  constexpr size_t WS_BUF_BYTES = LANE_MAX_LEDS * 3 * 8 * 3 + WS_RESET_BYTES; // 10080
  size_t wsEncodeParallel(const Lanes& lanes, uint8_t* out, size_t cap, bool swapPairs);
  ```
  Pour chaque octet i (jusqu'au plus long lenBytes) et chaque bit, MSB d'abord, 3 octets :
  `[masque des lanes avec lenBytes > i, bits des lanes, 0x00]`, le bit n correspondant à la lane n.
  Puis WS_RESET_BYTES zéros. `swapPairs` échange out[2k] et out[2k+1] (particularité possible de
  l'I2S ESP32 en 8 bits). Renvoie la longueur écrite, 0 si `cap` est trop petit.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_single_bit: lane0 = {0x80}, len 3 ; autres len 0 → out[0..5] == {0x01,0x01,0x00, 0x01,0x00,0x00}
  test_mask_short_lane: lane0 len 3, lane1 len 6 → triplet de l'octet 4 : masque == 0x02
  test_total_len: lanes par défaut (120/130) → retour == 390*24 + 720
  test_swap_pairs: swapPairs=true → out[0]==ancien out[1]
  test_cap_too_small: cap 100 → 0
  ```
- [ ] **Step 2 :** → FAIL. **Step 3 :** implémenter. **Step 4 :** → PASS.
- [ ] **Step 5 :** Commit `feat(encoder): encodage parallèle 8 lignes pour DMA`.

### Task 5 : Pilote LED I2S parallèle + premier allumage (POINT DE CONTRÔLE 1)

**Files :** Create `src/led_driver.h/.cpp`, Modify `src/main.cpp`

**Interfaces :**
- Consumes : `wsEncodeParallel`, `WS_BUF_BYTES` (Task 4).
- Produces :
  ```cpp
  class LedDriver { public:
    bool begin(const int dataPins[NLANES], int wrPin, bool swapPairs);
    bool show(const Lanes& lanes);   // encode dans le tampon libre puis lance le DMA ; attend la fin du précédent
    void waitDone(); };
  ```

- [ ] **Step 1 :** Implémenter avec `esp_lcd` en bus i80 (I2S0) : bus 8 bits, `pclk_hz = 2400000`,
  `dc_gpio_num` sur une broche libre ou −1 si la version d'IDF l'accepte, `cs_gpio_num = -1`,
  `max_transfer_bytes = WS_BUF_BYTES`, 2 tampons DMA (`heap_caps_malloc(MALLOC_CAP_DMA)`),
  envoi par `esp_lcd_panel_io_tx_color(io, -1, buf, len)`, fin signalée par le callback
  `on_color_trans_done` vers un sémaphore.
- [ ] **Step 2 :** `main.cpp` temporaire : mapping par défaut, chaque sortie dans sa couleur
  (0 rouge, 1 vert, 2 bleu, 3 jaune, 4 cyan, 5 magenta, 6 blanc, 7 orange), luminosité 16, à 30 fps.
- [ ] **Step 3 :** `pio run -e esp32` → SUCCESS.
- [ ] **Step 4 — POINT DE CONTRÔLE 1 (utilisateur) :** `pio run -e esp32 -t upload` puis
  `pio device monitor`. À observer : chaque section entière dans une seule couleur, sans
  scintillement. Noter quelle couleur sort où (ça donne l'affectation câble → GPIO).
  Si les couleurs sont fausses ou mélangées par paires : passer `swapPairs` à l'inverse.
  Si rien ne marche : repli sur RMT (`led_strip`, 8 canaux) dans le même `LedDriver`.
- [ ] **Step 5 :** Commit `feat(led): pilote I2S parallèle DMA`.

### Task 6 : Configuration et stockage

**Files :** Create `lib/cubecore/config.h/.cpp`, `src/storage.h/.cpp`,
Test `test/test_config/test_main.cpp`

**Interfaces :**
- Consumes : `MappingCfg`, `defaultMapping`, `buildMap` (Task 2), `PipelineCfg`, `ColorOrder` (Task 3).
- Produces :
  ```cpp
  struct PinCfg { int led[NLANES]; int wr, micSck, micWs, micSd, sda, scl; };
  struct AudioCfg { float gain = 1.0f; bool agc = true; float beatSensitivity = 1.5f; float smoothing = 0.6f; };
  enum class ShakeAction : uint8_t { None, Next, Random, Burst };
  struct ImuCfg { std::string axisMap = "+x+y+z"; float shakeThreshold = 1.5f; ShakeAction shakeAction = ShakeAction::Next; };
  struct PlaylistItem { std::string id; uint32_t seconds; std::map<std::string,double> params; };
  struct PlaylistCfg { bool enabled = false; bool shuffle = false; std::vector<PlaylistItem> items; };
  struct CubeConfig { MappingCfg mapping; PinCfg pins; PipelineCfg led; uint16_t fps = 60;
                      AudioCfg audio; ImuCfg imu; std::string startup = "plasma";
                      PlaylistCfg playlist; std::string hostname = "ledcube"; };
  CubeConfig defaultConfig();
  bool configFromJson(const std::string& json, CubeConfig& inout, std::string& err); // inout inchangé si false
  std::string configToJson(const CubeConfig&);
  // storage (ESP32) :
  bool storageMount();  bool readFile(const char* path, std::string& out);
  bool writeFileAtomic(const char* path, const std::string& data);   // écrit .tmp puis renomme
  size_t fsFree();
  ```
  Schéma JSON : `mapping{boards[{quad,rot,outA,outB,mirror}],strandStartsBottom,flipX,flipY,flipZ,rotateZ}`,
  `pins{led[8],wr,micSck,micWs,micSd,sda,scl}`,
  `led{brightness,maxCurrentA,fps,colorOrder,gamma}`, `audio{gain,agc,beatSensitivity,smoothing}`,
  `imu{axisMap,shakeThreshold,shakeAction}`, `startup`, `playlist{enabled,shuffle,items[{id,seconds,params}]}`,
  `hostname`. Bornage silencieux : brightness 0–255, maxCurrentA 1–60, fps 10–120, gamma 1–3,
  beatSensitivity 1–3, shakeThreshold 0,5–4. Clés inconnues ignorées. Un mapping que `buildMap`
  refuse rend tout le JSON invalide.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_roundtrip: configFromJson(configToJson(defaultConfig())) → true, champs égaux
  test_clamp_current: {"led":{"maxCurrentA":500}} → led.maxmA == 60000
  test_corrupt_json_keeps_input: "{oops" → false, err non vide, config inchangée
  test_bad_mapping_keeps_previous: deux cartes outA=0 → false, mapping inchangé
  test_partial_json: {"led":{"brightness":10}} → brightness 10, le reste aux valeurs d'avant
  ```
- [ ] **Step 2 :** → FAIL. **Step 3 :** implémenter. **Step 4 :** → PASS.
- [ ] **Step 5 :** `storage.cpp` : LittleFS monté sur `/fs` (partition `littlefs`, formatage si le
  montage échoue), dossiers `/fs/scripts`, `/fs/frames`, `/fs/www`. Au boot,
  `/fs/config.json` est lu, sinon `defaultConfig()`. `pio run -e esp32` → SUCCESS.
- [ ] **Step 6 :** Commit `feat(config): configuration JSON + stockage LittleFS`.

### Task 7 : Moteur d'animation, animations C++, tâche de rendu (POINT DE CONTRÔLE 2)

**Files :**
- Create : `lib/cubecore/animation.h`, `lib/cubecore/anim_manager.h/.cpp`,
  `lib/cubecore/anims/{rainbow,plasma,rain,beat_sphere,spectrum,sand,fireworks,test_pattern}.cpp`,
  `lib/cubecore/anims/builtin.h`, `src/render_task.h/.cpp`
- Test : `test/test_anims/test_main.cpp`

**Interfaces :**
- Consumes : `Frame`, `pipelineProcess`, `LedDriver`, `CubeConfig`, `buildMap`.
- Produces :
  ```cpp
  enum class ParamType : uint8_t { Float, Int, Bool, Color, Choice };
  struct ParamDef { std::string name; ParamType type; double min, max, def; std::vector<std::string> choices; };
  using ParamValues = std::map<std::string, double>;      // Color = 0xRRGGBB, Choice = index
  struct AudioState { float level = 0; float bands[16] = {}; bool beat = false; uint32_t beatCount = 0; bool present = false; };
  struct ImuState { float gx = 0, gy = 0, gz = -1; bool shake = false; uint32_t shakeCount = 0; float tempC = 0; bool present = false; };
  struct RenderCtx { float t, dt; Frame& frame; const AudioState& audio; const ImuState& imu; const ParamValues& params; };
  class Animation { public: virtual ~Animation() = default;
    virtual std::vector<ParamDef> params() const { return {}; }
    virtual bool begin(std::string& err) { return true; }
    virtual bool render(RenderCtx& ctx, std::string& err) = 0; };   // false = erreur → repli
  enum class AnimKind : uint8_t { Native, Lua, Frames };
  struct AnimInfo { std::string id; AnimKind kind; };
  using AnimFactory = std::function<std::unique_ptr<Animation>()>;
  class AnimManager { public:
    void add(const std::string& id, AnimKind, AnimFactory);   void remove(const std::string& id);
    std::vector<AnimInfo> list() const;
    bool select(const std::string& id, std::string& err);  const std::string& current() const;
    std::vector<ParamDef> currentParams() const;  void setParam(const std::string&, double);
    void setPlaylist(const PlaylistCfg&);  void onShake(ShakeAction);
    void renderFrame(Frame&, float dt, const AudioState&, const ImuState&);
    const std::string& lastError() const; };
  void registerBuiltins(AnimManager&, const VoxelAddr* map);   // ids : rainbow plasma rain beat_sphere spectrum sand fireworks test
  ```
  `renderFrame` : si `render` renvoie false (ou si `begin` échoue), garder l'erreur dans
  `lastError` et passer à `plasma`. Playlist : enchaîne les items au bout de `seconds`
  (ordre ou aléatoire), et chaque item applique ses `params`. `onShake` : Next = item ou animation
  suivante, Random = au hasard, Burst = flash blanc de 300 ms puis retour à l'animation.
  `test` : paramètre `mode` (Choice : `lanes`, `planes`, `origin`). `lanes` colore chaque voxel
  selon sa sortie (mêmes couleurs que Task 5). `planes` fait défiler un plan X rouge, puis Y vert,
  puis Z bleu. `origin` allume le voxel (0,0,0) en blanc et les axes x rouge, y vert, z bleu.
  `sand` : 150 grains qui tombent selon (gx,gy,gz) et s'empilent.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_all_builtins_render: chaque id rend 300 frames (dt 1/60) avec une erreur vide ; au moins une frame non noire
  test_render_error_falls_back: animation factice dont render renvoie false → current()=="plasma", lastError non vide
  test_playlist_advances: items {a:1 s, b:1 s}, 70 frames à 1/60 → current()=="b"
  test_shake_next: liste [plasma, rain], onShake(Next) → "rain"
  test_sand_settles: gravité (0,0,-1), 600 frames → 150 voxels allumés, tous avec z <= 1
  test_origin_mode: mode origin → frame.at(0,0,0) == {255,255,255}
  ```
- [ ] **Step 2 :** → FAIL. **Step 3 :** implémenter. **Step 4 :** → PASS.
- [ ] **Step 5 :** `render_task.cpp`, épinglé sur le cœur 1, priorité 10, cadencé à `cfg.fps`.
  Il consomme d'abord une `QueueHandle_t` de `RenderCmd` :
  `struct RenderCmd { enum Type { Select, SetParam, SetConfig, RawTest, Preview } type; std::string a; double v; int lane, index; };`
  (`std::string` dans une file FreeRTOS : passer un pointeur alloué, libéré par la tâche).
  `RawTest` court‑circuite le mapping : une seule LED blanche, la n° `index` de la sortie
  `lane`, avec `lane = -1` pour arrêter. La tâche publie ensuite un instantané sous mutex :
  `RenderSnapshot { std::string anim; float fps; uint32_t mA; std::string luaError; Frame preview; }`.
- [ ] **Step 6 :** `main.cpp` démarre stockage → config → mapping → pilote → rendu avec
  `cfg.startup`. `pio run -e esp32` → SUCCESS.
- [ ] **Step 7 — POINT DE CONTRÔLE 2 (utilisateur) :** startup temporairement sur `test`, mode
  `origin`. À observer : le coin blanc en bas, devant, à gauche, la ligne rouge vers la droite,
  la verte vers l'arrière, la bleue vers le haut. Si c'est faux, ajuster le mapping dans
  `config.json` (avant le web : par un fichier par défaut recompilé) jusqu'à ce que ce soit juste.
  Puis vérifier `plasma` à l'œil.
- [ ] **Step 8 :** Commit `feat(engine): moteur d'animation, animations intégrées, tâche de rendu`.

### Task 8 : WiFi, serveur web, API, OTA (POINT DE CONTRÔLE 3)

**Files :** Create `src/net/wifi.h/.cpp`, `src/net/web.h/.cpp`, `src/net/ota.h/.cpp`,
`src/www_embedded/index.html` (page minimale : WiFi, OTA, envoi de fichiers), Modify `src/main.cpp`

**Interfaces :**
- Consumes : file `RenderCmd`, `RenderSnapshot`, `configFromJson`/`configToJson`,
  `writeFileAtomic`, `fsFree`, `AnimManager::list` (via l'instantané).
- Produces (API HTTP, utilisée par l'UI et l'outil PC) :
  - `GET /api/info` → `{version, flashSize, freeHeap, fsTotal, fsUsed, imu, mic, bootCount, resetReason}`
    (`bootCount` = compteur en NVS incrémenté à chaque démarrage)
  - `GET /api/state` → `{anim, fps, currentmA, brightness, playlist}`
  - `GET|POST /api/config` (POST = JSON complet ou partiel ; 400 `{error}` si invalide)
  - `GET /api/animations` → `[{id, kind, params:[{name,type,min,max,def,choices}]}]`
  - `POST /api/animation {id, params}` ; `POST /api/params {nom: valeur}`
  - `GET|PUT|DELETE /api/files/{scripts|frames|www}/<nom>` ; `GET /api/files/<dir>` → liste ;
    PUT : 507 si `Content-Length` > `fsFree()` − 16 Ko ; noms limités à `[A-Za-z0-9_.-]{1,32}`
  - `POST /api/lua/run` (corps = script, exécuté sans être enregistré) → `{ok, error}`
  - `POST /api/test {lane, index}` (lane −1 = arrêt)
  - `POST /api/wifi {ssid, pass}` ; `POST /api/ota` (octet‑stream) ; `POST /api/reboot`
  - `WS /ws` : toutes les 200 ms, JSON `{fps, mA, level, bands[16], beat, g:[x,y,z], shake, temp, luaError}` ;
    si le client envoie `{"preview":true}`, frames binaires de 3000 octets (index `vidx`) à 15 fps.
  - Statique : `/fs/www/<fichier>` (avec `.gz` si présent), sinon page embarquée.

- [ ] **Step 1 :** `wifi.cpp` : mode station avec identifiants en NVS. Après 15 s d'échec, ou sur
  appui long de BOOT, ou sans identifiants : point d'accès `LedCube-XXXX` (4 derniers hexa de la
  MAC), ouvert, en 192.168.4.1, avec un DNS captif qui répond 192.168.4.1 à tout. mDNS
  `<hostname>.local`. LED d'état : clignote = AP, fixe = connecté.
- [ ] **Step 2 :** `web.cpp` : `esp_http_server` avec `uri_match_fn = httpd_uri_match_wildcard`
  et `max_uri_handlers = 24`. Les handlers ne font que poster des `RenderCmd` ou lire
  l'instantané. Les uploads s'écrivent par blocs de 4 Ko dans `.tmp`, puis renommage.
- [ ] **Step 3 :** `ota.cpp` : `esp_ota_begin/write/end` par blocs. Une image invalide donne
  400 `{error}` et ne change rien. Après succès : 200, puis redémarrage 1 s plus tard. Au boot,
  si l'image est `PENDING_VERIFY`, `esp_ota_mark_app_valid_cancel_rollback()` après 30 s de
  rendu et de WiFi OK.
- [ ] **Step 4 :** `pio run -e esp32` → SUCCESS.
- [ ] **Step 5 — POINT DE CONTRÔLE 3 (utilisateur) :** se connecter au WiFi `LedCube-XXXX`, saisir
  le WiFi de la maison dans la page, ouvrir `http://ledcube.local/api/state`. OTA :
  `curl --data-binary @.pio/build/esp32/firmware.bin http://ledcube.local/api/ota` → le cube
  redémarre sur le nouveau firmware. Puis envoyer un faux fichier sur `/api/ota` → erreur, et le
  cube continue de tourner.
- [ ] **Step 6 :** Commit `feat(net): WiFi/AP, API REST, websocket, OTA avec rollback`.

### Task 9 : Audio (POINT DE CONTRÔLE 4)

**Files :** Create `lib/cubecore/audio_analyzer.h/.cpp`, `src/audio_task.h/.cpp`,
Test `test/test_audio/test_main.cpp`

**Interfaces :**
- Consumes : `AudioState`, `AudioCfg`.
- Produces :
  ```cpp
  constexpr int AUDIO_RATE = 22050, FFT_N = 1024, HOP = 512;
  class AudioAnalyzer { public:
    void configure(const AudioCfg&);
    void push(const int16_t* samples, int n);   // lance une analyse à chaque HOP accumulés
    AudioState state() const; };
  ```
  FFT radix‑2 maison (fenêtre de Hann), 16 bandes log entre 50 Hz et 10 kHz
  (bord i = 50·200^(i/16)), au moins un bin par bande. Niveau = RMS normalisé 0..1, lissé par
  `smoothing`. Beat : énergie des bandes 0 à 2 > `beatSensitivity` × moyenne glissante sur 1 s,
  avec 150 ms de réfractaire. L'AGC ramène le pic glissant vers 0,8.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_sine_1k_band: sinus 1 kHz → la bande qui contient 1 kHz est la plus forte
  test_silence_is_neutral: zéros pendant 2 s → level < 0.01, beat jamais vrai
  test_beat_bursts: rafales de 60 Hz de 50 ms toutes les 500 ms pendant 4 s → beatCount entre 7 et 9
  ```
- [ ] **Step 2 :** → FAIL. **Step 3 :** implémenter. **Step 4 :** → PASS.
- [ ] **Step 5 :** `audio_task.cpp` (cœur 0) : canal I2S1 RX en mode standard, Philips, 32 bits,
  slot gauche, 22050 Hz, conversion `>> 14` vers int16 puis × gain. Si aucun échantillon non
  nul pendant 2 s : `present = false`. Publication par copie sous mutex, lue par la tâche de rendu.
- [ ] **Step 6 — POINT DE CONTRÔLE 4 (utilisateur) :** lancer `spectrum` puis `beat_sphere` avec
  de la musique. À observer : les barres suivent les graves et les aigus, la sphère pulse sur le
  temps. Micro débranché : le cube tourne quand même.
- [ ] **Step 7 :** Commit `feat(audio): analyse INMP441, bandes et beat`.

### Task 10 : Mouvement MPU6050 (POINT DE CONTRÔLE 5)

**Files :** Create `lib/cubecore/motion.h/.cpp`, `src/imu_mpu6050.h/.cpp`,
Test `test/test_motion/test_main.cpp`

**Interfaces :**
- Consumes : `ImuState`, `ImuCfg`, `AnimManager::onShake`.
- Produces :
  ```cpp
  struct ImuSample { float ax, ay, az; float tempC; };     // en g, repère du capteur
  class ImuSensor { public: virtual ~ImuSensor() = default; virtual bool begin() = 0; virtual bool read(ImuSample&) = 0; };
  class Mpu6050 : public ImuSensor { public: Mpu6050(int sda, int scl); bool begin() override; bool read(ImuSample&) override; };
  class Motion { public:
    bool configure(const ImuCfg&, std::string& err);   // axisMap : 3 axes signés, ex. "-y+x+z"
    void push(const ImuSample&, float dt);
    ImuState state() const;  bool takeShake(); };        // vrai une fois par secousse
  ```
  Gravité = passe‑bas (constante de temps 0,2 s) de l'accélération remappée, normalisée.
  Secousse : `| |a| − 1 | > shakeThreshold` sur au moins 2 échantillons en 300 ms, puis 1 s de
  pause.

- [ ] **Step 1 : Tests qui échouent.**
  ```cpp
  test_no_samples_is_neutral: aucun push → g == (0,0,-1), present false
  test_tilt: 200 échantillons (1,0,0) à 100 Hz → gx > 0.95
  test_axis_map: axisMap "-y+x+z", échantillon (0,1,0) → gx < -0.95
  test_shake: 3 échantillons |a| = 3 g en 30 ms → takeShake() vrai une fois, puis faux
  test_bad_axis_map: "+x+x+z" → configure false
  ```
- [ ] **Step 2 :** → FAIL. **Step 3 :** implémenter. **Step 4 :** → PASS.
- [ ] **Step 5 :** `Mpu6050` avec `i2c_master` (nouveau driver), 400 kHz, adresse 0x68 puis 0x69,
  sortie de veille (PWR_MGMT_1 = 0), ±4 g, DLPF 44 Hz, lecture à 100 Hz dans une tâche du cœur 0.
  Si `begin` échoue, `present = false` et nouvel essai toutes les 10 s. La tâche de rendu
  appelle `takeShake()` puis `AnimManager::onShake(cfg.imu.shakeAction)`.
- [ ] **Step 6 — POINT DE CONTRÔLE 5 (utilisateur) :** lancer `sand` et incliner le cube → le sable
  coule vers le bas réel (sinon, corriger `axisMap` dans la config). Secouer → animation suivante.
- [ ] **Step 7 :** Commit `feat(imu): MPU6050, gravité et secousse`.

### Task 11 : Animations Lua (POINT DE CONTRÔLE 6)

**Files :** Create `lib/lua/` (Lua 5.4.7 depuis lua.org, sans `lua.c` ni `luac.c`, avec
`library.json`), `lib/cubecore/lua_anim.h/.cpp`, `lib/cubecore/noise.h/.cpp`,
`data/scripts/{vagues.lua,pluie_couleur.lua,spectre_sphere.lua}`, Modify `src/render_task.cpp`
(enregistrer `/fs/scripts/*.lua` sous l'id `lua/<nom>`). Test : `test/test_lua/test_main.cpp`

**Interfaces :**
- Consumes : `Animation`, `RenderCtx`, `ParamDef`, `AnimManager::add/remove`.
- Produces :
  ```cpp
  class LuaAnimation : public Animation { public:
    explicit LuaAnimation(std::string source, size_t heapLimit = 64 * 1024, uint32_t instrPerFrame = 1000000);
    std::vector<ParamDef> params() const override;
    bool begin(std::string& err) override;      // charge le script, lit `params`, appelle setup()
    bool render(RenderCtx&, std::string& err) override; };
  float noise3(float x, float y, float z);       // Perlin 3D, -1..1
  ```
  API Lua : `cube.set(x,y,z,r,g,b)`, `cube.get(x,y,z)→r,g,b`, `cube.fill(r,g,b)`,
  `cube.fade(a)`, `cube.clear()`, `cube.line(x0,y0,z0,x1,y1,z1,r,g,b)`,
  `cube.sphere(cx,cy,cz,rayon,r,g,b[,plein])`, `cube.plane("x"|"y"|"z",pos,r,g,b)`,
  `cube.box(x0,y0,z0,x1,y1,z1,r,g,b)`, `hsv(h,s,v)→r,g,b` (h, s, v de 0 à 1, sortie 0–255),
  `rgb(r,g,b)` (borné), `noise(x,y,z)`, `audio.level`, `audio.bands[1..16]`, `audio.beat`,
  `imu.gx/gy/gz`, `imu.shake`, `imu.temp`, `P.<nom>` (valeurs des paramètres).
  Le script déclare `params = { nom = {type="float"|"int"|"bool"|"color"|"choice", min, max, default, choices} }`.
  Il définit `frame(t, dt)` et/ou `voxel(x,y,z,t)→r,g,b` : si `voxel` existe, la boucle sur les
  1000 voxels est faite en C++, après `frame`. Bibliothèques ouvertes : base (sans `dofile`,
  `loadfile`, `load`, `require`), math, string, table. Allocateur à plafond ; hook toutes les
  1000 instructions, avec erreur `script trop lent` au‑delà de `instrPerFrame`. Les erreurs
  contiennent le numéro de ligne.

- [ ] **Step 1 :** Télécharger `lua-5.4.7.tar.gz` dans un dossier vide à part, l'extraire et ne
  copier que `src/*.c|h` dans `lib/lua/`.
- [ ] **Step 2 : Tests qui échouent.**
  ```cpp
  test_voxel_mode: "function voxel(x,y,z,t) return x*25,0,0 end" → frame.at(4,0,0) == {100,0,0}
  test_params_parsed: params={vitesse={type="float",min=0,max=5,default=1}} → 1 ParamDef, def 1
  test_param_value: P.vitesse lu dans frame() après setParam("vitesse",3)
  test_infinite_loop_aborts: "function frame() while true do end end" → render false, err contient "trop lent", durée < 2 s
  test_memory_bomb_errors: boucle qui remplit une table → render false, pas de crash
  test_no_os: "function frame() os.execute('x') end" → render false (os vaut nil)
  test_syntax_error_line: script cassé ligne 3 → begin false, err contient ":3:"
  test_audio_visible: audio.bands[1] == valeur injectée dans AudioState
  ```
- [ ] **Step 3 :** → FAIL. **Step 4 :** implémenter. **Step 5 :** → PASS.
- [ ] **Step 6 :** Brancher `POST /api/lua/run` (id temporaire `lua/_essai`) et la mise à jour de
  la liste après un PUT ou un DELETE dans `scripts`. `pio run -e esp32` → SUCCESS.
- [ ] **Step 7 — POINT DE CONTRÔLE 6 (utilisateur) :** envoyer les 3 scripts d'exemple, relever les
  fps affichés (objectif ≥ 30), puis envoyer un script avec une boucle infinie → le cube passe
  sur plasma et l'erreur s'affiche.
- [ ] **Step 8 :** Commit `feat(lua): animations Lua en bac à sable`.

### Task 12 : Fichiers de frames + outil PC

**Files :** Create `lib/cubecore/cube_file.h/.cpp`, `tools/cubeframes.py`,
`tools/tests/test_cubeframes.py`, Modify `src/render_task.cpp` (enregistrer
`/fs/frames/*.cube` sous l'id `frames/<nom>`). Test : `test/test_cubefile/test_main.cpp`

**Interfaces :**
- Produces :
  ```cpp
  // En-tête 16 octets, little-endian : "CUBE" | u8 version=1 | u8 flags (bit0 boucle) | u16 réservé
  //                                     | u32 frameCount | u16 frameMs | u16 réservé
  // puis frameCount × 3000 octets RGB dans l'ordre vidx.
  struct CubeHeader { uint8_t version, flags; uint32_t frameCount; uint16_t frameMs; };
  bool parseCubeHeader(const uint8_t hdr[16], size_t fileSize, CubeHeader&, std::string& err);
  class FrameSource { public: virtual ~FrameSource() = default; virtual bool readFrame(uint32_t i, uint8_t out[3000]) = 0; };
  class FramePlayer : public Animation { public: FramePlayer(CubeHeader, std::unique_ptr<FrameSource>);
    bool render(RenderCtx&, std::string& err) override; };   // paramètre "vitesse" 0.25–4
  ```
  Python : `write_cube(path, frames: np.ndarray[n,10,10,10,3] indexé [z,y,x], frame_ms, loop=True)`,
  `read_cube(path)`, et une CLI :
  `python tools/cubeframes.py demo <sortie.cube>` (vague arc‑en‑ciel de 120 frames),
  `python tools/cubeframes.py upload --host ledcube.local <fichier>` (choisit `frames`, `scripts`
  ou `www` selon l'extension, PUT vers `/api/files/...`),
  `python tools/cubeframes.py ota --host ledcube.local <firmware.bin>`.

- [ ] **Step 1 : Tests qui échouent (C++).**
  ```cpp
  test_header_ok: en-tête valide, taille 16+2*3000 → true, frameCount 2
  test_bad_magic_rejected: "CUBX" → false
  test_truncated_rejected: frameCount 3 pour une taille 16+2*3000 → false
  test_timing: frameMs 100, t = 0,25 s → frame 2 affichée
  test_no_loop_holds_last: flags 0, au-delà de la fin → dernière frame
  ```
  (Python) `test_roundtrip` : write puis read → tableaux égaux ; `test_layout` : le voxel
  [z=1,y=2,x=3] est à l'octet 16 + (3+20+100)*3.
- [ ] **Step 2 :** `pio test -e native -f test_cubefile` et `python -m pytest tools/tests -q` → FAIL.
- [ ] **Step 3 :** implémenter. **Step 4 :** les deux → PASS.
- [ ] **Step 5 :** Sur l'ESP32, `FileFrameSource` lit la frame demandée par `fseek`. Les fichiers
  invalides sont ignorés au listage, avec un avertissement dans le log. `pio run -e esp32` → SUCCESS.
- [ ] **Step 6 :** Commit `feat(frames): format .cube, lecteur et outil PC`.

### Task 13 : Interface web complète

**Files :** Create `data/www/{index.html,app.js,preview.js,style.css}`, `tools/mock_server.py`,
Modify `src/www_embedded/` (embarquer l'UI gzip via `EMBED_FILES`, générée par un script
`extra_scripts` PlatformIO qui gzippe `data/www`)

**Interfaces :**
- Consumes : uniquement l'API de la Task 8.
- Produces : pages **Animations** (liste par type, contrôles générés à partir des `ParamDef`),
  **Playlist**, **Lua** (zone d'édition, Exécuter, Enregistrer sous, erreur affichée),
  **Fichiers** (envoi, suppression, espace libre), **Capteurs** (vumètre, 16 bandes, beat,
  vecteur gravité, température, réglages audio et IMU), **Mapping** (cartes : quadrant, rotation,
  sorties, miroir ; boutons des modes `test` ; balayage brut avec choix de la sortie et de la LED,
  ±1), **Réglages** (WiFi, nom, luminosité, plafond en A, fps, ordre des couleurs, gamma),
  **Système** (version, tas libre, OTA avec barre de progression, redémarrage). Aperçu 3D
  `preview.js` : canvas 2D, projection perspective des 1000 voxels, rotation à la souris ou au doigt.

- [ ] **Step 1 :** `tools/mock_server.py` (stdlib `http.server`) sert `data/www` et simule toute
  l'API, plus un websocket factice ou du polling `/api/state` si le websocket est trop lourd
  pour un mock.
- [ ] **Step 2 :** Écrire l'UI. Vérification : `python tools/mock_server.py`, ouvrir
  `http://localhost:8080`. Chaque page charge sans erreur dans la console, un réglage modifié
  part bien en POST vers le mock, et l'aperçu tourne.
- [ ] **Step 3 :** `pio run -e esp32` → SUCCESS. Le firmware fait moins de 1,5 Mo (vérifier la
  sortie de taille).
- [ ] **Step 4 :** Commit `feat(ui): interface web complète et aperçu 3D`.

### Task 14 : Intégration finale et documentation (POINT DE CONTRÔLE 7)

**Files :** Create `README.md` (en français), Modify `src/main.cpp`

- [ ] **Step 1 :** `README.md` : brochage, premier flash USB, mode AP, OTA, écrire un script Lua
  (API complète avec un exemple), générer des frames, procédure de calibration du mapping.
- [ ] **Step 2 :** `pio test -e native` (tous les tests) → PASS ; `python -m pytest tools/tests -q`
  → PASS ; `pio run -e esp32` → SUCCESS.
- [ ] **Step 3 — POINT DE CONTRÔLE 7 (utilisateur) :** OTA du firmware final, puis 30 min en
  playlist avec musique et WiFi actif (UI ouverte avec l'aperçu). À observer : aucun scintillement,
  courant affiché ≤ plafond, pas de redémarrage (le compteur de démarrages dans `/api/info` ne
  bouge pas).
- [ ] **Step 4 :** Commit `docs: README et intégration finale`.

---

## Phase 2 (hors de ce plan)

Éditeur de frames graphique (à partir d'images), réaction à la température, pilote ICM45686,
MQTT/Home Assistant.
