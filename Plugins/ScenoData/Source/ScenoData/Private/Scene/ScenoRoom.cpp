// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoRoom.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	const TCHAR* RoomFormat = TEXT("sceno.room");
	constexpr int32 RoomVersion = 1;

	void AddObstacle(FScenoRoom& Room, const TCHAR* Id, const TCHAR* Name,
		EScenoRoomObstacleKind Kind, const FVector& Center, const FVector& Size,
		double RotationYaw = 0.0)
	{
		FScenoRoomObstacle Obstacle;
		Obstacle.Id = Id;
		Obstacle.Name = Name;
		Obstacle.Kind = Kind;
		Obstacle.Center = Center;
		Obstacle.SizeCm = Size;
		Obstacle.RotationYaw = RotationYaw;
		Obstacle.bBlocksPlacement = Kind != EScenoRoomObstacleKind::TechnicalZone;
		Room.Obstacles.Add(MoveTemp(Obstacle));
	}

	FScenoRoom MakeRoom(const TCHAR* Id, const TCHAR* Name, double Width, double Depth, double Height)
	{
		FScenoRoom Room;
		Room.Id = Id;
		Room.Name = Name;
		Room.WidthCm = Width;
		Room.DepthCm = Depth;
		Room.HeightCm = Height;
		return Room;
	}

	bool ReadNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default,
		double& OutValue)
	{
		if (!Object->TryGetNumberField(Field, OutValue))
		{
			OutValue = Default;
		}
		return FMath::IsFinite(OutValue);
	}
}

const TCHAR* ScenoRoomKinds::ToString(EScenoRoomObstacleKind Kind)
{
	switch (Kind)
	{
	case EScenoRoomObstacleKind::Wall: return TEXT("wall");
	case EScenoRoomObstacleKind::Column: return TEXT("column");
	case EScenoRoomObstacleKind::Stage: return TEXT("stage");
	case EScenoRoomObstacleKind::Riser: return TEXT("riser");
	case EScenoRoomObstacleKind::TechnicalZone: return TEXT("technical_zone");
	default: return TEXT("other");
	}
}

bool ScenoRoomKinds::FromString(const FString& Text, EScenoRoomObstacleKind& OutKind)
{
	if (Text.Equals(TEXT("wall"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::Wall; return true; }
	if (Text.Equals(TEXT("column"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::Column; return true; }
	if (Text.Equals(TEXT("stage"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::Stage; return true; }
	if (Text.Equals(TEXT("riser"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::Riser; return true; }
	if (Text.Equals(TEXT("technical_zone"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::TechnicalZone; return true; }
	if (Text.Equals(TEXT("other"), ESearchCase::IgnoreCase)) { OutKind = EScenoRoomObstacleKind::Other; return true; }
	return false;
}

FBox FScenoRoomObstacle::GetBounds() const
{
	const double Radians = FMath::DegreesToRadians(RotationYaw);
	const double Cos = FMath::Abs(FMath::Cos(Radians));
	const double Sin = FMath::Abs(FMath::Sin(Radians));
	const FVector Extent(
		(SizeCm.X * Cos + SizeCm.Y * Sin) * 0.5,
		(SizeCm.X * Sin + SizeCm.Y * Cos) * 0.5,
		SizeCm.Z * 0.5);
	return FBox(Center - Extent, Center + Extent);
}

FBox FScenoRoom::GetBounds() const
{
	return FBox(FVector(-WidthCm * 0.5, -DepthCm * 0.5, 0.0),
		FVector(WidthCm * 0.5, DepthCm * 0.5, HeightCm));
}

bool FScenoRoom::ContainsXY(const FVector& Point, double MarginCm) const
{
	const double HalfWidth = FMath::Max(0.0, WidthCm * 0.5 - MarginCm);
	const double HalfDepth = FMath::Max(0.0, DepthCm * 0.5 - MarginCm);
	return FMath::Abs(Point.X) <= HalfWidth && FMath::Abs(Point.Y) <= HalfDepth;
}

FVector FScenoRoom::ClampXY(const FVector& Point, double MarginCm) const
{
	const double HalfWidth = FMath::Max(0.0, WidthCm * 0.5 - MarginCm);
	const double HalfDepth = FMath::Max(0.0, DepthCm * 0.5 - MarginCm);
	return FVector(FMath::Clamp(Point.X, -HalfWidth, HalfWidth),
		FMath::Clamp(Point.Y, -HalfDepth, HalfDepth), Point.Z);
}

int32 FScenoRoom::CountObstacles(EScenoRoomObstacleKind Kind) const
{
	int32 Count = 0;
	for (const FScenoRoomObstacle& Obstacle : Obstacles)
	{
		if (Obstacle.Kind == Kind)
		{
			++Count;
		}
	}
	return Count;
}

FScenoRoom ScenoRoomLibrary::MakeDefault()
{
	return GetTemplates()[0];
}

TArray<FScenoRoom> ScenoRoomLibrary::GetTemplates()
{
	TArray<FScenoRoom> Rooms;

	{
		FScenoRoom Room = MakeRoom(TEXT("blackbox-12x8"), TEXT("Black box 12 x 8 x 6"), 1200.0, 800.0, 600.0);
		AddObstacle(Room, TEXT("stage"), TEXT("Scene"), EScenoRoomObstacleKind::Stage,
			FVector(0.0, -300.0, 25.0), FVector(800.0, 200.0, 50.0));
		AddObstacle(Room, TEXT("column-left"), TEXT("Poteau gauche"), EScenoRoomObstacleKind::Column,
			FVector(-550.0, 300.0, 150.0), FVector(40.0, 40.0, 300.0));
		AddObstacle(Room, TEXT("column-right"), TEXT("Poteau droit"), EScenoRoomObstacleKind::Column,
			FVector(550.0, 300.0, 150.0), FVector(40.0, 40.0, 300.0));
		AddObstacle(Room, TEXT("tech"), TEXT("Zone technique"), EScenoRoomObstacleKind::TechnicalZone,
			FVector(0.0, 350.0, 0.5), FVector(400.0, 100.0, 1.0));
		Rooms.Add(MoveTemp(Room));
	}

	{
		FScenoRoom Room = MakeRoom(TEXT("club-15x10"), TEXT("Club 15 x 10 x 6,5"), 1500.0, 1000.0, 650.0);
		AddObstacle(Room, TEXT("stage"), TEXT("Scene"), EScenoRoomObstacleKind::Stage,
			FVector(0.0, -375.0, 30.0), FVector(900.0, 250.0, 60.0));
		AddObstacle(Room, TEXT("bar"), TEXT("Bar"), EScenoRoomObstacleKind::Other,
			FVector(500.0, 350.0, 55.0), FVector(300.0, 120.0, 110.0));
		AddObstacle(Room, TEXT("column-left"), TEXT("Poteau gauche"), EScenoRoomObstacleKind::Column,
			FVector(-650.0, 0.0, 175.0), FVector(50.0, 50.0, 350.0));
		AddObstacle(Room, TEXT("column-right"), TEXT("Poteau droit"), EScenoRoomObstacleKind::Column,
			FVector(650.0, 0.0, 175.0), FVector(50.0, 50.0, 350.0));
		AddObstacle(Room, TEXT("tech"), TEXT("Zone technique"), EScenoRoomObstacleKind::TechnicalZone,
			FVector(0.0, 400.0, 0.5), FVector(500.0, 100.0, 1.0));
		Rooms.Add(MoveTemp(Room));
	}

	{
		FScenoRoom Room = MakeRoom(TEXT("theatre-18x12"), TEXT("Theatre 18 x 12 x 8"), 1800.0, 1200.0, 800.0);
		AddObstacle(Room, TEXT("stage"), TEXT("Scene"), EScenoRoomObstacleKind::Stage,
			FVector(0.0, -450.0, 30.0), FVector(1200.0, 300.0, 60.0));
		AddObstacle(Room, TEXT("proscenium-left"), TEXT("Manteau gauche"), EScenoRoomObstacleKind::Wall,
			FVector(-700.0, -350.0, 250.0), FVector(40.0, 200.0, 500.0));
		AddObstacle(Room, TEXT("proscenium-right"), TEXT("Manteau droit"), EScenoRoomObstacleKind::Wall,
			FVector(700.0, -350.0, 250.0), FVector(40.0, 200.0, 500.0));
		AddObstacle(Room, TEXT("tech"), TEXT("Regie"), EScenoRoomObstacleKind::TechnicalZone,
			FVector(0.0, 500.0, 0.5), FVector(500.0, 100.0, 1.0));
		Rooms.Add(MoveTemp(Room));
	}

	{
		FScenoRoom Room = MakeRoom(TEXT("arena-30x20"), TEXT("Arena 30 x 20 x 10"), 3000.0, 2000.0, 1000.0);
		AddObstacle(Room, TEXT("stage"), TEXT("Scene"), EScenoRoomObstacleKind::Stage,
			FVector(0.0, -800.0, 40.0), FVector(1600.0, 400.0, 80.0));
		AddObstacle(Room, TEXT("tower-left"), TEXT("Tour delaie gauche"), EScenoRoomObstacleKind::Column,
			FVector(-1100.0, 400.0, 250.0), FVector(100.0, 100.0, 500.0));
		AddObstacle(Room, TEXT("tower-right"), TEXT("Tour delaie droite"), EScenoRoomObstacleKind::Column,
			FVector(1100.0, 400.0, 250.0), FVector(100.0, 100.0, 500.0));
		AddObstacle(Room, TEXT("tech"), TEXT("Zone technique"), EScenoRoomObstacleKind::TechnicalZone,
			FVector(0.0, 850.0, 0.5), FVector(900.0, 150.0, 1.0));
		Rooms.Add(MoveTemp(Room));
	}

	return Rooms;
}

bool ScenoRoomLibrary::FindTemplate(const FString& Id, FScenoRoom& OutRoom)
{
	for (const FScenoRoom& Room : GetTemplates())
	{
		if (Room.Id == Id)
		{
			OutRoom = Room;
			return true;
		}
	}
	return false;
}

bool ScenoRoomValidation::Validate(const FScenoRoom& Room, TArray<FString>& OutWarnings)
{
	OutWarnings.Reset();
	bool bValid = true;
	if (Room.WidthCm <= 0.0 || Room.DepthCm <= 0.0 || Room.HeightCm <= 0.0)
	{
		OutWarnings.Add(TEXT("dimensions de salle invalides : largeur, profondeur et hauteur doivent etre positives"));
		bValid = false;
	}

	const FBox Bounds = Room.GetBounds();
	TSet<FString> Ids;
	for (const FScenoRoomObstacle& Obstacle : Room.Obstacles)
	{
		if (Obstacle.Id.IsEmpty() || Ids.Contains(Obstacle.Id))
		{
			OutWarnings.Add(FString::Printf(TEXT("obstacle '%s' : identifiant vide ou duplique"), *Obstacle.Name));
			bValid = false;
		}
		Ids.Add(Obstacle.Id);

		if (Obstacle.SizeCm.X <= 0.0 || Obstacle.SizeCm.Y <= 0.0 || Obstacle.SizeCm.Z <= 0.0)
		{
			OutWarnings.Add(FString::Printf(TEXT("obstacle '%s' : taille nulle ou negative"), *Obstacle.Name));
			bValid = false;
		}
		const FBox ObstacleBounds = Obstacle.GetBounds();
		if (ObstacleBounds.Min.X < Bounds.Min.X - 1.0 || ObstacleBounds.Max.X > Bounds.Max.X + 1.0
			|| ObstacleBounds.Min.Y < Bounds.Min.Y - 1.0 || ObstacleBounds.Max.Y > Bounds.Max.Y + 1.0
			|| ObstacleBounds.Min.Z < Bounds.Min.Z - 1.0 || ObstacleBounds.Max.Z > Bounds.Max.Z + 1.0)
		{
			OutWarnings.Add(FString::Printf(TEXT("obstacle '%s' : depasse les limites de la salle"), *Obstacle.Name));
			bValid = false;
		}
	}
	return bValid;
}

bool ScenoRoomJson::ToJson(const FScenoRoom& Room, FString& OutJson)
{
	TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("format"), RoomFormat);
	Object->SetNumberField(TEXT("version"), RoomVersion);
	Object->SetStringField(TEXT("id"), Room.Id);
	Object->SetStringField(TEXT("name"), Room.Name);
	Object->SetNumberField(TEXT("width_cm"), Room.WidthCm);
	Object->SetNumberField(TEXT("depth_cm"), Room.DepthCm);
	Object->SetNumberField(TEXT("height_cm"), Room.HeightCm);

	TArray<TSharedPtr<FJsonValue>> Obstacles;
	for (const FScenoRoomObstacle& Obstacle : Room.Obstacles)
	{
		TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("id"), Obstacle.Id);
		Item->SetStringField(TEXT("name"), Obstacle.Name);
		Item->SetStringField(TEXT("kind"), ScenoRoomKinds::ToString(Obstacle.Kind));
		Item->SetNumberField(TEXT("x_cm"), Obstacle.Center.X);
		Item->SetNumberField(TEXT("y_cm"), Obstacle.Center.Y);
		Item->SetNumberField(TEXT("z_cm"), Obstacle.Center.Z);
		Item->SetNumberField(TEXT("size_x_cm"), Obstacle.SizeCm.X);
		Item->SetNumberField(TEXT("size_y_cm"), Obstacle.SizeCm.Y);
		Item->SetNumberField(TEXT("size_z_cm"), Obstacle.SizeCm.Z);
		Item->SetNumberField(TEXT("rotation_yaw"), Obstacle.RotationYaw);
		Item->SetBoolField(TEXT("blocks_placement"), Obstacle.bBlocksPlacement);
		Obstacles.Add(MakeShared<FJsonValueObject>(Item));
	}
	Object->SetArrayField(TEXT("obstacles"), Obstacles);

	OutJson.Empty();
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
	return FJsonSerializer::Serialize(Object, Writer);
}

bool ScenoRoomJson::FromJson(const FString& Json, FScenoRoom& OutRoom, FString& OutError)
{
	OutError.Empty();
	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		OutError = TEXT("JSON de salle invalide");
		return false;
	}

	FString Format;
	if (!Object->TryGetStringField(TEXT("format"), Format) || Format != RoomFormat)
	{
		OutError = TEXT("format de salle inconnu");
		return false;
	}
	double Version = 0.0;
	if (!ReadNumber(Object, TEXT("version"), 0.0, Version) || FMath::RoundToInt(Version) != RoomVersion)
	{
		OutError = TEXT("version de salle non prise en charge");
		return false;
	}

	FScenoRoom Room;
	Object->TryGetStringField(TEXT("id"), Room.Id);
	Object->TryGetStringField(TEXT("name"), Room.Name);
	ReadNumber(Object, TEXT("width_cm"), 0.0, Room.WidthCm);
	ReadNumber(Object, TEXT("depth_cm"), 0.0, Room.DepthCm);
	ReadNumber(Object, TEXT("height_cm"), 0.0, Room.HeightCm);
	if (Room.WidthCm <= 0.0 || Room.DepthCm <= 0.0 || Room.HeightCm <= 0.0)
	{
		OutError = TEXT("dimensions de salle invalides");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Obstacles = nullptr;
	if (Object->TryGetArrayField(TEXT("obstacles"), Obstacles) && Obstacles != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Obstacles)
		{
			const TSharedPtr<FJsonObject>* ItemPtr = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(ItemPtr) || ItemPtr == nullptr)
			{
				OutError = TEXT("obstacle de salle invalide");
				return false;
			}
			const TSharedPtr<FJsonObject>& Item = *ItemPtr;
			FScenoRoomObstacle Obstacle;
			Item->TryGetStringField(TEXT("id"), Obstacle.Id);
			Item->TryGetStringField(TEXT("name"), Obstacle.Name);
			FString Kind;
			Item->TryGetStringField(TEXT("kind"), Kind);
			if (!Kind.IsEmpty() && !ScenoRoomKinds::FromString(Kind, Obstacle.Kind))
			{
				OutError = FString::Printf(TEXT("type d'obstacle inconnu : %s"), *Kind);
				return false;
			}
			ReadNumber(Item, TEXT("x_cm"), 0.0, Obstacle.Center.X);
			ReadNumber(Item, TEXT("y_cm"), 0.0, Obstacle.Center.Y);
			ReadNumber(Item, TEXT("z_cm"), 0.0, Obstacle.Center.Z);
			ReadNumber(Item, TEXT("size_x_cm"), 0.0, Obstacle.SizeCm.X);
			ReadNumber(Item, TEXT("size_y_cm"), 0.0, Obstacle.SizeCm.Y);
			ReadNumber(Item, TEXT("size_z_cm"), 0.0, Obstacle.SizeCm.Z);
			ReadNumber(Item, TEXT("rotation_yaw"), 0.0, Obstacle.RotationYaw);
			Item->TryGetBoolField(TEXT("blocks_placement"), Obstacle.bBlocksPlacement);
			Room.Obstacles.Add(MoveTemp(Obstacle));
		}
	}

	OutRoom = MoveTemp(Room);
	return true;
}
