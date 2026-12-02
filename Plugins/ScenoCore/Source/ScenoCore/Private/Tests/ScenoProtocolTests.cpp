// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Protocol/CitpDriver.h"
#include "Protocol/OscDriver.h"
#include "Protocol/ScenoProtocolRegistry.h"

namespace ScenoProtocolTest
{
	/** Driver factice pour tester le registre sans materiel ni socket. */
	class FTestDriver : public IScenoProtocolDriver
	{
	public:
		explicit FTestDriver(FName InProtocolId, bool bInFailOnStart = false, int32 InApiVersion = IScenoProtocolDriver::ApiVersion)
			: ProtocolId(InProtocolId)
			, bFailOnStart(bInFailOnStart)
			, Api(InApiVersion)
		{
		}

		virtual int32 GetApiVersion() const override { return Api; }
		virtual FName GetProtocolId() const override { return ProtocolId; }
		virtual FString GetVersion() const override { return TEXT("0.1"); }

		virtual TArray<FScenoCapability> GetCapabilities() const override
		{
			FScenoCapability Capability;
			Capability.Name = FName(*FString::Printf(TEXT("test.%s"), *ProtocolId.ToString()));
			TArray<FScenoCapability> Capabilities;
			Capabilities.Add(Capability);
			return Capabilities;
		}

		virtual bool Start(const FScenoDriverConfig& InConfig, FString& OutError) override
		{
			Config = InConfig;
			if (bFailOnStart)
			{
				State = EScenoDriverState::Error;
				OutError = TEXT("echec simule");
				return false;
			}
			State = EScenoDriverState::Started;
			return true;
		}

		virtual void Stop() override
		{
			if (State == EScenoDriverState::Started)
			{
				State = EScenoDriverState::Stopped;
			}
		}

		virtual bool IsRunning() const override { return State == EScenoDriverState::Started; }
		virtual EScenoDriverState GetState() const override { return State; }
		virtual void Send(const FScenoMessage& Message) override { ++SentCount; }
		virtual FScenoProtocolMessageEvent& OnMessage() override { return MessageEvent; }

		const FScenoDriverConfig& GetConfig() const { return Config; }

	private:
		FName ProtocolId;
		bool bFailOnStart = false;
		int32 Api = IScenoProtocolDriver::ApiVersion;
		EScenoDriverState State = EScenoDriverState::Created;
		FScenoDriverConfig Config;
		FScenoProtocolMessageEvent MessageEvent;
		int32 SentCount = 0;
	};
}

/** OSC : un message /adresse ,f 0.5 est decode avec son adresse et sa valeur. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolOscParseTest,
	"Sceno.Protocol.Osc.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolOscParseTest::RunTest(const FString& Parameters)
{
	uint8 Packet[256];
	const int32 Size = FScenoOscParser::BuildMessage(Packet, sizeof(Packet), TEXT("/sceno/fixture/12/dimmer"), 0.75f);
	TestTrue(TEXT("message OSC construit"), Size > 0);

	TArray<FScenoOscMessage> Messages;
	TestTrue(TEXT("message accepte"), FScenoOscParser::Parse(Packet, Size, Messages));
	TestEqual(TEXT("un message"), Messages.Num(), 1);

	if (Messages.Num() == 1)
	{
		TestEqual(TEXT("adresse"), Messages[0].Address, FString(TEXT("/sceno/fixture/12/dimmer")));
		TestEqual(TEXT("typetag"), Messages[0].TypeTag, FString(TEXT(",f")));
		TestEqual(TEXT("un argument"), Messages[0].Arguments.Num(), 1);
		TestTrue(TEXT("valeur float"), FMath::IsNearlyEqual(Messages[0].GetNumericValue(), 0.75f, 0.0001f));
	}

	uint8 TextPacket[256];
	const int32 TextSize = FScenoOscParser::BuildStringMessage(TextPacket, sizeof(TextPacket), TEXT("/sceno/status"), TEXT("ok"));
	TestTrue(TEXT("message texte construit"), TextSize > 0);
	TestTrue(TEXT("message texte accepte"), FScenoOscParser::Parse(TextPacket, TextSize, Messages));
	if (Messages.Num() == 1 && Messages[0].Arguments.Num() == 1)
	{
		TestEqual(TEXT("argument texte"), Messages[0].Arguments[0].StringValue, FString(TEXT("ok")));
	}

	return true;
}

/** OSC : un bundle est ouvert et son message interne decode. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolOscBundleTest,
	"Sceno.Protocol.Osc.Bundle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolOscBundleTest::RunTest(const FString& Parameters)
{
	uint8 MessagePacket[256];
	const int32 MessageSize = FScenoOscParser::BuildMessage(MessagePacket, sizeof(MessagePacket), TEXT("/sceno/power"), 1.f);

	uint8 Bundle[512];
	const int32 BundleSize = FScenoOscParser::BuildBundle(Bundle, sizeof(Bundle), MessagePacket, MessageSize);
	TestTrue(TEXT("bundle construit"), BundleSize > 0);
	TestTrue(TEXT("reconnu comme bundle"), FScenoOscParser::IsBundle(Bundle, BundleSize));

	TArray<FScenoOscMessage> Messages;
	TestTrue(TEXT("bundle accepte"), FScenoOscParser::Parse(Bundle, BundleSize, Messages));
	TestEqual(TEXT("un message dans le bundle"), Messages.Num(), 1);
	if (Messages.Num() == 1)
	{
		TestEqual(TEXT("adresse du message du bundle"), Messages[0].Address, FString(TEXT("/sceno/power")));
	}

	return true;
}

/** OSC : paquets tronques, types inconnus et paquets non-OSC rejetes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolOscRejectTest,
	"Sceno.Protocol.Osc.RejectInvalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolOscRejectTest::RunTest(const FString& Parameters)
{
	TArray<FScenoOscMessage> Messages;

	uint8 Packet[256];
	const int32 Size = FScenoOscParser::BuildMessage(Packet, sizeof(Packet), TEXT("/sceno/fixture/1/dimmer"), 0.5f);

	TestFalse(TEXT("paquet tronque rejete"), FScenoOscParser::Parse(Packet, Size - 4, Messages));

	uint8 NotOsc[16] = { 'A', 'r', 't', '-', 'N', 'e', 't', 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	TestFalse(TEXT("paquet non-OSC rejete"), FScenoOscParser::Parse(NotOsc, sizeof(NotOsc), Messages));

	// Type non gere (double, tag 'd') : rejete plutot que decode de travers.
	uint8 Unsupported[32] = {};
	FMemory::Memcpy(Unsupported, "/a\0", 3);
	FMemory::Memcpy(Unsupported + 4, ",d\0", 3);
	TestFalse(TEXT("type non gere rejete"), FScenoOscParser::Parse(Unsupported, 16, Messages));

	TestFalse(TEXT("paquet vide rejete"), FScenoOscParser::Parse(nullptr, 0, Messages));
	return true;
}

/** OSC : table de mapping adresse -> attribut interne. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolOscMappingTest,
	"Sceno.Protocol.Osc.Mapping",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolOscMappingTest::RunTest(const FString& Parameters)
{
	FScenoOscDriver Driver;
	Driver.AddMapping(TEXT("/sceno/fixture/12/dimmer"), TEXT("Fixture12.Dimmer"));

	TestTrue(TEXT("attribut mappe"), Driver.ResolveAttribute(TEXT("/sceno/fixture/12/dimmer")) == FName(TEXT("Fixture12.Dimmer")));
	TestTrue(TEXT("adresse non mappee"), Driver.ResolveAttribute(TEXT("/sceno/fixture/13/dimmer")).IsNone());
	TestEqual(TEXT("deux capacites"), Driver.GetCapabilities().Num(), 2);
	TestTrue(TEXT("etat initial"), Driver.GetState() == EScenoDriverState::Created);

	return true;
}

/** CITP : en-tete, type et nom de pair decodes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolCitpParseTest,
	"Sceno.Protocol.Citp.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolCitpParseTest::RunTest(const FString& Parameters)
{
	uint8 Packet[256];
	const int32 Size = FScenoCitpParser::BuildPeerInfo(Packet, sizeof(Packet), 3, TEXT("MediaServer-A"));
	TestTrue(TEXT("PInf construit"), Size > FScenoCitpParser::HeaderSize);

	FScenoCitpMessage Message;
	TestTrue(TEXT("PInf accepte"), FScenoCitpParser::Parse(Packet, Size, Message));
	TestEqual(TEXT("type"), Message.Type, FString(TEXT("PInf")));
	TestEqual(TEXT("version"), Message.Version, 1);

	int32 LayerId = 0;
	FString Name;
	TestTrue(TEXT("nom de pair decode"), FScenoCitpParser::ParsePeerName(Message, LayerId, Name));
	TestEqual(TEXT("couche"), LayerId, 3);
	TestEqual(TEXT("nom"), Name, FString(TEXT("MediaServer-A")));

	return true;
}

/** CITP : magie invalide et message tronque rejetes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolCitpRejectTest,
	"Sceno.Protocol.Citp.RejectInvalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolCitpRejectTest::RunTest(const FString& Parameters)
{
	uint8 Packet[256];
	const int32 Size = FScenoCitpParser::BuildPeerInfo(Packet, sizeof(Packet), 1, TEXT("Server"));
	FScenoCitpMessage Message;

	TestFalse(TEXT("message tronque rejete"), FScenoCitpParser::Parse(Packet, FScenoCitpParser::HeaderSize - 1, Message));
	TestFalse(TEXT("taille annoncee incoherente rejetee"), FScenoCitpParser::Parse(Packet, Size - 2, Message));

	uint8 WrongMagic[32] = {};
	FMemory::Memcpy(WrongMagic, "XITP", 4);
	TestFalse(TEXT("magie invalide rejetee"), FScenoCitpParser::Parse(WrongMagic, sizeof(WrongMagic), Message));

	// En-tete valide mais charge utile sans nom termine : le pair n'est pas extrait.
	const int32 EmptySize = FScenoCitpParser::BuildEmpty(Packet, sizeof(Packet), TEXT("LstM"));
	TestTrue(TEXT("message vide accepte"), FScenoCitpParser::Parse(Packet, EmptySize, Message));
	int32 LayerId = 0;
	FString Name;
	TestFalse(TEXT("pas de nom sur LstM"), FScenoCitpParser::ParsePeerName(Message, LayerId, Name));

	return true;
}

/** Registre : un deuxieme driver avec le meme ProtocolId est refuse. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolRegistryDuplicateTest,
	"Sceno.Protocol.Registry.DuplicateId",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolRegistryDuplicateTest::RunTest(const FString& Parameters)
{
	FScenoProtocolRegistryCore Registry;

	FString Error;
	TestTrue(TEXT("premier driver accepte"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(FName(TEXT("TEST.A"))), TEXT("test"), Error));
	TestEqual(TEXT("registre a 1 driver"), Registry.Num(), 1);

	Error.Reset();
	TestFalse(TEXT("doublon refuse"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(FName(TEXT("TEST.A"))), TEXT("test"), Error));
	TestTrue(TEXT("message explicite"), Error.Contains(TEXT("deja enregistre")));
	TestEqual(TEXT("registre toujours a 1"), Registry.Num(), 1);

	// API incompatible : refuse aussi.
	Error.Reset();
	TestFalse(TEXT("API incompatible refusee"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(FName(TEXT("TEST.B")), false, 99), TEXT("test"), Error));

	// ProtocolId vide.
	Error.Reset();
	TestFalse(TEXT("ProtocolId vide refuse"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(NAME_None), TEXT("test"), Error));

	return true;
}

/** Registre : cycle de vie complet et decouverte de capacites. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolRegistryLifecycleTest,
	"Sceno.Protocol.Registry.Lifecycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolRegistryLifecycleTest::RunTest(const FString& Parameters)
{
	FScenoProtocolRegistryCore Registry;
	const FName Id(TEXT("TEST.LIFECYCLE"));

	TSharedPtr<ScenoProtocolTest::FTestDriver> Driver = MakeShared<ScenoProtocolTest::FTestDriver>(Id);

	FString Error;
	TestTrue(TEXT("inscription"), Registry.RegisterDriver(Driver, TEXT("test"), Error));
	TestTrue(TEXT("etat initial"), Registry.GetState(Id) == EScenoDriverState::Created);

	FScenoDriverConfig Config;
	Config.Port = 7000;
	TestTrue(TEXT("demarrage"), Registry.StartDriver(Id, Config, Error));
	TestTrue(TEXT("etat demarre"), Registry.GetState(Id) == EScenoDriverState::Started);
	TestEqual(TEXT("port transmis au driver"), Driver->GetConfig().Port, 7000);

	TestEqual(TEXT("capacites decouvertes"), Registry.GetCapabilities().Num(), 1);
	TestEqual(TEXT("capacite du driver"), Registry.GetCapabilitiesOf(Id).Num(), 1);

	Registry.StopDriver(Id);
	TestTrue(TEXT("etat arrete"), Registry.GetState(Id) == EScenoDriverState::Stopped);

	TestTrue(TEXT("retrait"), Registry.UnregisterDriver(Id));
	TestFalse(TEXT("driver absent"), Registry.Contains(Id));
	TestFalse(TEXT("pointeur nul apres retrait"), Registry.FindDriver(Id).IsValid());

	return true;
}

/** Registre : un driver qui echoue n'empeche pas les autres de tourner. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolRegistryIsolationTest,
	"Sceno.Protocol.Registry.Isolation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolRegistryIsolationTest::RunTest(const FString& Parameters)
{
	FScenoProtocolRegistryCore Registry;
	FString Error;

	TestTrue(TEXT("driver defaillant inscrit"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(FName(TEXT("TEST.FAIL")), true), TEXT("test"), Error));
	TestTrue(TEXT("driver sain inscrit"),
		Registry.RegisterDriver(MakeShared<ScenoProtocolTest::FTestDriver>(FName(TEXT("TEST.OK"))), TEXT("test"), Error));

	FScenoDriverConfig Config;
	TestFalse(TEXT("demarrage du driver defaillant echoue"), Registry.StartDriver(FName(TEXT("TEST.FAIL")), Config, Error));
	TestTrue(TEXT("driver defaillant en erreur"), Registry.GetState(FName(TEXT("TEST.FAIL"))) == EScenoDriverState::Error);

	TestTrue(TEXT("le driver sain demarre toujours"), Registry.StartDriver(FName(TEXT("TEST.OK")), Config, Error));
	TestTrue(TEXT("driver sain demarre"), Registry.GetState(FName(TEXT("TEST.OK"))) == EScenoDriverState::Started);
	TestEqual(TEXT("registre a 2 drivers"), Registry.Num(), 2);

	return true;
}

/** Plugin : la fabrique du plugin d'exemple est enregistree et instancie un driver. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProtocolPluginFactoryTest,
	"Sceno.Protocol.Plugin.Factory",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoProtocolPluginFactoryTest::RunTest(const FString& Parameters)
{
	const TArray<FName> Factories = ScenoProtocols::GetFactoryIds();
	TestTrue(TEXT("fabrique EXAMPLE.LOOPBACK enregistree"), Factories.Contains(FName(TEXT("EXAMPLE.LOOPBACK"))));

	const TArray<TSharedPtr<IScenoProtocolDriver>> Drivers = ScenoProtocols::CreateAllDrivers();
	bool bFound = false;
	for (const TSharedPtr<IScenoProtocolDriver>& Driver : Drivers)
	{
		if (Driver.IsValid() && Driver->GetProtocolId() == FName(TEXT("EXAMPLE.LOOPBACK")))
		{
			bFound = true;
			TestEqual(TEXT("version du driver plugin"), Driver->GetVersion(), FString(TEXT("1.0")));
			TestTrue(TEXT("capacite declaree"), Driver->GetCapabilities().Num() > 0);
		}
	}
	TestTrue(TEXT("driver EXAMPLE.LOOPBACK instancie"), bFound);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
