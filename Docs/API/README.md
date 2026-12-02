# Documentation API ScenoSuite

Version SDK : **1.0.0** (voir `SDK/VERSION`).

| Guide | Contenu |
|---|---|
| [GettingStarted](GettingStarted.md) | premier plugin compilé, chargé et signé en moins de 10 min |
| [PluginLifecycle](PluginLifecycle.md) | découverte, dépendances, activation, hot reload |
| [Shaders](Shaders.md) | `IScenoShaderExtension`, registre, matériaux |
| [Protocols](Protocols.md) | `IScenoProtocolDriver`, threading, capacités |
| [DataModel](DataModel.md) | SQLite, transactions, change sets, `.sceno` |
| [Marketplace](Marketplace.md) | manifeste, signature Ed25519, portail, installation |
| [BestPractices](BestPractices.md) | performance, threading, sécurité, checklist |
| [Reference](Reference.md) | index généré des en-têtes publics |

Les en-têtes livrés se trouvent dans `SDK/Include`, les exemples dans
`SDK/Samples`, le squelette dans `SDK/Templates`.

## Compatibilité

Le SDK 1.0.0 cible UE 5.5 et le contrat d'extension `IScenoExtension` version 1.
La compatibilité est garantie sur une version mineure : un plugin compilé contre
1.0.x doit fonctionner avec 1.1.x, pas nécessairement avec 2.x.

## Générer la référence

Doxygen n'est pas installé sur cette machine. La référence livrée est produite par
l'analyseur fourni, qui extrait les types et signatures déclarés :

```bash
python Tools/generate_reference.py --include SDK/Include --output Docs/API/Reference.md
```

Pour une référence HTML complète, installer Doxygen puis utiliser `Docs/Doxyfile` :

```bash
doxygen Docs/Doxyfile
```
