#pragma once

// Finds the nearest place a shape fits without touching anything solid (town walls, fences, cars, rock, the rover).

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace OWFreeSpot
{
	inline bool Blocked(const UWorld* W, const FVector& At, const FQuat& Rot, const FCollisionShape& Shape, const AActor* Ignore)
	{
		FCollisionObjectQueryParams O(ECC_WorldStatic);
		O.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(OWFreeSpot), false, Ignore);
		return W->OverlapAnyTestByObjectType(At, Rot, O, Shape, Q);
	}

	/** Rings around At, nearest first. False = nothing free within MaxRadius (Out untouched). */
	inline bool Find(const UWorld* W, const FVector& At, const FQuat& Rot, const FCollisionShape& Shape, const AActor* Ignore, float MaxRadius, FVector& Out)
	{
		if (!Blocked(W, At, Rot, Shape, Ignore)) { Out = At; return true; }
		for (float R = 40.f; R <= MaxRadius; R += 40.f)
			for (int32 k = 0; k < 16; ++k)
			{
				const FVector P = At + FRotator(0.f, k * 22.5f, 0.f).Vector() * R;
				if (!Blocked(W, P, Rot, Shape, Ignore)) { Out = P; return true; }
			}
		return false;
	}
}
