# Shaders et matériaux (étape 05)

Un plugin de rendu implémente `IScenoShaderExtension` et enregistre son instance auprès
de `FScenoShaderRegistry`. Le registre associe :

- un identifiant de shader stable (`GetShaderId()`) à l'extension ;
- un identifiant de matériau à un `UMaterialInterface`.

## Contrat

```cpp
UCLASS()
class UMyShaderExtension : public UObject, public IScenoShaderExtension
{
    GENERATED_BODY()
public:
    virtual FName GetShaderId() const override { return TEXT("MyStudio.Beam"); }
    virtual FString GetShaderSourcePath() const override
    {
        return TEXT("/Plugin/MyPlugin/Private/MyBeam.usf");
    }
    virtual FName GetEntryPoint() const override { return TEXT("MyBeamMain"); }
    virtual bool RegisterMaterial(UMaterialInterface* Material) override;
    virtual int32 GetApiVersion() const override { return 1; }
};
```

Enregistrement (typiquement dans `StartupModule()`) :

```cpp
FScenoShaderRegistry::Get().RegisterExtension(Extension);
FScenoShaderRegistry::Get().RegisterMaterial(TEXT("MyStudio.BeamMaterial"), Material);
```

Au `ShutdownModule()` : `UnregisterExtension(Extension)` puis
`FScenoShaderRegistry::Get().Reset()` si le module est le dernier propriétaire.
Le registre ne possède pas l'extension ; les matériaux sont stockés en `TWeakObjectPtr`.

## Version d'API

`GetApiVersion()` doit valoir `1`. Une version inconnue est refusée par le registre.
La compatibilité est garantie sur une version mineure du SDK ; une rupture de contrat
impose une nouvelle interface versionnée.

## Portée réelle

Le registre est un **annuaire** : il conserve l'identifiant, le chemin virtuel `.usf`,
le point d'entrée et le matériau. Il ne compile pas de shader à chaud et ne remplace
pas le pipeline de matériaux d'Unreal. Un plugin qui a besoin d'une permutation HLSL
doit fournir son `.usf` dans son propre module/CG et l'enregistrer dans le moteur selon
les règles UE ; `ScenoRender` ne fait que référencer ce chemin.

## Exemple fourni

`SDK/Samples/ShaderEffect` déclare `ScenoExample.Optics`, s'appuie sur
`/Plugin/ScenoRender/Private/ScenoOptics.usf` et enregistre un matériau
`M_ScenoReactiveDemo` piloté par le paramètre `ReactionIntensity`.
