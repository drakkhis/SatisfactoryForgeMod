#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Patching/NativeHookManager.h"

class UFGInteractWidget;
class SForgeCodexViewportOverlay;
class SWidget;

class FForgeCodexInjector
{
public:
	static FForgeCodexInjector& Get();

	void Install();
	void Uninstall();

	void CloseActiveCodex();
	void OpenForgeInExternalBrowser();
	void ToggleForgeTab();

private:
	FForgeCodexInjector() = default;

	void OnInteractWidgetConstructed(UFGInteractWidget* Widget);
	void OnInteractWidgetDestructed(UFGInteractWidget* Widget);
	void AttachViewportOverlay(UFGInteractWidget* CodexWidget);
	void DetachViewportOverlay();

	bool bInstalled = false;
	FDelegateHandle ConstructHookHandle;
	FDelegateHandle DestructHookHandle;
	TWeakObjectPtr<UFGInteractWidget> ActiveCodexWidget;
	TSharedPtr<SForgeCodexViewportOverlay> ViewportOverlay;
	TSharedPtr<SWidget> ViewportWrapper;
	TArray<IConsoleObject*> ConsoleCommands;
};
