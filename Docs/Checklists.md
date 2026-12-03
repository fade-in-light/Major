# Checklists de conformité — P2 de [`FieldUsages.md`](FieldUsages.md)

Deuxième usage terrain ouvert après l'étiquetage des câbles (P1). Cette étape livre le
**mécanisme** d'une checklist : modèle, persistance, items alimentés par les règles de
validation existantes, état « prêt à ouvrir », signature qui fige la révision, et PDF daté et
nominatif.

Elle ne livre **pas** de contenu réglementaire. La note de cadrage est explicite : cocher des
items de sécurité ne se fait pas sans contenu validé par un professionnel du spectacle
([`FieldUsages.md`](FieldUsages.md) §10). Ce qui est écrit ici est le support ; ce qui sera écrit
dessus reste à valider.

---

## 1. Ce que contient une checklist

Un document (`FScenoChecklistRun`) porte un titre, un rédacteur, une date et des **items**
(`FScenoChecklistItem`) rangés par section :

| Champ | Rôle |
|---|---|
| `Section` | regroupement imprimé (`Controles automatiques`, `Sorties`, …) |
| `Label` | le contrôle, en clair |
| `RuleId` | règle de validation qui alimente l'item ; vide = item saisi à la main |
| `bBlocking` | un item bloquant non résolu interdit la signature |
| `State` | `à faire`, `conforme`, `non conforme`, `sans objet` |
| `Note` | preuve ou constat ; **obligatoire** pour déclarer conforme un item bloquant |
| `Author`, `UpdatedAt` | qui a tranché, quand |

Le modèle vierge (`ScenoChecklist::MakeRun`) ne contient que les cinq règles déjà livrées en T5 :
`dmx.overlap`, `dmx.range`, `layout.collision`, `power.budget`, `power.circuit-missing`. Un item
non informationnel est bloquant. Tout le reste vient de l'équipe, via `AddManualItem`.

## 2. Règles du modèle

- **Cocher sans regarder** : `SetItemState(Pass)` sur un item bloquant sans note est refusé
  (« preuve exigee »). Une case ne prouve rien ; la note porte la valeur mesurée ou le constat.
- **Alertes automatiques** : `ApplyValidation` met l'item d'une règle en `Fail` avec le compte
  d'alertes et d'erreurs, et en `Pass` (« aucune alerte ») quand la règle est muette. Un item
  déclaré `sans objet` n'est pas écrasé : un projet sans DMX peut neutraliser la règle DMX.
- **État « prêt à ouvrir »** : `Evaluate` rend `bReady` vrai seulement si aucun item bloquant
  n'est `à faire` ou `non conforme`. Les blocages sont listés en clair (`Label : état`).
- **Signature** : `Seal` reporte d'abord les alertes, refuse un signataire vide, refuse s'il reste
  un blocage, puis fige `SealedAt` / `SealedBy`. Après signature, `SetItemState`, `AddManualItem`
  et un second `Seal` sont refusés : une correction passe par une nouvelle révision.
- **Verrou côté base** : `FScenoChecklistRepo::UpdateItem` recharge la révision et refuse
  d'écrire dans une révision signée — la garantie ne dépend pas de l'appelant.

## 3. Persistance

Migration `014_add_checklists.sql` : `checklist_run` (une ligne par révision, numéro unique par
projet) et `checklist_item` (items dans l'ordre de saisie, `rule_id`, `blocking`, `state`).

`FScenoChecklistRepo` : `Create` (numéro de révision calculé, jamais fourni), `Load`,
`LoadLatest`, `ListRuns`, `UpdateItem`, `SealRun`, `NextRevision`. Deux brouillons ne peuvent pas
porter le même numéro : `Create` prend toujours la prochaine révision libre du projet.

## 4. PDF

`ScenoLayoutExport::WriteChecklistPdf(Database, RunId, Path, Summary, Error)` écrit une feuille
A4 portrait :

- titre, projet, révision (`R01`), rédacteur et date de rédaction ;
- l'avertissement, en clair : **« Aide a la decision, pas une certification »**, et ce que le
  document ne remplace pas (contrôle réglementaire, organisme agréé) ;
- l'état (`ETAT : PRET A OUVRIR` / `ETAT : NON PRET`), les comptes par état et, si besoin, la
  liste des blocages ;
- la signature (`Signee par … le …`) ou la mention « Non signee : brouillon, aucune valeur de
  preuve » ;
- les items par section, avec leur case (`[x]`, `[!]`, `[-]`, `[ ]`), leur caractère bloquant et
  leur preuve (note, auteur, date) ;
- un pied de page qui répète l'avertissement et la révision, page *n* sur *N*.

Le texte est coupé à la largeur utile avant d'être dessiné : un titre long ne sort pas de la
marge. Une checklist inconnue rend une erreur explicite, pas un fichier muet.

## 5. Comment s'en servir aujourd'hui

Il n'y a **pas encore de panneau** : la chaîne est appelable en code et testée de bout en bout.

```cpp
FScenoChecklistRun Run = ScenoChecklist::MakeRun(ProjectId, TEXT("Montage"), TEXT("Camille"),
    FDateTime::UtcNow().ToUnixTimestamp());
ScenoChecklist::AddManualItem(Run, TEXT("Sorties"), TEXT("Extincteurs verifies"), true, Error);
ScenoChecklist::ApplyValidation(Run, Issues, TEXT("Camille"), Now);   // Issues = validation T5
ScenoChecklist::Seal(Run, Issues, TEXT("Camille"), Now, Error);

FScenoChecklistRepo Checklists(Database);
Checklists.Create(Run);
ScenoLayoutExport::WriteChecklistPdf(Database, Run.Id, Path / TEXT("checklist.pdf"), Summary, Error);
```

## 6. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Checklist.Model` | items issus des cinq règles, preuve exigée sur un item bloquant, alerte → non conforme, blocage → signature refusée, « sans objet » → prêt, signature qui fige |
| `Sceno.Checklist.Persistence` | écriture/relue d'une révision, items et preuves, prochaine révision, mise à jour avant signature, refus d'écriture après signature, deuxième révision, `LoadLatest`, liste ordonnée |
| `Sceno.Checklist.Pdf` | PDF signé (1 page, 6 items, état prêt, signataire, avertissement, A4), brouillon (non prêt, blocages, « Non signee »), checklist inconnue refusée sans fichier |
| Rendu du PDF | page 1 rendue par pdfium et lue : titre, projet, révision, avertissement, état, signature, sections, preuves indentées, pied de page — sans chevauchement après correction de l'interligne |
| Suite `Sceno` | **189 tests**, 0 échec |

## 7. Ce qui reste ouvert

- **Contenu** : les items métier (élingues, sorties, extincteurs, DMX, électricité) doivent être
  écrits et validés par un professionnel ; c'est la décision demandée dans `FieldUsages.md` §10.
- **Panneau** : aucune interface. Le prochain lot naturel est un onglet « Checklists » dans
  l'espace de travail (liste des révisions, items, états, signature, bouton PDF), sur le modèle de
  l'onglet Validation.
- **Preuves** : la note est la seule preuve. Une photo ou une valeur mesurée demanderait un
  stockage de fichiers, hors périmètre.
- **Responsabilité** : le PDF dit ce qu'il est. Il ne constitue pas une certification et ne
  couvre aucune obligation réglementaire propre à un pays.
