#include "SwordNetMontageComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"

USwordNetMontageComponent::USwordNetMontageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void USwordNetMontageComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// The owner already plays it; everyone else gets it from the server.
	DOREPLIFETIME_CONDITION(USwordNetMontageComponent, State, COND_SkipOwner);
}

UAnimInstance* USwordNetMontageComponent::GetAnimInstance() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	return Mesh ? Mesh->GetAnimInstance() : nullptr;
}

bool USwordNetMontageComponent::IsLocallyControlled() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled();
}

void USwordNetMontageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UAnimInstance* Anim = GetAnimInstance();
	if (!Anim || !IsLocallyControlled() || !GetWorld() || GetNetMode() == NM_Standalone)
	{
		return;
	}

	UAnimMontage* Current = Anim->GetCurrentActiveMontage();
	const FName Section = Current ? Anim->Montage_GetCurrentSection(Current) : NAME_None;
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bChanged = Current != LastSent.Montage || Section != LastSent.Section;
	const bool bResync = Current && Now - LastSentAt >= ResyncInterval;
	if (!bChanged && !bResync)
	{
		return;
	}

	FSwordMontageState NewState;
	NewState.Montage = Current;
	NewState.Section = Section;
	NewState.Position = Current ? Anim->Montage_GetPosition(Current) : 0.f;
	NewState.PlayRate = Current ? Anim->Montage_GetPlayRate(Current) : 1.f;
	NewState.Serial = LastSent.Serial + 1;
	LastSent = NewState;
	LastSentAt = Now;

	if (GetOwner()->HasAuthority())
	{
		State = NewState;		// the host's own character: replicate straight to the clients
	}
	else
	{
		ServerSetState(NewState);
	}
}

void USwordNetMontageComponent::ServerSetState_Implementation(const FSwordMontageState& NewState)
{
	State = NewState;
	if (!IsLocallyControlled())
	{
		Apply(NewState);
	}
}

void USwordNetMontageComponent::OnRep_State()
{
	if (!IsLocallyControlled())
	{
		Apply(State);
	}
}

void USwordNetMontageComponent::Apply(const FSwordMontageState& NewState) const
{
	UAnimInstance* Anim = GetAnimInstance();
	if (!Anim)
	{
		return;
	}
	if (!NewState.Montage)
	{
		if (UAnimMontage* Playing = Anim->GetCurrentActiveMontage())
		{
			Anim->Montage_Stop(0.2f, Playing);
		}
		return;
	}

	if (Anim->GetCurrentActiveMontage() != NewState.Montage)
	{
		Anim->Montage_Play(NewState.Montage, NewState.PlayRate, EMontagePlayReturnType::MontageLength, NewState.Position, true);
		return;
	}
	if (!NewState.Section.IsNone() && Anim->Montage_GetCurrentSection(NewState.Montage) != NewState.Section)
	{
		Anim->Montage_JumpToSection(NewState.Section, NewState.Montage);
	}
	if (FMath::Abs(Anim->Montage_GetPosition(NewState.Montage) - NewState.Position) > PositionTolerance)
	{
		Anim->Montage_SetPosition(NewState.Montage, NewState.Position);
	}
	Anim->Montage_SetPlayRate(NewState.Montage, NewState.PlayRate);
}
