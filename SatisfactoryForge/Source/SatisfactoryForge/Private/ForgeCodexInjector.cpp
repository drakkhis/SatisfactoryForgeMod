#include "ForgeCodexInjector.h"

#include "ForgeLocalServer.h"
#include "ForgeProfileExporter.h"
#include "ForgeWebViewHost.h"
#include "SatisfactoryForgeModule.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#if !UE_SERVER

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/FGInteractWidget.h"

#endif

class SForgeCodexOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SForgeCodexOverlay) {}
		SLATE_EVENT(FSimpleDelegate, OnToggleForge)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnToggleForge = InArgs._OnToggleForge;

		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));

		ChildSlot
		[
			SNew(SOverlay)

			// 1. Header Tab Toggle Pill (sits cleanly in the Codex top bar next to Inbox / Recipes)
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 18.f, 76.f, 0.f))
			[
				SNew(SButton)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.ContentPadding(FMargin(0.f))
				.OnClicked(this, &SForgeCodexOverlay::HandleToggleClicked)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(this, &SForgeCodexOverlay::GetTabButtonColor)
					.Padding(FMargin(14.f, 7.f))
					[
						SNew(STextBlock)
						.Text(this, &SForgeCodexOverlay::GetTabButtonLabel)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(FLinearColor::White)
					]
				]
			]

			// 2. Full Codex Body Forge Panel (visible only when the Factory Forge tab is active)
			+ SOverlay::Slot()
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
			.Padding(FMargin(28.f, 64.f, 28.f, 24.f))
			[
				SNew(SBorder)
				.Visibility(this, &SForgeCodexOverlay::GetPanelVisibility)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor(0.055f, 0.071f, 0.098f, 0.98f))
				.Padding(FMargin(0.f))
				[
					SNew(SVerticalBox)

					// Compact 34px native Slate utility bar above WebView2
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
								.OnClicked(this, &SForgeCodexOverlay::HandleRefreshClicked)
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
								.OnClicked(this, &SForgeCodexOverlay::HandleOpenBrowserClicked)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("Pop Out (Browser)")))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								]
							]
						]
					]

					// WebView2 viewport slot (or fallback card when WebView2 runtime is unavailable)
					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					[
						SAssignNew(ViewportBox, SBox)
						.HAlign(HAlign_Fill)
						.VAlign(VAlign_Fill)
						[
							SNew(SBox)
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.Visibility(this, &SForgeCodexOverlay::GetFallbackVisibility)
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
										.Text(FText::FromString(TEXT("Satisfactory Forge — Embedded View")))
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
										.ColorAndOpacity(FLinearColor::White)
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.f, 0.f, 0.f, 14.f))
									[
										SNew(STextBlock)
										.Text(this, &SForgeCodexOverlay::GetStatusText)
										.AutoWrapText(true)
										.WrapTextAt(460.f)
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
											.OnClicked(this, &SForgeCodexOverlay::HandleOpenBrowserClicked)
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
											.OnClicked(this, &SForgeCodexOverlay::HandleCopyUrlClicked)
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

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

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
	FReply HandleToggleClicked()
	{
		OnToggleForge.ExecuteIfBound();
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
#if !UE_SERVER
		const FString Url = FForgeLocalServer::Get().GetAppUrl();
		if (!Url.IsEmpty())
		{
			FPlatformApplicationMisc::ClipboardCopy(*Url);
		}
#endif
		return FReply::Handled();
	}

	FSlateColor GetTabButtonColor() const
	{
		return bIsOpen
			? FSlateColor(FLinearColor(0.85f, 0.36f, 0.05f, 1.0f))
			: FSlateColor(FLinearColor(0.14f, 0.17f, 0.23f, 0.95f));
	}

	FText GetTabButtonLabel() const
	{
		return bIsOpen
			? FText::FromString(TEXT("← BACK TO CODEX"))
			: FText::FromString(TEXT("FACTORY FORGE"));
	}

	EVisibility GetPanelVisibility() const
	{
		return bIsOpen ? EVisibility::Visible : EVisibility::Collapsed;
	}

	EVisibility GetFallbackVisibility() const
	{
		return (bIsOpen && FForgeWebViewHost::Get().GetStatus() != EForgeWebViewStatus::Ready)
			? EVisibility::Visible
			: EVisibility::Collapsed;
	}

	FText GetStatusText() const
	{
		const FString& Detail = FForgeWebViewHost::Get().GetStatusDetail();
		return Detail.IsEmpty()
			? FText::FromString(TEXT("Initializing local live-save bridge…"))
			: FText::FromString(Detail);
	}

	bool bIsOpen = false;
	FSimpleDelegate OnToggleForge;
	TSharedPtr<SBox> ViewportBox;
};

TSharedRef<SWidget> UForgeCodexHostWidget::RebuildWidget()
{
	MySlateWidget = SNew(SForgeCodexOverlay)
		.OnToggleForge(FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			SetForgeTabOpen(!bForgeTabOpen);
		}));
	MySlateWidget->SetOpen(bForgeTabOpen);
	return MySlateWidget.ToSharedRef();
}

void UForgeCodexHostWidget::SetForgeTabOpen(bool bInOpen)
{
	bForgeTabOpen = bInOpen;
	if (MySlateWidget.IsValid())
	{
		MySlateWidget->SetOpen(bForgeTabOpen);
	}
}

void UForgeCodexHostWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	FForgeWebViewHost::Get().Hide();
	MySlateWidget.Reset();
}

#if !UE_SERVER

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
	UE_LOG(LogSatisfactoryForge, Log, TEXT("ForgeCodexInjector installed (UFGInteractWidget hooks + console commands)."));
}

void FForgeCodexInjector::Uninstall()
{
	if (!bInstalled)
	{
		return;
	}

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

	ActiveHostWidget.Reset();
	ActiveCodexWidget.Reset();

	FForgeWebViewHost::Get().Shutdown();
	FForgeLocalServer::Get().Stop();
	FForgeProfileExporter::Get().ResetCache();

	bInstalled = false;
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
	if (!Widget->WidgetTree)
	{
		return;
	}

	ActiveCodexWidget = Widget;

	// Avoid duplicate injection if the Codex widget is cached and re-constructed
	if (UForgeCodexHostWidget* Existing = Cast<UForgeCodexHostWidget>(Widget->WidgetTree->FindWidget(TEXT("SatisfactoryForgeHost"))))
	{
		ActiveHostWidget = Existing;
		Existing->SetForgeTabOpen(false);
		return;
	}

	UPanelWidget* RootPanel = Cast<UPanelWidget>(Widget->WidgetTree->RootWidget);
	if (!RootPanel)
	{
		UE_LOG(LogSatisfactoryForge, Warning, TEXT("Widget_Codex_Container root is not a UPanelWidget; skipping tab injection."));
		return;
	}

	UForgeCodexHostWidget* HostWidget = Widget->WidgetTree->ConstructWidget<UForgeCodexHostWidget>(
		UForgeCodexHostWidget::StaticClass(),
		TEXT("SatisfactoryForgeHost")
	);
	if (!HostWidget)
	{
		return;
	}

	UPanelSlot* AddedSlot = RootPanel->AddChild(HostWidget);
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(AddedSlot))
	{
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		CanvasSlot->SetOffsets(FMargin(0.f));
		CanvasSlot->SetZOrder(50);
	}
	else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(AddedSlot))
	{
		OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(VAlign_Fill);
	}

	ActiveHostWidget = HostWidget;
	UE_LOG(LogSatisfactoryForge, Log, TEXT("Injected Factory Forge tab into %s."), *ClassName);
}

void FForgeCodexInjector::OnInteractWidgetDestructed(UFGInteractWidget* Widget)
{
	if (Widget && ActiveCodexWidget.Get() == Widget)
	{
		if (UForgeCodexHostWidget* Host = ActiveHostWidget.Get())
		{
			Host->SetForgeTabOpen(false);
		}
		FForgeWebViewHost::Get().Hide();
		ActiveHostWidget.Reset();
		ActiveCodexWidget.Reset();
	}
}

void FForgeCodexInjector::CloseActiveCodex()
{
	if (UForgeCodexHostWidget* Host = ActiveHostWidget.Get())
	{
		Host->SetForgeTabOpen(false);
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
void FForgeCodexInjector::OnInteractWidgetConstructed(UFGInteractWidget*) {}
void FForgeCodexInjector::OnInteractWidgetDestructed(UFGInteractWidget*) {}

#endif
