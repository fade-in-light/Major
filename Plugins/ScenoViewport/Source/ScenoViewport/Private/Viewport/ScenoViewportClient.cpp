// Copyright Epic Games, Inc. All Rights Reserved.

#include "Viewport/ScenoViewportClient.h"

#include "CanvasItem.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Engine/Canvas.h"
#include "Repo/ScenoViewportCameraRepo.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoViewport, Log, All);

namespace
{
	// Couleurs du plan : gris neutre pour la grille, axes du monde en rouge et vert.
	const FLinearColor GridColor(0.35f, 0.36f, 0.38f, 0.55f);
	const FLinearColor AxisXColor(0.85f, 0.25f, 0.25f, 0.90f);
	const FLinearColor AxisYColor(0.30f, 0.80f, 0.35f, 0.90f);
	constexpr uint8 GridAxisNone = 0;
	constexpr uint8 GridAxisX = 1;
	constexpr uint8 GridAxisY = 2;

	bool KeyIs(const FString& Key, const TCHAR* Name)
	{
		return Key == Name;
	}
}

FScenoViewportClient::FScenoViewportClient()
	: Camera(ScenoViewport::MakeDefault())
{
	// Vue 3/4 par defaut : a l'horizon exact, la grille du sol se reduit a une seule ligne et
	// on ne voit pas qu'elle est metrique.
	Camera.Pitch = -20.0;
	Camera.Yaw = 35.0;
}

void FScenoViewportClient::SetCamera(const FScenoViewportCamera& InCamera)
{
	Camera = InCamera;
	NormalizeCamera();
}

void FScenoViewportClient::NormalizeCamera()
{
	ScenoViewport::Sanitize(Camera);
}

void FScenoViewportClient::SetCameraRepo(FScenoViewportCameraRepo* InRepo,
	const FString& InProjectId)
{
	CameraRepoRaw = InRepo;
	ProjectId = InProjectId;
}

void FScenoViewportClient::SaveCamera()
{
	if (CameraRepoRaw != nullptr && !ProjectId.IsEmpty())
	{
		CameraRepoRaw->Save(ProjectId, Camera);
	}
}

bool FScenoViewportClient::LoadCamera()
{
	if (CameraRepoRaw == nullptr || ProjectId.IsEmpty())
	{
		return false;
	}

	FScenoViewportCamera Loaded;
	if (!CameraRepoRaw->Load(ProjectId, Loaded))
	{
		return false;
	}
	Camera = Loaded;
	NormalizeCamera();
	return true;
}

void FScenoViewportClient::OnMouseButtonDown(int32 Button, const FVector2D& Position)
{
	LastMousePosition = Position;
	const EScenoViewportDrag NewDrag = ScenoViewportInput::DragForButton(Button);
	if (NewDrag != EScenoViewportDrag::None)
	{
		Drag = NewDrag;
	}
}

void FScenoViewportClient::OnMouseButtonUp(int32 Button)
{
	// Relacher n'importe quel bouton termine le geste : un glissement perdu laisserait la
	// camera coller au curseur.
	if (ScenoViewportInput::DragForButton(Button) == Drag)
	{
		Drag = EScenoViewportDrag::None;
	}
}

void FScenoViewportClient::OnMouseMove(const FVector2D& Position)
{
	if (Drag == EScenoViewportDrag::None)
	{
		LastMousePosition = Position;
		return;
	}

	const FVector2D Delta = Position - LastMousePosition;
	LastMousePosition = Position;
	ScenoViewportInput::ApplyDrag(Camera, Drag, Delta, ViewportSize);
	NormalizeCamera();
}

void FScenoViewportClient::OnMouseWheel(double Delta)
{
	ScenoViewportInput::ApplyWheel(Camera, Delta);
	NormalizeCamera();
}

bool FScenoViewportClient::OnKeyDown(const FString& KeyName)
{
	EScenoViewPreset Preset;
	if (ScenoViewportInput::PresetForKeyName(KeyName, Preset))
	{
		ScenoViewport::SetPreset(Camera, Preset);
		NormalizeCamera();
		return true;
	}

	const FString Key = KeyName.ToLower();
	if (KeyIs(Key, TEXT("w")) || KeyIs(Key, TEXT("z"))) { Keys.bForward = true; return true; }
	if (KeyIs(Key, TEXT("s"))) { Keys.bBack = true; return true; }
	if (KeyIs(Key, TEXT("a")) || KeyIs(Key, TEXT("q"))) { Keys.bLeft = true; return true; }
	if (KeyIs(Key, TEXT("d"))) { Keys.bRight = true; return true; }
	if (KeyIs(Key, TEXT("e"))) { Keys.bUp = true; return true; }
	if (KeyIs(Key, TEXT("c"))) { Keys.bDown = true; return true; }
	return false;
}

void FScenoViewportClient::OnKeyUp(const FString& KeyName)
{
	const FString Key = KeyName.ToLower();
	if (KeyIs(Key, TEXT("w")) || KeyIs(Key, TEXT("z"))) { Keys.bForward = false; }
	else if (KeyIs(Key, TEXT("s"))) { Keys.bBack = false; }
	else if (KeyIs(Key, TEXT("a")) || KeyIs(Key, TEXT("q"))) { Keys.bLeft = false; }
	else if (KeyIs(Key, TEXT("d"))) { Keys.bRight = false; }
	else if (KeyIs(Key, TEXT("e"))) { Keys.bUp = false; }
	else if (KeyIs(Key, TEXT("c"))) { Keys.bDown = false; }
}

void FScenoViewportClient::Tick(float DeltaSeconds)
{
	if (!Keys.Any())
	{
		return;
	}

	ScenoViewportInput::ApplyKeyMovement(Camera, Keys.bForward, Keys.bBack, Keys.bLeft,
		Keys.bRight, Keys.bUp, Keys.bDown, DeltaSeconds);
	NormalizeCamera();
}

static TAutoConsoleVariable<int32> CVarScenoViewportDrawGrid(
	TEXT("ScenoViewport.DrawGrid"),
	1,
	TEXT("0 = ne dessine pas la grille (pour isoler le goulot de rendu). 1 = dessin normal."),
	ECVF_Default);

void FScenoViewportClient::Draw(FViewport* InViewport, FCanvas* Canvas)
{
	if (Canvas == nullptr)
	{
		return;
	}

	const double TDrawStart = FPlatformTime::Seconds();

	// Mesure de cadence : chaque Draw est une image dessinee.
	FrameStats.AddFrame(TDrawStart);
	const double TAfterFrameStats = FPlatformTime::Seconds();

	if (InViewport != nullptr && InViewport->GetSizeXY().X > 0 && InViewport->GetSizeXY().Y > 0)
	{
		ViewportSize = FVector2D(InViewport->GetSizeXY().X, InViewport->GetSizeXY().Y);
	}
	if (ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0)
	{
		return;
	}

	const double TGridStart = FPlatformTime::Seconds();
	FScenoGrid Grid;
	if (CVarScenoViewportDrawGrid.GetValueOnGameThread() != 0)
	{
		Grid = ScenoViewport::BuildGrid(Camera, ViewportSize);
		LastGridSegments = Grid.Segments.Num();
	}
	else
	{
		LastGridSegments = 0;
	}
	const double TGridEnd = FPlatformTime::Seconds();

	const double TCanvasStart = FPlatformTime::Seconds();
	if (CVarScenoViewportDrawGrid.GetValueOnGameThread() != 0)
	{
		for (const FScenoGridSegment& Segment : Grid.Segments)
		{
			FCanvasLineItem Item(Segment.Start, Segment.End);
			Item.SetColor(Segment.Axis == GridAxisX ? AxisXColor
				: Segment.Axis == GridAxisY ? AxisYColor : GridColor);
			Item.LineThickness = Segment.Axis != GridAxisNone ? 1.5f : 1.0f;
			Canvas->DrawItem(Item);
		}
	}
	const double TCanvasEnd = FPlatformTime::Seconds();
	const double TDrawEnd = FPlatformTime::Seconds();

	// Le resume est journalise toutes les 120 images : le critere « 60 fps » se lit dans le log.
	if (FrameStats.GetFrameCount() % 120 == 0)
	{
		UE_LOG(LogScenoViewport, Display,
			TEXT("[ScenoViewport] %s · %d segments · %dx%d · timing: FrameStats %.3f ms, BuildGrid %.3f ms, Canvas %.3f ms, Total %.3f ms"),
			*FrameStats.Describe(), LastGridSegments,
			FMath::RoundToInt(ViewportSize.X), FMath::RoundToInt(ViewportSize.Y),
			(TAfterFrameStats - TDrawStart) * 1000.0,
			(TGridEnd - TGridStart) * 1000.0,
			(TCanvasEnd - TCanvasStart) * 1000.0,
			(TDrawEnd - TDrawStart) * 1000.0);
	}
}
