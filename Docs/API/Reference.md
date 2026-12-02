# Reference API ScenoSuite 1.0.0

Index **genere automatiquement** depuis les en-tetes de `SDK/Include` par
`Tools/generate_reference.py`. Il liste les types et signatures declares ;
les commentaires de contrat restent dans les en-tetes. Doxygen n'a pas ete
execute sur cette machine (voir `Docs/Doxyfile`).

En-tetes indexes : **59**.

## Sommaire

- [ScenoCore/FScenoEntityRegistry.h](#scenocorefscenoentityregistryh)
- [ScenoCore/FScenoExtensionManager.h](#scenocorefscenoextensionmanagerh)
- [ScenoCore/FScenoOctree.h](#scenocorefscenooctreeh)
- [ScenoCore/FScenoOptics.h](#scenocorefscenoopticsh)
- [ScenoCore/FScenoServiceRegistry.h](#scenocorefscenoserviceregistryh)
- [ScenoCore/IScenoExtension.h](#scenocoreiscenoextensionh)
- [ScenoCore/Laser/IldaParser.h](#scenocorelaserildaparserh)
- [ScenoCore/Laser/ScenoLaserShow.h](#scenocorelaserscenolasershowh)
- [ScenoCore/Net/ArtNetReceiver.h](#scenocorenetartnetreceiverh)
- [ScenoCore/Net/DmxThread.h](#scenocorenetdmxthreadh)
- [ScenoCore/Net/SacnReceiver.h](#scenocorenetsacnreceiverh)
- [ScenoCore/Net/ScenoDmxBuffer.h](#scenocorenetscenodmxbufferh)
- [ScenoCore/Net/ScenoDmxLog.h](#scenocorenetscenodmxlogh)
- [ScenoCore/Protocol/CitpDriver.h](#scenocoreprotocolcitpdriverh)
- [ScenoCore/Protocol/IScenoProtocolDriver.h](#scenocoreprotocoliscenoprotocoldriverh)
- [ScenoCore/Protocol/OscDriver.h](#scenocoreprotocoloscdriverh)
- [ScenoCore/Protocol/ScenoProtocolRegistry.h](#scenocoreprotocolscenoprotocolregistryh)
- [ScenoCore/Safety/ScenoSafetyZone.h](#scenocoresafetyscenosafetyzoneh)
- [ScenoCore/ScenoCoreLog.h](#scenocorescenocorelogh)
- [ScenoCore/ScenoDependencyGraph.h](#scenocorescenodependencygraphh)
- [ScenoCore/ScenoExtensionFactory.h](#scenocorescenoextensionfactoryh)
- [ScenoCore/Tracking/PsnParser.h](#scenocoretrackingpsnparserh)
- [ScenoCore/Tracking/RttrpmParser.h](#scenocoretrackingrttrpmparserh)
- [ScenoCore/Tracking/ScenoLiveLinkSource.h](#scenocoretrackingscenolivelinksourceh)
- [ScenoCore/Tracking/ScenoTrackingLog.h](#scenocoretrackingscenotrackinglogh)
- [ScenoCore/Tracking/ScenoTrackingSample.h](#scenocoretrackingscenotrackingsampleh)
- [ScenoCore/Tracking/ScenoUdpReceiver.h](#scenocoretrackingscenoudpreceiverh)
- [ScenoCore/Tracking/UScenoTrackingSubsystem.h](#scenocoretrackinguscenotrackingsubsystemh)
- [ScenoCore/UScenoBeamComponent.h](#scenocoreuscenobeamcomponenth)
- [ScenoCore/UScenoCoreBlueprintLibrary.h](#scenocoreuscenocoreblueprintlibraryh)
- [ScenoCore/UScenoDmxSubsystem.h](#scenocoreuscenodmxsubsystemh)
- [ScenoCore/UScenoFixtureComponent.h](#scenocoreuscenofixturecomponenth)
- [ScenoCore/UScenoLaserComponent.h](#scenocoreuscenolasercomponenth)
- [ScenoCore/UScenoSceneSubsystem.h](#scenocoreuscenoscenesubsystemh)
- [ScenoCore/UScenoStaticMeshComponent.h](#scenocoreuscenostaticmeshcomponenth)
- [ScenoCore/Video/ScenoSurfaceQuad.h](#scenocorevideoscenosurfacequadh)
- [ScenoCore/Video/ScenoVideoBuffer.h](#scenocorevideoscenovideobufferh)
- [ScenoCore/Video/ScenoVideoSources.h](#scenocorevideoscenovideosourcesh)
- [ScenoCore/Video/UScenoVideoSurfaceComponent.h](#scenocorevideouscenovideosurfacecomponenth)
- [ScenoData/Binding/ScenoChangeBus.h](#scenodatabindingscenochangebush)
- [ScenoData/Binding/ScenoChangeSet.h](#scenodatabindingscenochangeseth)
- [ScenoData/Binding/ScenoCommand.h](#scenodatabindingscenocommandh)
- [ScenoData/Binding/ScenoRenderThrottle.h](#scenodatabindingscenorenderthrottleh)
- [ScenoData/Binding/ScenoUndoStack.h](#scenodatabindingscenoundostackh)
- [ScenoData/Db/ScenoDatabase.h](#scenodatadbscenodatabaseh)
- [ScenoData/Db/ScenoTransaction.h](#scenodatadbscenotransactionh)
- [ScenoData/Repo/ScenoCableRepo.h](#scenodatareposcenocablerepoh)
- [ScenoData/Repo/ScenoDataTypes.h](#scenodatareposcenodatatypesh)
- [ScenoData/Repo/ScenoFixtureRepo.h](#scenodatareposcenofixturerepoh)
- [ScenoData/Repo/ScenoInventoryRepo.h](#scenodatareposcenoinventoryrepoh)
- [ScenoData/Repo/ScenoLayerRepo.h](#scenodatareposcenolayerrepoh)
- [ScenoData/Repo/ScenoProjectRepo.h](#scenodatareposcenoprojectrepoh)
- [ScenoData/ScenoDataLog.h](#scenodatascenodatalogh)
- [ScenoData/ScenoProjectFile.h](#scenodatascenoprojectfileh)
- [ScenoMarket/Market/ScenoCrypto.h](#scenomarketmarketscenocryptoh)
- [ScenoMarket/Market/ScenoMarketTypes.h](#scenomarketmarketscenomarkettypesh)
- [ScenoMarket/Market/ScenoPluginInstaller.h](#scenomarketmarketscenoplugininstallerh)
- [ScenoRender/FScenoShaderRegistry.h](#scenorenderfscenoshaderregistryh)
- [ScenoRender/IScenoShaderExtension.h](#scenorenderiscenoshaderextensionh)

## Declarations

<a id="scenocorefscenoentityregistryh"></a>
### `ScenoCore/FScenoEntityRegistry.h`

- `type` `struct SCENOCORE_API FScenoEntityId`
- propriete `operator` : `bool operator==(const FScenoEntityId& Other) const { return Value == Other.Value; }`
- `type` `struct SCENOCORE_API FScenoTransform`
- `type` `class SCENOCORE_API FScenoEntityRegistry`
- methode `Create` : `FScenoEntityId Create(const FScenoTransform& LocalTransform, FScenoEntityId Parent = FScenoEntityId());`
- methode `Destroy` : `void Destroy(FScenoEntityId Id);`
- methode `SetParent` : `bool SetParent(FScenoEntityId Child, FScenoEntityId Parent);`
- methode `GetLocalTransform` : `bool GetLocalTransform(FScenoEntityId Id, FScenoTransform& OutTransform) const;`
- methode `SetLocalTransform` : `bool SetLocalTransform(FScenoEntityId Id, const FScenoTransform& Transform);`
- methode `GetWorldTransform` : `FTransform GetWorldTransform(FScenoEntityId Id);`
- methode `GetChildren` : `TArray<FScenoEntityId> GetChildren(FScenoEntityId Id) const;`
- methode `InvalidateTransform` : `void InvalidateTransform(FScenoEntityId Id);`
- `type` `struct FEntityRecord`
- methode `WouldCreateCycle` : `bool WouldCreateCycle(FScenoEntityId Child, FScenoEntityId NewParent) const;`
- methode `ComputeWorldTransform` : `FTransform ComputeWorldTransform(FScenoEntityId Id) const;`

<a id="scenocorefscenoextensionmanagerh"></a>
### `ScenoCore/FScenoExtensionManager.h`

- `type` `class IScenoExtension;`
- `type` `struct SCENOCORE_API FScenoExtensionRecord`
- `type` `class SCENOCORE_API FScenoExtensionManager`
- methode `Get` : `static FScenoExtensionManager& Get();`
- methode `Initialize` : `bool Initialize(FString* OutError = nullptr);`
- methode `Shutdown` : `void Shutdown();`
- methode `RefreshDiscoveredExtensions` : `bool RefreshDiscoveredExtensions(FString* OutError = nullptr);`
- methode `ActivateAll` : `int32 ActivateAll();`
- methode `DeactivateAll` : `void DeactivateAll();`
- methode `LoadExtension` : `bool LoadExtension(FName ExtensionId, FString* OutError = nullptr);`
- methode `UnloadExtension` : `bool UnloadExtension(FName ExtensionId, FString* OutError = nullptr);`
- methode `IsExtensionActive` : `bool IsExtensionActive(FName ExtensionId) const;`
- methode `GetLoadedExtensions` : `TArray<FName> GetLoadedExtensions() const;`
- methode `GetDiscoveredExtensions` : `TArray<FName> GetDiscoveredExtensions() const;`
- methode `GetExtensionVersion` : `bool GetExtensionVersion(FName ExtensionId, FString& OutVersion) const;`
- methode `BuildDependencyMap` : `TMap<FName, TArray<FName>> BuildDependencyMap() const;`
- methode `EnsureExtensionInstance` : `bool EnsureExtensionInstance(FScenoExtensionRecord& Record, FString& OutError);`
- methode `ActivateExtension` : `bool ActivateExtension(FName ExtensionId, FString& OutError);`
- methode `DeactivateExtension` : `bool DeactivateExtension(FName ExtensionId);`
- methode `CollectDependencyClosure` : `bool CollectDependencyClosure(FName ExtensionId, TSet<FName>& OutClosure, FString& OutError) const;`

<a id="scenocorefscenooctreeh"></a>
### `ScenoCore/FScenoOctree.h`

- `type` `class SCENOCORE_API FScenoOctree`
- methode `Insert` : `void Insert(FScenoEntityId Id, const FVector& Position);`
- methode `Remove` : `void Remove(FScenoEntityId Id);`
- methode `QuerySphere` : `void QuerySphere(const FVector& Center, float Radius, TArray<FScenoEntityId>& OutIds) const;`
- methode `QueryBox` : `void QueryBox(const FBox& Box, TArray<FScenoEntityId>& OutIds) const;`
- methode `QueryRay` : `void QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance, TArray<FScenoEntityId>& OutIds, float Tolerance = 50.f) const;`
- methode `Clear` : `void Clear();`
- `type` `struct FNode`
- methode `Subdivide` : `void Subdivide(FNode& Node);`
- methode `InsertInto` : `void InsertInto(FNode& Node, FScenoEntityId Id, const FVector& Position);`
- methode `QuerySphereNode` : `void QuerySphereNode(const FNode& Node, const FVector& Center, float Radius, TArray<FScenoEntityId>& Out) const;`
- methode `QueryBoxNode` : `void QueryBoxNode(const FNode& Node, const FBox& Box, TArray<FScenoEntityId>& Out) const;`
- methode `QueryRayNode` : `void QueryRayNode(const FNode& Node, const FVector& Origin, const FVector& Direction, float MaxDistance, float Tolerance, TArray<FScenoEntityId>& Out) const;`

<a id="scenocorefscenoopticsh"></a>
### `ScenoCore/FScenoOptics.h`

- `type` `struct FScenoOptics`
- propriete `A` : `const FString A = Attribute.ToString().ToLower();`

<a id="scenocorefscenoserviceregistryh"></a>
### `ScenoCore/FScenoServiceRegistry.h`

- `type` `struct SCENOCORE_API FScenoServiceEntry`
- `type` `class SCENOCORE_API FScenoServiceRegistry`
- methode `RegisterServiceInternal` : `return RegisterServiceInternal(ServiceId, StaticCastSharedPtr<void>(Service.ToSharedPtr()), ScenoServiceTypeName<T>());`
- methode `Contains` : `bool Contains(FName ServiceId) const;`
- methode `UnregisterService` : `bool UnregisterService(FName ServiceId);`
- methode `UnregisterServicesOwnedBy` : `int32 UnregisterServicesOwnedBy(FName OwnerId);`
- methode `NumServicesOwnedBy` : `int32 NumServicesOwnedBy(FName OwnerId) const;`
- methode `Num` : `int32 Num() const;`
- methode `Reset` : `void Reset();`
- methode `SetCurrentOwner` : `void SetCurrentOwner(FName OwnerId);`
- methode `GetCurrentOwner` : `FName GetCurrentOwner() const;`
- methode `RegisterServiceInternal` : `bool RegisterServiceInternal(FName ServiceId, const TSharedPtr<void>& Service, FName TypeName);`
- methode `ResolveServiceInternal` : `bool ResolveServiceInternal(FName ServiceId, FName ExpectedTypeName, TSharedPtr<void>& OutService) const;`

<a id="scenocoreiscenoextensionh"></a>
### `ScenoCore/IScenoExtension.h`

- `type` `class FScenoServiceRegistry;`
- `type` `class UScenoExtension : public UInterface`
- `type` `class SCENOCORE_API IScenoExtension`
- methode `GetExtensionId` : `virtual FName GetExtensionId() const = 0;`
- methode `OnActivate` : `virtual bool OnActivate(FScenoServiceRegistry& Registry) = 0;`
- methode `OnDeactivate` : `virtual void OnDeactivate() = 0;`

<a id="scenocorelaserildaparserh"></a>
### `ScenoCore/Laser/IldaParser.h`

- `type` `class SCENOCORE_API FScenoIldaParser`
- methode `Parse` : `static bool Parse(const TArray<uint8>& Data, FScenoLaserShow& OutShow, FString* OutError = nullptr);`
- methode `ParseFile` : `static bool ParseFile(const FString& FilePath, FScenoLaserShow& OutShow, FString* OutError = nullptr);`
- methode `ParseCsv` : `static bool ParseCsv(const FString& CsvText, FScenoLaserShow& OutShow, FString* OutError = nullptr);`

<a id="scenocorelaserscenolasershowh"></a>
### `ScenoCore/Laser/ScenoLaserShow.h`

- `type` `struct FScenoLaserPoint`
- propriete `Galvo` : `FVector2D Galvo = FVector2D::ZeroVector;`
- propriete `Color` : `FLinearColor Color = FLinearColor::White;`
- propriete `Intensity` : `float Intensity = 1.f;`
- `type` `struct FScenoLaserFrame`
- propriete `Points` : `TArray<FScenoLaserPoint> Points;`
- propriete `DurationMs` : `float DurationMs = 16.666f;`
- `type` `struct FScenoLaserShow`
- propriete `Frames` : `TArray<FScenoLaserFrame> Frames;`
- propriete `Fps` : `float Fps = 60.f;`
- propriete `SourceFormat` : `FString SourceFormat;`
- `type` `class FScenoLaserPlayer`

<a id="scenocorenetartnetreceiverh"></a>
### `ScenoCore/Net/ArtNetReceiver.h`

- `type` `struct FScenoArtNetDatagram`
- `type` `class SCENOCORE_API FScenoArtNetParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, FScenoArtNetDatagram& Out);`
- methode `BuildPoll` : `static int32 BuildPoll(uint8* Out, int32 Capacity);`
- methode `ReadOpCode` : `static uint16 ReadOpCode(const uint8* Data, int32 Size);`
- `type` `class SCENOCORE_API FScenoArtNetReceiver : public FScenoDmxReceiver`
- methode `FScenoArtNetReceiver` : `explicit FScenoArtNetReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse = 1, int32 InUniverseCount = 32);`
- methode `Start` : `bool Start(FString& OutError);`
- methode `ParsePacket` : `virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) override;`

<a id="scenocorenetdmxthreadh"></a>
### `ScenoCore/Net/DmxThread.h`

- `type` `class FSocket;`
- `type` `class FRunnableThread;`
- `type` `class FInternetAddr;`
- `type` `struct FIPv4Address;`
- `type` `class SCENOCORE_API FScenoDmxReceiver : public FRunnable`
- `type` `struct FStats`
- methode `Start` : `bool Start(const TArray<FIPv4Address>& MulticastGroups, FString& OutError);`
- methode `Stop` : `virtual void Stop() override;`
- methode `GetStats` : `FStats GetStats() const;`
- methode `GetApplyLatencySamples` : `void GetApplyLatencySamples(TArray<float>& Out) const;`
- methode `Init` : `virtual bool Init() override;`
- methode `Run` : `virtual uint32 Run() override;`
- methode `ParsePacket` : `virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) = 0;`
- methode `PushApplyLatency` : `void PushApplyLatency(double Milliseconds);`

<a id="scenocorenetsacnreceiverh"></a>
### `ScenoCore/Net/SacnReceiver.h`

- `type` `struct FScenoSacnDatagram`
- `type` `class SCENOCORE_API FScenoSacnParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, FScenoSacnDatagram& Out);`
- methode `GetMulticastAddress` : `static FIPv4Address GetMulticastAddress(int32 Universe);`
- `type` `class SCENOCORE_API FScenoSacnReceiver : public FScenoDmxReceiver`
- methode `FScenoSacnReceiver` : `explicit FScenoSacnReceiver(FScenoDmxBuffer& InBuffer, int32 InFirstUniverse = 1, int32 InUniverseCount = 32);`
- methode `Start` : `bool Start(FString& OutError);`
- methode `ParsePacket` : `virtual bool ParsePacket(const uint8* Data, int32 Size, double ReceiveSeconds) override;`

<a id="scenocorenetscenodmxbufferh"></a>
### `ScenoCore/Net/ScenoDmxBuffer.h`

- `type` `enum class EScenoDmxProtocol : uint8`
- `type` `struct FScenoDmxUniverse`
- methode `GetSlot` : `uint8 GetSlot(int32 Address1Based) const;`
- `type` `class SCENOCORE_API FScenoDmxBuffer`
- methode `Read` : `bool Read(int32 Universe, FScenoDmxUniverse& Out) const;`
- methode `ReadSlot` : `bool ReadSlot(int32 Universe, int32 Address1Based, uint8& OutValue) const;`
- methode `IsUniverseValid` : `bool IsUniverseValid(int32 Universe) const;`
- methode `GetValidUniverseCount` : `int32 GetValidUniverseCount() const;`
- `type` `struct FUniverseSlot`

<a id="scenocorenetscenodmxlogh"></a>
### `ScenoCore/Net/ScenoDmxLog.h`

- methode `DECLARE_LOG_CATEGORY_EXTERN` : `SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoDmx, Log, All);`

<a id="scenocoreprotocolcitpdriverh"></a>
### `ScenoCore/Protocol/CitpDriver.h`

- `type` `class FSocket;`
- `type` `class FRunnableThread;`
- `type` `struct FScenoCitpServer`
- `type` `struct FScenoCitpMessage`
- `type` `class SCENOCORE_API FScenoCitpParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, FScenoCitpMessage& Out);`
- methode `ParsePeerName` : `static bool ParsePeerName(const FScenoCitpMessage& Message, int32& OutLayerId, FString& OutName);`
- methode `BuildPeerInfoRequest` : `static int32 BuildPeerInfoRequest(uint8* Out, int32 Capacity, const TCHAR* Name);`
- methode `BuildPeerInfo` : `static int32 BuildPeerInfo(uint8* Out, int32 Capacity, int32 LayerId, const TCHAR* Name);`
- methode `BuildEmpty` : `static int32 BuildEmpty(uint8* Out, int32 Capacity, const TCHAR* Type);`
- `type` `class SCENOCORE_API FScenoCitpDriver : public IScenoProtocolDriver`
- methode `GetCapabilities` : `virtual TArray<FScenoCapability> GetCapabilities() const override;`
- methode `Start` : `virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) override;`
- methode `Stop` : `virtual void Stop() override;`
- methode `IsRunning` : `virtual bool IsRunning() const override;`
- methode `Send` : `virtual void Send(const FScenoMessage& Message) override;`
- methode `GetServers` : `TArray<FScenoCitpServer> GetServers() const;`
- methode `HandleMessage` : `void HandleMessage(const FScenoCitpMessage& CitpMessage, const FString& SenderAddress, double ReceiveSeconds);`
- methode `SendDiscovery` : `void SendDiscovery();`
- `type` `class FCitpReceiveThread* Runnable = nullptr;`
- methode `MergeServer` : `void MergeServer(const FString& Name, const FString& Address, int32 LayerId, double ReceiveSeconds);`

<a id="scenocoreprotocoliscenoprotocoldriverh"></a>
### `ScenoCore/Protocol/IScenoProtocolDriver.h`

- `type` `enum class EScenoDriverState : uint8`
- `type` `struct SCENOCORE_API FScenoCapability`
- propriete `Name` : `FName Name;`
- propriete `Description` : `FString Description;`
- propriete `Direction` : `FName Direction = TEXT("in");`
- propriete `Version` : `int32 Version = 1;`
- `type` `struct SCENOCORE_API FScenoDriverConfig`
- propriete `BindAddress` : `FString BindAddress = TEXT("0.0.0.0");`
- propriete `Port` : `int32 Port = 0;`
- propriete `bMulticast` : `bool bMulticast = false;`
- propriete `Extra` : `TMap<FName, FString> Extra;`
- `type` `struct SCENOCORE_API FScenoMessage`
- propriete `Protocol` : `FName Protocol;`
- propriete `Address` : `FString Address;`
- propriete `Attribute` : `FName Attribute;`
- propriete `NumericValue` : `float NumericValue = 0.f;`
- propriete `TextValue` : `FString TextValue;`
- propriete `Payload` : `TArray<uint8> Payload;`
- propriete `TimestampSeconds` : `double TimestampSeconds = 0.0;`
- `type` `class SCENOCORE_API IScenoProtocolDriver`
- methode `GetProtocolId` : `virtual FName GetProtocolId() const = 0;`
- methode `GetVersion` : `virtual FString GetVersion() const = 0;`
- methode `GetCapabilities` : `virtual TArray<FScenoCapability> GetCapabilities() const = 0;`
- methode `Start` : `virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) = 0;`
- methode `Stop` : `virtual void Stop() = 0;`
- methode `IsRunning` : `virtual bool IsRunning() const = 0;`
- methode `GetState` : `virtual EScenoDriverState GetState() const = 0;`
- methode `Send` : `virtual void Send(const FScenoMessage& Message) = 0;`
- methode `OnMessage` : `virtual FScenoProtocolMessageEvent& OnMessage() = 0;`
- methode `TEXT` : `case EScenoDriverState::Created: return TEXT("Created");`
- methode `TEXT` : `case EScenoDriverState::Started: return TEXT("Started");`
- methode `TEXT` : `case EScenoDriverState::Stopped: return TEXT("Stopped");`
- methode `TEXT` : `case EScenoDriverState::Error: return TEXT("Error");`
- methode `TEXT` : `default: return TEXT("?");`

<a id="scenocoreprotocoloscdriverh"></a>
### `ScenoCore/Protocol/OscDriver.h`

- `type` `class FSocket;`
- `type` `class FRunnableThread;`
- `type` `struct FScenoOscArgument`
- `type` `enum class EType : uint8`
- `type` `struct FScenoOscMessage`
- methode `GetNumericValue` : `float GetNumericValue() const;`
- `type` `class SCENOCORE_API FScenoOscParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out);`
- methode `BuildMessage` : `static int32 BuildMessage(uint8* Out, int32 Capacity, const TCHAR* Address, float Value);`
- methode `BuildStringMessage` : `static int32 BuildStringMessage(uint8* Out, int32 Capacity, const TCHAR* Address, const TCHAR* Text);`
- methode `BuildBundle` : `static int32 BuildBundle(uint8* Out, int32 Capacity, const uint8* MessageData, int32 MessageSize, uint64 Timetag = 1);`
- methode `IsBundle` : `static bool IsBundle(const uint8* Data, int32 Size);`
- methode `ParseOne` : `static bool ParseOne(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out, int32 Depth);`
- methode `ReadOscString` : `static FString ReadOscString(const uint8* Data, int32 Size, int32& Offset);`
- `type` `class SCENOCORE_API FScenoOscDriver : public IScenoProtocolDriver`
- methode `GetCapabilities` : `virtual TArray<FScenoCapability> GetCapabilities() const override;`
- methode `Start` : `virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) override;`
- methode `Stop` : `virtual void Stop() override;`
- methode `IsRunning` : `virtual bool IsRunning() const override;`
- methode `Send` : `virtual void Send(const FScenoMessage& Message) override;`
- methode `AddMapping` : `void AddMapping(const FString& OscAddress, FName Attribute);`
- methode `ResolveAttribute` : `FName ResolveAttribute(const FString& OscAddress) const;`
- methode `GetP99DispatchLatencyMs` : `float GetP99DispatchLatencyMs() const;`
- methode `DispatchMessage` : `void DispatchMessage(const FScenoOscMessage& OscMessage, double ReceiveSeconds);`
- `type` `class FOscReceiveThread* Runnable = nullptr;`
- methode `PushDispatchLatency` : `void PushDispatchLatency(double Milliseconds);`

<a id="scenocoreprotocolscenoprotocolregistryh"></a>
### `ScenoCore/Protocol/ScenoProtocolRegistry.h`

- `type` `struct FScenoRegisteredDriver`
- `type` `class SCENOCORE_API FScenoProtocolRegistryCore`
- methode `RegisterDriver` : `bool RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FName SourceModule, FString& OutError);`
- methode `UnregisterDriver` : `bool UnregisterDriver(FName ProtocolId);`
- methode `FindDriver` : `TSharedPtr<IScenoProtocolDriver> FindDriver(FName ProtocolId) const;`
- methode `GetDriverIds` : `TArray<FName> GetDriverIds() const;`
- methode `StartDriver` : `bool StartDriver(FName ProtocolId, const FScenoDriverConfig& Config, FString& OutError);`
- methode `StopDriver` : `void StopDriver(FName ProtocolId);`
- methode `StopAll` : `void StopAll();`
- methode `StartAll` : `int32 StartAll(const FScenoDriverConfig& Config);`
- methode `GetCapabilities` : `TArray<FScenoCapability> GetCapabilities() const;`
- methode `GetCapabilitiesOf` : `TArray<FScenoCapability> GetCapabilitiesOf(FName ProtocolId) const;`
- methode `GetState` : `EScenoDriverState GetState(FName ProtocolId) const;`
- methode `LogTransition` : `void LogTransition(const FScenoRegisteredDriver& Entry, EScenoDriverState From, EScenoDriverState To) const;`
- methode `RegisterFactory` : `SCENOCORE_API void RegisterFactory(FName ProtocolId, const FString& ModuleName, FScenoDriverFactory Factory);`
- methode `UnregisterFactory` : `SCENOCORE_API void UnregisterFactory(FName ProtocolId);`
- methode `CreateAllDrivers` : `SCENOCORE_API TArray<TSharedPtr<IScenoProtocolDriver>> CreateAllDrivers();`
- methode `GetFactoryIds` : `SCENOCORE_API TArray<FName> GetFactoryIds();`
- `type` `class SCENOCORE_API UScenoProtocolRegistry : public UGameInstanceSubsystem`
- methode `Initialize` : `virtual void Initialize(FSubsystemCollectionBase& Collection) override;`
- methode `Deinitialize` : `virtual void Deinitialize() override;`
- methode `RegisterDriver` : `bool RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FString& OutError);`
- methode `UnregisterDriver` : `bool UnregisterDriver(FName ProtocolId);`
- methode `LoadPluginDrivers` : `int32 LoadPluginDrivers();`
- methode `StartAll` : `int32 StartAll();`
- methode `StopAll` : `void StopAll();`

<a id="scenocoresafetyscenosafetyzoneh"></a>
### `ScenoCore/Safety/ScenoSafetyZone.h`

- `type` `enum class EScenoSafetyZoneType : uint8`
- `type` `struct FScenoSafetyZone`
- propriete `Name` : `FString Name;`
- propriete `Type` : `EScenoSafetyZoneType Type = EScenoSafetyZoneType::Public;`
- propriete `Center` : `FVector Center = FVector::ZeroVector;`
- propriete `HalfExtents` : `FVector HalfExtents = FVector(100.f);`

<a id="scenocorescenocorelogh"></a>
### `ScenoCore/ScenoCoreLog.h`

- methode `DECLARE_LOG_CATEGORY_EXTERN` : `SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoCore, Log, All);`

<a id="scenocorescenodependencygraphh"></a>
### `ScenoCore/ScenoDependencyGraph.h`

- `type` `struct SCENOCORE_API FScenoDependencyGraphUtils`
- methode `ComputeActivationOrder` : `static bool ComputeActivationOrder(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutOrder, FString& OutError);`
- methode `FindCycle` : `static bool FindCycle(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutCycle);`
- methode `DescribeOrder` : `static FString DescribeOrder(const TArray<FName>& Order);`

<a id="scenocorescenoextensionfactoryh"></a>
### `ScenoCore/ScenoExtensionFactory.h`

- `type` `class IScenoExtension;`
- `type` `class SCENOCORE_API FScenoExtensionFactories`
- methode `RegisterFactory` : `static void RegisterFactory(FName ExtensionId, FScenoExtensionFactory Factory);`
- methode `UnregisterFactory` : `static void UnregisterFactory(FName ExtensionId);`
- methode `Create` : `static TSharedPtr<IScenoExtension> Create(FName ExtensionId);`
- methode `HasFactory` : `static bool HasFactory(FName ExtensionId);`
- methode `GetRegisteredIds` : `static TArray<FName> GetRegisteredIds();`
- methode `Reset` : `static void Reset();`

<a id="scenocoretrackingpsnparserh"></a>
### `ScenoCore/Tracking/PsnParser.h`

- `type` `enum class EScenoPsnUpAxis : uint8`
- `type` `struct FScenoPsnTracker`
- `type` `struct FScenoPsnFrame`
- `type` `class SCENOCORE_API FScenoPsnParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, FScenoPsnFrame& OutFrame);`

<a id="scenocoretrackingrttrpmparserh"></a>
### `ScenoCore/Tracking/RttrpmParser.h`

- `type` `struct FScenoRttrpmTrackable`
- `type` `struct FScenoRttrpmFrame`
- `type` `class SCENOCORE_API FScenoRttrpmParser`
- methode `Parse` : `static bool Parse(const uint8* Data, int32 Size, FScenoRttrpmFrame& OutFrame);`

<a id="scenocoretrackingscenolivelinksourceh"></a>
### `ScenoCore/Tracking/ScenoLiveLinkSource.h`

- `type` `class ILiveLinkClient;`
- `type` `class SCENOCORE_API FScenoLiveLinkSource : public ILiveLinkSource`
- methode `GetLiveLinkClient` : `static ILiveLinkClient* GetLiveLinkClient();`
- methode `ReceiveClient` : `virtual void ReceiveClient(ILiveLinkClient* InClient, FGuid InSourceGuid) override;`
- methode `IsSourceStillValid` : `virtual bool IsSourceStillValid() const override;`
- methode `RequestSourceShutdown` : `virtual bool RequestSourceShutdown() override;`
- methode `GetSourceType` : `virtual FText GetSourceType() const override;`
- methode `GetSourceMachineName` : `virtual FText GetSourceMachineName() const override;`
- methode `GetSourceStatus` : `virtual FText GetSourceStatus() const override;`
- methode `PublishTransform` : `bool PublishTransform(FName Subject, const FTransform& Transform, double WorldTimeSeconds);`
- methode `GetStatusText` : `FString GetStatusText() const;`
- methode `RemoveSubjects` : `void RemoveSubjects();`

<a id="scenocoretrackingscenotrackinglogh"></a>
### `ScenoCore/Tracking/ScenoTrackingLog.h`

- methode `DECLARE_LOG_CATEGORY_EXTERN` : `SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoTracking, Log, All);`
- methode `DECLARE_LOG_CATEGORY_EXTERN` : `SCENOCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogScenoVideo, Log, All);`

<a id="scenocoretrackingscenotrackingsampleh"></a>
### `ScenoCore/Tracking/ScenoTrackingSample.h`

- methode `FQuat` : `return FQuat(-Axis, Angle);`
- `type` `struct FScenoTrackedSample`

<a id="scenocoretrackingscenoudpreceiverh"></a>
### `ScenoCore/Tracking/ScenoUdpReceiver.h`

- `type` `class FSocket;`
- `type` `class FRunnableThread;`
- `type` `class SCENOCORE_API FScenoUdpReceiver : public FRunnable`
- methode `Start` : `bool Start(FString& OutError);`
- methode `Stop` : `virtual void Stop() override;`
- methode `GetCpuFraction` : `float GetCpuFraction() const;`
- methode `Init` : `virtual bool Init() override;`
- methode `Run` : `virtual uint32 Run() override;`

<a id="scenocoretrackinguscenotrackingsubsystemh"></a>
### `ScenoCore/Tracking/UScenoTrackingSubsystem.h`

- `type` `class FArchive;`
- `type` `struct FScenoTrackingStats`
- propriete `ActiveTrackers` : `int32 ActiveTrackers = 0;`
- propriete `PsnPackets` : `int64 PsnPackets = 0;`
- propriete `RttrpmPackets` : `int64 RttrpmPackets = 0;`
- propriete `MalformedPackets` : `int64 MalformedPackets = 0;`
- propriete `ModelUpdates` : `int64 ModelUpdates = 0;`
- propriete `SceneUpdates` : `int64 SceneUpdates = 0;`
- propriete `ModelLatencyMeanMs` : `float ModelLatencyMeanMs = 0.f;`
- propriete `ModelLatencyP99Ms` : `float ModelLatencyP99Ms = 0.f;`
- propriete `ModelLatencyMaxMs` : `float ModelLatencyMaxMs = 0.f;`
- propriete `SceneLatencyMeanMs` : `float SceneLatencyMeanMs = 0.f;`
- propriete `SceneLatencyP99Ms` : `float SceneLatencyP99Ms = 0.f;`
- propriete `SceneLatencyMaxMs` : `float SceneLatencyMaxMs = 0.f;`
- propriete `BoundTrackers` : `int32 BoundTrackers = 0;`
- propriete `bRecording` : `bool bRecording = false;`
- propriete `bReplaying` : `bool bReplaying = false;`
- propriete `RecordedSamples` : `int32 RecordedSamples = 0;`
- propriete `ReplayedSamples` : `int32 ReplayedSamples = 0;`
- propriete `LiveLinkSubjects` : `int32 LiveLinkSubjects = 0;`
- propriete `LiveLinkFrames` : `int64 LiveLinkFrames = 0;`
- `type` `class SCENOCORE_API UScenoTrackingSubsystem : public UTickableWorldSubsystem`
- methode `Initialize` : `virtual void Initialize(FSubsystemCollectionBase& Collection) override;`
- methode `Deinitialize` : `virtual void Deinitialize() override;`
- methode `Tick` : `virtual void Tick(float DeltaTime) override;`
- methode `GetStatId` : `virtual TStatId GetStatId() const override;`
- methode `IsTickable` : `virtual bool IsTickable() const override;`
- methode `StartReceivers` : `bool StartReceivers(int32 PsnPort, int32 RttrpmPort);`
- methode `StopReceivers` : `void StopReceivers();`
- methode `BindTracker` : `void BindTracker(FName Key, TFunction<void(const FTransform&)> Callback);`
- methode `GetTrackerTransform` : `FTransform GetTrackerTransform(FName Key, bool& bOutValid) const;`
- methode `GetTrackerCount` : `int32 GetTrackerCount() const;`
- methode `GetFirstTrackerKey` : `FName GetFirstTrackerKey() const;`
- methode `GetStats` : `FScenoTrackingStats GetStats() const;`
- methode `ResetStats` : `void ResetStats();`
- methode `StartRecording` : `bool StartRecording(const FString& Path);`
- methode `StopRecording` : `void StopRecording();`
- methode `StartReplay` : `bool StartReplay(const FString& Path);`
- methode `StopReplay` : `void StopReplay();`
- methode `SetSourceZUp` : `void SetSourceZUp(bool bInSourceZUp);`
- propriete `bPublishToLiveLink` : `bool bPublishToLiveLink = true;`
- propriete `PredictionMs` : `float PredictionMs = 0.f;`
- propriete `SmoothingHalfLifeMs` : `float SmoothingHalfLifeMs = 0.f;`
- propriete `OnTrackerUpdated` : `FScenoTrackerUpdated OnTrackerUpdated;`
- `type` `struct FTrackerState`
- `type` `struct FPendingApply`
- `type` `struct FReplaySample`
- methode `OnPsnDatagram` : `void OnPsnDatagram(const uint8* Data, int32 Size, double ReceiveSeconds);`
- methode `OnRttrpmDatagram` : `void OnRttrpmDatagram(const uint8* Data, int32 Size, double ReceiveSeconds);`
- methode `StoreSample` : `void StoreSample(const FScenoTrackedSample& Sample, bool bFromReplay);`
- methode `FindOrAddSlot` : `int32 FindOrAddSlot(FName Key);`
- methode `ApplyToScene` : `void ApplyToScene(float DeltaTime);`
- methode `AdvanceReplay` : `void AdvanceReplay();`
- methode `EnsureLiveLink` : `void EnsureLiveLink();`
- methode `ShutdownLiveLink` : `void ShutdownLiveLink();`
- methode `PushModelLatency` : `void PushModelLatency(float Milliseconds);`
- methode `PushSceneLatency` : `void PushSceneLatency(float Milliseconds);`
- methode `GetStatsUnlocked` : `FScenoTrackingStats GetStatsUnlocked() const;`

<a id="scenocoreuscenobeamcomponenth"></a>
### `ScenoCore/UScenoBeamComponent.h`

- `type` `class UStaticMeshComponent;`
- `type` `class USpotLightComponent;`
- `type` `class UMaterialInstanceDynamic;`
- `type` `class SCENOCORE_API UScenoBeamComponent : public USceneComponent`
- propriete `Optics` : `FScenoOptics Optics;`
- methode `ApplyOptics` : `void ApplyOptics();`
- propriete `bEnableRealLight` : `bool bEnableRealLight = true;`
- propriete `HazeOpacity` : `float HazeOpacity = 0.35f;`
- methode `SetHazeOpacity` : `void SetHazeOpacity(float InOpacity);`
- methode `OnRegister` : `virtual void OnRegister() override;`

<a id="scenocoreuscenocoreblueprintlibraryh"></a>
### `ScenoCore/UScenoCoreBlueprintLibrary.h`

- `type` `class SCENOCORE_API UScenoCoreBlueprintLibrary : public UBlueprintFunctionLibrary`
- methode `LoadScenoExtension` : `static bool LoadScenoExtension(FName ExtensionId);`
- methode `UnloadScenoExtension` : `static bool UnloadScenoExtension(FName ExtensionId);`
- methode `GetLoadedScenoExtensions` : `static TArray<FName> GetLoadedScenoExtensions();`
- methode `GetDiscoveredScenoExtensions` : `static TArray<FName> GetDiscoveredScenoExtensions();`
- methode `IsScenoExtensionActive` : `static bool IsScenoExtensionActive(FName ExtensionId);`

<a id="scenocoreuscenodmxsubsystemh"></a>
### `ScenoCore/UScenoDmxSubsystem.h`

- `type` `struct FScenoDmxStats`
- propriete `UniversesWithData` : `int32 UniversesWithData = 0;`
- propriete `ModelAppliedFrames` : `int64 ModelAppliedFrames = 0;`
- propriete `SceneAppliedFrames` : `int64 SceneAppliedFrames = 0;`
- propriete `ReceivedPackets` : `int64 ReceivedPackets = 0;`
- propriete `MalformedPackets` : `int64 MalformedPackets = 0;`
- propriete `LostSequences` : `int32 LostSequences = 0;`
- propriete `TornReads` : `int64 TornReads = 0;`
- propriete `ModelLatencyMeanMs` : `float ModelLatencyMeanMs = 0.f;`
- propriete `ModelLatencyP99Ms` : `float ModelLatencyP99Ms = 0.f;`
- propriete `ModelLatencyMaxMs` : `float ModelLatencyMaxMs = 0.f;`
- propriete `LastLatencyMs` : `float LastLatencyMs = 0.f;`
- propriete `MaxLatencyMs` : `float MaxLatencyMs = 0.f;`
- propriete `P99LatencyMs` : `float P99LatencyMs = 0.f;`
- propriete `MeanLatencyMs` : `float MeanLatencyMs = 0.f;`
- propriete `ReceiverCpuSacn` : `float ReceiverCpuSacn = 0.f;`
- propriete `ReceiverCpuArtNet` : `float ReceiverCpuArtNet = 0.f;`
- propriete `BoundTargets` : `int32 BoundTargets = 0;`
- `type` `class SCENOCORE_API UScenoDmxSubsystem : public UTickableWorldSubsystem`
- methode `Initialize` : `virtual void Initialize(FSubsystemCollectionBase& Collection) override;`
- methode `Deinitialize` : `virtual void Deinitialize() override;`
- methode `Tick` : `virtual void Tick(float DeltaTime) override;`
- methode `GetStatId` : `virtual TStatId GetStatId() const override;`
- methode `StartReceivers` : `bool StartReceivers();`
- methode `StopReceivers` : `void StopReceivers();`
- methode `MapChannel` : `void MapChannel(int32 Universe, int32 Address, FName Target);`
- methode `BindTarget` : `void BindTarget(FName Target, TFunction<void(uint8)> Callback);`
- methode `ClearPatch` : `void ClearPatch();`
- methode `GetChannelValue` : `uint8 GetChannelValue(int32 Universe, int32 Address) const;`
- methode `GetTargetValue` : `uint8 GetTargetValue(FName Target) const;`
- methode `GetModelAppliedFrames` : `int64 GetModelAppliedFrames() const;`
- methode `GetStats` : `FScenoDmxStats GetStats() const;`
- methode `ResetStats` : `void ResetStats();`
- propriete `OnChannelApplied` : `FScenoDmxChannelApplied OnChannelApplied;`
- propriete `FirstUniverse` : `int32 FirstUniverse = 1;`
- propriete `UniverseCount` : `int32 UniverseCount = 32;`
- `type` `struct FHotPatch`
- `type` `struct FChannelTarget`
- methode `OnReceivedFrame` : `void OnReceivedFrame(int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds);`
- methode `SyncTargets` : `void SyncTargets();`
- methode `PublishPatches` : `void PublishPatches();`
- methode `EnsureTarget` : `int32 EnsureTarget(FName Target, int32 Universe, int32 Address);`

<a id="scenocoreuscenofixturecomponenth"></a>
### `ScenoCore/UScenoFixtureComponent.h`

- `type` `class SCENOCORE_API UScenoFixtureComponent : public UActorComponent`
- propriete `EntityId` : `FScenoEntityId EntityId;`

<a id="scenocoreuscenolasercomponenth"></a>
### `ScenoCore/UScenoLaserComponent.h`

- `type` `class USpotLightComponent;`
- `type` `class UMaterialInstanceDynamic;`
- `type` `class UStaticMeshComponent;`
- `type` `class UInstancedStaticMeshComponent;`
- `type` `class SCENOCORE_API UScenoLaserComponent : public USceneComponent`
- propriete `PowerWatts` : `float PowerWatts = 1.f;`
- propriete `DivergenceDeg` : `float DivergenceDeg = 1.f;`
- propriete `BeamColor` : `FLinearColor BeamColor = FLinearColor(0.f, 1.f, 0.f, 1.f);`
- propriete `ScanAngleDeg` : `float ScanAngleDeg = 60.f;`
- propriete `GalvoSpeed` : `float GalvoSpeed = 30000.f;`
- propriete `CurrentFrame` : `FScenoLaserFrame CurrentFrame;`
- propriete `bEnableRealLight` : `bool bEnableRealLight = true;`
- propriete `ProjectionDistanceCm` : `float ProjectionDistanceCm = 1200.f;`
- propriete `PointSizeCm` : `float PointSizeCm = 40.f;`
- methode `SetFrame` : `void SetFrame(const FScenoLaserFrame& InFrame);`
- methode `SetShow` : `void SetShow(const FScenoLaserShow& InShow);`
- methode `ApplyTimecode` : `void ApplyTimecode(float TimeSeconds);`
- methode `ResetTimecodeStats` : `void ResetTimecodeStats();`
- methode `ApplyLaser` : `void ApplyLaser();`
- methode `GalvoToWorld` : `static FVector GalvoToWorld(const FVector2D& Galvo, float DistanceCm);`
- methode `OnRegister` : `virtual void OnRegister() override;`
- propriete `Show` : `FScenoLaserShow Show;`
- methode `RebuildPoints` : `void RebuildPoints();`
- propriete `RenderedPointCount` : `int32 RenderedPointCount = 0;`

<a id="scenocoreuscenoscenesubsystemh"></a>
### `ScenoCore/UScenoSceneSubsystem.h`

- `type` `class SCENOCORE_API UScenoSceneSubsystem : public UWorldSubsystem`
- methode `Initialize` : `virtual void Initialize(FSubsystemCollectionBase& Collection) override;`
- methode `Deinitialize` : `virtual void Deinitialize() override;`
- methode `SpawnEntity` : `FScenoEntityId SpawnEntity(const FScenoTransform& LocalTransform, FScenoEntityId Parent = FScenoEntityId());`
- methode `RemoveEntity` : `void RemoveEntity(FScenoEntityId Id);`
- methode `AttachEntity` : `bool AttachEntity(FScenoEntityId Child, FScenoEntityId Parent);`
- methode `GetWorldTransform` : `FTransform GetWorldTransform(FScenoEntityId Id);`
- methode `QuerySphere` : `TArray<FScenoEntityId> QuerySphere(const FVector& Center, float Radius) const;`
- methode `QueryBox` : `TArray<FScenoEntityId> QueryBox(const FBox& Box) const;`
- methode `QueryRay` : `TArray<FScenoEntityId> QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance) const;`
- propriete `OnSceneChanged` : `FScenoSceneChangedSignature OnSceneChanged;`
- methode `GetEntityCount` : `int32 GetEntityCount() const;`

<a id="scenocoreuscenostaticmeshcomponenth"></a>
### `ScenoCore/UScenoStaticMeshComponent.h`

- `type` `class SCENOCORE_API UScenoStaticMeshComponent : public UStaticMeshComponent`
- methode `IsNaniteEnabled` : `bool IsNaniteEnabled() const;`

<a id="scenocorevideoscenosurfacequadh"></a>
### `ScenoCore/Video/ScenoSurfaceQuad.h`

- `type` `struct SCENOCORE_API FScenoSurfaceQuad`
- methode `SetCorner` : `void SetCorner(int32 Index, const FVector& Point);`
- methode `GetCorner` : `FVector GetCorner(int32 Index) const;`
- methode `IsValid` : `bool IsValid() const;`
- methode `UVToPoint` : `FVector UVToPoint(const FVector2D& UV) const;`
- methode `PointToUV` : `bool PointToUV(const FVector& Point, FVector2D& OutUV) const;`
- methode `GetRoundTripErrorCm` : `float GetRoundTripErrorCm() const;`
- methode `GetMaxCornerDistance` : `float GetMaxCornerDistance(const FScenoSurfaceQuad& Other) const;`
- methode `Serialize` : `FString Serialize() const;`
- methode `Deserialize` : `static bool Deserialize(const FString& Value, FScenoSurfaceQuad& OutQuad);`

<a id="scenocorevideoscenovideobufferh"></a>
### `ScenoCore/Video/ScenoVideoBuffer.h`

- `type` `class UTexture2D;`
- `type` `class SCENOCORE_API FScenoVideoBufferCore`
- methode `Configure` : `void Configure(int32 InWidth, int32 InHeight, int32 InBytesPerPixel);`
- methode `AcquireWriteBuffer` : `uint8* AcquireWriteBuffer();`
- methode `Publish` : `void Publish();`
- methode `AcquireReadBuffer` : `const uint8* AcquireReadBuffer(int32& OutSlot);`
- methode `ReleaseReadBuffer` : `void ReleaseReadBuffer(int32 InSlot);`
- methode `ResetCounters` : `void ResetCounters();`
- `type` `class SCENOCORE_API FScenoVideoSink`
- methode `SetFormat` : `bool SetFormat(int32 InWidth, int32 InHeight);`
- methode `PushFrame` : `bool PushFrame(const uint8* Bgra, int32 InWidth, int32 InHeight, double SourceSeconds);`
- methode `FlushToTexture` : `bool FlushToTexture();`
- methode `CopyLatestFrame` : `bool CopyLatestFrame(TArray<uint8>& OutBgra, int32& OutWidth, int32& OutHeight);`
- methode `GetMeanLatencyMs` : `float GetMeanLatencyMs() const;`
- `type` `struct FUploadSlot`
- methode `EnsureUploadSlots` : `void EnsureUploadSlots();`
- methode `ReleaseUploadSlots` : `void ReleaseUploadSlots();`
- methode `SaveBmp` : `SCENOCORE_API bool SaveBmp(const FString& Path, const uint8* Bgra, int32 Width, int32 Height);`
- methode `BuildTestPattern` : `SCENOCORE_API void BuildTestPattern(uint8* Bgra, int32 Width, int32 Height);`

<a id="scenocorevideoscenovideosourcesh"></a>
### `ScenoCore/Video/ScenoVideoSources.h`

- `type` `class FRunnableThread;`
- `type` `class SCENOCORE_API IScenoVideoSource`
- methode `GetName` : `virtual FName GetName() const = 0;`
- methode `GetStatus` : `virtual FString GetStatus() const = 0;`
- methode `IsAvailable` : `virtual bool IsAvailable() const = 0;`
- methode `Start` : `virtual bool Start(FString& OutError) = 0;`
- methode `Stop` : `virtual void Stop() = 0;`
- methode `GetSink` : `virtual FScenoVideoSink& GetSink() = 0;`
- `type` `class SCENOCORE_API FScenoNdiReceiver : public IScenoVideoSource`
- methode `Discover` : `bool Discover(FString& OutRuntimePath);`
- methode `GetStatus` : `virtual FString GetStatus() const override;`
- methode `IsAvailable` : `virtual bool IsAvailable() const override;`
- methode `Start` : `virtual bool Start(FString& OutError) override;`
- methode `Stop` : `virtual void Stop() override;`
- `type` `class SCENOCORE_API FScenoSpoutReceiver : public IScenoVideoSource`
- methode `Discover` : `bool Discover(FString& OutRuntimePath);`
- methode `GetStatus` : `virtual FString GetStatus() const override;`
- methode `IsAvailable` : `virtual bool IsAvailable() const override;`
- methode `Start` : `virtual bool Start(FString& OutError) override;`
- methode `Stop` : `virtual void Stop() override;`
- `type` `class SCENOCORE_API FScenoSyntheticVideoSource : public IScenoVideoSource, public FRunnable`
- methode `GetStatus` : `virtual FString GetStatus() const override;`
- methode `Start` : `virtual bool Start(FString& OutError) override;`
- methode `Stop` : `virtual void Stop() override;`
- methode `GetMeanGenerateMs` : `float GetMeanGenerateMs() const;`
- methode `GetCpuFraction` : `float GetCpuFraction() const;`
- methode `Init` : `virtual bool Init() override;`
- methode `Run` : `virtual uint32 Run() override;`
- methode `BuildBasePattern` : `void BuildBasePattern();`

<a id="scenocorevideouscenovideosurfacecomponenth"></a>
### `ScenoCore/Video/UScenoVideoSurfaceComponent.h`

- `type` `class UTexture2D;`
- `type` `class SCENOCORE_API UScenoVideoSurfaceComponent : public USceneComponent`
- propriete `SurfaceResolution` : `FIntPoint SurfaceResolution = FIntPoint(512, 288);`
- propriete `EdgeFeather` : `float EdgeFeather = 0.f;`
- propriete `BlendWeight` : `float BlendWeight = 1.f;`
- propriete `BackgroundColor` : `FLinearColor BackgroundColor = FLinearColor::Black;`
- propriete `MappingKey` : `FString MappingKey = TEXT("LedWall0");`
- methode `SetCorners` : `void SetCorners(const TArray<FVector>& InCorners);`
- methode `GetCorners` : `TArray<FVector> GetCorners() const;`
- methode `SetSourceUVCorner` : `void SetSourceUVCorner(int32 Index, FVector2D UV);`
- methode `GetSourceUVCorner` : `FVector2D GetSourceUVCorner(int32 Index) const;`
- methode `SetSourceFrame` : `void SetSourceFrame(const uint8* Bgra, int32 InWidth, int32 InHeight);`
- methode `RebuildWarpedTexture` : `void RebuildWarpedTexture();`
- methode `WorldToSurfaceUV` : `FVector2D WorldToSurfaceUV(FVector WorldPoint) const;`
- methode `CalibrateToMire` : `float CalibrateToMire(const TArray<FVector>& MireCorners);`
- methode `SaveMapping` : `bool SaveMapping();`
- methode `LoadMapping` : `bool LoadMapping();`
- methode `SerializeMapping` : `FString SerializeMapping() const;`
- methode `DeserializeMapping` : `bool DeserializeMapping(const FString& Value);`
- methode `EnsureTexture` : `void EnsureTexture();`

<a id="scenodatabindingscenochangebush"></a>
### `ScenoData/Binding/ScenoChangeBus.h`

- `type` `class SCENODATA_API FScenoChangeBus`
- methode `MakeChannel` : `static FName MakeChannel(EScenoEntityKind Kind, const FString& EntityId);`
- methode `Subscribe` : `FDelegateHandle Subscribe(FName Channel, FScenoChangeDelegate::FDelegate Delegate);`
- methode `Unsubscribe` : `void Unsubscribe(FName Channel, FDelegateHandle Handle);`
- methode `Publish` : `bool Publish(const FScenoChangeSet& ChangeSet);`
- methode `ResetStats` : `void ResetStats();`
- methode `ClearSubscriptions` : `void ClearSubscriptions();`
- methode `DispatchTo` : `void DispatchTo(FName Channel, const FScenoChangeSet& ChangeSet);`
- `type` `class SCENODATA_API UScenoChangeBus : public UGameInstanceSubsystem`
- methode `Get` : `static UScenoChangeBus* Get(const UObject* WorldContextObject);`

<a id="scenodatabindingscenochangeseth"></a>
### `ScenoData/Binding/ScenoChangeSet.h`

- `type` `enum class EScenoEntityKind : uint8`
- `type` `enum class EScenoChangeOrigin : uint8`
- `type` `struct SCENODATA_API FScenoFieldChange`
- propriete `Field` : `FName Field;`
- propriete `OldValue` : `FString OldValue;`
- propriete `NewValue` : `FString NewValue;`
- `type` `struct SCENODATA_API FScenoEntityEdit`
- propriete `EntityId` : `FString EntityId;`
- propriete `Changes` : `TArray<FScenoFieldChange> Changes;`
- `type` `struct SCENODATA_API FScenoChangeSet`
- propriete `TransactionId` : `FGuid TransactionId;`
- propriete `Kind` : `EScenoEntityKind Kind = EScenoEntityKind::Fixture;`
- propriete `Origin` : `EScenoChangeOrigin Origin = EScenoChangeOrigin::System;`
- propriete `Entities` : `TArray<FScenoEntityEdit> Entities;`
- propriete `Revision` : `int32 Revision = 0;`

<a id="scenodatabindingscenocommandh"></a>
### `ScenoData/Binding/ScenoCommand.h`

- `type` `class FScenoDatabase;`
- `type` `class FScenoChangeBus;`
- `type` `class FScenoUndoStack;`
- `type` `enum class EScenoCommandStatus : uint8`
- `type` `class SCENODATA_API FScenoFixtureCommands`

<a id="scenodatabindingscenorenderthrottleh"></a>
### `ScenoData/Binding/ScenoRenderThrottle.h`

- `type` `struct FScenoRefreshBatch`
- `type` `class SCENODATA_API FScenoRenderThrottle`
- methode `FScenoRenderThrottle` : `explicit FScenoRenderThrottle(FRefreshDelegate InRefresh = FRefreshDelegate());`
- methode `Record` : `void Record(const FScenoChangeSet& ChangeSet);`
- methode `Tick` : `bool Tick(uint64 FrameNumber);`
- methode `Flush` : `void Flush();`
- methode `Refresh` : `void Refresh();`

<a id="scenodatabindingscenoundostackh"></a>
### `ScenoData/Binding/ScenoUndoStack.h`

- `type` `class FScenoDatabase;`
- `type` `class FScenoChangeBus;`
- `type` `class SCENODATA_API FScenoUndoStack`
- methode `Record` : `void Record(const FScenoChangeSet& Applied);`
- methode `Undo` : `bool Undo(FString& OutError);`
- methode `Redo` : `bool Redo(FString& OutError);`
- methode `Clear` : `void Clear();`
- methode `ApplyAndPublish` : `bool ApplyAndPublish(const FScenoChangeSet& Applied, bool bUseOldValues, FString& OutError);`

<a id="scenodatadbscenodatabaseh"></a>
### `ScenoData/Db/ScenoDatabase.h`

- `type` `class FScenoTransaction;`
- `type` `class SCENODATA_API FScenoDatabase`
- methode `Open` : `bool Open(const FString& InFilename, FString& OutError);`
- methode `OpenAtVersion` : `bool OpenAtVersion(const FString& InFilename, int32 MigrateToVersion, FString& OutError);`
- methode `Close` : `void Close();`
- methode `GetSchemaVersion` : `int32 GetSchemaVersion();`
- methode `GetSoftwareSchemaVersion` : `static int32 GetSoftwareSchemaVersion();`
- methode `MigrateTo` : `bool MigrateTo(int32 TargetVersion, FString& OutError);`
- methode `RunIntegrityCheck` : `bool RunIntegrityCheck(FString& OutError);`
- methode `Checkpoint` : `bool Checkpoint(FString& OutError);`
- methode `CreateSnapshot` : `bool CreateSnapshot(const FString& TargetPath, FString& OutError);`
- methode `GetPragmaValue` : `FString GetPragmaValue(const TCHAR* PragmaName);`
- methode `ApplyPragmas` : `bool ApplyPragmas(FString& OutError);`
- methode `OpenInternal` : `bool OpenInternal(const FString& InFilename, int32 MigrateToVersion, FString& OutError);`
- methode `EnsureMigrationTable` : `bool EnsureMigrationTable(FString& OutError);`
- methode `BackupBeforeMigration` : `bool BackupBeforeMigration(int32 FromVersion, FString& OutError);`

<a id="scenodatadbscenotransactionh"></a>
### `ScenoData/Db/ScenoTransaction.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoTransaction`
- methode `FScenoTransaction` : `explicit FScenoTransaction(FScenoDatabase& InDatabase);`
- methode `Commit` : `bool Commit();`
- methode `Rollback` : `void Rollback();`

<a id="scenodatareposcenocablerepoh"></a>
### `ScenoData/Repo/ScenoCableRepo.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoCableRepo`
- methode `Create` : `bool Create(FScenoCable& InOutCable);`
- methode `Update` : `bool Update(const FScenoCable& Cable);`
- methode `GetById` : `bool GetById(const FString& Id, FScenoCable& OutCable);`
- methode `Delete` : `bool Delete(const FString& Id);`
- methode `ListByProject` : `int32 ListByProject(const FString& ProjectId, TArray<FScenoCable>& OutCables);`

<a id="scenodatareposcenodatatypesh"></a>
### `ScenoData/Repo/ScenoDataTypes.h`

- `type` `enum class EScenoWriteResult : uint8`
- `type` `struct SCENODATA_API FScenoProject`
- `type` `struct SCENODATA_API FScenoLayer`
- `type` `struct SCENODATA_API FScenoFixtureTypeRow`
- `type` `struct SCENODATA_API FScenoFixture`
- `type` `struct SCENODATA_API FScenoCable`
- `type` `struct SCENODATA_API FScenoInventoryItem`

<a id="scenodatareposcenofixturerepoh"></a>
### `ScenoData/Repo/ScenoFixtureRepo.h`

- `type` `class FScenoDatabase;`
- `type` `class FSQLitePreparedStatement;`
- `type` `class SCENODATA_API FScenoFixtureRepo`
- methode `Insert` : `bool Insert(FScenoFixture& InOutFixture);`
- methode `InsertBatch` : `bool InsertBatch(TArray<FScenoFixture>& InOutFixtures, int32& OutInserted);`
- methode `Update` : `bool Update(const FScenoFixture& Fixture);`
- methode `UpdateOptimistic` : `EScenoWriteResult UpdateOptimistic(const FScenoFixture& Fixture, int32& OutRevision);`
- methode `GetById` : `bool GetById(const FString& Id, FScenoFixture& OutFixture);`
- methode `Delete` : `bool Delete(const FString& Id);`
- methode `ListByProject` : `int32 ListByProject(const FString& ProjectId, TArray<FScenoFixture>& OutFixtures);`
- methode `ListByLayer` : `int32 ListByLayer(const FString& LayerId, TArray<FScenoFixture>& OutFixtures);`
- methode `CountByProject` : `int32 CountByProject(const FString& ProjectId);`
- methode `CountAtAddress` : `int32 CountAtAddress(int32 Universe, int32 Address);`
- methode `UpsertType` : `bool UpsertType(const FScenoFixtureTypeRow& Type);`
- methode `GetType` : `bool GetType(const FString& Id, FScenoFixtureTypeRow& OutType);`
- methode `CountTypes` : `int32 CountTypes();`
- methode `BindFixture` : `static void BindFixture(FSQLitePreparedStatement& Statement, const FScenoFixture& Fixture);`
- methode `ReadFixture` : `static FScenoFixture ReadFixture(const FSQLitePreparedStatement& Statement);`

<a id="scenodatareposcenoinventoryrepoh"></a>
### `ScenoData/Repo/ScenoInventoryRepo.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoInventoryRepo`
- methode `Create` : `bool Create(FScenoInventoryItem& InOutItem);`
- methode `Update` : `bool Update(const FScenoInventoryItem& Item);`
- methode `GetById` : `bool GetById(const FString& Id, FScenoInventoryItem& OutItem);`
- methode `Delete` : `bool Delete(const FString& Id);`
- methode `ListByProject` : `int32 ListByProject(const FString& ProjectId, TArray<FScenoInventoryItem>& OutItems);`

<a id="scenodatareposcenolayerrepoh"></a>
### `ScenoData/Repo/ScenoLayerRepo.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoLayerRepo`
- methode `Create` : `bool Create(FScenoLayer& InOutLayer);`
- methode `Update` : `bool Update(const FScenoLayer& Layer);`
- methode `GetById` : `bool GetById(const FString& Id, FScenoLayer& OutLayer);`
- methode `Delete` : `bool Delete(const FString& Id);`
- methode `ListByProject` : `TArray<FScenoLayer> ListByProject(const FString& ProjectId);`

<a id="scenodatareposcenoprojectrepoh"></a>
### `ScenoData/Repo/ScenoProjectRepo.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoProjectRepo`
- methode `Create` : `bool Create(FScenoProject& InOutProject);`
- methode `Update` : `bool Update(const FScenoProject& Project);`
- methode `GetById` : `bool GetById(const FString& Id, FScenoProject& OutProject);`
- methode `Delete` : `bool Delete(const FString& Id);`
- methode `Exists` : `bool Exists(const FString& Id);`
- methode `List` : `TArray<FScenoProject> List();`

<a id="scenodatascenodatalogh"></a>
### `ScenoData/ScenoDataLog.h`

- (aucune declaration publique detectee)

<a id="scenodatascenoprojectfileh"></a>
### `ScenoData/ScenoProjectFile.h`

- `type` `class FScenoDatabase;`
- `type` `class SCENODATA_API FScenoProjectFile`
- methode `ListFiles` : `static bool ListFiles(const FString& ArchivePath, TArray<FString>& OutNames, FString& OutError);`

<a id="scenomarketmarketscenocryptoh"></a>
### `ScenoMarket/Market/ScenoCrypto.h`

- methode `Sha256Hex` : `SCENOMARKET_API FString Sha256Hex(const TArray<uint8>& Data);`
- methode `Sha256File` : `SCENOMARKET_API bool Sha256File(const FString& FilePath, FString& OutHex, FString& OutError);`
- methode `ParseSignature` : `SCENOMARKET_API bool ParseSignature(const FString& Text, TArray<uint8>& OutSignature, FString& OutError);`
- methode `FormatSignature` : `SCENOMARKET_API FString FormatSignature(const TArray<uint8>& Signature);`
- methode `ParseHash` : `SCENOMARKET_API bool ParseHash(const FString& Text, FString& OutHex, FString& OutError);`
- methode `FormatHash` : `SCENOMARKET_API FString FormatHash(const FString& Hex);`

<a id="scenomarketmarketscenomarkettypesh"></a>
### `ScenoMarket/Market/ScenoMarketTypes.h`

- `type` `struct SCENOMARKET_API FScenoSemanticVersion`
- methode `Parse` : `static bool Parse(const FString& Text, FScenoSemanticVersion& OutVersion);`
- methode `ToString` : `FString ToString() const;`
- methode `Compare` : `int32 Compare(const FScenoSemanticVersion& Other) const;`
- methode `IsCompatibleWith` : `bool IsCompatibleWith(const FScenoSemanticVersion& Minimum) const;`
- methode `GetSdkVersionString` : `SCENOMARKET_API FString GetSdkVersionString();`
- methode `GetSdkVersion` : `SCENOMARKET_API FScenoSemanticVersion GetSdkVersion();`
- methode `KnownPermissions` : `SCENOMARKET_API const TArray<FString>& KnownPermissions();`
- methode `IsKnown` : `SCENOMARKET_API bool IsKnown(const FString& Permission);`
- `type` `struct SCENOMARKET_API FScenoPluginManifest`
- propriete `Id` : `FString Id;`
- propriete `Name` : `FString Name;`
- propriete `Version` : `FString Version;`
- propriete `MinSdk` : `FString MinSdk;`
- propriete `Author` : `FString Author;`
- propriete `Entry` : `FString Entry;`
- propriete `Permissions` : `TArray<FString> Permissions;`
- propriete `Signature` : `FString Signature;`
- propriete `Hash` : `FString Hash;`
- propriete `Description` : `FString Description;`
- methode `BuildSigningPayload` : `FString BuildSigningPayload() const;`
- methode `Validate` : `bool Validate(FString& OutError) const;`
- methode `FromJson` : `static bool FromJson(const FString& Json, FScenoPluginManifest& OutManifest, FString& OutError);`
- methode `ToJson` : `FString ToJson() const;`
- methode `GetSemanticVersion` : `FScenoSemanticVersion GetSemanticVersion() const;`
- methode `GetMinimumSdk` : `FScenoSemanticVersion GetMinimumSdk() const;`
- methode `IsValidId` : `static bool IsValidId(const FString& InId);`
- `type` `struct SCENOMARKET_API FScenoMarketplaceEntry`
- propriete `Id` : `FString Id;`
- propriete `Name` : `FString Name;`
- propriete `Version` : `FString Version;`
- propriete `Author` : `FString Author;`
- propriete `Description` : `FString Description;`
- propriete `MinSdk` : `FString MinSdk;`
- propriete `Hash` : `FString Hash;`
- propriete `DownloadUrl` : `FString DownloadUrl;`
- methode `GetSemanticVersion` : `FScenoSemanticVersion GetSemanticVersion() const;`
- `type` `struct SCENOMARKET_API FScenoMarketplaceCatalog`
- methode `Parse` : `static bool Parse(const FString& Json, FScenoMarketplaceCatalog& OutCatalog, FString& OutError);`
- methode `FindLatestCompatible` : `const FScenoMarketplaceEntry* FindLatestCompatible(const FString& PluginId) const;`
- methode `FindAll` : `TArray<const FScenoMarketplaceEntry*> FindAll(const FString& PluginId) const;`

<a id="scenomarketmarketscenoplugininstallerh"></a>
### `ScenoMarket/Market/ScenoPluginInstaller.h`

- `type` `enum class EScenoInstallError : uint8`
- `type` `struct SCENOMARKET_API FScenoInstallOptions`
- `type` `struct SCENOMARKET_API FScenoInstallResult`
- `type` `class SCENOMARKET_API FScenoPluginPermissionGuard`
- methode `RegisterPlugin` : `static void RegisterPlugin(const FString& PluginId, const TArray<FString>& Permissions);`
- methode `UnregisterPlugin` : `static void UnregisterPlugin(const FString& PluginId);`
- methode `HasPermission` : `static bool HasPermission(const FString& PluginId, const FString& Permission);`
- methode `GetPermissions` : `static TArray<FString> GetPermissions(const FString& PluginId);`
- methode `Reset` : `static void Reset();`
- `type` `class SCENOMARKET_API FScenoPluginInstaller`
- methode `GetDefaultInstallRoot` : `static FString GetDefaultInstallRoot();`
- methode `ActivateInstalledPlugin` : `static bool ActivateInstalledPlugin(const FString& PluginName, FString& OutError);`
- methode `Uninstall` : `static bool Uninstall(const FString& PluginName, const FString& InstallRoot, FString& OutError);`
- methode `ListInstalled` : `static TArray<FString> ListInstalled(const FString& InstallRoot);`
- methode `GetAuditLogPath` : `static FString GetAuditLogPath();`
- methode `AppendAudit` : `static void AppendAudit(const FString& Line);`

<a id="scenorenderfscenoshaderregistryh"></a>
### `ScenoRender/FScenoShaderRegistry.h`

- `type` `class IScenoShaderExtension;`
- `type` `class UMaterialInterface;`
- `type` `class SCENORENDER_API FScenoShaderRegistry`
- methode `Get` : `static FScenoShaderRegistry& Get();`
- methode `RegisterExtension` : `bool RegisterExtension(IScenoShaderExtension* Extension);`
- methode `UnregisterExtension` : `void UnregisterExtension(IScenoShaderExtension* Extension);`
- methode `FindExtension` : `IScenoShaderExtension* FindExtension(FName ShaderId) const;`
- methode `RegisterMaterial` : `bool RegisterMaterial(FName MaterialId, UMaterialInterface* Material);`
- methode `FindMaterial` : `UMaterialInterface* FindMaterial(FName MaterialId) const;`
- methode `Reset` : `void Reset();`

<a id="scenorenderiscenoshaderextensionh"></a>
### `ScenoRender/IScenoShaderExtension.h`

- `type` `class UMaterialInterface;`
- `type` `class UScenoShaderExtension : public UInterface`
- `type` `class SCENORENDER_API IScenoShaderExtension`
- methode `GetShaderId` : `virtual FName GetShaderId() const = 0;`
- methode `GetShaderSourcePath` : `virtual FString GetShaderSourcePath() const = 0;`
- methode `GetEntryPoint` : `virtual FName GetEntryPoint() const = 0;`
- methode `RegisterMaterial` : `virtual bool RegisterMaterial(UMaterialInterface* Material) = 0;`

