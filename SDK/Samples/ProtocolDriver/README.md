# ProtocolDriver — driver E/S tiers

Exemple de driver `IScenoProtocolDriver` en boucle locale : aucune matériel requis.
Il montre `GetCapabilities()`, `Start()/Stop()`, l'envoi de `FScenoMessage` et
l'événement `OnMessage()`.

Copier le dossier dans `<Projet>/Plugins/`, compiler, puis enregistrer le protocole
dans l'interface de protocoles Sceno. Le driver est enregistré sous `EXAMPLE.LOOPBACK`
par `StartupModule()` et retiré par `ShutdownModule()`.

Points à respecter pour un vrai driver :

- `GetProtocolId()` stable et préfixé par votre domaine (`VOTRE_STUDIO.PROTO`).
- `Start()` ne bloque pas le game thread ; le socket et sa boucle vivent dans un thread dédié.
- `Stop()` est idempotent et attend la fin du thread avant de libérer les ressources.
- `Send()` ne lève jamais ; en cas d'erreur, passer l'état à `Error` et journaliser.
- Déclarer les capacités réellement supportées, pas celles souhaitées.
