// Copyright Epic Games, Inc. All Rights Reserved.

#include "Viewport/SScenoViewport.h"

#include "HAL/PlatformTime.h"

#include "InputCoreTypes.h"
#include "Slate/SceneViewport.h"
#include "Viewport/ScenoViewportClient.h"
#include "Widgets/SViewport.h"

void SScenoViewport::Construct(const FArguments& InArgs)
{
	Client = MakeShared<FScenoViewportClient>();
	Client->SetViewportSize(InArgs._InitialViewportSize);
	// La camera par defaut vient du client (vue 3/4) : la reecrire ici annulerait ce choix.

	ChildSlot
	[
		SAssignNew(ViewportWidget, SViewport)
	];

	// Le SceneViewport a besoin du widget qui l'affiche : il est donc cree apres la SViewport,
	// puis branche dessus. C'est l'ordre impose par l'API du moteur.
	if (ViewportWidget.IsValid() && Client.IsValid())
	{
		SceneViewport = MakeShared<FSceneViewport>(Client.Get(), ViewportWidget);
		ViewportWidget->SetViewportInterface(SceneViewport.ToSharedRef());
	}
}

void SScenoViewport::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime,
	const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (!Client.IsValid())
	{
		return;
	}

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X > 0.0 && Size.Y > 0.0)
	{
		Client->SetViewportSize(Size);
	}
	Client->Tick(InDeltaTime);

	// Une FSceneViewport ne se redessine que sur invalidation : sans cet appel, la fenetre
	// affiche une seule image et la mesure de cadence n'a plus rien a mesurer.
	const double TTickEnd = FPlatformTime::Seconds();
	if (SceneViewport.IsValid())
	{
		const double TInvStart = FPlatformTime::Seconds();
		SceneViewport->InvalidateDisplay();
		const double TInvEnd = FPlatformTime::Seconds();
		static int32 TickLogCounter = 0;
		if (++TickLogCounter % 120 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("[ScenoViewportTick] InvalidateDisplay %.3f ms, Tick total %.3f ms"),
				(TInvEnd - TInvStart) * 1000.0, (TInvEnd - TTickEnd + (TInvEnd - TInvStart)) * 1000.0);
		}
	}
}

int32 SScenoViewport::ButtonIndex(const FPointerEvent& MouseEvent)
{
	const FKey Button = MouseEvent.GetEffectingButton();
	if (Button == EKeys::LeftMouseButton)
	{
		return 0;
	}
	if (Button == EKeys::RightMouseButton)
	{
		return 1;
	}
	if (Button == EKeys::MiddleMouseButton)
	{
		return 2;
	}
	return 3;
}

FReply SScenoViewport::OnMouseButtonDown(const FGeometry& MyGeometry,
	const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	Client->OnMouseButtonDown(ButtonIndex(MouseEvent), Local);

	if (Client->IsDragging())
	{
		// Capture : la camera continue de tourner meme si le curseur sort du widget.
		return FReply::Handled().CaptureMouse(SharedThis(this))
			.SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	return FReply::Handled();
}

FReply SScenoViewport::OnMouseButtonUp(const FGeometry& MyGeometry,
	const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	Client->OnMouseButtonUp(ButtonIndex(MouseEvent));
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SScenoViewport::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	Client->OnMouseMove(Local);
	return FReply::Handled();
}

FReply SScenoViewport::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	Client->OnMouseWheel(MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

FReply SScenoViewport::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	if (Client->OnKeyDown(InKeyEvent.GetKey().ToString()))
	{
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SScenoViewport::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	Client->OnKeyUp(InKeyEvent.GetKey().ToString());
	return FReply::Handled();
}
