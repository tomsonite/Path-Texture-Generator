// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

class SDockTab;
class FSpawnTabArgs;

class FPathTextureGeneratorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterTabSpawner();
	TSharedRef<SDockTab> SpawnToolTab(const FSpawnTabArgs& Args);

	bool bTabRegistered = false;
};
