#include "SwordHealthComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "SwordAbilityComponent.h"
#include "TimerManager.h"

USwordHealthComponent::USwordHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void USwordHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(USwordHealthComponent, Health);
	DOREPLIFETIME(USwordHealthComponent, bDead);
	DOREPLIFETIME(USwordHealthComponent, KnockOuts);
	DOREPLIFETIME(USwordHealthComponent, DeathMontage);
}

void USwordHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	Health = MaxHealth;
	if (Character && Character->GetMesh())
	{
		MeshRelative = Character->GetMesh()->GetRelativeTransform();
		MeshProfile = Character->GetMesh()->GetCollisionProfileName();
		if (GetOwner()->HasAuthority())
		{
			// The server judges hits from where the fists are, so its copy must keep animating
			// even when nobody on that machine is looking at it.
			Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
	}
}

float USwordHealthComponent::ApplyHit(float Damage, AActor* Attacker, FVector Point)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bDead || Damage <= 0.f)
	{
		return 0.f;
	}

	bool bBlocked = false;
	const USwordAbilityComponent* Abilities = GetOwner()->FindComponentByClass<USwordAbilityComponent>();
	if (Abilities && Abilities->IsBlocking() && Attacker)
	{
		const FVector ToAttacker = (Attacker->GetActorLocation() - GetOwner()->GetActorLocation()).GetSafeNormal2D();
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ToAttacker, GetOwner()->GetActorForwardVector())));
		bBlocked = Angle <= BlockArc;
	}
	const float Done = FMath::Min(Health, bBlocked ? Damage * BlockedDamageFraction : Damage);
	Health -= Done;

	// Where did it come from and how high did it land, seen from the victim?
	const FVector From = GetOwner()->GetActorTransform().InverseTransformPosition(Attacker ? Attacker->GetActorLocation() : Point);
	const FString Direction = FMath::Abs(From.X) >= FMath::Abs(From.Y) ? (From.X >= 0.f ? TEXT("F") : TEXT("B")) : (From.Y >= 0.f ? TEXT("R") : TEXT("L"));
	const float Height = Point.Z - GetOwner()->GetActorLocation().Z;
	const FString Part = Height > 45.f ? TEXT("Head") : Height > 10.f ? TEXT("Chest") : TEXT("Gut");
	const bool bHeavy = Damage >= HeavyDamage;
	const bool bLethal = Health <= 0.f;

	UAnimMontage* Reaction = bLethal ? nullptr : FindReaction(bHeavy ? TEXT("Heavy") : TEXT("Medium"), Part, Direction);
	if (!Reaction && !bLethal && HitReactions.Num() > 0)
	{
		Reaction = HitReactions[FMath::RandHelper(HitReactions.Num())];
	}
	MulticastHit(Done, bBlocked, Attacker, Reaction, bHeavy ? HeavyReactionRate : MediumReactionRate);

	if (bLethal)
	{
		DeathMontage = FindReaction(TEXT("Knockdown"), TEXT("Torso"), Direction);
		bDead = true;
		++KnockOuts;
		SetDeadVisuals(true);
		OnDied.Broadcast(Attacker);
		GetWorld()->GetTimerManager().SetTimer(RespawnTimer, this, &USwordHealthComponent::Respawn, RespawnDelay, false);
	}
	return Done;
}

UAnimMontage* USwordHealthComponent::FindReaction(const FString& Tier, const FString& Part, const FString& Direction) const
{
	for (const FString& Try : { Part, FString(TEXT("Chest")), FString(TEXT("Torso")) })
	{
		if (const TObjectPtr<UAnimMontage>* Found = Reactions.Find(FName(*(Tier + TEXT("_") + Try + TEXT("_") + Direction))))
		{
			if (*Found)
			{
				return *Found;
			}
		}
	}
	return nullptr;
}

bool USwordHealthComponent::IsStaggered() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < StaggerUntil;
}

void USwordHealthComponent::MulticastHit_Implementation(float Damage, bool bBlocked, AActor* Attacker, UAnimMontage* Reaction, float Rate)
{
	OnHit.Broadcast(Damage, bBlocked, Attacker);
	if (bBlocked || bDead || !Character || !Reaction)
	{
		return;
	}
	if (UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
	{
		const float Played = Anim->Montage_Play(Reaction, FMath::Max(0.25f, Rate));
		StaggerUntil = GetWorld()->GetTimeSeconds() + Played / FMath::Max(0.25f, Rate) * StaggerFraction;
	}
}

void USwordHealthComponent::OnRep_Dead()
{
	SetDeadVisuals(bDead);
}

void USwordHealthComponent::SetDeadVisuals(bool bNowDead)
{
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	UAnimInstance* Anim = Mesh->GetAnimInstance();
	if (bNowDead && DeathMontage && Anim)
	{
		// A knock-down animation: it carries the body itself and stays on its last frame, lying down.
		Movement->StopMovementImmediately();
		Anim->Montage_Play(DeathMontage, 1.f);
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		StaggerUntil = 0.0;
	}
	else if (bNowDead)
	{
		if (Anim)
		{
			Anim->Montage_Stop(0.1f);
		}
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
		Mesh->SetSimulatePhysics(true);
	}
	else
	{
		if (Anim)
		{
			Anim->Montage_Stop(0.15f);
		}
		Character->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCollisionProfileName(MeshProfile);
		Mesh->AttachToComponent(Character->GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Mesh->SetRelativeTransform(MeshRelative);
		Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Movement->SetMovementMode(MOVE_Walking);
	}
}

void USwordHealthComponent::Respawn()
{
	if (!Character || !GetOwner()->HasAuthority())
	{
		return;
	}
	// The spawn point furthest from every other fighter.
	const APlayerStart* Best = nullptr;
	float BestDistance = -1.f;
	for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
	{
		float Nearest = TNumericLimits<float>::Max();
		for (TActorIterator<ACharacter> Other(GetWorld()); Other; ++Other)
		{
			if (*Other != Character)
			{
				Nearest = FMath::Min(Nearest, float(FVector::Dist(Other->GetActorLocation(), Start->GetActorLocation())));
			}
		}
		if (Nearest > BestDistance)
		{
			BestDistance = Nearest;
			Best = *Start;
		}
	}
	Health = MaxHealth;
	bDead = false;
	SetDeadVisuals(false);
	DeathMontage = nullptr;
	if (Best)
	{
		Character->TeleportTo(Best->GetActorLocation(), Best->GetActorRotation(), false, true);
	}
	if (USwordAbilityComponent* Abilities = GetOwner()->FindComponentByClass<USwordAbilityComponent>())
	{
		Abilities->ResetCooldowns();
	}
}

void USwordHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!bDrawHealthBar || !World || World->GetNetMode() == NM_DedicatedServer || !GetOwner() || bDead)
	{
		return;
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
	const FVector Right = Camera ? Camera->GetCameraRotation().RotateVector(FVector::RightVector) : FVector::RightVector;
	const FVector Centre = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 118.f);
	const float Half = 38.f;
	const float Fraction = FMath::Clamp(Health / FMath::Max(1.f, MaxHealth), 0.f, 1.f);
	const FColor Colour = Fraction > 0.5f ? FColor(240, 190, 40) : Fraction > 0.25f ? FColor(240, 120, 30) : FColor(220, 40, 40);
	DrawDebugLine(World, Centre - Right * Half, Centre + Right * Half, FColor(25, 25, 25), false, -1.f, 0, 7.f);
	DrawDebugLine(World, Centre - Right * Half, Centre - Right * Half + Right * (2.f * Half * Fraction), Colour, false, -1.f, 1, 4.5f);
#endif
}
