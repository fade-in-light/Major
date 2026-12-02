# Étape 02 — Rapport de performance

## Configuration cible
- RHI : DirectX 12 / SM6 (`Config/DefaultEngine.ini`).
- Nanite activé sur les meshes compatibles ; LOD classique pour les meshes dynamiques / matériaux masqués.
- Hardware cible : à renseigner (GPU/CPU/RAM).

## Protocole
1. Générer 500 instances d'un mesh Nanite de ~20 k triangles (≈ 10 M triangles) via `UHierarchicalInstancedStaticMeshComponent` ou `UScenoStaticMeshComponent`.
2. Lancer la scène en mode Shipping (`-game`).
3. Mesurer avec `stat unit`, `stat gpu`, `stat scenerendering`, `stat memory`.
4. Critère : `Frame` ≤ 16,6 ms (≥ 60 FPS).

## Résultats
| Métrique | Valeur | Statut |
|---|---|---|
| Triangles Nanite | — | non mesuré sur cible |
| Frame time (ms) | — | non mesuré sur cible |
| GPU time (ms) | — | non mesuré sur cible |
| Draw calls | — | non mesuré sur cible |
| Mémoire (MB) | — | non mesuré sur cible |

> Les mesures réelles doivent être effectuées sur la machine cible avec une scène de test Quixel.
> Le composant `UScenoStaticMeshComponent` expose `IsNaniteEnabled()` pour vérifier la présence de données Nanite valides.

## Composants livrés (étape 02)
- `FScenoEntityRegistry` (ECS léger, hiérarchie + cache dirty).
- `FScenoOctree` (insert/remove/query sphere/box/ray).
- `UScenoSceneSubsystem` (Spawn/Remove/Attach + QuerySphere/Box/Ray + bus `OnSceneChanged`).
- `UScenoStaticMeshComponent` (mesh statique, Nanite via le mesh).
- `UScenoFixtureComponent` (Actor minimal, lien entité/fixture).
- `UScenoFixtureComponent` réutilisé pour l'étape 03.
