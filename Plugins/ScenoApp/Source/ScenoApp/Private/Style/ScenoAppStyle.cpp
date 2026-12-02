// Copyright Epic Games, Inc. All Rights Reserved.

#include "Style/ScenoAppStyle.h"

#include "Misc/Paths.h"
#include "Styling/SlateStyleRegistry.h"

namespace
{
	TSharedPtr<FScenoAppStyle> StyleInstance;
}

const FName FScenoAppStyle::PanelBackgroundKey(TEXT("Sceno.Panel.Background"));
const FName FScenoAppStyle::PanelBorderKey(TEXT("Sceno.Panel.Border"));
const FName FScenoAppStyle::ToolbarBackgroundKey(TEXT("Sceno.Toolbar.Background"));
const FName FScenoAppStyle::AccentColorKey(TEXT("Sceno.Color.Accent"));
const FName FScenoAppStyle::TextColorKey(TEXT("Sceno.Color.Text"));
const FName FScenoAppStyle::MutedTextColorKey(TEXT("Sceno.Color.TextMuted"));

const FName& FScenoAppStyle::GetStyleSetId()
{
	static const FName Name(TEXT("ScenoAppStyle"));
	return Name;
}

FScenoAppStyle::FScenoAppStyle()
	: FSlateStyleSet(GetStyleSetId())
{
	// Racine de contenu facultative : aucune image pour l'instant, mais la racine
	// evite un chemin vide si une icone est ajoutee plus tard.
	SetContentRoot(FPaths::EngineContentDir() / TEXT("Slate"));

	Set(PanelBackgroundKey, new FSlateColorBrush(FLinearColor(0.055f, 0.062f, 0.078f, 1.f)));
	Set(PanelBorderKey, new FSlateColorBrush(FLinearColor(0.16f, 0.19f, 0.24f, 1.f)));
	Set(ToolbarBackgroundKey, new FSlateColorBrush(FLinearColor(0.085f, 0.094f, 0.115f, 1.f)));

	// FLinearColor et non FSlateColor : GetColor lit ColorValues, la ou
	// Set(FName, FSlateColor) remplit SlateColorValues (deux tables distinctes).
	Set(AccentColorKey, FLinearColor(0.98f, 0.60f, 0.10f, 1.f));
	Set(TextColorKey, FLinearColor(0.86f, 0.88f, 0.92f, 1.f));
	Set(MutedTextColorKey, FLinearColor(0.58f, 0.62f, 0.70f, 1.f));
}

FScenoAppStyle::~FScenoAppStyle()
{
}

void FScenoAppStyle::Initialize()
{
	if (!StyleInstance.IsValid())
	{
		StyleInstance = MakeShareable(new FScenoAppStyle());
		FSlateStyleRegistry::RegisterSlateStyle(*StyleInstance);
	}
}

void FScenoAppStyle::Shutdown()
{
	if (StyleInstance.IsValid())
	{
		FSlateStyleRegistry::UnRegisterSlateStyle(*StyleInstance);
		StyleInstance.Reset();
	}
}

bool FScenoAppStyle::IsInitialized()
{
	return StyleInstance.IsValid();
}

const FScenoAppStyle& FScenoAppStyle::Get()
{
	checkf(StyleInstance.IsValid(), TEXT("FScenoAppStyle::Get appele avant Initialize"));
	return *StyleInstance;
}
