#include "UI/TargetInfo/TerTargetInfoComponent.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

// ---------------- Component 생명주기 ----------------

UTerTargetInfoComponent::UTerTargetInfoComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UTerTargetInfoComponent::BeginPlay()
{
    Super::BeginPlay();
    for (FTerTargetArmorBinding& Armor : ArmorBindings)
    {
        for (FTerArmorShieldValue& Shield : Armor.Shields)
        {
            Shield.ShieldValue = FMath::Max(0, Shield.ShieldValue);
        }
    }
    if (TargetViewModel)
    {
        TargetViewModel->Initialize(this);
    }
    else
    {
        EnsureTargetViewModel();
    }
}

// ---------------- Target 정보 / 전체 바운드 ----------------

void UTerTargetInfoComponent::SetDisplayName(const FText& NewName)
{
    DisplayName = NewName;
    EnsureTargetViewModel();
    TargetViewModel->SetDisplayName(DisplayName);
    OnInfoChanged.Broadcast();
}

void UTerTargetInfoComponent::SetHealth(float NewHealth, float NewMaxHealth)
{
    MaxHealth = FMath::Max(1.0f, NewMaxHealth);
    Health = FMath::Clamp(NewHealth, 0.0f, MaxHealth);
    EnsureTargetViewModel();
    TargetViewModel->SetHealth(Health, MaxHealth);
    OnInfoChanged.Broadcast();
}

UTerTargetInfoViewModel* UTerTargetInfoComponent::GetTargetViewModel()
{
    EnsureTargetViewModel();
    return TargetViewModel;
}

void UTerTargetInfoComponent::EnsureTargetViewModel()
{
    if (!TargetViewModel)
    {
        TargetViewModel = NewObject<UTerTargetInfoViewModel>(this);
        TargetViewModel->Initialize(this);
    }
}

TArray<UMeshComponent*> UTerTargetInfoComponent::GetTrackedMeshes() const
{
    TArray<UMeshComponent*> Meshes;
    if (TrackedMeshes.IsEmpty())
    {
        if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
        {
            if (UMeshComponent* Mesh = Character->GetMesh())
            {
                Meshes.Add(Mesh);
            }
        }
        return Meshes;
    }

    for (const FComponentReference& Reference : TrackedMeshes)
    {
        UMeshComponent* Mesh = Cast<UMeshComponent>(Reference.GetComponent(GetOwner()));
        if (IsValid(Mesh) && Mesh->GetOwner() == GetOwner())
        {
            Meshes.AddUnique(Mesh);
        }
    }
    return Meshes;
}

bool UTerTargetInfoComponent::GetWorldBounds(FVector& Min, FVector& Max)
{
    FBox Bounds(ForceInit);
    if (GetOwner() && !GetOwner()->IsHidden())
    {
        for (UMeshComponent* Mesh : GetTrackedMeshes())
        {
            if (Mesh->IsRegistered() && Mesh->IsVisible() && !Mesh->bHiddenInGame)
            {
                Bounds += Mesh->Bounds.GetBox();
            }
        }
    }
    Min = Bounds.IsValid ? Bounds.Min : FVector::ZeroVector;
    Max = Bounds.IsValid ? Bounds.Max : FVector::ZeroVector;
    return Bounds.IsValid != 0;
}

// ---------------- Armor 목록 / 정보 갱신 ----------------

void UTerTargetInfoComponent::SetArmorList(const TArray<FTerTargetArmorBinding>& NewArmors)
{
    ArmorBindings = NewArmors;
    for (FTerTargetArmorBinding& Armor : ArmorBindings)
    {
        for (FTerArmorShieldValue& Shield : Armor.Shields)
        {
            Shield.ShieldValue = FMath::Max(0, Shield.ShieldValue);
        }
    }
    ArmorBoundsCaches.Reset();
    EnsureTargetViewModel();
    TargetViewModel->SetArmorList(ArmorBindings);
    OnArmorListChanged.Broadcast();
}

TArray<FTerTargetArmorBinding> UTerTargetInfoComponent::GetArmorList() const
{
    return ArmorBindings;
}

bool UTerTargetInfoComponent::SetArmorShieldValue(int32 ArmorIndex,
    ETerArmorShieldType ArmorType, int32 ShieldValue)
{
    if (!ArmorBindings.IsValidIndex(ArmorIndex))
    {
        return false;
    }
    TArray<FTerArmorShieldValue>& Shields = ArmorBindings[ArmorIndex].Shields;
    // 같은 타입의 중복 작성도 하나의 갱신 값으로 정리한다.
    Shields.RemoveAll([ArmorType](const FTerArmorShieldValue& Value)
    {
        return Value.ArmorType == ArmorType;
    });
    Shields.Emplace(ArmorType, FMath::Max(0, ShieldValue));
    EnsureTargetViewModel();
    TargetViewModel->SetArmorData(ArmorIndex, &ArmorBindings[ArmorIndex]);
    OnInfoChanged.Broadcast();
    return true;
}

bool UTerTargetInfoComponent::SetArmorDisplayName(int32 ArmorIndex, const FText& NewName)
{
    if (!ArmorBindings.IsValidIndex(ArmorIndex))
    {
        return false;
    }
    ArmorBindings[ArmorIndex].DisplayName = NewName;
    EnsureTargetViewModel();
    TargetViewModel->SetArmorData(ArmorIndex, &ArmorBindings[ArmorIndex]);
    OnInfoChanged.Broadcast();
    return true;
}

// ---------------- Armor 메시 / 본-정점 캐시 ----------------

USkeletalMeshComponent* UTerTargetInfoComponent::GetArmorSocketMesh() const
{
    USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(
        ArmorSocketMesh.GetComponent(GetOwner()));
    if (Mesh)
    {
        return Mesh;
    }
    for (UMeshComponent* TrackedMesh : GetTrackedMeshes())
    {
        if (USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(TrackedMesh))
        {
            return SkeletalMesh;
        }
    }
    return nullptr;
}

void UTerTargetInfoComponent::RebuildBoundsCache()
{
    ArmorBoundsCaches.Reset();
    OnInfoChanged.Broadcast();
}

FString UTerTargetInfoComponent::GetArmorBoundsError(int32 ArmorIndex) const
{
    if (!ArmorBindings.IsValidIndex(ArmorIndex))
    {
        return TEXT("Armor List index does not exist.");
    }
    return ArmorBoundsCaches.IsValidIndex(ArmorIndex)
        ? ArmorBoundsCaches[ArmorIndex].Error : FString();
}

void UTerTargetInfoComponent::BuildArmorBoundsCache(USkeletalMeshComponent* Mesh,
    const FTerTargetArmorBinding& Armor, FTerArmorBoundsCache& Cache)
{
    Cache.PathBones.Reset();
    Cache.PathVertices.Reset();
    Cache.Error.Reset();
    Cache.Asset = Mesh->GetSkeletalMeshAsset();
    Cache.StartSocket = Armor.StartSocket;
    Cache.EndSocket = Armor.EndSocket;
    const int32 Start = Mesh->GetBoneIndex(Mesh->GetSocketBoneName(Armor.StartSocket));
    int32 Bone = Mesh->GetBoneIndex(Mesh->GetSocketBoneName(Armor.EndSocket));
    if (Start == INDEX_NONE || Bone == INDEX_NONE)
    {
        Cache.Error = TEXT("Sockets must resolve to skeletal bones.");
        return;
    }
    const FReferenceSkeleton& Skeleton = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
    TArray<int32> Ancestors;
    for (int32 Parent = Start; Parent != INDEX_NONE; Parent = Skeleton.GetParentIndex(Parent))
    {
        Ancestors.Add(Parent);
    }
    while (Bone != INDEX_NONE && !Ancestors.Contains(Bone))
    {
        Cache.PathBones.Add(Bone);
        Bone = Skeleton.GetParentIndex(Bone);
    }
    if (Bone == INDEX_NONE)
    {
        Cache.Error = TEXT("Start and end bones have no shared hierarchy.");
        Cache.PathBones.Reset();
        return;
    }
    for (int32 Parent : Ancestors)
    {
        Cache.PathBones.Add(Parent);
        if (Parent == Bone)
        {
            break;
        }
    }
    FSkeletalMeshRenderData* RenderData = Mesh->GetSkeletalMeshRenderData();
    FSkinWeightVertexBuffer* Weights = RenderData && !RenderData->LODRenderData.IsEmpty()
        ? Mesh->GetSkinWeightBuffer(0) : nullptr;
    if (!RenderData || RenderData->LODRenderData.IsEmpty() || !Weights
        || !Weights->GetDataVertexBuffer()->GetWeightData()
        || !RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetVertexData())
    {
        Cache.Error = TEXT("LOD0 CPU vertex/skin-weight data required. Enable Allow CPU Access.");
        return;
    }
    const FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[0];
    for (const FSkelMeshRenderSection& Section : LOD.RenderSections)
    {
        for (uint32 Vertex = Section.BaseVertexIndex;
            Vertex < Section.BaseVertexIndex + Section.NumVertices; ++Vertex)
        {
            uint32 Offset;
            uint32 Count;
            Weights->GetVertexInfluenceOffsetCount(Vertex, Offset, Count);
            for (uint32 Influence = 0; Influence < Count; ++Influence)
            {
                const uint32 LocalBone = Weights->GetBoneIndex(Vertex, Influence);
                if (Weights->GetBoneWeight(Vertex, Influence) > 0
                    && Section.BoneMap.IsValidIndex(LocalBone)
                    && Cache.PathBones.Contains(Section.BoneMap[LocalBone]))
                {
                    Cache.PathVertices.Add(Vertex);
                    break;
                }
            }
        }
    }
}

// ---------------- Armor 부착 메시 / 스키닝 / 최종 바운드 ----------------

FBox UTerTargetInfoComponent::GetAttachedArmorBounds(USkeletalMeshComponent* Mesh,
    const FTerTargetArmorBinding& Armor, const FTerArmorBoundsCache& Cache) const
{
    const bool bSingleSocket = Armor.StartSocket == Armor.EndSocket;
    FBox Bounds(ForceInit);
    TArray<USceneComponent*> Children;
    Mesh->GetChildrenComponents(true, Children);
    for (USceneComponent* Child : Children)
    {
        UMeshComponent* AttachedMesh = Cast<UMeshComponent>(Child);
        if (!AttachedMesh || !AttachedMesh->IsRegistered() || !AttachedMesh->IsVisible()
            || AttachedMesh->bHiddenInGame || AttachedMesh->GetOwner()->IsHidden())
        {
            continue;
        }
        USceneComponent* Attachment = Child;
        while (Attachment->GetAttachParent() && Attachment->GetAttachParent() != Mesh)
        {
            Attachment = Attachment->GetAttachParent();
        }
        const FName Socket = Attachment->GetAttachSocketName();
        const int32 Bone = Mesh->GetBoneIndex(Mesh->GetSocketBoneName(Socket));
        if (bSingleSocket ? Socket == Armor.StartSocket : Cache.PathBones.Contains(Bone))
        {
            Bounds += AttachedMesh->Bounds.GetBox();
        }
    }
    return Bounds;
}

bool UTerTargetInfoComponent::UpdateSkinnedArmorBounds(USkeletalMeshComponent* Mesh,
    const FTerTargetArmorBinding& Armor, FTerArmorBoundsCache& Cache, FBox& Bounds)
{
    FSkeletalMeshRenderData* RenderData = Mesh->GetSkeletalMeshRenderData();
    FSkinWeightVertexBuffer* Weights = RenderData && !RenderData->LODRenderData.IsEmpty()
        ? Mesh->GetSkinWeightBuffer(0) : nullptr;
    if (!RenderData || RenderData->LODRenderData.IsEmpty() || !Weights
        || !Weights->GetDataVertexBuffer()->GetWeightData()
        || !RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer
            .GetVertexData())
    {
        Cache.Error = TEXT("CPU bounds data is no longer available.");
        return false;
    }
    TArray<FMatrix44f> Matrices;
    Mesh->GetCurrentRefToLocalMatrices(Matrices, 0);
    for (int32 Vertex : Cache.PathVertices)
    {
        const FVector Position(USkinnedMeshComponent::GetSkinnedVertexPosition(
            Mesh, Vertex, RenderData->LODRenderData[0], *Weights, Matrices));
        Bounds += Mesh->GetComponentTransform().TransformPosition(Position);
    }
    // Include socket offsets even if they extend beyond the influenced vertex region.
    Bounds += Mesh->GetSocketLocation(Armor.StartSocket);
    Bounds += Mesh->GetSocketLocation(Armor.EndSocket);
    return true;
}

bool UTerTargetInfoComponent::GetArmorWorldBounds(int32 ArmorIndex, FVector& Min, FVector& Max)
{
    Min = Max = FVector::ZeroVector;
    if (!ArmorBindings.IsValidIndex(ArmorIndex))
    {
        return false;
    }
    ArmorBoundsCaches.SetNum(ArmorBindings.Num());
    const FTerTargetArmorBinding& Armor = ArmorBindings[ArmorIndex];
    FTerArmorBoundsCache& Cache = ArmorBoundsCaches[ArmorIndex];
    if (Armor.StartSocket.IsNone() && Armor.EndSocket.IsNone())
    {
        Cache.Error.Reset();
        Cache.Asset.Reset();
        return GetWorldBounds(Min, Max);
    }
    USkeletalMeshComponent* Mesh = GetArmorSocketMesh();
    if (!Mesh || !Mesh->GetSkeletalMeshAsset() || Mesh->GetOwner() != GetOwner()
        || !Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->bHiddenInGame
        || GetOwner()->IsHidden())
    {
        Cache.Error = TEXT("Select a visible skeletal mesh on this actor.");
        Cache.Asset.Reset();
        return false;
    }
    if (Armor.StartSocket.IsNone() || Armor.EndSocket.IsNone()
        || !Mesh->DoesSocketExist(Armor.StartSocket) || !Mesh->DoesSocketExist(Armor.EndSocket))
    {
        Cache.Error = TEXT("Start/end socket or bone does not exist.");
        Cache.Asset.Reset();
        return false;
    }
    const bool bSingleSocket = Armor.StartSocket == Armor.EndSocket;
    if (!bSingleSocket && (Cache.Asset != Mesh->GetSkeletalMeshAsset()
        || Cache.StartSocket != Armor.StartSocket || Cache.EndSocket != Armor.EndSocket))
    {
        BuildArmorBoundsCache(Mesh, Armor, Cache);
    }
    if (!bSingleSocket && !Cache.Error.IsEmpty())
    {
        return false;
    }
    FBox Bounds = GetAttachedArmorBounds(Mesh, Armor, Cache);
    if (bSingleSocket)
    {
        Cache.Error.Reset();
        if (!Bounds.IsValid)
        {
            const FVector HalfSize = Armor.MinimumBoundsSize.ComponentMax(FVector(1.0)) * 0.5;
            Bounds = FBox(-HalfSize, HalfSize).TransformBy(
                Mesh->GetSocketTransform(Armor.StartSocket));
        }
    }
    else if (!UpdateSkinnedArmorBounds(Mesh, Armor, Cache, Bounds))
    {
        return false;
    }
    Min = Bounds.Min;
    Max = Bounds.Max;
    return Bounds.IsValid != 0;
}
