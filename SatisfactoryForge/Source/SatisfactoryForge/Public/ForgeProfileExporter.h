#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class UTexture2D;
class UFGRecipe;
class UWorld;

struct FForgeTodoEntry
{
	FString MachineId;
	int32 Count = 0;
};

class FForgeProfileExporter
{
public:
	static FForgeProfileExporter& Get();

	/** Returns the best active game UWorld (non-editor gameplay world). */
	static UWorld* FindGameWorld();

	/** Returns the sanitized session filename for saving per-session Forge plans. */
	static FString GetCurrentSessionName(UWorld* World);

	/** Builds the full ModProfile JSON matching Satisfactory Forge's schema from the live running game. */
	FString ExportLiveProfileJson(UWorld* World);

	/** Returns cached or freshly PNG-encoded 96x96 RGBA icon bytes for an item or building class key. */
	bool GetOrEncodeIconPng(const FString& IconKey, TArray<uint8>& OutPngBytes);

	/** Pushes solved machine build counts to Satisfactory's native HUD To-Do List. */
	int32 PushBuildingsToTodoList(UWorld* World, const TArray<FForgeTodoEntry>& Entries, FString& OutMessage);

	/** Clears cached textures/maps on world teardown or module shutdown. */
	void ResetCache();

private:
	FForgeProfileExporter() = default;

	bool RenderTextureToPng(UTexture2D* Texture, TArray<uint8>& OutPngBytes);

	TMap<FString, TWeakObjectPtr<UTexture2D>> IconTexturesByKey;
	TMap<FString, TArray<uint8>> EncodedPngCache;
	TMap<FString, TWeakObjectPtr<UClass>> MachineBuildRecipeByMachineId;
	TWeakObjectPtr<class UTextureRenderTarget2D> ScratchRenderTarget;
};
