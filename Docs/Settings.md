# Préférences et chemins — E08

Étape **E08** du plan [`App.md`](../App.md).

Les réglages vivent hors du projet, dans le profil de l'utilisateur, et se modifient sans
redémarrage : dossiers des dialogues, langue, unités, qualité de rendu, autosave.

---

## 1. Emplacement et format

```
%LOCALAPPDATA%/ScenoSuite/Settings.json
```

Via `FPlatformProcess::UserSettingsDir()`, avec repli sur `Saved/` si le profil n'est pas
disponible. Le fichier survit donc à une mise à jour de l'application et n'est pas copié
avec un projet.

```json
{
	"version": "1",
	"projects": "C:/Users/…/ScenoSuite/Projects",
	"gdtf": "C:/Users/…/ScenoSuite/GdtfLibrary",
	"captures": "C:/Users/…/ScenoSuite/Captures",
	"exports": "C:/Users/…/ScenoSuite/Exports",
	"language": "fr",
	"units": "m",
	"quality": "high",
	"autosave": true,
	"autosaveMinutes": 5
}
```

**Écriture sûre** : le JSON est écrit dans `Settings.json.tmp` puis renommé. Une coupure
pendant l'écriture ne laisse jamais un `Settings.json` tronqué à la place du bon fichier.

## 2. Validation

Rien n'est appliqué sans contrôle — c'est la garantie demandée par l'étape (« chemin
invalide refusé avec message clair ») :

| Cas | Résultat |
|---|---|
| chemin vide ou blanc | refusé, message, **valeur précédente conservée** |
| chemin relatif (`Projets/Ici`) | refusé, message « doit être absolu » |
| caractère interdit (guillemet, saut de ligne) | refusé |
| autosave hors 1..120 min | refusé, message avec la valeur reçue |
| langue / unité / qualité inconnues | refusées par les parseurs, texte inchangé |
| fichier JSON corrompu | `Load` renvoie **false**, valeurs courantes conservées, avertissement loggé |
| fichier absent | `Load` renvoie false, réglages par défaut utilisables |
| chemin invalide **dans le fichier** | ignoré champ par champ, les autres champs s'appliquent |
| clé inconnue dans le fichier | ignorée (compatibilité ascendante) |

`ResetToDefaults()` remet dossiers, langue, unités, qualité, autosave et intervalle à leurs
valeurs d'origine.

## 3. Application immédiate

- **Dossiers** : les dialogues d'ouverture et d'enregistrement de projet s'ouvrent sur le
  dossier `projects` des préférences (auparavant : le dossier du moteur). Un chemin vide
  retombe sur le dossier du projet.
- **Langue, unités, qualité, autosave** : exposés par le modèle et persistés ; ils sont
  consommés par les vues qui les afficheront (barre d'état pour les unités, qualité pour le
  viewport en E09). `GetUnitScale` fournit le facteur mètre → unité choisie (1 / 100 / 3.28).
- **Console** :
  ```
  Sceno.Settings.Show
  Sceno.Settings.Set <cle> <valeur>
  Sceno.Settings.Reset
  Sceno.Settings.Save
  ```
  `Set` accepte `projects`, `gdtf`, `captures`, `exports`, `language` (fr|en), `units`
  (m|cm|ft), `quality` (low|medium|high|ultra), `autosave` (true|false),
  `autosaveMinutes` (1..120). Un `Set` réussi enregistre immédiatement le fichier ; un
  refus n'écrit rien.

## 4. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Settings.Persist` | défauts corrects ; quatre dossiers + langue + unités + qualité + autosave + intervalle écrits puis **relus dans une instance neuve** à l'identique ; facteurs d'unité exacts (100 cm, 3.28 ft) |
| `Sceno.Settings.Validation` | chemin vide / relatif / à guillemet refusé **sans modifier la valeur** ; autosave 0 et 500 refusés ; JSON corrompu → `Load` false, pas de crash ; fichier absent → false ; fichier partiel → langue lue, chemin relatif ignoré, clé inconnue tolérée ; `ResetToDefaults` restaure langue et qualité |

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **124 tests** (122 avant E08) |

## 5. Limites connues

- **Pas de panneau Préférences** : l'étape prévoyait `FScenoSettings` **et** un panneau
  Slate. Seul le modèle est livré, piloté par la console, parce que la fenêtre principale
  n'a jamais pu être affichée sur ce poste (cf. `Docs/AppWindow.md`) : un panneau
  supplémentaire serait du code jamais exécuté. Le modèle expose tout ce qu'un panneau
  demandera (getters/setters validants, `Describe`, `ResetToDefaults`).
- **Autosave non planifié** : l'option et l'intervalle sont stockés et validés, mais aucun
  minuteur n'enregistre encore le projet. C'est un comportement de session (E06/E12), pas
  de réglage.
- **Langue non appliquée aux textes** : les libellés Slate sont figés en `LOCTEXT` français.
  Le réglage existe et se persiste ; la traduction des libellés n'est pas faite.
- **Qualité de rendu non câblée** : il n'y a pas encore de viewport pour la consommer (E09).
- Les dossiers ne sont pas créés à la volée : un dossier choisi peut ne pas exister, et le
  dialogue s'ouvrira alors sur le dernier dossier valide du système.
