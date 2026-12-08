// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

// The following copyright notice only pertains to functinality within this code file, 
// and has no jurisdiction over any other funcionality within the Path Material Generator plugin.

// Copyright (c) 2025 Rohan Singh

// Blueprint Color Picker
// 
// Slate color picker exposed to Blueprints
//
// The MIT License (MIT)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PathTextureColorPicker.generated.h"

class UMaterialInterface;
class UMaterialInstanceConstant;
class UStaticMeshComponent;
class UTexture;
class UTexture2D;

UCLASS()
class PATHTEXTUREGENERATOR_API UPathTextureColorPicker : public UWidget
{
    GENERATED_BODY()

public:
    virtual TSharedRef<SWidget> RebuildWidget() override;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PathMaterial;

    FSimpleDelegate RefreshTarget;

    void SetPlane(UStaticMeshComponent* Component);
    bool CanApplyMaterialSettings() const;
    bool ApplyMaterialSettings(UTexture2D* GeneratedTexture = nullptr);
    static UTexture* GetPlanePathTexture(const UStaticMeshComponent& Plane);
    UTexture2D* GetReusablePathTexture(FName PackageName, FName AssetName) const;

private:
    UMaterialInstanceConstant* GetEditablePreview() const;
    void SetMaterialParameters(UMaterialInstanceConstant& Material, UTexture* Mask) const;

    TWeakObjectPtr<UStaticMeshComponent> PlaneComp;
    FLinearColor SelectedColor = FLinearColor::White;
    float GlowStrength = 0.f;
    float PathOpacity = 1.f;
    FText StatusText;
};
