// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Tracking/PsnParser.h"
#include "Tracking/RttrpmParser.h"
#include "Tracking/ScenoTrackingSample.h"
#include "Video/ScenoSurfaceQuad.h"
#include "Video/ScenoVideoBuffer.h"

/** PSN : un paquet DATA restitue identifiant, position, vitesse et orientation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingPsnParseTest,
	"Sceno.Tracking.Psn.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingPsnParseTest::RunTest(const FString& Parameters)
{
	TArray<FScenoPsnTracker> Sent;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FScenoPsnTracker Tracker;
		Tracker.Id = Index + 1;
		Tracker.Position = FVector(1.5 + Index, 2.0, 3.5);
		Tracker.Speed = FVector(0.5, -0.25, 0.0);
		Tracker.Orientation = FQuat(FVector(0.0, 1.0, 0.0), 0.5);
		Tracker.Channels.Add(0.75f);
		Sent.Add(Tracker);
	}

	uint8 Packet[4096];
	const int32 Size = FScenoPsnParser::BuildData(Packet, sizeof(Packet), Sent, 4200000ULL);
	TestTrue(TEXT("paquet DATA construit"), Size > 0);

	FScenoPsnFrame Frame;
	TestTrue(TEXT("paquet DATA accepte"), FScenoPsnParser::Parse(Packet, Size, Frame));
	TestTrue(TEXT("marque comme donnees"), Frame.bHasData);
	// Le timestamp PSN code les fractions sur 32 bits : tolerance d'une microseconde.
	TestTrue(TEXT("timestamp (us)"), FMath::Abs(static_cast<int64>(Frame.TimestampUsec) - 4200000) <= 1);
	TestEqual(TEXT("deux trackers"), Frame.Trackers.Num(), 2);

	if (Frame.Trackers.Num() == 2)
	{
		TestEqual(TEXT("identifiant"), Frame.Trackers[1].Id, 2);
		TestTrue(TEXT("position"), Frame.Trackers[1].Position.Equals(FVector(2.5, 2.0, 3.5), 0.001));
		TestTrue(TEXT("vitesse"), Frame.Trackers[1].Speed.Equals(FVector(0.5, -0.25, 0.0), 0.001));
		TestTrue(TEXT("orientation"), FMath::IsNearlyEqual(Frame.Trackers[1].Orientation.GetAngle(), 0.5f, 0.001f));
		TestEqual(TEXT("canal"), Frame.Trackers[1].Channels.Num(), 1);
	}

	uint8 InfoPacket[1024];
	const int32 InfoSize = FScenoPsnParser::BuildInfo(InfoPacket, sizeof(InfoPacket), TEXT("ScenoServer"),
		{ TEXT("Actor1"), TEXT("Actor2") });
	TestTrue(TEXT("paquet INFO construit"), InfoSize > 0);

	FScenoPsnFrame InfoFrame;
	TestTrue(TEXT("paquet INFO accepte"), FScenoPsnParser::Parse(InfoPacket, InfoSize, InfoFrame));
	TestTrue(TEXT("marque comme info"), InfoFrame.bHasInfo);
	TestEqual(TEXT("nom du serveur"), InfoFrame.ServerName, FString(TEXT("ScenoServer")));
	TestEqual(TEXT("deux noms de trackers"), InfoFrame.TrackerNames.Num(), 2);
	if (InfoFrame.TrackerNames.Num() == 2)
	{
		TestEqual(TEXT("nom du tracker 2"), InfoFrame.TrackerNames[1], FString(TEXT("Actor2")));
	}

	return true;
}

/** PSN : en-tete, longueurs et magie invalides rejetes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingPsnRejectTest,
	"Sceno.Tracking.Psn.RejectInvalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingPsnRejectTest::RunTest(const FString& Parameters)
{
	FScenoPsnFrame Frame;

	FScenoPsnTracker Tracker;
	Tracker.Id = 3;
	uint8 Packet[512];
	const int32 Size = FScenoPsnParser::BuildData(Packet, sizeof(Packet), { Tracker });
	TestTrue(TEXT("paquet valide"), Size > 0);

	TestFalse(TEXT("paquet tronque rejete"), FScenoPsnParser::Parse(Packet, Size - 3, Frame));

	uint8 WrongMagic[32] = {};
	FMemory::Memcpy(WrongMagic, "PSN!", 4);
	TestFalse(TEXT("magie invalide rejetee"), FScenoPsnParser::Parse(WrongMagic, sizeof(WrongMagic), Frame));

	TestFalse(TEXT("paquet vide rejete"), FScenoPsnParser::Parse(nullptr, 0, Frame));

	// Longueur de chunk annoncee au-dela du paquet.
	uint8 Overrun[32] = {};
	FMemory::Memcpy(Overrun, "psn", 3);
	Overrun[4] = 0x02;
	Overrun[5] = 0x60;
	Overrun[6] = 0x00; // chunk DATA
	Overrun[7] = 0x01;
	Overrun[8] = 0x7F; // longueur 0x7FFF
	Overrun[9] = 0xFF;
	TestFalse(TEXT("longueur aberrante rejetee"), FScenoPsnParser::Parse(Overrun, sizeof(Overrun), Frame));

	uint8 TooShort[5] = { 'p', 's', 'n', 0x02, 0x60 };
	TestFalse(TEXT("en-tete incomplet rejete"), FScenoPsnParser::Parse(TooShort, sizeof(TooShort), Frame));
	return true;
}

/** Conversion de repere : positions et rotations coherentes avec la matrice de passage. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingConversionTest,
	"Sceno.Tracking.Repers.Conversion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingConversionTest::RunTest(const FString& Parameters)
{
	// Metres, main droite, Y-up (defaut PSN) -> centimetres, main gauche, Z-up.
	const FVector Converted = ScenoTracking::PositionToUnreal(FVector(100.0, 200.0, 300.0), false);
	TestTrue(TEXT("position convertie"), Converted.Equals(FVector(30000.0, -10000.0, 20000.0), 0.01));

	// Le repere Z-up echange les deux premiers axes.
	const FVector ConvertedZUp = ScenoTracking::PositionToUnreal(FVector(100.0, 200.0, 300.0), true);
	TestTrue(TEXT("position convertie (Z-up)"), ConvertedZUp.Equals(FVector(20000.0, 10000.0, 30000.0), 0.01));

	TestTrue(TEXT("identite conservee"),
		ScenoTracking::RotationToUnreal(FQuat::Identity, false).Equals(FQuat::Identity, 0.0001));

	// Invariant : l'image d'un vecteur par la rotation convertie est la conversion de son image.
	const FQuat Sources[] = {
		FQuat(FVector(0.0, 1.0, 0.0), UE_HALF_PI),
		FQuat(FVector(1.0, 0.0, 0.0), 0.6),
		FQuat(FVector(0.3, 0.5, 0.8).GetSafeNormal(), 1.1) };

	const FVector Points[] = {
		FVector(0.0, 0.0, 1.0), FVector(1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0) };

	for (const FQuat& Source : Sources)
	{
		const FQuat Rotation = ScenoTracking::RotationToUnreal(Source, false);
		for (const FVector& Point : Points)
		{
			const FVector Expected = ScenoTracking::MapAxisToUnreal(Source * Point, false);
			const FVector Actual = Rotation * ScenoTracking::MapAxisToUnreal(Point, false);
			TestTrue(TEXT("image du vecteur coherente"), Actual.Equals(Expected, 0.001));
		}
	}

	// Une rotation de 90 degres autour de l'axe vertical source devient une rotation
	// de 90 degres autour de l'axe vertical Unreal (le sens s'inverse : reflexion).
	const FQuat Yaw = ScenoTracking::RotationToUnreal(FQuat(FVector(0.0, 1.0, 0.0), UE_HALF_PI), false);
	TestTrue(TEXT("axe vertical conserve"), FMath::Abs(Yaw.GetRotationAxis().Z) > 0.999f);
	TestTrue(TEXT("angle conserve"), FMath::IsNearlyEqual(FMath::RadiansToDegrees(Yaw.GetAngle()), 90.f, 0.01f));

	return true;
}

/** RTTrPM : deux cibles, position, rotation et timestamp decodes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingRttrpmParseTest,
	"Sceno.Tracking.Rttrpm.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingRttrpmParseTest::RunTest(const FString& Parameters)
{
	TArray<FScenoRttrpmTrackable> Sent;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FScenoRttrpmTrackable Trackable;
		Trackable.Id = 7 + Index;
		Trackable.Position = FVector(1.25, -2.5, 0.75 + Index);
		Trackable.bHasPosition = true;
		Trackable.Rotation = FQuat(FVector(0.0, 0.0, 1.0), 0.25 * (Index + 1));
		Trackable.bHasRotation = true;
		Sent.Add(Trackable);
	}

	uint8 Packet[4096];
	const int32 Size = FScenoRttrpmParser::BuildTrackablePacket(Packet, sizeof(Packet), Sent, 12.5);
	TestTrue(TEXT("paquet RTTrPM construit"), Size > 0);

	FScenoRttrpmFrame Frame;
	TestTrue(TEXT("paquet RTTrPM accepte"), FScenoRttrpmParser::Parse(Packet, Size, Frame));
	TestEqual(TEXT("deux cibles"), Frame.Trackables.Num(), 2);
	TestTrue(TEXT("timestamp"), FMath::IsNearlyEqual(Frame.TimestampSeconds, 12.5, 0.001));

	if (Frame.Trackables.Num() == 2)
	{
		TestEqual(TEXT("identifiant"), Frame.Trackables[1].Id, 8);
		TestTrue(TEXT("position"), Frame.Trackables[1].Position.Equals(FVector(1.25, -2.5, 1.75), 0.001));
		TestTrue(TEXT("rotation"), FMath::IsNearlyEqual(Frame.Trackables[1].Rotation.GetAngle(), 0.5f, 0.001f));
		TestTrue(TEXT("position presente"), Frame.Trackables[1].bHasPosition);
	}

	return true;
}

/** RTTrPM : magie, type de paquet et tailles de module invalides rejetes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingRttrpmRejectTest,
	"Sceno.Tracking.Rttrpm.RejectInvalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingRttrpmRejectTest::RunTest(const FString& Parameters)
{
	FScenoRttrpmTrackable Trackable;
	Trackable.Id = 1;
	Trackable.bHasPosition = true;
	uint8 Packet[512];
	const int32 Size = FScenoRttrpmParser::BuildTrackablePacket(Packet, sizeof(Packet), { Trackable });
	TestTrue(TEXT("paquet valide"), Size > 0);

	FScenoRttrpmFrame Frame;
	TestFalse(TEXT("paquet tronque rejete"), FScenoRttrpmParser::Parse(Packet, Size - 2, Frame));

	uint8 WrongMagic[16] = {};
	FMemory::Memcpy(WrongMagic, "RTTrPX", 6);
	TestFalse(TEXT("magie invalide rejetee"), FScenoRttrpmParser::Parse(WrongMagic, sizeof(WrongMagic), Frame));

	uint8 WrongType[32] = {};
	FMemory::Memcpy(WrongType, "RTTrPM", 6);
	WrongType[6] = 0x09;
	WrongType[7] = 0x00;
	WrongType[8] = 0x20;
	TestFalse(TEXT("type de paquet non gere rejete"), FScenoRttrpmParser::Parse(WrongType, sizeof(WrongType), Frame));

	TestFalse(TEXT("paquet vide rejete"), FScenoRttrpmParser::Parse(nullptr, 0, Frame));
	return true;
}

/** Quadrilatere : point -> UV -> point sans derive, y compris sur un quad deforme. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTrackingSurfaceQuadTest,
	"Sceno.Video.SurfaceQuad.Inverse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTrackingSurfaceQuadTest::RunTest(const FString& Parameters)
{
	FScenoSurfaceQuad Quad;
	TestTrue(TEXT("quad par defaut valide"), Quad.IsValid());

	// Quad deforme (trapeze plan) : les coins restent exacts.
	Quad.SetCorner(0, FVector(0.0, -320.0, 180.0));
	Quad.SetCorner(1, FVector(10.0, 320.0, 150.0));
	Quad.SetCorner(2, FVector(10.0, 320.0, -150.0));
	Quad.SetCorner(3, FVector(0.0, -320.0, -180.0));

	const FVector2D ExpectedUV[4] = { FVector2D(0.0, 0.0), FVector2D(1.0, 0.0), FVector2D(1.0, 1.0), FVector2D(0.0, 1.0) };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FVector2D UV;
		TestTrue(TEXT("coin resolu"), Quad.PointToUV(Quad.GetCorner(Index), UV));
		TestTrue(TEXT("UV du coin"), UV.Equals(ExpectedUV[Index], 0.001));
	}

	FVector2D Center;
	TestTrue(TEXT("centre resolu"), Quad.PointToUV(Quad.UVToPoint(FVector2D(0.5, 0.5)), Center));
	TestTrue(TEXT("UV du centre"), Center.Equals(FVector2D(0.5, 0.5), 0.001));

	TestTrue(TEXT("aller-retour sous le millimetre"), Quad.GetRoundTripErrorCm() < 0.1f);

	TestFalse(TEXT("quad degenere rejete"), []()
	{
		FScenoSurfaceQuad Flat;
		Flat.SetCorner(1, Flat.GetCorner(0));
		Flat.SetCorner(2, Flat.GetCorner(0));
		Flat.SetCorner(3, Flat.GetCorner(0));
		FVector2D UV;
		return Flat.PointToUV(FVector(0.0, 10.0, 10.0), UV);
	}());

	// Serialisation.
	const FString Serialized = Quad.Serialize();
	FScenoSurfaceQuad Restored;
	TestTrue(TEXT("quad deserialise"), FScenoSurfaceQuad::Deserialize(Serialized, Restored));
	TestTrue(TEXT("coins conserves"), Quad.GetMaxCornerDistance(Restored) < 0.01f);
	TestFalse(TEXT("valeur illisible rejetee"), FScenoSurfaceQuad::Deserialize(TEXT("1,2,3;4,5,6"), Restored));

	return true;
}

/** Triple buffer : publication, lecture, ecrasement compte et abandon si lecture en cours. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVideoBufferTest,
	"Sceno.Video.Buffer.TripleBuffer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVideoBufferTest::RunTest(const FString& Parameters)
{
	FScenoVideoBufferCore Core;
	Core.Configure(4, 2, 4);
	TestEqual(TEXT("taille d'une frame"), Core.GetNumBytes(), 32);

	uint8* Write = Core.AcquireWriteBuffer();
	TestNotNull(TEXT("emplacement d'ecriture obtenu"), Write);
	if (Write != nullptr)
	{
		FMemory::Memset(Write, 0xAB, Core.GetNumBytes());
		Core.Publish();
	}

	int32 Slot = INDEX_NONE;
	const uint8* Read = Core.AcquireReadBuffer(Slot);
	TestNotNull(TEXT("frame publiee lisible"), Read);
	if (Read != nullptr)
	{
		TestEqual(TEXT("contenu conserve"), static_cast<int32>(Read[0]), 0xAB);
		TestEqual(TEXT("nombre de frames poussees"), static_cast<int32>(Core.GetPushedFrames()), 1);
		TestEqual(TEXT("nombre de frames lues"), static_cast<int32>(Core.GetConsumedFrames()), 1);
		Core.ReleaseReadBuffer(Slot);
	}

	// Lecture en cours : le producteur doit abandonner au lieu d'ecraser.
	Write = Core.AcquireWriteBuffer();
	if (Write != nullptr)
	{
		Core.Publish();
	}
	Read = Core.AcquireReadBuffer(Slot);
	TestNotNull(TEXT("lecture en cours"), Read);

	bool bAcquiredSome = false;
	for (int32 Attempt = 0; Attempt < 3; ++Attempt)
	{
		uint8* Next = Core.AcquireWriteBuffer();
		if (Next == nullptr)
		{
			continue;
		}
		bAcquiredSome = true;
		Core.Publish();
	}

	TestTrue(TEXT("abandon compte"), Core.GetDroppedFrames() + Core.GetOverwrittenFrames() > 0);
	TestTrue(TEXT("emplacements libres utilises"), bAcquiredSome);
	if (Read != nullptr)
	{
		Core.ReleaseReadBuffer(Slot);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
