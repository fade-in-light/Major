// Copyright Epic Games, Inc. All Rights Reserved.

#include "Widgets/ScenoAppStatusModel.h"

void FScenoAppStatusModel::SetMessage(const FText& InMessage)
{
	Message = InMessage;
	Changed.Broadcast();
}

void FScenoAppStatusModel::SetBusy(bool bInBusy)
{
	if (bBusy == bInBusy)
	{
		return;
	}
	bBusy = bInBusy;
	Changed.Broadcast();
}

void FScenoAppStatusModel::Clear()
{
	Message = FText::GetEmpty();
	bBusy = false;
	Changed.Broadcast();
}
