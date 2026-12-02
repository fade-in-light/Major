# BlankPlugin — squelette SDK

Copier ce dossier dans `<Projet>/Plugins/`, puis renommer `BlankPlugin` en votre nom
partout : nom du dossier, `.uplugin`, nom de module dans `Source/`, `Build.cs`, classes,
macro `BLANKPLUGIN_API` et identifiant d'extension.

Checklist :

- [ ] `GetExtensionId()` == nom du plugin.
- [ ] Dépendances réelles déclarées dans `GetDependencies()` et dans `Plugins` du `.uplugin`.
- [ ] `StartupModule()` enregistre la fabrique, `ShutdownModule()` la retire.
- [ ] `SupportsDynamicReloading()` renvoie `true`.
- [ ] Aucun état statique pointant vers un autre module.
- [ ] Permissions demandées au minimum dans le manifeste Marketplace.
- [ ] Compilation testée avec `Build.bat <Projet>Editor Win64 Development`.

Le template ne contient volontairement ni Slate, ni réseau, ni dépendance moteur
supplémentaire : ajoutez uniquement ce que votre plugin utilise.
