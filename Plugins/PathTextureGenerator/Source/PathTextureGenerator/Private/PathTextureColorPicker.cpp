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

#include "PathTextureColorPicker.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Editor/Transactor.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"
#include "UObject/ReferencerFinder.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PathTextureAppearance"

namespace
{
    const FName PathTextureParameter(TEXT("PathTexture"));
    const FName PathColorParameter(TEXT("PathColor"));
    const FName GlowStrengthParameter(TEXT("GlowStrength"));
    const FName PathOpacityParameter(TEXT("PathOpacity"));
    const FName LegacyTextureParameter(TEXT("RouteTexture"));
    const FName LegacyColorParameter(TEXT("Color"));
    constexpr float MaxGlowStrength = 20.f;
    constexpr EReferencerFinderFlags ReferenceFlags =
        EReferencerFinderFlags::SkipInnerReferences | EReferencerFinderFlags::SkipWeakReferences;

    UTexture* GetPreviewTexture(const UMaterialInterface* Material)
    {
        UTexture* Texture = nullptr;
        if (Material && !Material->GetTextureParameterValue(FHashedMaterialParameterInfo(PathTextureParameter), Texture))
        {
            Material->GetTextureParameterValue(FHashedMaterialParameterInfo(LegacyTextureParameter), Texture);
        }
        return Texture;
    }
}

TSharedRef<SWidget> UPathTextureColorPicker::RebuildWidget()
{
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(2)
        [
            SNew(SGridPanel)
            .FillColumn(1, 1.f)
            + SGridPanel::Slot(0, 0).VAlign(VAlign_Center).Padding(0, 0, 12, 4)
            [
                SNew(STextBlock).Text(LOCTEXT("PathColor", "Path Color"))
            ]
            + SGridPanel::Slot(1, 0).Padding(0, 0, 0, 4)
            [
                SNew(SButton)
                .ToolTipText(LOCTEXT("ChoosePathColor", "Choose the path color"))
                .OnClicked_Lambda([this]()
                {
                    FColorPickerArgs Args;
                    Args.ParentWidget = TakeWidget();
                    Args.bIsModal = true;
                    Args.bClampValue = true;
                    Args.bOnlyRefreshOnOk = true;
                    Args.InitialColor = SelectedColor;
                    Args.OnColorCommitted = FOnLinearColorValueChanged::CreateWeakLambda(
                        this, [this](FLinearColor Color) { SelectedColor = Color.GetClamped(); });
                    OpenColorPicker(Args);
                    return FReply::Handled();
                })
                [
                    SNew(SColorBlock)
                    .Color_Lambda([this]() { return SelectedColor; })
                    .Size(FVector2D(64, 16))
                ]
            ]
            + SGridPanel::Slot(0, 1).VAlign(VAlign_Center).Padding(0, 0, 12, 4)
            [
                SNew(STextBlock).Text(LOCTEXT("GlowStrength", "Glow Strength"))
            ]
            + SGridPanel::Slot(1, 1).Padding(0, 0, 0, 4)
            [
                SNew(SSpinBox<float>)
                .ToolTipText(LOCTEXT("GlowStrengthHint", "Set to zero to turn off the additional glow."))
                .Value_Lambda([this]() { return GlowStrength; })
                .MinValue(0.f).MaxValue(MaxGlowStrength)
                .MaxFractionalDigits(2)
                .OnValueChanged_Lambda([this](float Value) { GlowStrength = Value; })
            ]
            + SGridPanel::Slot(0, 2).VAlign(VAlign_Center).Padding(0, 0, 12, 0)
            [
                SNew(STextBlock).Text(LOCTEXT("PathOpacity", "Path Opacity (%)"))
            ]
            + SGridPanel::Slot(1, 2)
            [
                SNew(SSpinBox<float>)
                .ToolTipText(LOCTEXT("PathOpacityHint", "Controls how much of the scene shows through the path."))
                .Value_Lambda([this]() { return PathOpacity * 100.f; })
                .MinValue(0.f).MaxValue(100.f)
                .MaxFractionalDigits(1)
                .OnValueChanged_Lambda([this](float Value) { PathOpacity = Value / 100.f; })
            ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(2, 8, 2, 2)
        [
            SNew(SButton)
            .HAlign(HAlign_Center)
            .Text(LOCTEXT("ApplyToPlane", "Apply to Plane"))
            .ToolTipText(LOCTEXT("ApplyToPlaneHint", "Apply these settings to the active preview plane."))
            .OnClicked_Lambda([this]()
            {
                StatusText = ApplyMaterialSettings()
                    ? LOCTEXT("Applied", "Material settings applied to the preview plane.")
                    : LOCTEXT("NoPreview", "Select or mark one preview plane to apply its material settings.");
                return FReply::Handled();
            })
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(2)
        [
            SNew(STextBlock)
            .Text_Lambda([this]() { return StatusText; })
            .Visibility_Lambda([this]() { return StatusText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
            .AutoWrapText(true)
        ];
}

void UPathTextureColorPicker::SetPlane(UStaticMeshComponent* Component)
{
    PlaneComp = Component;
    StatusText = FText::GetEmpty();
    const UMaterialInterface* Material = Component ? Component->GetMaterial(0) : nullptr;
    FLinearColor ExistingColor;
    const bool bHasPathColor = Material &&
        Material->GetVectorParameterValue(FHashedMaterialParameterInfo(PathColorParameter), ExistingColor);
    if (bHasPathColor || GetPreviewTexture(Material))
    {
        if (bHasPathColor || Material->GetVectorParameterValue(FHashedMaterialParameterInfo(LegacyColorParameter), ExistingColor))
        {
            SelectedColor = ExistingColor.GetClamped();
        }

        float ExistingGlow = 0.f;
        float ExistingOpacity = 1.f;
        Material->GetScalarParameterValue(FHashedMaterialParameterInfo(GlowStrengthParameter), ExistingGlow);
        Material->GetScalarParameterValue(FHashedMaterialParameterInfo(PathOpacityParameter), ExistingOpacity);
        GlowStrength = FMath::Clamp(ExistingGlow, 0.f, MaxGlowStrength);
        PathOpacity = FMath::Clamp(ExistingOpacity, 0.f, 1.f);
    }
}

bool UPathTextureColorPicker::CanApplyMaterialSettings() const
{
    const UStaticMeshComponent* Plane = PlaneComp.Get();
    return Plane && Plane->GetStaticMesh() && PathMaterial && GEditor && !GEditor->IsPlaySessionInProgress()
        && Plane->GetWorld() == GEditor->GetEditorWorldContext().World();
}

UTexture* UPathTextureColorPicker::GetPlanePathTexture(const UStaticMeshComponent& Plane)
{
    return GetPreviewTexture(Plane.GetMaterial(0));
}

UMaterialInstanceConstant* UPathTextureColorPicker::GetEditablePreview() const
{
    UStaticMeshComponent* Plane = PlaneComp.Get();
    UMaterialInstanceConstant* Preview = Plane ? Cast<UMaterialInstanceConstant>(Plane->GetMaterial(0)) : nullptr;
    if (!Preview || Preview->GetOuter() != Plane || Preview->Parent != PathMaterial)
    {
        return nullptr;
    }

    // The editor undo buffer keeps historical references to the preview.
    const TSet<UObject*> Ignored = { Plane, GEditor->Trans.Get() };
    const TArray<UObject*> Referencers = FReferencerFinder::GetAllReferencers(
        TArray<UObject*>{ Preview }, &Ignored, ReferenceFlags);
    return Referencers.IsEmpty() ? Preview : nullptr;
}

UTexture2D* UPathTextureColorPicker::GetReusablePathTexture(FName PackageName, FName AssetName) const
{
    const UStaticMeshComponent* Plane = PlaneComp.Get();
    UTexture2D* Texture = Plane ? Cast<UTexture2D>(GetPlanePathTexture(*Plane)) : nullptr;
    if (!Texture || Texture->GetFName() != AssetName || Texture->GetOutermost()->GetFName() != PackageName)
    {
        return nullptr;
    }

    UMaterialInstanceConstant* Preview = GetEditablePreview();
    IAssetRegistry& Registry = FAssetRegistryModule::GetRegistry();
    if (!Preview || Registry.IsLoadingAssets())
    {
        return nullptr;
    }

    TArray<FName> PackageReferencers;
    Registry.GetReferencers(PackageName, PackageReferencers);
    const FName PreviewPackage = Preview->GetPackage()->GetFName();
    if (PackageReferencers.ContainsByPredicate([PreviewPackage](FName Referencer) { return Referencer != PreviewPackage; }))
    {
        return nullptr;
    }

    // The registry covers saved assets. Also check live objects, including unsaved previews in this level.
    const TSet<UObject*> Ignored = { Preview, GEditor->Trans.Get() };
    const TArray<UObject*> LiveReferencers = FReferencerFinder::GetAllReferencers(
        TArray<UObject*>{ Texture }, &Ignored, ReferenceFlags);
    return LiveReferencers.IsEmpty() ? Texture : nullptr;
}

bool UPathTextureColorPicker::ApplyMaterialSettings(UTexture2D* GeneratedTexture)
{
    RefreshTarget.ExecuteIfBound();
    if (!CanApplyMaterialSettings())
    {
        return false;
    }

    UStaticMeshComponent* Plane = PlaneComp.Get();
    UMaterialInterface* PreviousMaterial = Plane->GetMaterial(0);
    UTexture* Mask = GeneratedTexture ? GeneratedTexture : GetPreviewTexture(PreviousMaterial);
    const FScopedTransaction Transaction(LOCTEXT("EditPreview", "Update Path Preview"));
    Plane->GetOwner()->Modify();
    Plane->Modify();

    // Store the preview material with its plane so each path keeps its own texture and appearance.
    UMaterialInstanceConstant* Preview = GetEditablePreview();
    if (!Preview)
    {
        Preview = NewObject<UMaterialInstanceConstant>(Plane, NAME_None, RF_Transactional);
        Preview->SetParentEditorOnly(PathMaterial);
    }
    Preview->Modify();
    SetMaterialParameters(*Preview, Mask);
    Plane->SetMaterial(0, Preview);
    Plane->MarkPackageDirty();
    GEditor->RedrawLevelEditingViewports();
    return true;
}

void UPathTextureColorPicker::SetMaterialParameters(UMaterialInstanceConstant& Material, UTexture* Mask) const
{
    Material.PreEditChange(nullptr);
    if (Mask)
    {
        Material.SetTextureParameterValueEditorOnly(PathTextureParameter, Mask);
    }
    Material.SetVectorParameterValueEditorOnly(PathColorParameter, SelectedColor);
    Material.SetScalarParameterValueEditorOnly(GlowStrengthParameter, GlowStrength);
    Material.SetScalarParameterValueEditorOnly(PathOpacityParameter, PathOpacity);
    Material.PostEditChange();
}

#undef LOCTEXT_NAMESPACE
