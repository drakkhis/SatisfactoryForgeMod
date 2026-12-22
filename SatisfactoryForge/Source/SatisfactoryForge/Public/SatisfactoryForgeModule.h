#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSatisfactoryForge, Log, All);

class SATISFACTORYFORGE_API FSatisfactoryForgeModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/**
	 * Roots post-startup LoadObject/LoadClass assets held by native CDOs so
	 * UE 5.6 CloseDisregardForGC cannot collect them during level transitions.
	 */
	static void KeepAssetAlive(UObject* Object);
};
