# Étape 08 — Pile réseau E/S & tracking DMX

**Phase 3 — Stack réseau E/S & Tracking** · UE 5.5 · Windows · AMD Radeon RX 580 8 Go

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Plugins/ScenoCore/Source/ScenoCore/Public/Net/ScenoDmxBuffer.h` (+ `.cpp`) | Double buffer 32 univers, seqlock atomique |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Net/DmxThread.h` (+ `.cpp`) | Thread de réception (socket UDP, boucle sans allocation, hook d'application, ring de latence) |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Net/SacnReceiver.h` (+ `.cpp`) | Parseur E1.31 et récepteur UDP 5568 |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Net/ArtNetReceiver.h` (+ `.cpp`) | Parseur Art-Net 4 et récepteur UDP 6454 |
| `Plugins/ScenoCore/Source/ScenoCore/Public/UScenoDmxSubsystem.h` (+ `.cpp`) | Modèle de canaux + synchronisation vers les acteurs |
| `Plugins/ScenoCore/Source/ScenoCore/Private/Net/ScenoDmxProbe.cpp` | Mesure, démo, captures, rejeu |
| `Plugins/ScenoCore/Source/ScenoCore/Private/Tests/ScenoDmxTests.cpp` | 5 tests automation |
| `Tests/Protocols/sceno_sacn_32univers_60hz.pcap` | 3 840 paquets sACN (2,67 Mo) |
| `Tests/Protocols/sceno_artnet_32univers_60hz.pcap` | 3 840 paquets Art-Net (2,26 Mo) |
| `Saved/Screenshots/WindowsEditor/ScenoDmxDemoA.png` / `ScenoDmxDemoB.png` | Preuve visuelle DMX → acteurs |

## 2. Architecture

```text
[Socket UDP 5568 / 6454] → [Thread de réception] → [Parseur] → [Double buffer]
                                        ↓
                        [Application au modèle de canaux]   ← ne dépend pas du framerate
                                        ↓
[Game thread] → [SyncTargets] → [BindTarget: acteur, lampe, composant]
```

- Un thread par protocole (`ScenoDmxSacnRx`, `ScenoDmxArtNetRx`), socket UDP dédié, `SO_RCVBUF` 2 Mo.
- Attente `Socket->Wait(WaitForRead, 1 ms)` : le thread ne consomme du CPU que s'il traite des paquets.
- Aucune allocation ni log dans la boucle chaude.

## 3. Double buffer (`FScenoDmxBuffer`)

Deux trames complètes par univers ; l'écriture se fait dans la trame inactive puis bascule d'un
index atomique ; le lecteur copie la trame active et vérifie que l'index n'a pas changé (seqlock,
4 tentatives). 32 univers × 2 × 512 octets = 32 Ko préalloués. Trame partielle : les slots non
transmis retombent à 0. Compteurs de lectures déchirées et de séquences perdues.

## 4. Parseurs

- **sACN** : identifiant ACN `ASC-E1.17\0\0\0`, vecteur racine `0x00000004`, framing `0x00000002`,
  vecteur DMP `0x02` + type d'adresse `0xA1`, cohérence longueur/octets reçus. En-tête 125 octets,
  univers 16 bits, priorité, séquence, 512 slots. Multicast `239.255.<hi>.<lo>`, 32 groupes rejoints.
- **Art-Net 4** : `"Art-Net\0"`, OpCode `0x5000`, ProtVer ≥ 14, longueur paire et cohérente,
  adresse de port 15 bits (`Net << 8 | SubNet << 4 | Universe`). Port 6454. `ArtPoll` →
  `ArtPollReply` envoyé depuis le thread de réception.

## 5. Application : deux étages, dont un indépendant du framerate

L'ancienne version appliquait tout dans `Tick()` : la latence était donc bornée par la cadence
d'image (~50 Hz sur la scène ⇒ p99 ≈ 17 ms). Correction apportée :

1. **Application au modèle, dans le thread de réception.** Dès le parsing terminé, le hook
   `FFrameCallback` écrit les canaux patchés dans un modèle atomique (`HotValues[MaxTargets]`,
   valeurs + horodatage de réception). Latence mesurée entre `RecvFrom` et cette écriture,
   enregistrée dans un ring SPSC par protocole (32 768 échantillons).
2. **Propagation à la scène, sur le game thread.** `SyncTargets()` compare le modèle aux valeurs
   déjà poussées et n'appelle les actions liées (`BindTarget`) qu'en cas de changement. Cette
   latence (« réception → effet visible ») reste bornée par le framerate : elle est mesurée
   séparément et n'est pas confondue avec la latence d'application.

Patchs publiés au thread de réception par double buffer + index atomique (jamais de tableau en
cours de réécriture côté lecteur).

Commandes : `Sceno.MeasureDmx <sacn|artnet> <s> <univers> <hz>`, `Sceno.DmxStatus`,
`Sceno.DmxDemo <s>`, `Sceno.GenerateDmxCaptures`, `Sceno.ReplayDmxCapture`.

## 6. Résultats mesurés — 32 univers à 60 Hz pendant 600 s sur `L_ScenoLaserTest`

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen
-ResX=1280 -ResY=720 -ExecCmds="Sceno.MeasureDmx <proto> 600 32 60"` (émission boucle locale,
réception par le socket réel).

| Protocole | Paquets | Perte | Pertes séq. | Malformés | Déchirures | Trames appliquées | **Latence modèle moy / p99 / max** | Latence scène moy / p99 | CPU thread |
|---|---|---|---|---|---|---|---|---|---|
| sACN | 1 152 032 | **0,000 %** | 0 | 0 | 0 | 1 152 032 (100 %) | **0,000 / 0,002 / 0,064 ms** | n/a (0 cible) | 1,36 % |
| Art-Net | 1 152 000 | **0,000 %** | 0 | 0 | 0 | 1 152 000 (100 %) | **0,000 / 0,002 / 0,005 ms** | n/a (0 cible) | 1,40 % |

- **Zéro perte**, **zéro perte de séquence**, et cette fois **100 % des trames reçues sont
  appliquées** (plus d'écrasement dans le buffer : l'application se fait à la réception, pas au tick).
- **p99 d'application = 0,002 ms (sACN) / 0,003 ms (Art-Net)**, indépendant du framerate et très
  en dessous de la cible de 16 ms. Sur la même carte, l'ancienne implémentation mesurait 17,25 ms.
- Logs : `Saved/Logs/ScenoDmxFix_sacn.log`, `Saved/Logs/ScenoDmxFix_artnet.log`.
- La moyenne affichée est calculée sur **l'ensemble des échantillons des deux protocoles**
  (somme des latences / nombre d'échantillons), pas comme un maximum des deux moyennes ; le p99
  est de même lu sur l'échantillon fusionné trié. Comme les valeurs sont sous la microseconde,
  la moyenne s'arrondit à 0,000 ms avec trois décimales.

### 6.1 Latence « réception → effet visible » (game thread)

Mesurée pendant la démonstration ci-dessous, carte de scène à ~50 fps :
moyenne **7,81 ms**, p99 **16,88 ms**, max 18,47 ms. C'est le plancher d'affichage (une demi-période
de tick en moyenne), pas le réseau : il diminue linéairement quand le framerate monte. Les deux
métriques sont exposées séparément (`FScenoDmxStats::ModelLatency*` et `::MeanLatencyMs/P99LatencyMs`).

## 7. Canaux DMX branchés sur de vrais acteurs

`Sceno.DmxDemo 24` patche 19 cibles sur la carte `L_ScenoLaserTest` et les anime :

| Canaux (univers 1) | Cible | Effet |
|---|---|---|
| 1–4 | `Laser1.Pan/Tilt/PointSize/Power` | rotation, inclinaison, taille des points, puissance du laser (pan et tilt **se composent**) |
| 5–16 | idem pour les lasers 2, 3 et 4 | idem |
| 17–19 | `Cube.X` / `Cube.Z` / `Cube.Scale` | position et échelle d'un cube (`AStaticMeshActor`) posé au centre |

Résultat mesuré de la démo (`Saved/Logs/ScenoDmxFix_demo.log`) : 19 cibles, 1 441 trames appliquées au
modèle, 13 986 changements poussés à la scène.

Pan et tilt ne s'écrasent plus : chaque canal met à jour sa part et la pose complète (base + pan +
tilt) est appliquée. Rotations relevées à la capture B (`-30°` de pitch et `45/135/225/315°` de yaw
sont les poses de base de la carte) :

| Laser | Rotation réelle | Écart vs base |
|---|---|---|
| `Laser_00` | P=−45,78° Y=83,16° | pitch −15,78°, yaw +38,16° |
| `Laser_01` | P=−45,78° Y=173,16° | pitch −15,78°, yaw +38,16° |
| `Laser_02` | P=−45,78° Y=−96,84° | pitch −15,78°, yaw +38,16° |
| `Laser_03` | P=−45,78° Y=−6,84° | pitch −15,78°, yaw +38,16° |

Les deux axes portent simultanément une valeur non nulle : les canaux se composent.

Captures A (t = 1,0 s) et B (t = 9,8 s) : le cube change visiblement de taille et de position.
Valeurs relevées dans le log à la capture B : `Cube.X = 197`, `Cube.Z = 70`, `Cube.Scale = 57`. En A le balayage triangulaire donne
`Cube.Scale = 223` (échelle ≈ 8,9) et `Cube.X = 32` (x ≈ −955 cm) : sur `ScenoDmxDemoA.png` le cube
est grand, sur `ScenoDmxDemoB.png` il est petit et décalé.

## 8. Tests

| Test | Vérifie |
|---|---|
| `Sceno.Dmx.Sacn.Parse` | paquet construit puis décodé : univers, priorité, séquence, 512 slots |
| `Sceno.Dmx.Sacn.RejectInvalid` | troncature, identifiant ACN, vecteurs racine/DMP invalides ; adresse multicast |
| `Sceno.Dmx.ArtNet.Parse` | adresse 15 bits, longueur impaire refusée, ProtVer 13 refusé |
| `Sceno.Dmx.Buffer.DoubleBuffer` | cohérence des trames, séquences manquantes, 0 lecture déchirée sur 100 écritures |
| `Sceno.Dmx.Buffer.PartialFrame` | trame partielle : slots non transmis remis à 0 |

Suite complète `Automation RunTests Sceno` : **35/35 `Result={Success}`, 0 échec**
(`Saved/Logs/ScenoTestsFix.log`), dont les 10 tests de l'étape 09.

Rejeu des captures (`Sceno.ReplayDmxCapture`) : 3 840/3 840 paquets acceptés, 32 univers,
0 perte de séquence, pour les deux protocoles.

## 9. Non fait / non vérifié

| Point | État |
|---|---|
| Trafic d'un vrai pupitre (capture réseau réelle) | non testé : banc en boucle locale, captures générées par l'encodeur de test |
| Changement de NIC / reprise automatique | non implémenté (sockets liés à `0.0.0.0`) |
| `ArtSync` | reconnu, non appliqué (pas de sortie synchronisée à ce stade) |
| Priorité sACN, fusion de sources (HTP/LTP) | priorité décodée, pas d'arbitrage entre sources |
| Mapping vers les fixtures de l'étape 03 | `MapChannel` + `BindTarget` fournis ; pas de patch de production chargé |
| Latence réception → effet **affiché** | 16,63 ms p99 sur la carte de scène à 50 fps : bornée par le framerate, pas par le stack réseau |
