# Firmware ESP32 pour cube LED 10×10×10 — Document de conception

Date : 2026-12-23 · Statut : en attente de validation

## 1. Intention

Le propriétaire possède un cube de 1000 LEDs WS2812B construit il y a longtemps (électronique terminée,
4 cartes « colonne » KiCad `LedsW2812b`). Il veut un firmware ESP32 qui :

- joue des animations **mathématiques**, **pré‑enregistrées (frames)** ou **réactives au son** ;
- réagit au **mouvement** (inclinaison / secousse) ;
- permet d'**ajouter des animations sans recompiler** et de mettre à jour le firmware en **OTA** ;
- offre un **serveur web** pour piloter le cube et changer sa configuration.

Il n'aime pas Arduino : on part sur **ESP‑IDF natif (C++) via PlatformIO** (choix A1),
avec **Lua** comme langage d'animation téléversable (choix B1).

## 2. Matériel (constaté dans KiCad + réponses du propriétaire)

- **ESP32‑WROOM** (sans PSRAM). Flash supposée 4 Mo (détectée au boot ; table de partitions adaptée).
- **Micro INMP441** (I2S), **MPU6050** (I2C). L'ICM45686 est disponible mais pas pour la v1 ;
  le code capteur passe par une interface pour pouvoir l'ajouter.
- **Alimentation 5 V 300 W (60 A)**. Limite de courant logicielle réglable obligatoire.
- **4 cartes identiques**, chacune = une colonne 5×5×10 = 25 brins verticaux de 10 LEDs,
  pas 22,86 mm. CMS vers le dessous, LEDs vers le haut.
- Connecteur 4 broches par carte : 1 = données A, 2 = GND, 3 = données B, 4 = GND.
  Chaque entrée traverse 2 inverseurs 74HCT14 (= buffer, accepte le 3,3 V).
- **Section A** (broche 1) = brins 1→12 = **120 LEDs** ; **section B** (broche 3) = brins 13→25
  = **130 LEDs** (R1 monté, R2 absent). → **8 sorties de données**.
- Serpentin vertical : brin impair entre en bas et monte, relié en haut au brin pair suivant qui
  descend. Brin 13 et 25 : impairs (montent) ; la section B finit en haut du brin 25.
- Disposition des brins sur une carte, **vue de dessus, connecteur à l'arrière** :

```
        ARRIÈRE (connecteur)
   1  10  11  20  21
   2   9  12  19  22
   3   8  13  18  23
   4   7  14  17  24
   5   6  15  16  25
        AVANT
```

- Les 4 cartes forment un carré 2×2 ; **toutes ont le connecteur côté arrière** (celui des cartes
  avant tombe au milieu du cube). L'affectation des 8 câbles aux GPIO n'est pas connue :
  elle est configurable et vérifiable par le mode test.

## 3. Objectifs

1. Affichage stable à 60 fps cible, **sans scintillement quand le WiFi travaille**.
2. Repère logique unique : `x` 0→9 gauche→droite (vu de face), `y` 0→9 avant→arrière,
   `z` 0→9 bas→haut. Toutes les animations ne connaissent que ce repère.
3. Mapping physique entièrement **configurable** (par carte : quadrant, rotation 0/90/180/270,
   sorties A/B, miroir, sens du serpentin) + **mode test** web pour le valider à l'œil.
4. Trois sources d'animation sous une même interface :
   C++ intégré, scripts **Lua** téléversés, fichiers de **frames** téléversés.
5. Réactivité audio : niveau, 16 bandes de fréquence, détection de beat, gain automatique.
6. Réactivité mouvement : vecteur gravité (inclinaison), secousse. Les deux comportements
   (ex. « secousse = animation suivante », « inclinaison = sable qui coule ») sont **activables et
   réglables depuis le web**.
7. Interface web complète (cf. §7), utilisable sans internet (point d'accès).
8. OTA firmware par le web avec **retour arrière automatique** si le nouveau firmware ne démarre pas.
9. **Limite de consommation** : luminosité globale + plafond en ampères (défaut 30 A,
   réglable 1–60 A), appliqués à chaque frame.
10. Outil PC (Python) pour générer et envoyer des fichiers de frames.

## 4. Non‑objectifs (v1)

- Éditeur de frames graphique (choisir des images, etc.) : **phase 2**, après le script PC.
  Le format de fichier est pensé pour lui.
- Réaction à la température/chaleur : **reportée à la fin** (le capteur du MPU6050 mesure sa puce ;
  la valeur est lue et exposée, mais aucune réaction n'est conçue).
- Home Assistant / MQTT : pas en v1 (à confirmer).
- Support ICM45686 : interface prévue, pilote plus tard.

## 5. Anti‑objectifs (échec même si « ça marche »)

- Scintillement / LEDs parasites lors du trafic WiFi ou d'un upload.
- Un script Lua bogué ou une boucle infinie qui fige ou plante le cube.
- Une OTA ratée qui oblige à rebrancher en USB.
- Dépassement du courant configuré (risque câblage/alim).

## 6. Approches considérées

**Base logicielle**
- *A1 — ESP‑IDF natif C++ via PlatformIO* (**retenu**) : HTTP server + websockets, OTA, I2S, I2C
  natifs et robustes ; sortie LED par DMA sans charge CPU. Plus de code à écrire.
- *A2 — Arduino + FastLED + AsyncWebServer* : plus rapide à écrire, bibliothèques web
  asynchrones capricieuses, et le propriétaire n'aime pas Arduino. Écarté.

**Animations sans recompiler**
- *B1 — Lua 5.4 embarqué* (**retenu**) : vrai langage, état entre frames (particules, serpent,
  sable), accès son/IMU/paramètres, primitives lourdes en C++. Coût : RAM et fps à surveiller.
- *B2 — langage de formules maison `f(x,y,z,t)`* : plus rapide mais sans état. Écarté.

**Sortie LED** (choix technique du constructeur, retenu par Claude)
- *I2S0 en mode parallèle 8 bits + DMA* (**retenu**) : un seul flux DMA pilote les 8 lignes
  simultanément ; insensible aux interruptions WiFi.
- *RMT 8 canaux* : sur l'ESP32 classique, 64 symboles/canal → recharges par interruption très
  fréquentes, glitchs connus avec le WiFi. Gardé comme **solution de repli** uniquement.

## 7. Conception

### 7.1 Brochage par défaut (configurable dans la config, effectif au redémarrage)

| Fonction | GPIO |
|---|---|
| Données LED sorties 0‑7 | 16, 17, 18, 19, 23, 25, 26, 27 |
| Horloge interne I2S (WR, non câblée) | 4 |
| INMP441 SCK / WS / SD | 32 / 33 / 35 (L/R du micro à GND) |
| MPU6050 SDA / SCL | 21 / 22 (adresse 0x68/0x69 auto‑détectée) |
| LED d'état | 2 |
| Bouton BOOT (appui long 5 s = mode point d'accès) | 0 |

Évite les broches de flash (6‑11), de strapping sensibles (0, 2, 5, 12, 15 en sortie données)
et les entrées seules (34‑39 sauf SD micro).

### 7.2 Pilote LED

- 8 lignes encodées en parallèle : chaque bit WS2812 = 3 tranches à 2,4 MHz
  (T0H ≈ 417 ns, T1H ≈ 833 ns). Une frame = 130 LEDs × 24 bits × 3 octets ≈ 9,4 Ko
  + reset (> 300 µs à zéro). Les sections de 120 LEDs sont complétées par du « rien » en fin
  (les 10 dernières positions ne sont pas émises sur ces lignes ; un WS2812 ignore la fin de trame).
- Double tampon DMA : on encode la frame N+1 pendant l'envoi de la frame N.
- Durée d'envoi ≈ 4,2 ms → plafond matériel ≈ 230 fps.
- Ordre des couleurs configurable (défaut GRB).
- Mise en œuvre possible via `esp_lcd` (bus i80 sur I2S, supporté sur ESP32) ou pilote I2S
  bas niveau ; au constructeur de choisir, avec validation sur le vrai cube.

### 7.3 Mapping

- Config : pour chaque carte `{quadrant: RL|RR|FL|FR, rotation: 0|90|180|270, outA, outB,
  mirror: bool}` + options globales `strandStartsBottom` (défaut vrai), `flipX/flipY/flipZ`,
  `rotateZ`.
- Défaut : cartes 0..3 = arrière‑gauche, arrière‑droite, avant‑gauche, avant‑droite, rotation 0,
  sorties (0,1), (2,3), (4,5), (6,7).
- Au chargement, on précalcule une table `voxel(x,y,z) → (sortie, index)` (1000 entrées).
- **Mode test** (page Mapping) : (a) chaque sortie dans une couleur différente ;
  (b) balayage LED par LED d'une sortie choisie ; (c) plans X, Y, Z successifs (rouge/vert/bleu)
  et coin d'origine en blanc pour vérifier le repère global. On corrige la config jusqu'à ce que
  tout soit juste.

### 7.4 Pipeline de rendu

`animation → tampon logique RGB 10×10×10 → luminosité globale → correction gamma →
limiteur de courant → mapping → encodage DMA`.

- **Limiteur** : courant estimé = Σ(R+G+B)/255 × 20 mA (+ ~1 mA par LED au repos) ;
  si > plafond, toute la frame est réduite proportionnellement. Le courant estimé est affiché
  dans l'UI.
- Tâche de rendu dédiée (cœur 1, haute priorité), cadencée à la fps cible (défaut 60, réglable).
- Le tampon logique est aussi la source de l'aperçu 3D web.

### 7.5 Moteur d'animation

Interface commune : `begin(params)`, `render(ctx)`, `end()`. `ctx` fournit temps, dt, tampon,
état audio, état IMU, paramètres.

- **C++ intégré** (~8 au départ) : arc‑en‑ciel plan, plasma 3D, pluie, sphère qui pulse sur le
  beat, barres de spectre, sable/eau qui suit la gravité, feu d'artifice, mode test.
- **Lua** (`/scripts/*.lua`) :
  - Le script déclare `params = { vitesse = {type="float", min=0, max=5, default=1}, ... }`
    → l'UI génère les contrôles automatiquement (float, int, bool, couleur, liste).
  - Fonctions optionnelles : `setup()`, `frame(t, dt)` (dessin libre),
    `voxel(x, y, z, t) → r, g, b` (mode par voxel, boucle faite en C++).
  - API : `cube.set/get/fill/fade/clear`, `hsv()`, `rgb()`, `noise(x,y,z)`, formes
    (`line`, `sphere`, `plane`, `box`), `audio.level/bands[1..16]/beat`,
    `imu.gx/gy/gz` (gravité), `imu.shake`, `imu.temp`, `math.*`.
  - Bac à sable : pas de `io`/`os`/`require` ; allocateur plafonné (~64 Ko) ;
    hook d'instructions = coupe un script trop long par frame. En cas d'erreur : message dans l'UI
    et repli sur une animation sûre.
- **Frames** (`/frames/*.cube`) : en‑tête (magic `CUBE`, version, nb frames, durée par frame ou
  fps, drapeau boucle) puis frames brutes RGB 1000×3 octets dans l'ordre logique x, y, z.
  Lues en flux depuis la flash (3 Ko/frame). Compression : à prévoir dans la version du format,
  pas obligatoire en v1.
- **Playlist** : liste ordonnée (ou aléatoire) d'animations avec durée et paramètres ;
  mode auto activable.

### 7.6 Audio

- INMP441 sur I2S1, 32 bits → 16 bits, ~22 kHz, fenêtres de 512 échantillons avec FFT
  (composant `esp-dsp`).
- Sorties : niveau RMS lissé, 16 bandes log, beat (énergie des basses vs moyenne glissante),
  gain automatique. Réglages web : gain/AGC, sensibilité du beat, lissage.
- Tâche dédiée sur le cœur 0 ; publication par copie atomique d'une structure.

### 7.7 Mouvement

- MPU6050 à ~100 Hz : vecteur gravité filtré (inclinaison), détection de secousse (seuil et
  durée réglables), température brute exposée.
- Comportements configurables : action sur secousse (rien / animation suivante / aléatoire /
  rafale) ; la gravité est exposée aux animations (sable, eau, niveau à bulle).
- Fonctionne sans IMU ni micro branchés (valeurs neutres, état « absent » dans l'UI).

### 7.8 Réseau, web, OTA

- WiFi station avec identifiants en NVS ; échec ou appui long BOOT → point d'accès
  `LedCube-XXXX` + portail captif. mDNS : `ledcube.local`.
- `esp_http_server` : API REST JSON + un websocket (état live : fps, courant, niveaux audio,
  IMU, aperçu).
- UI web monopage en JS natif (pas de CDN, marche hors‑ligne), stockée gzip dans LittleFS.
  Pages : **Animations** (choix + paramètres), **Playlist**, **Lua** (éditeur, exécuter,
  enregistrer, erreurs), **Fichiers** (envoi/suppression scripts et frames, espace libre),
  **Capteurs** (niveaux live et réglages), **Mapping** (config + modes test),
  **Réglages** (WiFi, nom, luminosité, plafond d'ampères, fps, ordre couleurs),
  **Système** (OTA, version, redémarrage).
- **Aperçu 3D** dans un canvas (rendu maison, rotation à la souris/au doigt), alimenté par le
  websocket à ~15 fps à la demande.
- **OTA** : upload du binaire par le web (et par `curl` pour l'automatiser depuis le PC),
  2 partitions applicatives, l'application se déclare valide après démarrage réussi
  (WiFi + rendu OK) sinon retour arrière au boot suivant. Les fichiers de l'UI web se mettent à
  jour par upload de fichiers, sans OTA complète.
- Partitions (4 Mo) : nvs, otadata, phy, ota_0 1,5 Mo, ota_1 1,5 Mo, LittleFS ~960 Ko.

### 7.9 Configuration

- `/config.json` dans LittleFS (cJSON) : mapping, broches, luminosité, plafond, fps, audio,
  IMU, playlist, animation au démarrage. Identifiants WiFi en NVS.
- Valeurs par défaut sûres si fichier absent ou corrompu.

### 7.10 Outil PC

- `tools/cubeframes.py` (Python 3 + numpy) : bibliothèque pour générer des `.cube` à partir de
  fonctions Python, plus une CLI `upload` (frames, scripts Lua, firmware) via l'API HTTP.
  Quelques exemples fournis.

### 7.11 Tests

- Tests sur PC (PlatformIO `native` + Unity) pour la logique pure : mapping, encodeur DMA
  (bits produits), limiteur, format `.cube`, bandes audio, API Lua.
- Validation matérielle par le propriétaire à des points de contrôle : (1) premières LEDs + mode test
  mapping, (2) WiFi/OTA, (3) audio, (4) IMU, (5) Lua. Claude ne peut pas voir le cube : chaque
  point de contrôle donne une procédure courte et ce qu'il faut observer.

## 8. Laissé au constructeur

- Implémentation exacte de l'I2S parallèle (esp_lcd vs registres), découpage en fichiers,
  intégration Lua comme composant IDF, choix fins de l'audio (fenêtre, lissage), style de l'UI.

## 9. Décisions de Claude à vérifier

1. Brochage par défaut du §7.1 (modifiable ensuite par config).
2. Plafond de courant par défaut 30 A.
3. Repère : y croît de l'avant vers l'arrière, origine en bas‑avant‑gauche.
4. Affectation par défaut des sorties : arrière‑gauche (0,1), arrière‑droite (2,3),
   avant‑gauche (4,5), avant‑droite (6,7).
5. MQTT/Home Assistant hors v1.
6. Flash 4 Mo supposée.
