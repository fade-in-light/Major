# Lib — bibliothèques

ScenoSuite est distribué en **modules Unreal** compilés depuis les sources ; il n'existe
pas de bibliothèque binaire autonome à lier hors d'Unreal.

Un plugin déclare ses dépendances dans son `Build.cs` :

```csharp
PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore", "ScenoRender", "ScenoData" });
```

UnrealBuildTool compile et lie les modules du projet et des plugins. Les fichiers
`UnrealEditor-<Module>.dll`/`.lib` présents dans `Plugins/*/Binaries` sont des artefacts
locaux de build, pas un SDK redistribuable : ils dépendent de la configuration, de la
plateforme et du moteur. Ce dossier reste volontairement vide de binaires opaques.

Pour distribuer un plugin, livrer son code source et son `.uplugin` ; pour distribuer
un paquet Marketplace, utiliser `sign_manifest.py`, qui embarque les binaires compilés
dans l'archive signée.
