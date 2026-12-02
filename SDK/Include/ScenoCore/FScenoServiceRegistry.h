// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Templates/SharedPointer.h"
#include "Templates/UnrealTypeTraits.h"
#include "UObject/NameTypes.h"
#include "UObject/Object.h"

#if defined(__FUNCSIG__)
	#define SCENO_SERVICE_FUNCSIG __FUNCSIG__
#elif defined(__PRETTY_FUNCTION__)
	#define SCENO_SERVICE_FUNCSIG __PRETTY_FUNCTION__
#else
	#define SCENO_SERVICE_FUNCSIG "ScenoService"
#endif

/**
 * Etiquette de type d'un service, stable entre modules (DLL).
 *
 * - Type UObject : nom de classe (identique partout).
 * - Type C++ : signature du gabarit (texte identique dans chaque module pour un meme T).
 *
 * Permet a FScenoServiceRegistry de verifier qu'un service est resolu avec le type
 * declare a l'enregistrement, sans RTTI (desactive dans UE par defaut).
 */
template <typename T>
FName ScenoServiceTypeName()
{
	if constexpr (TIsDerivedFrom<T, UObject>::IsDerived)
	{
		return T::StaticClass()->GetFName();
	}
	else
	{
		static const FName CachedName = FName(ANSI_TO_TCHAR(SCENO_SERVICE_FUNCSIG));
		return CachedName;
	}
}

/** Entree du registre : service type-erase + tracabilite (type et proprietaire). */
struct SCENOCORE_API FScenoServiceEntry
{
	/** Service type-erase (le deleter conserve le type reel). */
	TSharedPtr<void> Service;

	/** Etiquette de type fournie par ScenoServiceTypeName<T>(). */
	FName TypeName;

	/** Extension proprietaire (retiree automatiquement a sa desactivation). */
	FName OwnerId;
};

/**
 * Registre de services du noyau Sceno.
 *
 * Regles :
 * - un seul service par identifiant ;
 * - aucun remplacement implicite : UnregisterService() explicite obligatoire ;
 * - chaque operation est journalisee (categorie LogScenoCore) ;
 * - acces protege par un verrou (le noyau peut etre sollicite depuis plusieurs threads).
 */
class SCENOCORE_API FScenoServiceRegistry
{
public:
	FScenoServiceRegistry() = default;
	FScenoServiceRegistry(const FScenoServiceRegistry&) = delete;
	FScenoServiceRegistry& operator=(const FScenoServiceRegistry&) = delete;

	/** Enregistre un service sous ServiceId, proprietaire = CurrentOwner. */
	template <typename T>
	bool RegisterService(FName ServiceId, const TSharedRef<T>& Service)
	{
		return RegisterServiceInternal(ServiceId, StaticCastSharedPtr<void>(Service.ToSharedPtr()), ScenoServiceTypeName<T>());
	}

	/** Resout un service ; nullptr si absent ou si le type ne correspond pas. */
	template <typename T>
	TSharedPtr<T> ResolveService(FName ServiceId) const
	{
		TSharedPtr<void> RawService;
		if (!ResolveServiceInternal(ServiceId, ScenoServiceTypeName<T>(), RawService))
		{
			return nullptr;
		}
		return StaticCastSharedPtr<T>(RawService);
	}

	/** Vrai si l'identifiant est enregistre (le type n'est pas verifie). */
	bool Contains(FName ServiceId) const;

	/** Retire un service ; false s'il est absent. */
	bool UnregisterService(FName ServiceId);

	/** Retire tous les services d'un proprietaire ; renvoie le nombre retire. */
	int32 UnregisterServicesOwnedBy(FName OwnerId);

	/** Nombre de services enregistres pour un proprietaire. */
	int32 NumServicesOwnedBy(FName OwnerId) const;

	/** Nombre total de services. */
	int32 Num() const;

	/** Vide le registre (arret du noyau). */
	void Reset();

	/** Proprietaire courant : les services enregistres lui sont rattaches. */
	void SetCurrentOwner(FName OwnerId);
	FName GetCurrentOwner() const;

private:
	bool RegisterServiceInternal(FName ServiceId, const TSharedPtr<void>& Service, FName TypeName);
	bool ResolveServiceInternal(FName ServiceId, FName ExpectedTypeName, TSharedPtr<void>& OutService) const;

	mutable FCriticalSection Guard;
	TMap<FName, FScenoServiceEntry> Services;
	FName CurrentOwner;
};
