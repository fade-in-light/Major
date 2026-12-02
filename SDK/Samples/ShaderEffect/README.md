# ShaderEffect — extension de shader et matériau réactif

Exemple `IScenoShaderExtension` : déclare l'identifiant de shader `ScenoExample.Optics`,
le chemin source et le point d'entrée, puis enregistre un matériau réactif sous
`ScenoExample.ReactiveDemo`. Le module crée un onglet de démonstration avec un slider
`ReactionIntensity`.

Copier dans `<Projet>/Plugins/`, compiler l'éditeur, puis utiliser le matériau
`/Game/Materials/M_ScenoReactiveDemo` sur une géométrie. L'onglet se trouve dans
**Window → Sceno Shader Example**.

Le module dépend de `ScenoRender`, `UnrealEd`, `Slate` et `SlateCore` : il est prévu
pour l'éditeur, pas pour un serveur dédié sans Slate.
