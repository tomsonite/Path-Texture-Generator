// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PathTextureSettings.generated.h"

class UCanvasRenderTarget2D;
class UPathTextureColorPicker;
class UMaterialInterface;
class USplineComponent;
class UStaticMeshComponent;
class UTexture2D;
class UWorld;

UCLASS()
class PATHTEXTUREGENERATOR_API UPathTextureSettings : public UWidget
{
    GENERATED_BODY()

public:
    void ConfigureToolWindow(UPathTextureColorPicker* InColorPicker, UMaterialInterface* InLineMaterial);
    void SyncTargets();

private:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    void AddSpline();
    void AddPreviewPlane();
    void MarkSelectedSpline();
    void MarkSelectedPlane();
    void ClearSplineMark();
    void ClearPlaneMark();
    void SetPlane(UStaticMeshComponent* Component);
    void OpenFolderPicker();
    void GenerateAndApplyPathTexture();

    FText GetSplineLabel() const;
    FText GetPlaneLabel() const;
    USplineComponent* GetSpline() const;
    UStaticMeshComponent* GetPlane() const;
    USplineComponent* GetMarkedSpline() const;
    UStaticMeshComponent* GetMarkedPlane() const;
    bool DrawSplineToRenderTarget(UCanvasRenderTarget2D& RenderTarget, UWorld& World,
        const USplineComponent& Spline, const FBox& PlaneBounds) const;
    UTexture2D* SaveRenderTargetAsTexture(UCanvasRenderTarget2D& RenderTarget,
        const FString& PackageName, UTexture2D* ExistingTexture);
    static UTexture2D* CreateSplineDataTexture(const TArray<FVector2D>& Points);

    UPROPERTY()
    TObjectPtr<UMaterialInterface> LineMaterial;

    UPROPERTY()
    TObjectPtr<UPathTextureColorPicker> ColorPicker;

    TWeakObjectPtr<USplineComponent> SplineComp;
    TWeakObjectPtr<UStaticMeshComponent> PlaneComp;
    TWeakObjectPtr<USplineComponent> MarkedSpline;
    TWeakObjectPtr<UStaticMeshComponent> MarkedPlane;
    FString FolderPath = TEXT("/Game");
    FString TextureName = TEXT("MyPathTexture");
    float PathWidth = 5.f;
    float PathFeather = 2.f;
    int32 TextureResolution = 4096;
    FText LevelStatusText;
    FText PathStatusText;
};
