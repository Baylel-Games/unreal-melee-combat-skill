#include "SwordComboLibrary.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "SwordAbilityComponent.h"
#include "SwordCancelWindowNotifyState.h"
#include "SwordComboWindowNotifyState.h"

namespace
{
	const TCHAR* RecoverySuffix = TEXT("Recovery");

	// The last too-early click of each anim instance, in world seconds.
	TMap<TWeakObjectPtr<const UAnimInstance>, double> EarlyClicks;
	TWeakObjectPtr<const UAnimInstance> ReplayingFor;

	double Now(const UAnimInstance* AnimInstance)
	{
		const UWorld* World = AnimInstance->GetWorld();
		return World ? World->GetTimeSeconds() : 0.0;
	}

	void RememberEarlyClick(const UAnimInstance* AnimInstance)
	{
		for (auto It = EarlyClicks.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		EarlyClicks.Add(AnimInstance, Now(AnimInstance));
	}

	/** The Sword Combo Window notify that starts inside [AttackStart, AttackEnd), if there is one. */
	bool FindComboWindow(const UAnimMontage* Montage, float AttackStart, float AttackEnd, float& WindowStart, float& WindowEnd)
	{
		for (const FAnimNotifyEvent& Event : Montage->Notifies)
		{
			if (Event.NotifyStateClass && Event.NotifyStateClass->IsA<USwordComboWindowNotifyState>())
			{
				const float Start = Event.GetTriggerTime();
				if (Start >= AttackStart && Start < AttackEnd)
				{
					WindowStart = Start;
					WindowEnd = Event.GetEndTriggerTime();
					return true;
				}
			}
		}
		return false;
	}
}

bool USwordComboLibrary::GetSwordAttackProgress(const UAnimInstance* AnimInstance, const UAnimMontage* Montage, float& AttackStart, float& AttackEnd, float& Progress)
{
	AttackStart = AttackEnd = Progress = 0.f;
	if (!AnimInstance || !Montage)
	{
		return false;
	}
	// Only an instance that is not blending out counts as playing.
	const FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage);
	if (!Instance)
	{
		return false;
	}

	const float Position = Instance->GetPosition();
	const int32 SectionIndex = Montage->GetSectionIndexFromPosition(Position);
	if (!Montage->IsValidSectionIndex(SectionIndex))
	{
		return false;
	}
	Montage->GetSectionStartAndEndTime(SectionIndex, AttackStart, AttackEnd);

	const FString SectionName = Montage->GetSectionName(SectionIndex).ToString();
	if (SectionName.EndsWith(RecoverySuffix))
	{
		// In the recovery: the attack began with the section it recovers from.
		const int32 HitIndex = Montage->GetSectionIndex(FName(*SectionName.LeftChop(FCString::Strlen(RecoverySuffix))));
		if (Montage->IsValidSectionIndex(HitIndex))
		{
			float HitStart, HitEnd;
			Montage->GetSectionStartAndEndTime(HitIndex, HitStart, HitEnd);
			AttackStart = FMath::Min(AttackStart, HitStart);
		}
	}
	else
	{
		// In the hit: the attack runs on to the end of its recovery, if it has one.
		const int32 RecoveryIndex = Montage->GetSectionIndex(FName(*(SectionName + RecoverySuffix)));
		if (Montage->IsValidSectionIndex(RecoveryIndex))
		{
			float RecoveryStart, RecoveryEnd;
			Montage->GetSectionStartAndEndTime(RecoveryIndex, RecoveryStart, RecoveryEnd);
			AttackEnd = FMath::Max(AttackEnd, RecoveryEnd);
		}
	}

	const float Length = AttackEnd - AttackStart;
	Progress = Length > UE_KINDA_SMALL_NUMBER ? FMath::Clamp((Position - AttackStart) / Length, 0.f, 1.f) : 1.f;
	return true;
}

bool USwordComboLibrary::SwordComboAcceptsClick(const UAnimInstance* AnimInstance, const UAnimMontage* Montage, float WindowFraction)
{
	if (!AnimInstance || !Montage)
	{
		return true;
	}
	const FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage);
	float AttackStart, AttackEnd, Progress;
	if (!Instance || !GetSwordAttackProgress(AnimInstance, Montage, AttackStart, AttackEnd, Progress))
	{
		// Not playing: the click starts the combo, unless an ability is still committed.
		const AActor* Owner = AnimInstance->GetOwningActor();
		const USwordAbilityComponent* Abilities = Owner ? Owner->FindComponentByClass<USwordAbilityComponent>() : nullptr;
		if (Abilities && Abilities->IsCommitted() && ReplayingFor != AnimInstance)
		{
			RememberEarlyClick(AnimInstance);
			return false;
		}
		EarlyClicks.Remove(AnimInstance);
		return true;
	}
	// The last attack has nothing to chain into.
	if (AttackEnd >= Montage->GetPlayLength() - 0.01f)
	{
		return false;
	}

	const float Position = Instance->GetPosition();
	const int32 SectionIndex = Montage->GetSectionIndexFromPosition(Position);
	const FString SectionName = Montage->GetSectionName(SectionIndex).ToString();
	const bool bInRecovery = SectionName.EndsWith(RecoverySuffix);
	// One click per swing: once this swing has been pointed at the next hit instead of its own
	// recovery, a second click must not also queue the hit after that.
	const FName RecoveryName(*(SectionName + RecoverySuffix));
	if (!bInRecovery && Montage->IsValidSectionName(RecoveryName) && Instance->GetNextSection() != RecoveryName)
	{
		return false;
	}

	float WindowStart, WindowEnd;
	if (!FindComboWindow(Montage, AttackStart, AttackEnd, WindowStart, WindowEnd))
	{
		// No authored window on this attack: the end of the hit section.
		if (bInRecovery)
		{
			return false;
		}
		float SwingStart;
		Montage->GetSectionStartAndEndTime(SectionIndex, SwingStart, WindowEnd);
		WindowStart = WindowEnd - FMath::Clamp(WindowFraction, 0.f, 1.f) * (WindowEnd - SwingStart);
	}

	if (ReplayingFor == AnimInstance || (Position >= WindowStart && Position <= WindowEnd))
	{
		EarlyClicks.Remove(AnimInstance);
		return true;
	}
	if (Position < WindowStart)
	{
		RememberEarlyClick(AnimInstance);
	}
	return false;
}

bool USwordComboLibrary::SwordComboWindowAhead(const UAnimInstance* AnimInstance, const UAnimMontage* Montage)
{
	float AttackStart, AttackEnd, Progress;
	if (!GetSwordAttackProgress(AnimInstance, Montage, AttackStart, AttackEnd, Progress))
	{
		return false;
	}
	// The last attack has nothing to chain into.
	if (AttackEnd >= Montage->GetPlayLength() - 0.01f)
	{
		return false;
	}
	const FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage);
	const float Position = Instance->GetPosition();
	float WindowStart, WindowEnd;
	if (FindComboWindow(Montage, AttackStart, AttackEnd, WindowStart, WindowEnd))
	{
		return Position < WindowEnd;
	}
	const int32 SectionIndex = Montage->GetSectionIndexFromPosition(Position);
	return !Montage->GetSectionName(SectionIndex).ToString().EndsWith(RecoverySuffix);
}

bool USwordComboLibrary::TakeBufferedClick(const UAnimInstance* AnimInstance, float BufferTime)
{
	double ClickTime = 0.0;
	if (!AnimInstance || !EarlyClicks.RemoveAndCopyValue(AnimInstance, ClickTime))
	{
		return false;
	}
	const double Age = Now(AnimInstance) - ClickTime;
	return Age >= 0.0 && Age <= BufferTime;
}

USwordComboLibrary::FScopedBufferedClick::FScopedBufferedClick(const UAnimInstance* AnimInstance)
{
	ReplayingFor = AnimInstance;
}

USwordComboLibrary::FScopedBufferedClick::~FScopedBufferedClick()
{
	ReplayingFor = nullptr;
}

bool USwordComboLibrary::InCancelWindow(const UAnimMontage* Montage, float Position)
{
	if (!Montage)
	{
		return true;
	}
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		const UAnimNotifyState* State = Event.NotifyStateClass;
		if (State && (State->IsA<USwordCancelWindowNotifyState>() || State->IsA<USwordComboWindowNotifyState>())
			&& Position >= Event.GetTriggerTime() && Position <= Event.GetEndTriggerTime())
		{
			return true;
		}
	}
	return false;
}

void USwordComboLibrary::ReplayBufferedClick(USkeletalMeshComponent* MeshComp, float BufferTime, FName ClickEvent)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UAnimInstance* AnimInstance = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!Owner || !AnimInstance || !TakeBufferedClick(AnimInstance, BufferTime))
	{
		return;
	}
	UFunction* Event = Owner->FindFunction(ClickEvent);
	if (Event && Event->NumParms == 0)
	{
		FScopedBufferedClick Scope(AnimInstance);
		Owner->ProcessEvent(Event, nullptr);
	}
}
