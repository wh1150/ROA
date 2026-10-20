#pragma once

#include "Blueprint/UserWidget.h"
#include "TerSugetPaintWidget.generated.h"

class ATerSuget;
class UTerSugetPaintComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UTexture2D;
class AActor;
class ACameraActor;
class STextBlock;
class SEditableTextBox;
class USkeletalMesh;
class UStaticMesh;

UCLASS()
class TERSUGETCUSTOMIZATION_API UTerSugetPaintWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UTerSugetPaintWidget(const FObjectInitializer& ObjectInitializer);
	bool InitializePainter(ATerSuget* InSuget);
	void ActivatePainterInput();
	void ShutdownPainter();
	void PaintAt(const FVector2D& ScreenUV);
	void Orbit(const FVector2D& Delta);
	void Zoom(float Delta);
	void BeginStroke();
	void Close(bool bSave);
	bool GetBrushPreview(const FVector2D& ScreenUV, float& OutRadiusUV) const;
	FLinearColor GetBrushPreviewColor() const { return bErase ? FLinearColor::White : BrushColor; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FTerSugetPaintSurfaceTest;
#endif
	struct FPaintTriangle
	{
		FVector A, B, C;
		FVector2D UVA, UVB, UVC;
		FVector3f ReferenceX = FVector3f::ZeroVector;
		int32 PaintLayer = INDEX_NONE;
	};
	struct FComponentTickState
	{
		TWeakObjectPtr<UActorComponent> Component;
		bool bEnabled;
	};
	bool BuildTriangles();
	bool TraceSurface(const FVector2D& ScreenUV, FVector& OutPoint, FVector& OutDirection) const;
	void BuildPositionMaps();
	void FlushPendingPaint();
	void UpdateCamera();
	void UpdateViewportAspect();
	void CleanupPainterScene();
	void SetBrushColor(const FLinearColor& Color);
	void SetBrushHSV(const FLinearColor& HSV);
	void UpdateHexText();
	UPROPERTY(Transient) TObjectPtr<ATerSuget> Suget;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Preview", meta=(AllowPrivateAccess="true")) TObjectPtr<USkeletalMesh> PreviewMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Preview", meta=(AllowPrivateAccess="true")) TObjectPtr<UStaticMesh> PreviewVisorMesh;
	UPROPERTY(Transient) TObjectPtr<UTerSugetPaintComponent> PaintComponent;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> PaintCamera;
	TWeakObjectPtr<AActor> OriginalViewTarget;
	bool bOriginalAutoManageCamera = true;
	bool bOwnsCamera = false;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> PaintBody;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> PaintVisor;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> DepthCapture;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> DepthTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> PositivePositionMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> NegativePositionMap;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> VisorPositionMap;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> PaintTargets;
	struct FPaintSegment { FVector3f A, B; };
	TArray<FPaintSegment> PendingSegments;
	int32 PaintTargetIndex = 0;
	TArray<FPaintTriangle> Triangles;
	TArray<FComponentTickState> ComponentTicks;
	int32 OriginalForcedLOD = 0;
	bool bOriginalActorTick = false;
	bool bOriginalPauseAnims = false;
	bool bActorFrozen = false;
	TArray<FColor> OriginalPositive, OriginalNegative, OriginalVisor;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<SEditableTextBox> HexText;
	FVector PaintCenter = FVector::ZeroVector;
	FVector PreviousPoint = FVector::ZeroVector;
	FLinearColor BrushColor = FLinearColor::Red;
	FLinearColor BrushHSV = FLinearColor(0, 1, 1, 1);
	float BrushRadius = 0.8f;
	float ViewAspect = 1.0f;
	float Yaw = 90.0f;
	float Pitch = 5.0f;
	float Distance = 65.0f;
	bool bErase = false;
	bool bHasPreviousPoint = false;
	bool bCommitted = false;
	bool bHasPaintBaseline = false;
	bool bPainterShutdown = false;
	bool bOwnsInputMode = false;
	bool bOriginalShowMouseCursor = false;
};
