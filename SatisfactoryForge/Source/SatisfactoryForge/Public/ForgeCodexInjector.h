#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "HAL/IConsoleManager.h"
#include "Patching/NativeHookManager.h"
#include "ForgeCodexInjector.generated.h"

class UFGInteractWidget;
class SForgeCodexOverlay;

/**
 * Pure-Slate UWidget injected into Widget_Codex_Container to add the "Factory Forge"
 * header tab button and embedded WebView2 / Browser-Fallback host panel.
 */
UCLASS()
class SATISFACTORYFORGE_API UForgeCodexHostWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetForgeTabOpen(bool bInOpen);
	bool IsForgeTabOpen() const { return bForgeTabOpen; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	bool bForgeTabOpen = false;
	TSharedPtr<SForgeCodexOverlay> MySlateWidget;
};

class FForgeCodexInjector
{
public:
	static FForgeCodexInjector& Get();

	void Install();
	void Uninstall();

	void CloseActiveCodex();
	void OpenForgeInExternalBrowser();

private:
	FForgeCodexInjector() = default;

	void OnInteractWidgetConstructed(UFGInteractWidget* Widget);
	void OnInteractWidgetDestructed(UFGInteractWidget* Widget);

	bool bInstalled = false;
	FDelegateHandle ConstructHookHandle;
	FDelegateHandle DestructHookHandle;
	TWeakObjectPtr<UFGInteractWidget> ActiveCodexWidget;
	TWeakObjectPtr<UForgeCodexHostWidget> ActiveHostWidget;
	TArray<IConsoleObject*> ConsoleCommands;
};
