#include "VFX/TerArmorVFXProfile.h"

#if WITH_EDITOR
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Misc/DataValidation.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "VFX/TerAnimNotify_ArmorDeathExplosion.h"

EDataValidationResult UTerArmorVFXEffects::IsDataValid(FDataValidationContext& Context) const
{
	Super::IsDataValid(Context);
	bool bValid = true;
	for (const FTerArmorVFXEffect* Effect : { &BreakEffect, &SmokeEffect, &SparksEffect })
	{
		if (!Effect->System)
		{
			Context.AddError(FText::FromString(TEXT("Armor effect requires a Niagara system."))); bValid = false; continue;
		}
		for (const auto& Parameter : Effect->FloatParameters)
			if (!FMath::IsFinite(Parameter.Value) || Effect->System->GetExposedParameters().IndexOf(
				FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), Parameter.Key)) == INDEX_NONE)
			{
				Context.AddError(FText::FromString(FString::Printf(TEXT("Missing/invalid float parameter %s in %s."), *Parameter.Key.ToString(), *Effect->System->GetName())));
				bValid = false;
			}
		for (const auto& Parameter : Effect->ColorParameters)
			if (!FMath::IsFinite(Parameter.Value.R) || !FMath::IsFinite(Parameter.Value.G)
				|| !FMath::IsFinite(Parameter.Value.B) || !FMath::IsFinite(Parameter.Value.A)
				|| Effect->System->GetExposedParameters().IndexOf(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), Parameter.Key)) == INDEX_NONE)
			{
				Context.AddError(FText::FromString(FString::Printf(TEXT("Missing color parameter %s in %s."), *Parameter.Key.ToString(), *Effect->System->GetName())));
				bValid = false;
			}
	}
	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}

EDataValidationResult UTerArmorVFXProfile::IsDataValid(FDataValidationContext& Context) const
{
	Super::IsDataValid(Context);
	bool bValid = true;
	auto Error = [&](const FString& Message) { Context.AddError(FText::FromString(Message)); bValid = false; };
	if (bHealthDriven)
	{
		// No armor bake; sockets are checked against the owning Blueprint's mesh.
		if (!Effects || Effects->IsDataValid(Context) == EDataValidationResult::Invalid) Error(TEXT("Invalid shared armor effects."));
		if (Parts.IsEmpty()) Error(TEXT("Health-driven profile has no parts."));
		TSet<FName> PartIds;
		for (const auto& Part : Parts)
		{
			if (Part.EntryId.IsNone() || PartIds.Contains(Part.EntryId)) Error(TEXT("Part EntryId must be nonempty and unique."));
			PartIds.Add(Part.EntryId);
			if (!FMath::IsFinite(Part.HealthThreshold) || Part.HealthThreshold <= 0.0f || Part.HealthThreshold > 1.0f)
				Error(FString::Printf(TEXT("Part %s needs a HealthThreshold in (0, 1]."), *Part.EntryId.ToString()));
			for (const auto* Attachment : { &Part.Smoke, &Part.Sparks })
				if (Attachment->SocketName.IsNone() || !Attachment->Offset.IsValid()) Error(TEXT("Invalid smoke/sparks socket or transform."));
			if (Part.TwitchAngle > 0.0f && Part.TwitchBone.IsNone())
				Error(FString::Printf(TEXT("Part %s twitches but has no TwitchBone."), *Part.EntryId.ToString()));
		}
		if (!(Twitch.MinInterval > 0.0f && Twitch.MinInterval <= Twitch.MaxInterval && Twitch.Duration > 0.0f && Twitch.Frequency > 0.0f))
			Error(TEXT("Twitch needs positive timing with MinInterval <= MaxInterval."));
		// Without a montage the owner keeps its own death; with one, the shared death checks below apply.
		if (!Death.Montage)
		{
			return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
		}
		if (!Death.bRigor) Error(TEXT("Health-driven deaths have no armor to sever; enable Death.bRigor."));
	}
	else
	{
		if (PresentationVersion != TerArmorPresentation::DataVersion) Error(TEXT("Run the armored walker optimization bake before cooking."));
		if (!Effects || Effects->IsDataValid(Context) == EDataValidationResult::Invalid) Error(TEXT("Invalid shared armor effects."));
	}
	const USkeleton* Skeleton = Death.Montage ? Death.Montage->GetSkeleton() : nullptr;
	if (!Skeleton) Error(TEXT("Death requires a montage with a skeleton."));
	if (!bHealthDriven && (!RetainedMesh || RetainedMesh->GetSkeleton()!=Skeleton || RetainedMesh->GetLODNum()==0))
		Error(TEXT("Missing merged retained mesh or incompatible skeleton."));
	const auto HasBone = [Skeleton](FName Bone) { return Skeleton && (Skeleton->GetReferenceSkeleton().FindBoneIndex(Bone) != INDEX_NONE || Skeleton->FindSocket(Bone)); };
	TArray<const UAnimMontage*> DeathMontages = { Death.Montage };
	for (const UAnimMontage* Alternate : Death.AlternateMontages) DeathMontages.Add(Alternate);
	for (const UAnimMontage* DeathMontage : DeathMontages)
	{
		if (!DeathMontage || DeathMontage->GetSkeleton() != Skeleton) { Error(TEXT("Every death montage needs the profile skeleton.")); continue; }
		// The explosion cue starts physics/VFX; the watchdog only covers interrupted or skipped montages.
		float CueTime = -1.0f;
		for (const FSlotAnimationTrack& Track : DeathMontage->SlotAnimTracks)
			for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
				if (const UAnimSequenceBase* Anim = Segment.GetAnimReference())
					for (const FAnimNotifyEvent& Event : Anim->Notifies)
						if (Event.Notify && Event.Notify->IsA<UTerAnimNotify_ArmorDeathExplosion>())
							CueTime = Segment.StartPos + (Event.GetTriggerTime() - Segment.AnimStartTime) / FMath::Max(KINDA_SMALL_NUMBER, Segment.AnimPlayRate);
		if (CueTime < 0.0f) Error(FString::Printf(TEXT("Death montage %s has no Armored Walker Explosion notify."), *DeathMontage->GetName()));
		else if (CueTime >= Death.MaxMalfunctionDuration) Error(FString::Printf(TEXT("Death montage %s explodes after the malfunction watchdog."), *DeathMontage->GetName()));
	}
	TSet<FName> Ids;
	if (!bHealthDriven && Parts.IsEmpty()) Error(TEXT("Armor profile has no parts."));
	// Health-driven parts were checked above and carry no break sockets or debris.
	for (const auto& Part : Parts)
	{
		if (bHealthDriven) break;
		if (Part.EntryId.IsNone() || Ids.Contains(Part.EntryId)) Error(TEXT("Armor EntryId must be nonempty and unique."));
		Ids.Add(Part.EntryId);
		for (const auto* Attachment : { &Part.Break, &Part.Smoke, &Part.Sparks })
			if (!HasBone(Attachment->SocketName) || !Attachment->Offset.IsValid()) Error(TEXT("Invalid armor attachment socket or transform."));
		if (Part.Debris.IsEmpty()) Error(FString::Printf(TEXT("Missing baked debris for %s."), *Part.EntryId.ToString()));
		for (const auto& Piece : Part.Debris)
			if (!Piece.Mesh || !HasBone(Piece.Bone) || !Piece.BoneLocalTransform.IsValid()
				|| !Piece.Mesh->GetBodySetup() || Piece.Mesh->GetBodySetup()->AggGeom.BoxElems.IsEmpty())
				Error(TEXT("Debris requires a valid bone, mesh and prebaked simple collision."));
	}
	// Only a profile whose every death is a rigor fall may skip the explosion.
	const bool bCanExplode = !Death.bRigor || Death.RigorChance < 1.0f;
	if ((bCanExplode && !Death.Explosion) || !HasBone(Death.ExplosionSocket) || !Death.ExplosionOffset.IsValid()) Error(TEXT("Invalid death explosion."));
	if (!FMath::IsFinite(Death.ExplosionVolume) || Death.ExplosionVolume<0) Error(TEXT("Invalid death explosion sound volume."));
	if (Death.Explosion && Death.Explosion->GetExposedParameters().IndexOf(
		FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.ExplosionScale"))) == INDEX_NONE)
		Error(TEXT("Death explosion must expose User.ExplosionScale (float)."));
	if (!FMath::IsFinite(Death.CorpseHoldTime) || Death.CorpseHoldTime < 0
		|| !FMath::IsFinite(Death.DissolveDuration) || Death.DissolveDuration <= 0
		|| !FMath::IsFinite(Death.MaxMalfunctionDuration) || Death.MaxMalfunctionDuration <= 0)
		Error(TEXT("Death timing must be finite; dissolve/watchdog durations must be positive."));
	if (Death.Materials.IsEmpty()) Error(TEXT("Missing corpse material mapping."));
	if (Death.bRigor)
	{
		if (!FMath::IsFinite(Death.RigorToppleSpeed) || Death.RigorToppleSpeed < 0) Error(TEXT("Invalid rigor topple speed."));
		if (!FMath::IsFinite(Death.RigorMaxFallTime) || Death.RigorMaxFallTime <= 0) Error(TEXT("Rigor max fall time must be positive."));
		if (!FMath::IsFinite(Death.RigorSettleTime) || Death.RigorSettleTime < 0) Error(TEXT("Invalid rigor settle time."));
		if (!FMath::IsFinite(Death.RigorHoldStiffness) || Death.RigorHoldStiffness <= 0
			|| !FMath::IsFinite(Death.RigorHoldDamping) || Death.RigorHoldDamping < 0) Error(TEXT("Rigor hold needs a positive stiffness and non-negative damping."));
		if (!FMath::IsFinite(Death.RigorVibrationAngle) || Death.RigorVibrationAngle < 0
			|| !FMath::IsFinite(Death.RigorVibrationInterval) || Death.RigorVibrationInterval < 0.02f) Error(TEXT("Invalid rigor vibration."));
		if (!FMath::IsFinite(Death.RigorChance) || Death.RigorChance < 0.0f || Death.RigorChance > 1.0f) Error(TEXT("Rigor chance must be in [0, 1]."));
	}
	if (bCanExplode)
	{
		TSet<FName> ImpulseBones;
		if (Death.Impulses.IsEmpty() || !HasBone(Death.TorsoBone)) Error(TEXT("Death requires valid severed bones and torso."));
		for (const auto& Impulse : Death.Impulses)
		{
			if (!HasBone(Impulse.Bone) || Impulse.Bone==Death.TorsoBone || ImpulseBones.Contains(Impulse.Bone)
				|| Impulse.Velocity.ContainsNaN() || Impulse.AngularVelocity.ContainsNaN()) Error(TEXT("Invalid or duplicate death impulse."));
			ImpulseBones.Add(Impulse.Bone);
		}
		if (!FMath::IsFinite(Death.TorsoSpeed) || Death.TorsoSpeed<0 || !FMath::IsFinite(Death.TorsoSpin) || Death.TorsoSpin<0
			|| !FMath::IsFinite(Death.TorsoConeDegrees) || Death.TorsoConeDegrees<0 || Death.TorsoConeDegrees>85) Error(TEXT("Invalid torso impulse settings."));
	}
	for (const auto& Pair : Death.Materials)
	{
		if (!Pair.Intact || !Pair.Dissolving || Pair.Intact->GetBlendMode() != BLEND_Opaque || Pair.Dissolving->GetBlendMode() != BLEND_Masked)
		{ Error(TEXT("Corpse material pairs must map Opaque to Masked.")); continue; }
		UMaterial* Master = Pair.Dissolving->GetMaterial();
		const auto* Mask = static_cast<const FScalarMaterialInput*>(Master->GetExpressionInputForProperty(MP_OpacityMask));
		if (!Mask || Mask->UseConstant || !Mask->Expression) Error(TEXT("OpacityMask must evaluate its connected dissolve expression, not a constant."));
		bool bStart = false, bDuration = false;
		for (UMaterialExpression* Expression : Master->GetExpressions())
			if (const auto* Scalar = Cast<UMaterialExpressionScalarParameter>(Expression))
			{
				bStart |= Scalar->ParameterName == TEXT("CorpseDissolveStart") && Scalar->bUseCustomPrimitiveData && Scalar->PrimitiveDataIndex == TerArmorPresentation::DissolveStartIndex;
				bDuration |= Scalar->ParameterName == TEXT("CorpseDissolveDuration") && Scalar->bUseCustomPrimitiveData && Scalar->PrimitiveDataIndex == TerArmorPresentation::DissolveDurationIndex;
			}
		if (!bStart || !bDuration) Error(TEXT("Corpse dissolve must use its reserved CPD start/duration slots."));
	}
	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
