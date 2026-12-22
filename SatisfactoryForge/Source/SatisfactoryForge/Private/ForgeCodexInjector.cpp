#include "ForgeCodexInjector.h"

#include "ForgeLocalServer.h"
#include "ForgeProfileExporter.h"
#include "ForgeWebViewHost.h"
#include "SatisfactoryForgeModule.h"

#if !UE_SERVER

#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "FGHUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UI/FGGameUI.h"
#include "UI/FGInteractWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

class SForgeCodexViewportOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeCodexViewportOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UFGInteractWidget>, CodexWidget)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		CodexWidget = InArgs._CodexWidget;
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));

		SetVisibility(EVisibility::SelfHitTestInvisible);

		ChildSlot
		[
			SNew(SConstraintCanvas)
			.Visibility(EVisibility::SelfHitTestInvisible)

			// 1. Header Tab Button positioned inside the Codex top bar (left of the [X] close button)
			+ SConstraintCanvas::Slot()
			.Anchors(FAnchors(0.f, 0.f, 0.f, 0.f))
			.Alignment(FVector2D(0.f, 0.f))
			.AutoSize(true)
			.Offset(TAttribute<FMargin>::CreateRaw(this, &SForgeCodexViewportOverlay::GetButtonOffset))
			[
				SNew(SButton)
				.Visibility(this, &SForgeCodexViewportOverlay::GetButtonVisibility)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.ContentPadding(FMargin(0.f))
				.OnClicked(this, &SForgeCodexViewportOverlay::HandleToggleClicked)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(this, &SForgeCodexViewportOverlay::GetTabButtonColor)
					.Padding(FMargin(14.f, 8.f))
					[
						SNew(STextBlock)
						.Text(this, &SForgeCodexViewportOverlay::GetTabButtonLabel)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FLinearColor::White)
					]
				]
			]

			// 2. Full Codex Body Forge Panel (sits below the Codex top header bar when open)
			+ SConstraintCanvas::Slot()
			.Anchors(FAnchors(0.f, 0.f, 0.f, 0.f))
			.Alignment(FVector2D(0.f, 0.f))
			.AutoSize(false)
			.Offset(TAttribute<FMargin>::CreateRaw(this, &SForgeCodexViewportOverlay::GetPanelOffset))
			[
				SNew(SBorder)
				.Visibility(this, &SForgeCodexViewportOverlay::GetPanelVisibility)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor(0.055f, 0.071f, 0.098f, 0.99f))
				.Padding(FMargin(0.f))
				[
					SNew(SVerticalBox)

					// Slim native Slate toolbar above WebView2
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(FLinearColor(0.086f, 0.106f, 0.141f, 1.0f))
						.Padding(FMargin(12.f, 6.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT("SATISFACTORY FORGE  •  LIVE CODEX PLANNER")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
								.ColorAndOpacity(FLinearColor(0.976f, 0.451f, 0.086f, 1.0f))
							]
							+ SHorizontalBox::Slot()
							.FillWidth(1.0f)
							[
								SNullWidget::NullWidget
							]
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
							[
								SNew(SButton)
								.OnClicked(this, &SForgeCodexViewportOverlay::HandleRefreshClicked)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("Refresh Live Save")))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								]
							]
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
							[
								SNew(SButton)
								.OnClicked(this, &SForgeCodexViewportOverlay::HandleOpenBrowserClicked)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("Pop Out (Browser)")))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								]
							]
						]
					]

					// WebView2 viewport slot (or graceful fallback card when WebView2 Runtime is absent)
					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					[
						SAssignNew(ViewportBox, SBox)
						.HAlign(HAlign_Fill)
						.VAlign(VAlign_Fill)
						.Visibility(EVisibility::Visible)
						.Cursor(EMouseCursor::Default)
						[
							SNew(SBox)
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.Visibility(this, &SForgeCodexViewportOverlay::GetFallbackVisibility)
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(FLinearColor(0.09f, 0.11f, 0.15f, 1.0f))
								.Padding(FMargin(24.f))
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
									[
										SNew(STextBlock)
										.Text(FText::FromString(TEXT("Satisfactory Forge — Live Save Bridge Active")))
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
										.ColorAndOpacity(FLinearColor::White)
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.f, 0.f, 0.f, 14.f))
									[
										SNew(STextBlock)
										.Text(this, &SForgeCodexViewportOverlay::GetStatusText)
										.AutoWrapText(true)
										.WrapTextAt(480.f)
										.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
										.ColorAndOpacity(FLinearColor(0.75f, 0.80f, 0.88f, 1.0f))
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.AutoWidth()
										.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
										[
											SNew(SButton)
											.OnClicked(this, &SForgeCodexViewportOverlay::HandleOpenBrowserClicked)
											[
												SNew(STextBlock)
												.Text(FText::FromString(TEXT("Open in Browser (Live Synced)")))
												.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
											]
										]
										+ SHorizontalBox::Slot()
										.AutoWidth()
										[
											SNew(SButton)
											.OnClicked(this, &SForgeCodexViewportOverlay::HandleCopyUrlClicked)
											[
												SNew(STextBlock)
												.Text(FText::FromString(TEXT("Copy Local URL")))
												.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
											]
										]
									]
								]
							]
						]
					]
				]
			]
		];
	}

	void SetCodexWidget(UFGInteractWidget* InCodex)
	{
		CodexWidget = InCodex;
	}

	void SetOpen(bool bInOpen)
	{
		bIsOpen = bInOpen;
		if (bIsOpen)
		{
			if (!FForgeLocalServer::Get().IsRunning())
			{
				FForgeLocalServer::Get().Start();
			}
			const FString Url = FForgeLocalServer::Get().GetAppUrl();
			if (!Url.IsEmpty())
			{
				FForgeWebViewHost::Get().EnsureInitialized(Url);
			}
		}
		else
		{
			FForgeWebViewHost::Get().Hide();
		}
	}

	bool IsOpen() const { return bIsOpen; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

		UFGInteractWidget* Codex = CodexWidget.Get();
		bool bVisible = false;
		if (IsValid(Codex))
		{
			bool bInInteractStack = false;
			if (UWorld* World = Codex->GetWorld())
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					if (AFGHUD* Hud = Cast<AFGHUD>(PC->GetHUD()))
					{
						if (UFGGameUI* GameUI = Hud->GetGameUI())
						{
							const TArray<UFGInteractWidget*> Stack = GameUI->GetInteractWidgetStack();
							bInInteractStack = Stack.Contains(Codex);
						}
					}
				}
			}

			// Note: Widget_Codex_Container is a child of BP_GameUI (NOT directly added via AddToViewport),
			// so UUserWidget::IsInViewport() is always false! Use UFGGameUI's interact stack + IsVisible().
			bVisible = bInInteractStack && Codex->IsVisible();
		}

		const bool bJustOpened = bVisible && !bCodexVisible;
		bCodexVisible = bVisible;
		if (!bCodexVisible)
		{
			if (bIsOpen)
			{
				bIsOpen = false;
			}
			FForgeWebViewHost::Get().Hide();
			return;
		}

		// Find the centered dark Codex window child (Widget_Window_DarkMode / SizeBox) rather than a full-screen wrapper
		UWidget* TargetBoundsWidget = Codex;
		if (Codex->WidgetTree)
		{
			UWidget* FoundWindow = nullptr;
			Codex->WidgetTree->ForEachWidget([&FoundWindow](UWidget* Child)
			{
				if (!IsValid(Child) || FoundWindow)
				{
					return;
				}
				const FString Name = Child->GetName();
				const FString ClsName = Child->GetClass() ? Child->GetClass()->GetName() : FString();
				if (Name.Contains(TEXT("Window_DarkMode"), ESearchCase::IgnoreCase) ||
					ClsName.Contains(TEXT("Widget_Window_DarkMode"), ESearchCase::IgnoreCase))
				{
					FoundWindow = Child;
				}
			});
			if (FoundWindow && FoundWindow->GetCachedGeometry().GetAbsoluteSize().X > 200.f)
			{
				TargetBoundsWidget = FoundWindow;
			}
		}

		const FGeometry CodexGeo = TargetBoundsWidget->GetCachedGeometry();
		const FVector2D CodexAbsSize = CodexGeo.GetAbsoluteSize();
		const FVector2D MyLocalSize = AllottedGeometry.GetLocalSize();

		if (CodexAbsSize.X > 100.f && CodexAbsSize.Y > 100.f)
		{
			const FVector2D LocalTopLeft = AllottedGeometry.AbsoluteToLocal(CodexGeo.GetAbsolutePosition());
			const FVector2D LocalBottomRight = AllottedGeometry.AbsoluteToLocal(
				CodexGeo.GetAbsolutePosition() + CodexAbsSize
			);
			const FVector2D LocalSize = LocalBottomRight - LocalTopLeft;
			if (LocalSize.X > 100.f && LocalSize.Y > 100.f)
			{
				// If TargetBoundsWidget is still full-screen, inset to Satisfactory's centered Codex proportions
				if (MyLocalSize.X > 200.f && LocalSize.X > MyLocalSize.X * 0.95f && LocalSize.Y > MyLocalSize.Y * 0.95f)
				{
					CodexLocalSize = FVector2D(MyLocalSize.X * 0.74f, MyLocalSize.Y * 0.84f);
					CodexLocalPos = (MyLocalSize - CodexLocalSize) * 0.5f;
				}
				else
				{
					CodexLocalPos = LocalTopLeft;
					CodexLocalSize = LocalSize;
				}
			}
		}
		else if (MyLocalSize.X > 200.f && MyLocalSize.Y > 200.f)
		{
			CodexLocalSize = FVector2D(MyLocalSize.X * 0.74f, MyLocalSize.Y * 0.84f);
			CodexLocalPos = (MyLocalSize - CodexLocalSize) * 0.5f;
		}

		if (bJustOpened)
		{
			UE_LOG(
				LogSatisfactoryForge,
				Log,
				TEXT("Codex opened -> Forge tab visible at (%.0f, %.0f) inside box %.0fx%.0f (source=%s)"),
				CodexLocalPos.X,
				CodexLocalPos.Y,
				CodexLocalSize.X,
				CodexLocalSize.Y,
				*TargetBoundsWidget->GetName()
			);
		}

		if (bIsOpen && ViewportBox.IsValid())
		{
			const FSlateRect Rect = ViewportBox->GetTickSpaceGeometry().GetRenderBoundingRect();
			FForgeWebViewHost::Get().UpdateLayout(
				true,
				FVector2D(Rect.Left, Rect.Top),
				FVector2D(Rect.Right, Rect.Bottom)
			);
		}
		else
		{
			FForgeWebViewHost::Get().Hide();
		}
	}

private:
	FMargin GetButtonOffset() const
	{
		// Place cleanly inside the Codex dark header bar, just to the left of the [X] close button
		const float BtnWidth = 170.f;
		const float X = FMath::Max(16.f, CodexLocalPos.X + CodexLocalSize.X - BtnWidth - 110.f);
		const float Y = FMath::Max(8.f, CodexLocalPos.Y + 4.f);
		return FMargin(X, Y, 0.f, 0.f);
	}

	FMargin GetPanelOffset() const
	{
		const float HeaderHeight = 46.f;
		const float X = CodexLocalPos.X;
		const float Y = CodexLocalPos.Y + HeaderHeight;
		const float W = FMath::Max(320.f, CodexLocalSize.X);
		const float H = FMath::Max(240.f, CodexLocalSize.Y - HeaderHeight);
		return FMargin(X, Y, W, H);
	}

	EVisibility GetButtonVisibility() const
	{
		return bCodexVisible ? EVisibility::Visible : EVisibility::Collapsed;
	}

	EVisibility GetPanelVisibility() const
	{
		return (bCodexVisible && bIsOpen) ? EVisibility::Visible : EVisibility::Collapsed;
	}

	EVisibility GetFallbackVisibility() const
	{
		return (bCodexVisible && bIsOpen && FForgeWebViewHost::Get().GetStatus() != EForgeWebViewStatus::Ready)
			? EVisibility::Visible
			: EVisibility::Collapsed;
	}

	FSlateColor GetTabButtonColor() const
	{
		return bIsOpen
			? FSlateColor(FLinearColor(0.92f, 0.42f, 0.08f, 1.0f))
			: FSlateColor(FLinearColor(0.24f, 0.27f, 0.32f, 0.96f));
	}

	FText GetTabButtonLabel() const
	{
		return bIsOpen
			? FText::FromString(TEXT("← Back to Codex"))
			: FText::FromString(TEXT("⚙ Factory Forge"));
	}

	FText GetStatusText() const
	{
		const FString& Detail = FForgeWebViewHost::Get().GetStatusDetail();
		return Detail.IsEmpty()
			? FText::FromString(TEXT("Initializing local live-save bridge…"))
			: FText::FromString(Detail);
	}

	FReply HandleToggleClicked()
	{
		SetOpen(!bIsOpen);
		return FReply::Handled();
	}

	FReply HandleRefreshClicked()
	{
		FForgeWebViewHost::Get().PostCommandJson(TEXT("{\"type\":\"refresh_profile\"}"));
		return FReply::Handled();
	}

	FReply HandleOpenBrowserClicked()
	{
		FForgeCodexInjector::Get().OpenForgeInExternalBrowser();
		return FReply::Handled();
	}

	FReply HandleCopyUrlClicked()
	{
		const FString Url = FForgeLocalServer::Get().GetAppUrl();
		if (!Url.IsEmpty())
		{
			FPlatformApplicationMisc::ClipboardCopy(*Url);
		}
		return FReply::Handled();
	}

	TWeakObjectPtr<UFGInteractWidget> CodexWidget;
	TSharedPtr<SBox> ViewportBox;
	bool bCodexVisible = false;
	bool bIsOpen = false;
	FVector2D CodexLocalPos = FVector2D(220.f, 60.f);
	FVector2D CodexLocalSize = FVector2D(1400.f, 860.f);
};

FForgeCodexInjector& FForgeCodexInjector::Get()
{
	static FForgeCodexInjector Instance;
	return Instance;
}

void FForgeCodexInjector::Install()
{
	if (bInstalled)
	{
		return;
	}

	FForgeLocalServer::Get().Start();

	ConstructHookHandle = SUBSCRIBE_UOBJECT_METHOD_AFTER(
		UFGInteractWidget,
		NativeConstruct,
		[](UFGInteractWidget* Self)
		{
			FForgeCodexInjector::Get().OnInteractWidgetConstructed(Self);
		}
	);

	DestructHookHandle = SUBSCRIBE_UOBJECT_METHOD_AFTER(
		UFGInteractWidget,
		NativeDestruct,
		[](UFGInteractWidget* Self)
		{
			FForgeCodexInjector::Get().OnInteractWidgetDestructed(Self);
		}
	);

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Forge.Browser"),
		TEXT("Open Satisfactory Forge in the system web browser connected to your live save."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			FForgeCodexInjector::Get().OpenForgeInExternalBrowser();
		}),
		ECVF_Default
	));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Forge.DumpProfile"),
		TEXT("Export the live game's ModProfile JSON to Saved/SatisfactoryForge/live_profile_dump.json."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			UWorld* World = FForgeProfileExporter::FindGameWorld();
			const FString Json = FForgeProfileExporter::Get().ExportLiveProfileJson(World);
			const FString OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryForge"));
			IFileManager::Get().MakeDirectory(*OutDir, true);
			const FString OutPath = FPaths::Combine(OutDir, TEXT("live_profile_dump.json"));
			if (FFileHelper::SaveStringToFile(Json, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				UE_LOG(LogSatisfactoryForge, Log, TEXT("Dumped live ModProfile to %s (%d chars)"), *OutPath, Json.Len());
			}
		}),
		ECVF_Default
	));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Forge.Status"),
		TEXT("Print Satisfactory Forge local bridge & WebView2 status."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			UE_LOG(
				LogSatisfactoryForge,
				Log,
				TEXT("SatisfactoryForge Status: ServerRunning=%d Port=%u WebViewStatus=%d Detail='%s'"),
				FForgeLocalServer::Get().IsRunning() ? 1 : 0,
				FForgeLocalServer::Get().GetPort(),
				static_cast<int32>(FForgeWebViewHost::Get().GetStatus()),
				*FForgeWebViewHost::Get().GetStatusDetail()
			);
		}),
		ECVF_Default
	));

	bInstalled = true;
	UE_LOG(LogSatisfactoryForge, Log, TEXT("ForgeCodexInjector installed (GameViewport Codex overlay + console commands)."));
}

void FForgeCodexInjector::Uninstall()
{
	if (!bInstalled)
	{
		return;
	}

	DetachViewportOverlay();

	for (IConsoleObject* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	ConsoleCommands.Reset();

	if (DestructHookHandle.IsValid())
	{
		UNSUBSCRIBE_UOBJECT_METHOD(UFGInteractWidget, NativeDestruct, DestructHookHandle);
		DestructHookHandle.Reset();
	}
	if (ConstructHookHandle.IsValid())
	{
		UNSUBSCRIBE_UOBJECT_METHOD(UFGInteractWidget, NativeConstruct, ConstructHookHandle);
		ConstructHookHandle.Reset();
	}

	ActiveCodexWidget.Reset();

	FForgeWebViewHost::Get().Shutdown();
	FForgeLocalServer::Get().Stop();
	FForgeProfileExporter::Get().ResetCache();

	bInstalled = false;
}

void FForgeCodexInjector::AttachViewportOverlay(UFGInteractWidget* CodexWidget)
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	if (ViewportOverlay.IsValid())
	{
		ViewportOverlay->SetCodexWidget(CodexWidget);
		ViewportOverlay->SetOpen(false);
		return;
	}

	ViewportOverlay = SNew(SForgeCodexViewportOverlay)
		.CodexWidget(CodexWidget);
	ViewportWrapper = ViewportOverlay;
	GEngine->GameViewport->AddViewportWidgetContent(ViewportWrapper.ToSharedRef(), 150);
	UE_LOG(LogSatisfactoryForge, Log, TEXT("Attached Factory Forge overlay to GameViewport for Codex."));
}

void FForgeCodexInjector::DetachViewportOverlay()
{
	if (ViewportOverlay.IsValid())
	{
		ViewportOverlay->SetOpen(false);
	}
	if (ViewportWrapper.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportWrapper.ToSharedRef());
	}
	ViewportWrapper.Reset();
	ViewportOverlay.Reset();
}

void FForgeCodexInjector::OnInteractWidgetConstructed(UFGInteractWidget* Widget)
{
	if (!IsValid(Widget) || !Widget->GetClass())
	{
		return;
	}
	const FString ClassName = Widget->GetClass()->GetName();
	if (!ClassName.Contains(TEXT("Widget_Codex_Container"), ESearchCase::IgnoreCase))
	{
		return;
	}

	ActiveCodexWidget = Widget;
	AttachViewportOverlay(Widget);
}

void FForgeCodexInjector::OnInteractWidgetDestructed(UFGInteractWidget* Widget)
{
	if (Widget && ActiveCodexWidget.Get() == Widget)
	{
		if (ViewportOverlay.IsValid())
		{
			ViewportOverlay->SetOpen(false);
		}
		FForgeWebViewHost::Get().Hide();
		ActiveCodexWidget.Reset();
	}
}

void FForgeCodexInjector::ToggleForgeTab()
{
	if (ViewportOverlay.IsValid())
	{
		ViewportOverlay->SetOpen(!ViewportOverlay->IsOpen());
	}
}

void FForgeCodexInjector::CloseActiveCodex()
{
	if (ViewportOverlay.IsValid())
	{
		ViewportOverlay->SetOpen(false);
	}
	FForgeWebViewHost::Get().Hide();
	if (UFGInteractWidget* Codex = ActiveCodexWidget.Get())
	{
		Codex->OnEscapePressed();
	}
}

void FForgeCodexInjector::OpenForgeInExternalBrowser()
{
	if (!FForgeLocalServer::Get().IsRunning())
	{
		FForgeLocalServer::Get().Start();
	}
	const FString Url = FForgeLocalServer::Get().GetAppUrl();
	if (!Url.IsEmpty())
	{
		FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
	}
}

#else

FForgeCodexInjector& FForgeCodexInjector::Get()
{
	static FForgeCodexInjector Instance;
	return Instance;
}
void FForgeCodexInjector::Install() {}
void FForgeCodexInjector::Uninstall() {}
void FForgeCodexInjector::CloseActiveCodex() {}
void FForgeCodexInjector::OpenForgeInExternalBrowser() {}
void FForgeCodexInjector::ToggleForgeTab() {}
void FForgeCodexInjector::OnInteractWidgetConstructed(UFGInteractWidget*) {}
void FForgeCodexInjector::OnInteractWidgetDestructed(UFGInteractWidget*) {}
void FForgeCodexInjector::AttachViewportOverlay(UFGInteractWidget*) {}
void FForgeCodexInjector::DetachViewportOverlay() {}

#endif
