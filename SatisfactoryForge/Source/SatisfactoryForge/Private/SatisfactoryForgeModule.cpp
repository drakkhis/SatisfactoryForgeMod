#include "SatisfactoryForgeModule.h"

#include "CoreGlobals.h"
#include "ForgeCodexInjector.h"
#include "Misc/CoreMiscDefines.h"
#include "UObject/GCObject.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY(LogSatisfactoryForge);

namespace
{
class FSatisfactoryForgeAssetRooter final : public FGCObject
{
public:
	void Add(UObject* Object)
	{
		if (IsValid(Object))
		{
			KeepAliveObjects.AddUnique(Object);
		}
	}

	void Reset()
	{
		KeepAliveObjects.Reset();
	}

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override
	{
		Collector.AddReferencedObjects(KeepAliveObjects);
	}

	virtual FString GetReferencerName() const override
	{
		return TEXT("FSatisfactoryForgeAssetRooter");
	}

private:
	TArray<TObjectPtr<UObject>> KeepAliveObjects;
};

TUniquePtr<FSatisfactoryForgeAssetRooter> GSatisfactoryForgeAssetRooter;
} // namespace

void FSatisfactoryForgeModule::StartupModule()
{
	constexpr bool bIsEditorBuild = (WITH_EDITOR != 0);
	if (!bIsEditorBuild && !GIsEditor && !IsRunningCommandlet())
	{
#if !UE_SERVER
		FForgeCodexInjector::Get().Install();
		UE_LOG(LogSatisfactoryForge, Log, TEXT("SatisfactoryForge runtime client module initialized."));
#endif
	}
	else
	{
		UE_LOG(LogSatisfactoryForge, Log, TEXT("SatisfactoryForge module initialized (Editor/Commandlet; runtime hooks skipped)."));
	}
}

void FSatisfactoryForgeModule::KeepAssetAlive(UObject* Object)
{
	if (!IsValid(Object) || IsRunningCommandlet() || IsEngineExitRequested() || !IsInGameThread())
	{
		return;
	}
	if (!GSatisfactoryForgeAssetRooter)
	{
		GSatisfactoryForgeAssetRooter = MakeUnique<FSatisfactoryForgeAssetRooter>();
	}
	GSatisfactoryForgeAssetRooter->Add(Object);
}

void FSatisfactoryForgeModule::ShutdownModule()
{
#if !UE_SERVER
	FForgeCodexInjector::Get().Uninstall();
#endif
	if (GSatisfactoryForgeAssetRooter)
	{
		GSatisfactoryForgeAssetRooter->Reset();
		GSatisfactoryForgeAssetRooter.Reset();
	}
}

IMPLEMENT_MODULE(FSatisfactoryForgeModule, SatisfactoryForge)
