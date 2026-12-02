// Copyright Epic Games, Inc. All Rights Reserved.

#include "Tracking/ScenoLiveLinkSource.h"

#include "Features/IModularFeatures.h"
#include "HAL/PlatformProcess.h"
#include "ILiveLinkClient.h"
#include "Roles/LiveLinkTransformRole.h"
#include "Roles/LiveLinkTransformTypes.h"

FScenoLiveLinkSource::FScenoLiveLinkSource() = default;

ILiveLinkClient* FScenoLiveLinkSource::GetLiveLinkClient()
{
	IModularFeatures& ModularFeatures = IModularFeatures::Get();
	if (!ModularFeatures.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
	{
		return nullptr;
	}
	return &ModularFeatures.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
}

void FScenoLiveLinkSource::ReceiveClient(ILiveLinkClient* InClient, FGuid InSourceGuid)
{
	Client = InClient;
	SourceGuid = InSourceGuid;
	PublishedSubjects.Reset();
}

bool FScenoLiveLinkSource::IsSourceStillValid() const
{
	return Client != nullptr;
}

bool FScenoLiveLinkSource::RequestSourceShutdown()
{
	RemoveSubjects();
	Client = nullptr;
	return true;
}

FText FScenoLiveLinkSource::GetSourceType() const
{
	return FText::FromString(TEXT("ScenoSuite Tracking (PSN / RTTrPM)"));
}

FText FScenoLiveLinkSource::GetSourceMachineName() const
{
	return FText::FromString(FPlatformProcess::ComputerName());
}

FText FScenoLiveLinkSource::GetSourceStatus() const
{
	return FText::FromString(Client != nullptr
		? FString::Printf(TEXT("Actif, %d sujets"), PublishedSubjects.Num())
		: TEXT("Inactif"));
}

FString FScenoLiveLinkSource::GetStatusText() const
{
	return FString::Printf(TEXT("source %s, %d sujets, %llu frames"),
		Client != nullptr ? TEXT("active") : TEXT("inactive"),
		PublishedSubjects.Num(), static_cast<unsigned long long>(PushedFrames));
}

bool FScenoLiveLinkSource::PublishTransform(FName Subject, const FTransform& Transform, double WorldTimeSeconds)
{
	if (Client == nullptr)
	{
		return false;
	}

	const FLiveLinkSubjectKey SubjectKey(SourceGuid, Subject);

	// Les donnees statiques doivent preceder la premiere frame du sujet.
	if (!PublishedSubjects.Contains(Subject))
	{
		FLiveLinkStaticDataStruct StaticData(FLiveLinkTransformStaticData::StaticStruct());
		FLiveLinkTransformStaticData& TransformStaticData = *StaticData.Cast<FLiveLinkTransformStaticData>();
		TransformStaticData.bIsLocationSupported = true;
		TransformStaticData.bIsRotationSupported = true;
		TransformStaticData.bIsScaleSupported = false;

		Client->PushSubjectStaticData_AnyThread(SubjectKey, ULiveLinkTransformRole::StaticClass(), MoveTemp(StaticData));
		PublishedSubjects.Add(Subject);
	}

	FLiveLinkFrameDataStruct FrameData(FLiveLinkTransformFrameData::StaticStruct());
	FLiveLinkTransformFrameData& TransformFrameData = *FrameData.Cast<FLiveLinkTransformFrameData>();
	TransformFrameData.Transform = Transform;
	TransformFrameData.WorldTime = FLiveLinkWorldTime(WorldTimeSeconds);

	Client->PushSubjectFrameData_AnyThread(SubjectKey, MoveTemp(FrameData));
	++PushedFrames;
	return true;
}

void FScenoLiveLinkSource::RemoveSubjects()
{
	if (Client != nullptr)
	{
		for (const FName& Subject : PublishedSubjects)
		{
			Client->RemoveSubject_AnyThread(FLiveLinkSubjectKey(SourceGuid, Subject));
		}
	}
	PublishedSubjects.Reset();
}
