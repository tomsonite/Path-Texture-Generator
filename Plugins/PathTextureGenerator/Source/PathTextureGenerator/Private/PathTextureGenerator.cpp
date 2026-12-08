// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

#include "PathTextureGenerator.h"

#include "PathTextureColorPicker.h"
#include "Engine/Selection.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Materials/MaterialInterface.h"
#include "Styling/AppStyle.h"
#include "PathTextureSettings.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SCompoundWidget.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "FPathTextureGeneratorModule"

namespace
{
	const FName ToolTabId(TEXT("PathTextureGenerator"));

	class SPathTextureGenerator : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPathTextureGenerator) {}
		SLATE_END_ARGS()

		~SPathTextureGenerator()
		{
			USelection::SelectionChangedEvent.Remove(SelectionChangedHandle);
			USelection::SelectObjectEvent.Remove(SelectObjectHandle);
		}

		void Construct(const FArguments& Args)
		{
			ColorPicker.Reset(NewObject<UPathTextureColorPicker>());
			ColorPicker->PathMaterial = LoadObject<UMaterialInterface>(
				nullptr, TEXT("/PathTextureGenerator/Materials/M_Path_Unlit.M_Path_Unlit"));

			TextureSettings.Reset(NewObject<UPathTextureSettings>());
			TextureSettings->ConfigureToolWindow(ColorPicker.Get(), LoadObject<UMaterialInterface>(
				nullptr, TEXT("/PathTextureGenerator/Materials/M_LineMaterial.M_LineMaterial")));
			TextureSettings->SyncTargets();
			SelectionChangedHandle = USelection::SelectionChangedEvent.AddSP(this, &SPathTextureGenerator::OnEditorSelectionChanged);
			SelectObjectHandle = USelection::SelectObjectEvent.AddSP(this, &SPathTextureGenerator::OnEditorSelectionChanged);

			ChildSlot.Padding(12)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					TextureSettings->TakeWidget()
				]
			];
		}

	private:
		void OnEditorSelectionChanged(UObject*)
		{
			TextureSettings->SyncTargets();
		}

		TStrongObjectPtr<UPathTextureColorPicker> ColorPicker;
		TStrongObjectPtr<UPathTextureSettings> TextureSettings;
		FDelegateHandle SelectionChangedHandle;
		FDelegateHandle SelectObjectHandle;
	};
}

void FPathTextureGeneratorModule::StartupModule()
{
	if (IsRunningCommandlet())
	{
		return;
	}

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FPathTextureGeneratorModule::RegisterTabSpawner));
}

void FPathTextureGeneratorModule::ShutdownModule()
{
	UToolMenus::UnRegisterStartupCallback(this);

	if (bTabRegistered && FSlateApplication::IsInitialized())
	{
		const TSharedRef<FGlobalTabmanager> TabManager = FGlobalTabmanager::Get();
		if (TSharedPtr<SDockTab> Tab = TabManager->FindExistingLiveTab(ToolTabId))
		{
			Tab->SetContent(SNullWidget::NullWidget);
			Tab->RequestCloseTab();
		}
		TabManager->UnregisterNomadTabSpawner(ToolTabId);
	}
	bTabRegistered = false;
}

void FPathTextureGeneratorModule::RegisterTabSpawner()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(ToolTabId,
		FOnSpawnTab::CreateRaw(this, &FPathTextureGeneratorModule::SpawnToolTab))
		.SetDisplayName(LOCTEXT("ToolTabTitle", "Path Texture Generator"))
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.SplineComponent"))
		.SetTooltipText(LOCTEXT("OpenToolTooltip", "Generate a path texture from a level spline and preview it on a plane."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
	bTabRegistered = true;
}

TSharedRef<SDockTab> FPathTextureGeneratorModule::SpawnToolTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SPathTextureGenerator)
		];
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FPathTextureGeneratorModule, PathTextureGenerator)
