#include "SwordTraceNotifyState.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "SwordHealthComponent.h"

USwordTraceNotifyState::USwordTraceNotifyState()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(255, 140, 40);
#endif
}

FString USwordTraceNotifyState::GetNotifyName_Implementation() const
{
	return TEXT("Sword Trace");
}

UStaticMeshComponent* USwordTraceNotifyState::FindSword(const USkeletalMeshComponent* MeshComp) const
{
	const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!Owner)
	{
		return nullptr;
	}

	TInlineComponentArray<UStaticMeshComponent*> Components(Owner);
	for (UStaticMeshComponent* Component : Components)
	{
		if (Component && Component->GetFName() == SwordComponentName)
		{
			return Component;
		}
	}
	return nullptr;
}

void USwordTraceNotifyState::SampleBlade(const UStaticMeshComponent* Sword, TArray<FVector>& OutPoints) const
{
	const FTransform& ToWorld = Sword->GetComponentTransform();
	const int32 Count = FMath::Max(2, BladeSamples);
	OutPoints.Reset(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Alpha = static_cast<double>(Index) / (Count - 1);
		OutPoints.Add(ToWorld.TransformPosition(FMath::Lerp(BladeStart, BladeEnd, Alpha)));
	}
}

bool USwordTraceNotifyState::SamplePoints(const USkeletalMeshComponent* MeshComp, TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();
	if (!FistBone.IsNone())
	{
		if (MeshComp && MeshComp->GetBoneIndex(FistBone) != INDEX_NONE)
		{
			OutPoints.Add(MeshComp->GetBoneLocation(FistBone));
			return true;
		}
		return false;
	}
	if (const UStaticMeshComponent* Sword = FindSword(MeshComp))
	{
		SampleBlade(Sword, OutPoints);
		return true;
	}
	return false;
}

void USwordTraceNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	FTraceState& State = States.FindOrAdd(MeshComp);
	State.HitActors.Reset();
	State.PreviousPoints.Reset();
	SamplePoints(MeshComp, State.PreviousPoints);
}

void USwordTraceNotifyState::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	TArray<FVector> Points;
	if (!World || !SamplePoints(MeshComp, Points))
	{
		return;
	}

	FTraceState& State = States.FindOrAdd(MeshComp);
	if (State.PreviousPoints.Num() != Points.Num())
	{
		State.PreviousPoints = Points;
		return;
	}

	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_Pawn);
	ObjectTypes.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjectTypes.AddObjectTypesToQuery(ECC_Destructible);
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
	if (bHitWorld)
	{
		ObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(SwordTrace), /*bTraceComplex*/ false, MeshComp->GetOwner());
	const FCollisionShape Shape = FCollisionShape::MakeSphere(BladeRadius);

	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector& From = State.PreviousPoints[Index];
		const FVector& To = Points[Index];

		TArray<FHitResult> Hits;
		World->SweepMultiByObjectType(Hits, From, To, FQuat::Identity, ObjectTypes, Shape, Query);

#if ENABLE_DRAW_DEBUG
		if (bDrawDebug)
		{
			DrawDebugLine(World, From, To, FColor::Yellow, false, 2.f, 0, 0.5f);
		}
#endif

		for (const FHitResult& Hit : Hits)
		{
			AActor* HitActor = Hit.GetActor();
			if (!HitActor || State.HitActors.Contains(HitActor))
			{
				continue;
			}
			State.HitActors.Add(HitActor);
			if (AActor* Attacker = MeshComp->GetOwner(); Attacker && Attacker->HasAuthority())
			{
				if (USwordHealthComponent* Health = HitActor->FindComponentByClass<USwordHealthComponent>())
				{
					Health->ApplyHit(Damage, Attacker, FVector(Hit.ImpactPoint));
				}
			}

			// A sweep that starts inside something reports no useful impact point.
			const FVector Point = Hit.bStartPenetrating ? To : FVector(Hit.ImpactPoint);
			const FVector Normal = Hit.bStartPenetrating || Hit.ImpactNormal.IsNearlyZero()
				? (From - To).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)
				: FVector(Hit.ImpactNormal);

			if (ImpactEffect)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					MeshComp, ImpactEffect, Point, Normal.Rotation(), FVector(EffectScale),
					/*bAutoDestroy*/ true, /*bAutoActivate*/ true, ENCPoolMethod::AutoRelease);
			}

#if ENABLE_DRAW_DEBUG
			if (bDrawDebug)
			{
				DrawDebugSphere(World, Point, 8.f, 8, FColor::Red, false, 2.f);
			}
#endif
		}
	}

	State.PreviousPoints = MoveTemp(Points);
}

void USwordTraceNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	States.Remove(MeshComp);
	Super::NotifyEnd(MeshComp, Animation, EventReference);
}
