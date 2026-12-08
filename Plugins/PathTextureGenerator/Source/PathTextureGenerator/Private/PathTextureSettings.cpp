// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

#include "PathTextureSettings.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "PathTextureColorPicker.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Selection.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "IContentBrowserSingleton.h"
#include "ImageUtils.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "LevelEditorViewport.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/FeedbackContext.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "RHI.h"
#include "SceneView.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "TextureResource.h"
#if UE_VERSION_OLDER_THAN(5, 4, 0)
#include "TextureCompiler.h"
#endif
#include "UObject/SavePackage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PathTextureSettings"

namespace
{
    constexpr double DefaultPreviewSize = 2000.0;
    constexpr double SplineHeightAbovePlane = 1.0;
    constexpr double PointSpacing = 10.0;
    // M_LineMaterial clamps the sampled point count to this limit.
    constexpr int32 MaxMaterialPoints = 10000;

    UWorld* GetEditorWorld()
    {
        return GEditor && !GEditor->IsPlaySessionInProgress() ? GEditor->GetEditorWorldContext().World() : nullptr;
    }

    template <typename ComponentType, typename Predicate>
    ComponentType* FindSelectedComponent(const UWorld* World, Predicate IsEligible)
    {
        if (!World)
        {
            return nullptr;
        }

        TArray<ComponentType*, TInlineAllocator<4>> Candidates;
        const auto AddCandidate = [&](ComponentType* Component)
        {
            if (Component && Component->GetWorld() == World && IsEligible(*Component))
            {
                Candidates.AddUnique(Component);
            }
        };

        FSelectionIterator ComponentIt(*GEditor->GetSelectedComponents());
        if (ComponentIt)
        {
            for (; ComponentIt; ++ComponentIt)
            {
                AddCandidate(Cast<ComponentType>(*ComponentIt));
            }
        }
        else
        {
            for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
            {
                if (AActor* Actor = Cast<AActor>(*It); Actor && Actor->GetWorld() == World)
                {
                    for (ComponentType* Component : TInlineComponentArray<ComponentType*>(Actor))
                    {
                        AddCandidate(Component);
                    }
                }
            }
        }
        return Candidates.Num() == 1 ? Candidates[0] : nullptr;
    }

    USplineComponent* FindSelectedSpline(const UWorld* World)
    {
        return FindSelectedComponent<USplineComponent>(World, [](const USplineComponent&) { return true; });
    }

    UStaticMeshComponent* FindSelectedPlane(const UWorld* World, bool bAllowOtherMeshes = false)
    {
        return FindSelectedComponent<UStaticMeshComponent>(World, [bAllowOtherMeshes](const UStaticMeshComponent& Component)
        {
            const UStaticMesh* Mesh = Component.GetStaticMesh();
            if (!Mesh)
            {
                return false;
            }

            const FVector Size = Mesh->GetBoundingBox().GetSize();
            const double ShortSide = FMath::Min(Size.X, Size.Y);
            const bool bIsFlat = ShortSide > UE_KINDA_SMALL_NUMBER && Size.Z <= ShortSide * 0.02;
            return bAllowOtherMeshes || bIsFlat || UPathTextureColorPicker::GetPlanePathTexture(Component);
        });
    }

    FText ComponentLabel(const USceneComponent* Component, bool bMarked)
    {
        if (!Component)
        {
            return LOCTEXT("NoReference", "None");
        }

        return FText::Format(bMarked ? LOCTEXT("MarkedTarget", "Marked · {0} ({1})") : LOCTEXT("SelectedTarget", "Selected · {0} ({1})"),
            FText::FromString(Component->GetOwner()->GetActorLabel()), FText::FromName(Component->GetFName()));
    }

    FLevelEditorViewportClient* GetPlacementViewport(const UWorld& World)
    {
        const auto IsUsable = [&World](FLevelEditorViewportClient* Client)
        {
            return Client && Client->GetWorld() == &World && Client->Viewport
                && Client->Viewport->GetSizeXY().GetMin() > 0;
        };
        if (IsUsable(GCurrentLevelEditingViewportClient) && GCurrentLevelEditingViewportClient->IsVisible())
        {
            return GCurrentLevelEditingViewportClient;
        }

        FViewport* ActiveViewport = GEditor->GetActiveViewport();
        FLevelEditorViewportClient* FirstVisible = nullptr;
        for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
        {
            if (IsUsable(Client))
            {
                if (Client->Viewport == ActiveViewport)
                {
                    return Client;
                }
                if (!FirstVisible && Client->IsVisible())
                {
                    FirstVisible = Client;
                }
            }
        }
        return FirstVisible;
    }

    FVector GetPlacementLocation(const FLevelEditorViewportClient& Viewport)
    {
        const FVector Start = Viewport.GetViewLocation();
        if (Viewport.IsOrtho())
        {
            if (Viewport.GetViewportType() == LVT_OrthoXY || Viewport.GetViewportType() == LVT_OrthoNegativeXY)
            {
                return FVector(Start.X, Start.Y, 0.0);
            }
            return Start;
        }

        const FVector Direction = Viewport.GetViewRotation().Vector();
        if (Direction.Z < -UE_KINDA_SMALL_NUMBER)
        {
            const double DistanceToGround = -Start.Z / Direction.Z;
            if (DistanceToGround >= 500.0 && DistanceToGround <= 5000.0)
            {
                return Start + Direction * DistanceToGround;
            }
        }
        // Place horizontal previews below eye level when the camera looks along the horizon.
        const double Drop = FMath::Abs(Direction.Z) < 0.05 ? DefaultPreviewSize / 10.0 : 0.0;
        return Start + Direction * DefaultPreviewSize - FVector(0, 0, Drop);
    }

    void FramePlacementIfNeeded(FLevelEditorViewportClient& Viewport, const FBox& Bounds)
    {
        FVector2D Pixel;
        FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
            Viewport.Viewport, Viewport.GetScene(), Viewport.EngineShowFlags));
        const FSceneView* View = Viewport.CalcSceneView(&ViewFamily);
        if (View)
        {
#if UE_VERSION_OLDER_THAN(5, 8, 0)
            const FMatrix& WorldToClip = View->ViewMatrices.GetViewProjectionMatrix();
#else
            const FMatrix& WorldToClip = View->ViewMatrices.GetWorldToClip();
#endif
            if (FSceneView::ProjectWorldToScreen(Bounds.GetCenter(), View->UnscaledViewRect, WorldToClip, Pixel)
                && View->UnscaledViewRect.Contains(FIntPoint(FMath::FloorToInt(Pixel.X), FMath::FloorToInt(Pixel.Y))))
            {
                return;
            }
        }
        Viewport.FocusViewportOnBox(Bounds, true);
    }

    bool IsProjectFolder(const FString& Path)
    {
        return Path == TEXT("/Game") || Path.StartsWith(TEXT("/Game/"));
    }

    TSharedRef<SWidget> SettingRow(const FText& Label, const TSharedRef<SWidget>& Control)
    {
        return SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(0.35f).VAlign(VAlign_Center).Padding(0, 0, 8, 0)
            [
                SNew(STextBlock).Text(Label)
            ]
            + SHorizontalBox::Slot().FillWidth(0.65f)
            [
                Control
            ];
    }

    TSharedRef<SWidget> SettingsSection(const FText& Heading, const TSharedRef<SWidget>& Content)
    {
        const ISlateStyle& Style = FAppStyle::Get();
        return SNew(SBorder)
            .BorderImage(Style.GetBrush("Brushes.Recessed"))
            .Padding(1)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBorder)
                    .BorderImage(Style.GetBrush("Brushes.Header"))
                    .Padding(10, 6)
                    [
                        SNew(STextBlock)
                        .TextStyle(Style, "DetailsView.CategoryTextStyle")
                        .Text(Heading)
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBorder)
                    .BorderImage(Style.GetBrush("Brushes.Panel"))
                    .Padding(8)
                    [
                        Content
                    ]
                ]
            ];
    }

    int32 SnapResolution(int32 Value)
    {
        Value = FMath::Clamp(Value, 128, 8192);
        const int32 Upper = FMath::RoundUpToPowerOfTwo(Value);
        const int32 Lower = FMath::Max(128, Upper / 2);
        return Upper - Value < Value - Lower ? Upper : Lower;
    }
}

void UPathTextureSettings::ConfigureToolWindow(UPathTextureColorPicker* InColorPicker, UMaterialInterface* InLineMaterial)
{
    ColorPicker = InColorPicker;
    LineMaterial = InLineMaterial;
    ColorPicker->RefreshTarget.BindUObject(this, &UPathTextureSettings::SyncTargets);
}

TSharedRef<SWidget> UPathTextureSettings::RebuildWidget()
{
    const auto ActionButton = [](const FText& Label, FSimpleDelegate Action, TAttribute<bool> Enabled = true)
    {
        return SNew(SButton)
            .Text(Label)
            .IsEnabled(Enabled)
            .HAlign(HAlign_Center)
            .OnClicked_Lambda([Action]()
            {
                Action.ExecuteIfBound();
                return FReply::Handled();
            });
    };

    const auto ActorRow = [](const FText& Label, const TSharedRef<SWidget>& Target,
                              const TSharedRef<SWidget>& AddButton, const TSharedRef<SWidget>& MarkButton,
                              const TSharedRef<SWidget>& ClearButton)
    {
        return SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
            [
                SettingRow(Label, Target)
            ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 6, 0)
                [
                    AddButton
                ]
                + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 6, 0)
                [
                    MarkButton
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    ClearButton
                ]
            ];
    };

    const TSharedRef<SVerticalBox> LevelSetup = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(2, 2, 2, 10)
        [
            ActorRow(LOCTEXT("SplineLabel", "Spline"),
                SNew(STextBlock)
                .Text_UObject(this, &UPathTextureSettings::GetSplineLabel)
                .ToolTipText_UObject(this, &UPathTextureSettings::GetSplineLabel)
                .OverflowPolicy(ETextOverflowPolicy::Ellipsis),
                ActionButton(LOCTEXT("AddSpline", "Add Spline"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::AddSpline)),
                ActionButton(LOCTEXT("MarkSpline", "Mark Selected Spline"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::MarkSelectedSpline)),
                ActionButton(LOCTEXT("ClearMark", "Clear Mark"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::ClearSplineMark),
                    TAttribute<bool>::CreateLambda([this]() { return GetMarkedSpline() != nullptr; })))
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(2)
        [
            ActorRow(LOCTEXT("PlaneLabel", "Preview Plane"),
                SNew(STextBlock)
                .Text_UObject(this, &UPathTextureSettings::GetPlaneLabel)
                .ToolTipText_UObject(this, &UPathTextureSettings::GetPlaneLabel)
                .OverflowPolicy(ETextOverflowPolicy::Ellipsis),
                ActionButton(LOCTEXT("AddPlane", "Add Preview Plane"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::AddPreviewPlane)),
                ActionButton(LOCTEXT("MarkPlane", "Mark Selected Plane"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::MarkSelectedPlane)),
                ActionButton(LOCTEXT("ClearMark", "Clear Mark"),
                    FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::ClearPlaneMark),
                    TAttribute<bool>::CreateLambda([this]() { return GetMarkedPlane() != nullptr; })))
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(2, 6, 2, 2)
        [
            SNew(STextBlock)
            .Text_Lambda([this]() { return LevelStatusText; })
            .Visibility_Lambda([this]() { return LevelStatusText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
            .AutoWrapText(true)
        ];

    const TSharedRef<SVerticalBox> PathSettings = SNew(SVerticalBox);
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SettingRow(LOCTEXT("Width", "Path Width"), SNew(SSpinBox<float>)
            .Value_Lambda([this]() { return PathWidth; })
            .MinValue(1.f).MaxValue(50.f)
            .MinFractionalDigits(1).MaxFractionalDigits(3)
            .OnValueChanged_Lambda([this](float Value) { PathWidth = Value; }))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SettingRow(LOCTEXT("Feather", "Path Feather"), SNew(SSpinBox<float>)
            .Value_Lambda([this]() { return PathFeather; })
            .MinValue(0.f).MaxValue(20.f)
            .MinFractionalDigits(1).MaxFractionalDigits(3)
            .OnValueChanged_Lambda([this](float Value) { PathFeather = Value; }))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SettingRow(LOCTEXT("Resolution", "Texture Resolution"), SNew(SSpinBox<int32>)
            .Value_Lambda([this]() { return TextureResolution; })
            .MinValue(128).MaxValue(8192).Delta(128)
            .OnValueChanged_Lambda([this](int32 Value) { TextureResolution = SnapResolution(Value); })
            .OnValueCommitted_Lambda([this](int32 Value, ETextCommit::Type) { TextureResolution = SnapResolution(Value); }))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SettingRow(LOCTEXT("Name", "Texture Name"), SNew(SEditableTextBox)
            .Text_Lambda([this]() { return FText::FromString(TextureName); })
            .OnTextChanged_Lambda([this](const FText& Value) { TextureName = Value.ToString(); }))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SettingRow(LOCTEXT("Folder", "Output Folder"), SNew(SButton)
            .Text_Lambda([this]() { return FText::FromString(FolderPath); })
            .OnClicked_Lambda([this]()
            {
                OpenFolderPicker();
                return FReply::Handled();
            }))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2, 8, 2, 2)
    [
        ActionButton(LOCTEXT("Generate", "Generate Path Texture"),
            FSimpleDelegate::CreateUObject(this, &UPathTextureSettings::GenerateAndApplyPathTexture))
    ];
    PathSettings->AddSlot().AutoHeight().Padding(2)
    [
        SNew(STextBlock)
        .Text_Lambda([this]() { return PathStatusText; })
        .Visibility_Lambda([this]() { return PathStatusText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
        .AutoWrapText(true)
    ];

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
        [
            SettingsSection(LOCTEXT("LevelSetup", "Level Setup"), LevelSetup)
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
        [
            SettingsSection(LOCTEXT("PathSettings", "Path Settings"), PathSettings)
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SettingsSection(LOCTEXT("MaterialSettings", "Material Settings"), ColorPicker->TakeWidget())
        ];
}

USplineComponent* UPathTextureSettings::GetSpline() const
{
    USplineComponent* Spline = SplineComp.Get();
    return Spline && Spline->GetWorld() == GetEditorWorld() ? Spline : nullptr;
}

UStaticMeshComponent* UPathTextureSettings::GetPlane() const
{
    UStaticMeshComponent* Plane = PlaneComp.Get();
    return Plane && Plane->GetStaticMesh() && Plane->GetWorld() == GetEditorWorld() ? Plane : nullptr;
}

USplineComponent* UPathTextureSettings::GetMarkedSpline() const
{
    USplineComponent* Spline = MarkedSpline.Get();
    return Spline && Spline->GetWorld() == GetEditorWorld() ? Spline : nullptr;
}

UStaticMeshComponent* UPathTextureSettings::GetMarkedPlane() const
{
    UStaticMeshComponent* Plane = MarkedPlane.Get();
    return Plane && Plane->GetStaticMesh() && Plane->GetWorld() == GetEditorWorld() ? Plane : nullptr;
}

FText UPathTextureSettings::GetSplineLabel() const
{
    return ComponentLabel(GetSpline(), GetMarkedSpline() != nullptr);
}

FText UPathTextureSettings::GetPlaneLabel() const
{
    return ComponentLabel(GetPlane(), GetMarkedPlane() != nullptr);
}

void UPathTextureSettings::MarkSelectedSpline()
{
    if (USplineComponent* Spline = FindSelectedSpline(GetEditorWorld()))
    {
        MarkedSpline = Spline;
        SyncTargets();
        LevelStatusText = FText::GetEmpty();
        return;
    }
    LevelStatusText = LOCTEXT("SelectSplineToMark", "Select one spline to mark.");
}

void UPathTextureSettings::MarkSelectedPlane()
{
    if (UStaticMeshComponent* Plane = FindSelectedPlane(GetEditorWorld(), true))
    {
        MarkedPlane = Plane;
        SyncTargets();
        LevelStatusText = FText::GetEmpty();
        return;
    }
    LevelStatusText = LOCTEXT("SelectPlaneToMark", "Select one preview plane or mesh component to mark.");
}

void UPathTextureSettings::ClearSplineMark()
{
    MarkedSpline.Reset();
    SyncTargets();
    LevelStatusText = FText::GetEmpty();
}

void UPathTextureSettings::ClearPlaneMark()
{
    MarkedPlane.Reset();
    SyncTargets();
    LevelStatusText = FText::GetEmpty();
}

void UPathTextureSettings::SyncTargets()
{
    const UWorld* World = GetEditorWorld();
    USplineComponent* Spline = GetMarkedSpline();
    UStaticMeshComponent* Plane = GetMarkedPlane();
    if (!Spline)
    {
        Spline = FindSelectedSpline(World);
    }
    if (!Plane)
    {
        Plane = FindSelectedPlane(World);
    }

    const bool bSplineChanged = Spline != SplineComp.Get();
    const bool bPlaneChanged = Plane != PlaneComp.Get();
    if (bSplineChanged || bPlaneChanged)
    {
        SplineComp = Spline;
        if (bPlaneChanged)
        {
            SetPlane(Plane);
        }
        LevelStatusText = FText::GetEmpty();
        PathStatusText = FText::GetEmpty();
    }
}

void UPathTextureSettings::SetPlane(UStaticMeshComponent* Component)
{
    PlaneComp = Component;
    if (ColorPicker)
    {
        ColorPicker->SetPlane(Component);
    }
    if (Component)
    {
        if (const UTexture* Texture = UPathTextureColorPicker::GetPlanePathTexture(*Component))
        {
            const FString TextureFolder = FPackageName::GetLongPackagePath(Texture->GetOutermost()->GetName());
            if (IsProjectFolder(TextureFolder))
            {
                FolderPath = TextureFolder;
                TextureName = Texture->GetName();
            }
        }
    }
}

void UPathTextureSettings::AddSpline()
{
    UWorld* World = GetEditorWorld();
    if (!World || !World->GetCurrentLevel())
    {
        LevelStatusText = LOCTEXT("NoLevelSpline", "Open a level and stop Play in Editor before adding a spline.");
        return;
    }

    FLevelEditorViewportClient* Viewport = GetPlacementViewport(*World);
    if (!Viewport)
    {
        LevelStatusText = LOCTEXT("NoPlacementViewport", "Open a level viewport before adding actors.");
        return;
    }

    FVector Location = GetPlacementLocation(*Viewport) + FVector(0, 0, SplineHeightAbovePlane);
    TWeakObjectPtr<AActor> Companion;
    // A selected pair is complete. Only a selected companion can anchor a new actor.
    if (const UStaticMeshComponent* Plane = FindSelectedSpline(World) ? nullptr : FindSelectedPlane(World))
    {
        const FBoxSphereBounds Bounds = Plane->CalcBounds(Plane->GetComponentTransform());
        Location = Bounds.Origin + FVector(0, 0, Bounds.BoxExtent.Z + SplineHeightAbovePlane);
        if (!Plane->GetOwner()->FindComponentByClass<USplineComponent>())
        {
            Companion = Plane->GetOwner();
        }
    }

    const ELevelViewportType ViewportType = Viewport->GetViewportType();
    const bool bSideView = ViewportType == LVT_OrthoYZ || ViewportType == LVT_OrthoNegativeYZ;
    const double Yaw = Viewport->IsPerspective() ? Viewport->GetViewRotation().Yaw + 90.0 : (bSideView ? 90.0 : 0.0);
    const FRotator Rotation(0, Yaw, 0);
    FScopedTransaction Transaction(LOCTEXT("PlaceSpline", "Add Path Spline"));
    AActor* Actor = GEditor->AddActor(World->GetCurrentLevel(), AActor::StaticClass(), FTransform(Rotation, Location));
    if (!Actor)
    {
        Transaction.Cancel();
        LevelStatusText = LOCTEXT("SplineFailed", "Could not add a spline to the current level.");
        return;
    }

    Actor->Modify();
    USplineComponent* Spline = NewObject<USplineComponent>(Actor, TEXT("Spline"), RF_Transactional);
    Actor->AddInstanceComponent(Spline);
    Actor->SetRootComponent(Spline);
    const FVector Midpoint = Spline->GetLocationAtDistanceAlongSpline(
        Spline->GetSplineLength() / 2.0f, ESplineCoordinateSpace::Local);
    Spline->SetWorldLocationAndRotation(Location - Rotation.RotateVector(Midpoint), Rotation);
    Spline->RegisterComponent();
    FActorLabelUtilities::SetActorLabelUnique(Actor, LOCTEXT("SplineActorLabel", "Spline").ToString());
    Actor->PostEditMove(true);
    if (AActor* PlaneActor = Companion.Get())
    {
        GEditor->SelectActor(PlaneActor, true, false);
    }
    GEditor->NoteSelectionChange();
    SyncTargets();
    LevelStatusText = GetMarkedSpline()
        ? LOCTEXT("SplineAddedWithMark", "Spline added. Clear or replace the spline mark to use it.")
        : LOCTEXT("SplineAdded", "Spline added. Edit its points in the level viewport.");
    FramePlacementIfNeeded(*Viewport, Spline->Bounds.GetBox());
    GEditor->RedrawLevelEditingViewports();
}

void UPathTextureSettings::AddPreviewPlane()
{
    UWorld* World = GetEditorWorld();
    if (!World || !World->GetCurrentLevel())
    {
        LevelStatusText = LOCTEXT("NoLevelPlane", "Open a level and stop Play in Editor before adding a preview plane.");
        return;
    }

    FLevelEditorViewportClient* Viewport = GetPlacementViewport(*World);
    if (!Viewport)
    {
        LevelStatusText = LOCTEXT("NoPlacementViewport", "Open a level viewport before adding actors.");
        return;
    }

    UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!PlaneMesh)
    {
        LevelStatusText = LOCTEXT("NoPlaneAsset", "The engine's Plane mesh could not be loaded.");
        return;
    }

    FVector Location = GetPlacementLocation(*Viewport);
    double PreviewSize = DefaultPreviewSize;
    TWeakObjectPtr<AActor> Companion;
    if (const USplineComponent* Spline = FindSelectedPlane(World) ? nullptr : FindSelectedSpline(World))
    {
        const FBox Bounds = Spline->CalcBounds(Spline->GetComponentTransform()).GetBox();
        Location = Bounds.GetCenter();
        Location.Z = Bounds.Min.Z - SplineHeightAbovePlane;
        const FVector Size = Bounds.GetSize();
        PreviewSize = FMath::Max(PreviewSize, FMath::Max(Size.X, Size.Y) * 1.25);
        if (!Spline->GetOwner()->FindComponentByClass<UStaticMeshComponent>())
        {
            Companion = Spline->GetOwner();
        }
    }

    FScopedTransaction Transaction(LOCTEXT("PlacePlane", "Add Path Preview Plane"));
    AStaticMeshActor* Actor = Cast<AStaticMeshActor>(
        GEditor->AddActor(World->GetCurrentLevel(), AStaticMeshActor::StaticClass(), FTransform(Location)));
    if (!Actor)
    {
        Transaction.Cancel();
        LevelStatusText = LOCTEXT("PlaneFailed", "Could not add a preview plane to the current level.");
        return;
    }

    UStaticMeshComponent* Plane = Actor->GetStaticMeshComponent();
    Plane->Modify();
    Plane->SetStaticMesh(PlaneMesh);
    Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Plane->SetMobility(EComponentMobility::Movable);
    const double Scale = PreviewSize / PlaneMesh->GetBoundingBox().GetSize().X;
    Actor->SetActorScale3D(FVector(Scale, Scale, 1.0));
    FActorLabelUtilities::SetActorLabelUnique(Actor, LOCTEXT("PreviewPlaneActorLabel", "Path Preview Plane").ToString());
    Actor->PostEditMove(true);
    if (AActor* SplineActor = Companion.Get())
    {
        GEditor->SelectActor(SplineActor, true, false);
    }
    GEditor->NoteSelectionChange();
    SyncTargets();
    LevelStatusText = GetMarkedPlane()
        ? LOCTEXT("PlaneAddedWithMark", "Preview plane added. Clear or replace the plane mark to use it.")
        : LOCTEXT("PlaneAdded", "Preview plane added. Generate a texture to view the path on it.");
    FramePlacementIfNeeded(*Viewport, Plane->Bounds.GetBox());
    GEditor->RedrawLevelEditingViewports();
}

void UPathTextureSettings::OpenFolderPicker()
{
    FString ChosenPath = FolderPath;
    FPathPickerConfig Config;
    Config.DefaultPath = FolderPath;
    Config.bAllowReadOnlyFolders = false;
    Config.OnPathSelected = FOnPathSelected::CreateLambda([&ChosenPath](const FString& Path) { ChosenPath = Path; });

    const TSharedRef<SWindow> Window = SNew(SWindow)
        .Title(LOCTEXT("ChooseFolder", "Choose Output Folder"))
        .ClientSize(FVector2D(420, 440))
        .SupportsMinimize(false)
        .SupportsMaximize(false);
    IContentBrowserSingleton& Browser =
        FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get();
    Window->SetContent(SNew(SVerticalBox)
        + SVerticalBox::Slot().FillHeight(1).Padding(8)
        [
            Browser.CreatePathPicker(Config)
        ]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
            [
                SNew(SButton)
                .Text(LOCTEXT("UseFolder", "Use Folder"))
                .IsEnabled_Lambda([&ChosenPath]() { return IsProjectFolder(ChosenPath); })
                .OnClicked_Lambda([this, &ChosenPath, WeakWindow = TWeakPtr<SWindow>(Window)]()
                {
                    FolderPath = ChosenPath;
                    WeakWindow.Pin()->RequestDestroyWindow();
                    return FReply::Handled();
                })
            ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SButton)
                .Text(LOCTEXT("Cancel", "Cancel"))
                .OnClicked_Lambda([WeakWindow = TWeakPtr<SWindow>(Window)]()
                {
                    WeakWindow.Pin()->RequestDestroyWindow();
                    return FReply::Handled();
                })
            ]
        ]);
    FSlateApplication::Get().AddModalWindow(Window, FSlateApplication::Get().FindWidgetWindow(TakeWidget()));
}

void UPathTextureSettings::GenerateAndApplyPathTexture()
{
    SyncTargets();
    UWorld* World = GetEditorWorld();
    const USplineComponent* Spline = GetSpline();
    const UStaticMeshComponent* Plane = GetPlane();
    if (!World || !Spline || !Plane)
    {
        PathStatusText = LOCTEXT("MissingInputs", "Select or mark one spline and one preview plane in the current editor level.");
        return;
    }
    if (!LineMaterial || !ColorPicker || !ColorPicker->CanApplyMaterialSettings())
    {
        PathStatusText = LOCTEXT("MissingMaterials", "The line material or path material is unavailable.");
        return;
    }
    if (Spline->GetSplineLength() <= UE_KINDA_SMALL_NUMBER)
    {
        PathStatusText = LOCTEXT("EmptySpline", "Add at least two distinct points to the spline.");
        return;
    }
    const FBox PlaneBounds = Plane->CalcBounds(Plane->GetComponentTransform()).GetBox();
    if (PlaneBounds.GetSize().X <= UE_KINDA_SMALL_NUMBER || PlaneBounds.GetSize().Y <= UE_KINDA_SMALL_NUMBER)
    {
        PathStatusText = LOCTEXT("EmptyPlane", "The preview plane needs nonzero width and height in world X and Y.");
        return;
    }
    if (!FApp::CanEverRender() || GUsingNullRHI || TextureResolution > static_cast<int32>(GetMax2DTextureDimension()))
    {
        PathStatusText = LOCTEXT("UnsupportedResolution", "The renderer cannot generate a texture at this resolution.");
        return;
    }

    FString Name = TextureName.TrimStartAndEnd();
    FString PackageName = FolderPath / Name;
    const FString ObjectPath = PackageName + TEXT(".") + Name;
    if (!IsProjectFolder(FolderPath) || Name.IsEmpty() || Name.Len() >= NAME_SIZE
        || Name.Equals(TEXT("None"), ESearchCase::IgnoreCase)
        || !FPackageName::IsValidLongPackageName(PackageName)
        || !FPackageName::IsValidObjectPath(ObjectPath))
    {
        PathStatusText = LOCTEXT("InvalidOutput", "Enter a valid texture name and choose a folder in project Content.");
        return;
    }

    FScopedSlowTask Progress(1, LOCTEXT("Generating", "Generating path texture…"));
    Progress.MakeDialog();
    Progress.EnterProgressFrame();

    UCanvasRenderTarget2D* RenderTarget = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(
        World, UCanvasRenderTarget2D::StaticClass(), TextureResolution, TextureResolution);
    if (!RenderTarget || !DrawSplineToRenderTarget(*RenderTarget, *World, *Spline, PlaneBounds))
    {
        PathStatusText = LOCTEXT("RenderFailed", "Could not render the spline to a texture.");
        return;
    }

    SyncTargets();
    if (GetSpline() != Spline || GetPlane() != Plane)
    {
        PathStatusText = LOCTEXT("GenerationTargetsChanged", "A path input changed during generation. Set the targets and generate again.");
        return;
    }

    UTexture2D* ExistingTexture = ColorPicker->GetReusablePathTexture(FName(*PackageName), FName(*Name));
    if (!ExistingTexture)
    {
        const FString RequestedName = Name;
        for (int32 Suffix = 1; FindPackage(nullptr, *PackageName) || FPackageName::DoesPackageExist(PackageName); ++Suffix)
        {
            Name = FString::Printf(TEXT("%s_%d"), *RequestedName, Suffix);
            if (Name.Len() >= NAME_SIZE)
            {
                PathStatusText = LOCTEXT("OutputNameTooLong", "Enter a shorter texture name to save a separate texture for this plane.");
                return;
            }
            PackageName = FolderPath / Name;
        }
    }

    UTexture2D* GeneratedTexture = SaveRenderTargetAsTexture(*RenderTarget, PackageName, ExistingTexture);
    if (!GeneratedTexture)
    {
        return;
    }

    SyncTargets();
    const bool bTargetsMatch = GetSpline() == Spline && GetPlane() == Plane;
    if (bTargetsMatch)
    {
        TextureName = Name;
    }
    PathStatusText = bTargetsMatch && ColorPicker->ApplyMaterialSettings(GeneratedTexture)
        ? FText::Format(LOCTEXT("Generated", "Saved {0} and applied it to the preview plane."), FText::FromString(PackageName))
        : FText::Format(LOCTEXT("GeneratedWithoutPreview", "Saved {0}. The preview material could not be applied."),
            FText::FromString(PackageName));
}

UTexture2D* UPathTextureSettings::SaveRenderTargetAsTexture(UCanvasRenderTarget2D& RenderTarget,
    const FString& PackageName, UTexture2D* ExistingTexture)
{
    FTextureRenderTargetResource* Resource = RenderTarget.GameThread_GetRenderTargetResource();
    TArray<FColor> Pixels;
    if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != RenderTarget.SizeX * RenderTarget.SizeY)
    {
        PathStatusText = LOCTEXT("ReadbackFailed", "Could not read the rendered texture.");
        return nullptr;
    }

    UPackage* Package = ExistingTexture ? ExistingTexture->GetOutermost() : CreatePackage(*PackageName);
    const FString Name = FPackageName::GetLongPackageAssetName(PackageName);
    UTexture2D* Texture = ExistingTexture;
    if (Texture)
    {
        Texture->PreEditChange(nullptr);
        Texture->Source.Init(RenderTarget.SizeX, RenderTarget.SizeY, 1, 1, TSF_BGRA8,
            reinterpret_cast<const uint8*>(Pixels.GetData()));
        Texture->PostEditChange();
    }
    else
    {
        FCreateTexture2DParameters Params;
        Params.bSRGB = true;
        Params.CompressionSettings = TC_EditorIcon;
        Params.MipGenSettings = TMGS_NoMipmaps;
        Params.TextureGroup = TEXTUREGROUP_UI;
        Texture = FImageUtils::CreateTexture2D(RenderTarget.SizeX, RenderTarget.SizeY, Pixels, Package,
            Name, RF_Public | RF_Standalone, Params);
    }

#if UE_VERSION_OLDER_THAN(5, 4, 0)
    UTexture* TexturesToFinish[] = { Texture };
    FTextureCompilingManager::Get().FinishCompilation(TexturesToFinish);
#else
    Texture->BlockOnAnyAsyncBuild();
#endif
    Texture->MarkPackageDirty();
    const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    SaveArgs.Error = GWarn;
    const bool bSaved = UPackage::SavePackage(Package, Texture, *Filename, SaveArgs);

    if (!ExistingTexture)
    {
        FAssetRegistryModule::AssetCreated(Texture);
    }
    if (!bSaved)
    {
        PathStatusText = FText::Format(LOCTEXT("SaveFailed", "Could not save {0}. Check that the output folder is writable."),
            FText::FromString(PackageName));
        return nullptr;
    }
    return Texture;
}

bool UPathTextureSettings::DrawSplineToRenderTarget(UCanvasRenderTarget2D& RenderTarget, UWorld& World,
    const USplineComponent& Spline, const FBox& PlaneBounds) const
{
    const double SplineLength = Spline.GetSplineLength();
    const int32 MaxSegments = FMath::Min(MaxMaterialPoints, static_cast<int32>(GetMax2DTextureDimension())) - 1;
    const int32 NumSegments = FMath::CeilToInt(FMath::Min(SplineLength / PointSpacing, double(MaxSegments)));

    TArray<FVector2D> Points;
    Points.Reserve(NumSegments + 1);
    const FVector PlaneSize = PlaneBounds.GetSize();
    for (int32 Index = 0; Index <= NumSegments; ++Index)
    {
        const double Distance = SplineLength * Index / NumSegments;
        const FVector Location = Spline.GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
        Points.Emplace((Location.X - PlaneBounds.Min.X) / PlaneSize.X, (Location.Y - PlaneBounds.Min.Y) / PlaneSize.Y);
    }

    UTexture2D* PointTexture = CreateSplineDataTexture(Points);
    UMaterialInstanceDynamic* LineInstance = UMaterialInstanceDynamic::Create(LineMaterial, &RenderTarget);
    if (!PointTexture || !LineInstance)
    {
        return false;
    }

    LineInstance->SetTextureParameterValue(TEXT("PointsTex"), PointTexture);
    LineInstance->SetScalarParameterValue(TEXT("NumSegments"), Points.Num());
    LineInstance->SetScalarParameterValue(TEXT("WorldWidth"), PathWidth);
    LineInstance->SetScalarParameterValue(TEXT("FeatherAmount"), PathFeather);
    LineInstance->SetVectorParameterValue(TEXT("PlaneSize"), FLinearColor(PlaneSize.X / 10, PlaneSize.Y / 10, 0, 0));

    RenderTarget.bNeedsTwoCopies = false;
    UKismetRenderingLibrary::ClearRenderTarget2D(&World, &RenderTarget, FLinearColor::Transparent);
    UKismetRenderingLibrary::DrawMaterialToRenderTarget(&World, &RenderTarget, LineInstance);
    return true;
}

UTexture2D* UPathTextureSettings::CreateSplineDataTexture(const TArray<FVector2D>& Points)
{
    TArray<FVector4f> Pixels;
    Pixels.Reserve(Points.Num());
    for (const FVector2D& UV : Points)
    {
        Pixels.Emplace(UV.X, UV.Y, 0.f, 0.f);
    }
#if UE_VERSION_OLDER_THAN(5, 4, 0)
    UTexture2D* Texture = UTexture2D::CreateTransient(Points.Num(), 1, PF_A32B32G32R32F);
    if (Texture)
    {
        FByteBulkData& PixelData = Texture->GetPlatformData()->Mips[0].BulkData;
        void* Destination = PixelData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Destination, Pixels.GetData(), Pixels.Num() * sizeof(FVector4f));
        PixelData.Unlock();
    }
#else
    const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FVector4f));
    UTexture2D* Texture = UTexture2D::CreateTransient(Points.Num(), 1, PF_A32B32G32R32F, NAME_None, Bytes);
#endif
    if (Texture)
    {
        Texture->MipGenSettings = TMGS_NoMipmaps;
        Texture->SRGB = false;
        Texture->Filter = TF_Nearest;
        Texture->AddressX = TA_Clamp;
        Texture->AddressY = TA_Clamp;
        Texture->NeverStream = true;
        Texture->UpdateResource();
    }
    return Texture;
}

#undef LOCTEXT_NAMESPACE
