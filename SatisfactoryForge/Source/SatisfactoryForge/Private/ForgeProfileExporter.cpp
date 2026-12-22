#include "ForgeProfileExporter.h"

#include "ForgeCore.h"
#include "SatisfactoryForgeModule.h"

#if !UE_SERVER

#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "FGGameState.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "FGResourceSinkSubsystem.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "GameFramework/PlayerController.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGResourceDescriptor.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShoppingList/FGShoppingListComponent.h"
#include "ShoppingList/FGShoppingListObject.h"
#include "TextureResource.h"
#include "Unlocks/FGUnlock.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "UObject/UObjectIterator.h"

namespace
{

bool IsValidRuntimeClass(const UClass* Cls)
{
	if (!Cls)
	{
		return false;
	}
	if (Cls->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return false;
	}
	const FString Name = Cls->GetName();
	if (Name.StartsWith(TEXT("SKEL_")) || Name.StartsWith(TEXT("REINST_")) || Name.StartsWith(TEXT("TRASHCLASS_")))
	{
		return false;
	}
	return true;
}

FString ResourceFormToString(EResourceForm Form)
{
	switch (Form)
	{
	case EResourceForm::RF_LIQUID:
		return TEXT("fluid");
	case EResourceForm::RF_GAS:
		return TEXT("gas");
	default:
		return TEXT("solid");
	}
}

bool IsFluidOrGasForm(EResourceForm Form)
{
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

bool IsIgnoredProducerClass(const UClass* ProducerClass)
{
	if (!ProducerClass)
	{
		return true;
	}
	const FString Name = ProducerClass->GetName();
	if (Name.Contains(TEXT("BuildGun")) ||
		Name.Contains(TEXT("WorkBench")) ||
		Name.Contains(TEXT("Workshop")) ||
		Name.Contains(TEXT("AutomatedWorkBench")))
	{
		return true;
	}
	return !ProducerClass->IsChildOf(AFGBuildableFactory::StaticClass());
}

} // namespace

FForgeProfileExporter& FForgeProfileExporter::Get()
{
	static FForgeProfileExporter Instance;
	return Instance;
}

UWorld* FForgeProfileExporter::FindGameWorld()
{
	if (!GEngine)
	{
		return nullptr;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE))
		{
			if (AFGRecipeManager::Get(World) != nullptr)
			{
				return World;
			}
		}
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE))
		{
			return World;
		}
	}
	return nullptr;
}

FString FForgeProfileExporter::GetCurrentSessionName(UWorld* World)
{
	if (World)
	{
		if (const AFGGameState* GS = World->GetGameState<AFGGameState>())
		{
			const FString Session = GS->GetSessionName();
			if (!Session.IsEmpty())
			{
				return Session;
			}
		}
	}
	return TEXT("DefaultSession");
}

void FForgeProfileExporter::ResetCache()
{
	IconTexturesByKey.Reset();
	EncodedPngCache.Reset();
	MachineBuildRecipeByMachineId.Reset();
	ScratchRenderTarget.Reset();
}

FString FForgeProfileExporter::ExportLiveProfileJson(UWorld* World)
{
	check(IsInGameThread());

	IconTexturesByKey.Reset();
	MachineBuildRecipeByMachineId.Reset();

	AFGRecipeManager* RecipeManager = World ? AFGRecipeManager::Get(World) : nullptr;
	AFGSchematicManager* SchematicManager = World ? AFGSchematicManager::Get(World) : nullptr;
	AFGResourceSinkSubsystem* SinkSubsystem = World ? AFGResourceSinkSubsystem::Get(World) : nullptr;

	// 1. Scan schematics to map RecipeClass -> (minTier, bIsAlternate, unlockedByName) and detect unlocked tier
	struct FRecipeUnlockInfo
	{
		int32 Tier = 0;
		bool bIsAlternate = false;
		FString UnlockedBy;
		bool bHasStandard = false;
	};
	TMap<UClass*, FRecipeUnlockInfo> RecipeUnlockMap;
	int32 HighestUnlockedTier = 0;

	if (SchematicManager)
	{
		TArray<TSubclassOf<UFGSchematic>> AllSchematics;
		SchematicManager->GetAllSchematics(AllSchematics);

		APlayerController* LocalPC = World ? World->GetFirstPlayerController() : nullptr;

		for (const TSubclassOf<UFGSchematic>& SchemClass : AllSchematics)
		{
			if (!SchemClass)
			{
				continue;
			}
			const ESchematicType Type = UFGSchematic::GetType(SchemClass);
			const int32 TechTier = FMath::Max(0, UFGSchematic::GetTechTier(SchemClass));
			const FString SchemName = UFGSchematic::GetSchematicDisplayName(SchemClass).ToString();
			const bool bAlt = (Type == ESchematicType::EST_Alternate);

			if ((Type == ESchematicType::EST_Milestone || Type == ESchematicType::EST_Tutorial) &&
				SchematicManager->IsSchematicPurchased(SchemClass, LocalPC))
			{
				HighestUnlockedTier = FMath::Max(HighestUnlockedTier, TechTier);
			}

			const TArray<UFGUnlock*> Unlocks = UFGSchematic::GetUnlocks(SchemClass);
			for (UFGUnlock* Unlock : Unlocks)
			{
				if (const UFGUnlockRecipe* UnlockRec = Cast<UFGUnlockRecipe>(Unlock))
				{
					for (const TSubclassOf<UFGRecipe>& RecClass : UnlockRec->GetRecipesToUnlock())
					{
						if (!RecClass)
						{
							continue;
						}
						FRecipeUnlockInfo& Info = RecipeUnlockMap.FindOrAdd(RecClass.Get());
						if (Info.UnlockedBy.IsEmpty())
						{
							Info.Tier = TechTier;
							Info.bIsAlternate = bAlt;
							Info.bHasStandard = !bAlt;
							Info.UnlockedBy = SchemName;
						}
						else
						{
							if (!bAlt)
							{
								if (!Info.bHasStandard || TechTier < Info.Tier)
								{
									Info.Tier = TechTier;
									Info.UnlockedBy = SchemName;
								}
								Info.bHasStandard = true;
								Info.bIsAlternate = false;
							}
							else if (!Info.bHasStandard && TechTier < Info.Tier)
							{
								Info.Tier = TechTier;
								Info.UnlockedBy = SchemName;
							}
						}
					}
				}
			}
		}

		// Also respect SchematicManager's highest available tier if higher
		HighestUnlockedTier = FMath::Max(HighestUnlockedTier, SchematicManager->GetHighestAvailableTechTier());
	}

	// 2. Collect all recipes from AFGRecipeManager (or fallback to TObjectIterator)
	TArray<TSubclassOf<UFGRecipe>> AllRecipes;
	if (RecipeManager)
	{
		AllRecipes = RecipeManager->GetAllRecipes();
		for (const TSubclassOf<UFGRecipe>& Avail : RecipeManager->GetAllAvailableRecipes())
		{
			AllRecipes.AddUnique(Avail);
		}
	}
	if (AllRecipes.Num() == 0)
	{
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Cls = *It;
			if (IsValidRuntimeClass(Cls) && Cls->IsChildOf(UFGRecipe::StaticClass()))
			{
				AllRecipes.Add(Cls);
			}
		}
	}

	// Map BuildableClass -> BuildRecipeClass + BuildingDescriptorClass for buildCost & machine icons
	TMap<UClass*, TSubclassOf<UFGRecipe>> BuildRecipeByBuildable;
	TMap<UClass*, TSubclassOf<UFGBuildingDescriptor>> BuildingDescByBuildable;

	for (const TSubclassOf<UFGRecipe>& RecClass : AllRecipes)
	{
		if (!RecClass || !IsValidRuntimeClass(RecClass.Get()))
		{
			continue;
		}
		const TArray<FItemAmount> Products = UFGRecipe::GetProducts(RecClass);
		if (Products.Num() == 1 && Products[0].ItemClass &&
			Products[0].ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass()))
		{
			TSubclassOf<UFGBuildingDescriptor> BDesc(Products[0].ItemClass.Get());
			TSubclassOf<AFGBuildable> BuildableClass = UFGBuildingDescriptor::GetBuildableClass(BDesc);
			if (BuildableClass)
			{
				if (!BuildRecipeByBuildable.Contains(BuildableClass.Get()))
				{
					BuildRecipeByBuildable.Add(BuildableClass.Get(), RecClass);
				}
				if (!BuildingDescByBuildable.Contains(BuildableClass.Get()))
				{
					BuildingDescByBuildable.Add(BuildableClass.Get(), BDesc);
				}
			}
		}
	}

	// Track items & machines to export
	TMap<FString, TSharedPtr<FJsonObject>> ItemsMap;
	TMap<FString, TSharedPtr<FJsonObject>> MachinesMap;
	TMap<FString, TSharedPtr<FJsonObject>> RecipesMap;
	TSet<UClass*> SeenMachineClasses;

	auto RegisterItem = [&](TSubclassOf<UFGItemDescriptor> ItemClass) -> FString
	{
		if (!ItemClass || !IsValidRuntimeClass(ItemClass.Get()))
		{
			return FString();
		}
		if (ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass()))
		{
			return FString();
		}
		const FString ItemId = ItemClass->GetName();
		if (ItemsMap.Contains(ItemId))
		{
			return ItemId;
		}

		const FString ItemName = UFGItemDescriptor::GetItemName(ItemClass).ToString();
		const EResourceForm Form = UFGItemDescriptor::GetForm(ItemClass);
		const bool bIsRaw = ItemClass->IsChildOf(UFGResourceDescriptor::StaticClass());
		const int32 StackSize = FMath::Max(1, UFGItemDescriptor::GetStackSize(ItemClass));
		int32 SinkPoints = 0;
		if (SinkSubsystem)
		{
			SinkPoints = FMath::Max(0, SinkSubsystem->GetResourceSinkPointsForItem(ItemClass));
		}

		FString IconUrl;
		if (UTexture2D* IconTex = UFGItemDescriptor::GetBigIcon(ItemClass))
		{
			IconTexturesByKey.Add(ItemId, IconTex);
			IconUrl = FString::Printf(TEXT("/api/icon/%s.png"), *ItemId);
		}
		else if (UTexture2D* SmallTex = UFGItemDescriptor::GetSmallIcon(ItemClass))
		{
			IconTexturesByKey.Add(ItemId, SmallTex);
			IconUrl = FString::Printf(TEXT("/api/icon/%s.png"), *ItemId);
		}

		TSharedPtr<FJsonObject> ItemObj = MakeShared<FJsonObject>();
		ItemObj->SetStringField(TEXT("id"), ItemId);
		ItemObj->SetStringField(TEXT("name"), ItemName.IsEmpty() ? ItemId : ItemName);
		ItemObj->SetStringField(TEXT("form"), ResourceFormToString(Form));
		ItemObj->SetBoolField(TEXT("isRawResource"), bIsRaw);
		ItemObj->SetNumberField(TEXT("sinkPoints"), SinkPoints);
		ItemObj->SetNumberField(TEXT("stackSize"), StackSize);
		ItemObj->SetStringField(TEXT("icon"), IconUrl);

		ItemsMap.Add(ItemId, ItemObj);
		return ItemId;
	};

	auto RegisterMachine = [&](UClass* MachineClass, const FString& CategoryOverride = FString(), bool bSupportsPurityOverride = false, const FString& LogisticsRoleOverride = FString()) -> FString
	{
		if (!MachineClass || !IsValidRuntimeClass(MachineClass))
		{
			return FString();
		}
		const FString MachineId = MachineClass->GetName();
		if (MachinesMap.Contains(MachineId))
		{
			return MachineId;
		}

		const AFGBuildable* BuildableCDO = Cast<AFGBuildable>(MachineClass->GetDefaultObject());
		if (!BuildableCDO)
		{
			return FString();
		}
		const AFGBuildableFactory* FactoryCDO = Cast<AFGBuildableFactory>(BuildableCDO);
		const AFGBuildableGenerator* GenCDO = Cast<AFGBuildableGenerator>(BuildableCDO);

		FString DisplayName = BuildableCDO->mDisplayName.ToString();
		if (DisplayName.IsEmpty())
		{
			DisplayName = MachineId;
		}

		FString Category = CategoryOverride;
		if (Category.IsEmpty())
		{
			if (!LogisticsRoleOverride.IsEmpty())
			{
				Category = TEXT("logistics");
			}
			else if (MachineClass->IsChildOf(AFGBuildableGenerator::StaticClass()))
			{
				Category = TEXT("power");
			}
			else if (MachineClass->IsChildOf(AFGBuildableResourceExtractorBase::StaticClass()))
			{
				Category = TEXT("extraction");
			}
			else
			{
				Category = TEXT("production");
			}
		}

		double PowerMW = 0.0;
		double PowerGeneratedMW = 0.0;
		int32 SloopSlots = 0;

		if (GenCDO)
		{
			PowerGeneratedMW = FMath::Max(0.0, static_cast<double>(GenCDO->GetDefaultPowerProductionCapacity()));
		}
		else if (FactoryCDO)
		{
			PowerMW = FMath::Max(0.0, static_cast<double>(FactoryCDO->GetDefaultProducingPowerConsumption()));
			if (FactoryCDO->CanChangeProductionBoost())
			{
				SloopSlots = FMath::Max(0, FactoryCDO->mProductionShardSlotSize);
			}
		}

		// Extract buildCost & icon from building recipe / descriptor
		TArray<TSharedPtr<FJsonValue>> BuildCostArr;
		if (const TSubclassOf<UFGRecipe>* BuildRecPtr = BuildRecipeByBuildable.Find(MachineClass))
		{
			MachineBuildRecipeByMachineId.Add(MachineId, BuildRecPtr->Get());
			const TArray<FItemAmount> Ingredients = UFGRecipe::GetIngredients(World, *BuildRecPtr);
			for (const FItemAmount& Amt : Ingredients)
			{
				const FString CostItemId = RegisterItem(Amt.ItemClass);
				if (!CostItemId.IsEmpty() && Amt.Amount > 0)
				{
					TSharedPtr<FJsonObject> CostObj = MakeShared<FJsonObject>();
					CostObj->SetStringField(TEXT("itemId"), CostItemId);
					CostObj->SetNumberField(TEXT("amount"), Amt.Amount);
					BuildCostArr.Add(MakeShared<FJsonValueObject>(CostObj));
				}
			}
		}

		FString IconUrl;
		if (const TSubclassOf<UFGBuildingDescriptor>* DescPtr = BuildingDescByBuildable.Find(MachineClass))
		{
			if (UTexture2D* IconTex = UFGItemDescriptor::GetBigIcon(*DescPtr))
			{
				const FString IconKey = FString::Printf(TEXT("mach_%s"), *MachineId);
				IconTexturesByKey.Add(IconKey, IconTex);
				IconUrl = FString::Printf(TEXT("/api/icon/%s.png"), *IconKey);
			}
		}

		TSharedPtr<FJsonObject> MachObj = MakeShared<FJsonObject>();
		MachObj->SetStringField(TEXT("id"), MachineId);
		MachObj->SetStringField(TEXT("name"), DisplayName);
		MachObj->SetStringField(TEXT("category"), Category);
		if (!LogisticsRoleOverride.IsEmpty())
		{
			MachObj->SetStringField(TEXT("logisticsRole"), LogisticsRoleOverride);
		}
		if (bSupportsPurityOverride)
		{
			MachObj->SetBoolField(TEXT("supportsPurity"), true);
		}
		MachObj->SetNumberField(TEXT("powerMW"), FMath::RoundToDouble(PowerMW * 100.0) / 100.0);
		if (PowerGeneratedMW > 0.0)
		{
			MachObj->SetNumberField(TEXT("powerGeneratedMW"), FMath::RoundToDouble(PowerGeneratedMW * 100.0) / 100.0);
		}
		MachObj->SetNumberField(TEXT("somersloopSlots"), SloopSlots);
		MachObj->SetArrayField(TEXT("buildCost"), BuildCostArr);
		MachObj->SetStringField(TEXT("icon"), IconUrl);

		MachinesMap.Add(MachineId, MachObj);
		SeenMachineClasses.Add(MachineClass);
		return MachineId;
	};

	// 3. Export manufacturing recipes
	for (const TSubclassOf<UFGRecipe>& RecClass : AllRecipes)
	{
		if (!RecClass || !IsValidRuntimeClass(RecClass.Get()))
		{
			continue;
		}
		const TArray<FItemAmount> Products = UFGRecipe::GetProducts(RecClass);
		if (Products.Num() == 0)
		{
			continue;
		}
		// Skip build-gun recipes (outputs a UFGBuildingDescriptor)
		if (Products[0].ItemClass && Products[0].ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass()))
		{
			continue;
		}

		const TArray<TSubclassOf<UObject>> Producers = UFGRecipe::GetProducedIn(RecClass);
		UClass* SelectedProducer = nullptr;
		for (const TSubclassOf<UObject>& ProdObj : Producers)
		{
			if (ProdObj && !IsIgnoredProducerClass(ProdObj.Get()))
			{
				SelectedProducer = ProdObj.Get();
				break;
			}
		}
		if (!SelectedProducer)
		{
			continue;
		}

		const float DurationSec = UFGRecipe::GetManufacturingDuration(RecClass);
		if (DurationSec <= 0.0001f)
		{
			continue;
		}

		const FString MachineId = RegisterMachine(SelectedProducer);
		if (MachineId.IsEmpty())
		{
			continue;
		}

		TArray<TSharedPtr<FJsonValue>> InputsArr;
		const TArray<FItemAmount> Ingredients = UFGRecipe::GetIngredients(World, RecClass);
		bool bValidRecipe = true;
		for (const FItemAmount& Inp : Ingredients)
		{
			const FString InpId = RegisterItem(Inp.ItemClass);
			if (InpId.IsEmpty())
			{
				bValidRecipe = false;
				break;
			}
			const double Amount = ForgeCore::ConvertIngredientAmount(
				Inp.Amount,
				IsFluidOrGasForm(UFGItemDescriptor::GetForm(Inp.ItemClass))
			);
			if (Amount <= 0.0)
			{
				continue;
			}
			TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("itemId"), InpId);
			Obj->SetNumberField(TEXT("amount"), Amount);
			InputsArr.Add(MakeShared<FJsonValueObject>(Obj));
		}

		TArray<TSharedPtr<FJsonValue>> OutputsArr;
		for (const FItemAmount& Out : Products)
		{
			const FString OutId = RegisterItem(Out.ItemClass);
			if (OutId.IsEmpty())
			{
				bValidRecipe = false;
				break;
			}
			const double Amount = ForgeCore::ConvertIngredientAmount(
				Out.Amount,
				IsFluidOrGasForm(UFGItemDescriptor::GetForm(Out.ItemClass))
			);
			if (Amount <= 0.0)
			{
				continue;
			}
			TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("itemId"), OutId);
			Obj->SetNumberField(TEXT("amount"), Amount);
			OutputsArr.Add(MakeShared<FJsonValueObject>(Obj));
		}

		if (!bValidRecipe || OutputsArr.Num() == 0)
		{
			continue;
		}

		const FString RecipeId = RecClass->GetName();
		FString RecipeName = UFGRecipe::GetRecipeName(RecClass).ToString();
		if (RecipeName.IsEmpty())
		{
			RecipeName = RecipeId;
		}

		const FRecipeUnlockInfo* UnlockInfo = RecipeUnlockMap.Find(RecClass.Get());
		const bool bIsAlt = UnlockInfo ? UnlockInfo->bIsAlternate : RecipeName.StartsWith(TEXT("Alternate:"));
		const int32 Tier = UnlockInfo ? UnlockInfo->Tier : 0;

		TSharedPtr<FJsonObject> RecObj = MakeShared<FJsonObject>();
		RecObj->SetStringField(TEXT("id"), RecipeId);
		RecObj->SetStringField(TEXT("name"), RecipeName);
		RecObj->SetStringField(TEXT("machineId"), MachineId);
		RecObj->SetNumberField(TEXT("durationSec"), FMath::RoundToDouble(static_cast<double>(DurationSec) * 1000.0) / 1000.0);
		RecObj->SetBoolField(TEXT("isAlternate"), bIsAlt);
		RecObj->SetNumberField(TEXT("tier"), Tier);
		RecObj->SetArrayField(TEXT("inputs"), InputsArr);
		RecObj->SetArrayField(TEXT("outputs"), OutputsArr);
		if (UnlockInfo && !UnlockInfo->UnlockedBy.IsEmpty())
		{
			RecObj->SetStringField(TEXT("unlockedBy"), UnlockInfo->UnlockedBy);
		}

		// Variable power machines (Particle Accelerator, Converter, Quantum Encoder, etc.)
		if (const UFGRecipe* RecCDO = Cast<UFGRecipe>(RecClass->GetDefaultObject()))
		{
			const double VarConst = static_cast<double>(RecCDO->GetPowerConsumptionConstant());
			const double VarFactor = static_cast<double>(RecCDO->GetPowerConsumptionFactor());
			if (VarFactor > 0.01)
			{
				RecObj->SetNumberField(TEXT("powerMinMW"), VarConst);
				RecObj->SetNumberField(TEXT("powerMaxMW"), VarConst + VarFactor);
			}
		}

		RecipesMap.Add(RecipeId, RecObj);
	}

	// 4. Collect all natural resource descriptors for extractor recipe synthesis
	TArray<TSubclassOf<UFGResourceDescriptor>> AllResources;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Cls = *It;
		if (IsValidRuntimeClass(Cls) && Cls->IsChildOf(UFGResourceDescriptor::StaticClass()))
		{
			AllResources.Add(Cls);
			RegisterItem(Cls);
		}
	}

	// 5. Discover Extractors, Generators, Belts, Pipes, and Logistics buildings
	struct FLogisticsTierEntry
	{
		FString Id;
		FString Name;
		double RatePerMin = 0.0;
	};
	TArray<FLogisticsTierEntry> BeltTiers;
	TArray<FLogisticsTierEntry> PipeTiers;

	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Cls = *It;
		if (!IsValidRuntimeClass(Cls) || !Cls->IsChildOf(AFGBuildable::StaticClass()))
		{
			continue;
		}
		const AFGBuildable* BuildableCDO = Cast<AFGBuildable>(Cls->GetDefaultObject());
		if (!BuildableCDO)
		{
			continue;
		}
		// Only include buildables that actually have a building recipe (filters internal/test classes)
		const bool bHasBuildRecipe = BuildRecipeByBuildable.Contains(Cls);

		// Belts
		if (Cls->IsChildOf(AFGBuildableConveyorBelt::StaticClass()) && bHasBuildRecipe)
		{
			if (const AFGBuildableConveyorBelt* BeltCDO = Cast<AFGBuildableConveyorBelt>(BuildableCDO))
			{
				const double Rate = ForgeCore::ComputeBeltRatePerMin(static_cast<double>(BeltCDO->GetSpeed()));
				const FString DisplayName = BeltCDO->mDisplayName.ToString();
				BeltTiers.Add({ Cls->GetName(), DisplayName.IsEmpty() ? Cls->GetName() : DisplayName, Rate });
			}
			continue;
		}

		// Pipes
		if (Cls->IsChildOf(AFGBuildablePipeline::StaticClass()) && bHasBuildRecipe)
		{
			if (const AFGBuildablePipeline* PipeCDO = Cast<AFGBuildablePipeline>(BuildableCDO))
			{
				const double Rate = ForgeCore::ComputePipeRatePerMin(static_cast<double>(PipeCDO->GetFlowLimit()));
				const FString DisplayName = PipeCDO->mDisplayName.ToString();
				PipeTiers.Add({ Cls->GetName(), DisplayName.IsEmpty() ? Cls->GetName() : DisplayName, Rate });
			}
			continue;
		}

		// Resource Extractors (Miners, Oil Extractor, Water Extractor, modded extractors)
		if (Cls->IsChildOf(AFGBuildableResourceExtractor::StaticClass()) && bHasBuildRecipe)
		{
			if (const AFGBuildableResourceExtractor* ExtCDO = Cast<AFGBuildableResourceExtractor>(BuildableCDO))
			{
				const float CycleSec = ExtCDO->GetDefaultExtractCycleTime();
				const int32 ItemsPerCycle = ExtCDO->GetNumExtractedItemsPerCycle();
				if (CycleSec > 0.0001f && ItemsPerCycle > 0)
				{
					const FString ClsName = Cls->GetName();
					const bool bWaterPump = ClsName.Contains(TEXT("WaterPump"), ESearchCase::IgnoreCase);
					const FString MachineId = RegisterMachine(Cls, TEXT("extraction"), !bWaterPump);
					const FString MachName = ExtCDO->mDisplayName.ToString();

					for (const TSubclassOf<UFGResourceDescriptor>& ResClass : AllResources)
					{
						const EResourceForm ResForm = UFGItemDescriptor::GetForm(ResClass);
						if (ExtCDO->mAllowedResourceForms.Num() > 0 && !ExtCDO->mAllowedResourceForms.Contains(ResForm))
						{
							continue;
						}
						if (ExtCDO->mOnlyAllowCertainResources && !ExtCDO->mAllowedResources.Contains(ResClass))
						{
							continue;
						}
						const FString ResId = RegisterItem(ResClass);
						if (ResId.IsEmpty())
						{
							continue;
						}
						const double OutAmt = ForgeCore::ConvertIngredientAmount(ItemsPerCycle, IsFluidOrGasForm(ResForm));
						if (OutAmt <= 0.0)
						{
							continue;
						}
						const FString ExtRecId = FString::Printf(TEXT("Extract_%s_%s"), *MachineId, *ResId);
						if (RecipesMap.Contains(ExtRecId))
						{
							continue;
						}

						TArray<TSharedPtr<FJsonValue>> EmptyInputs;
						TArray<TSharedPtr<FJsonValue>> OutArr;
						TSharedPtr<FJsonObject> OutObj = MakeShared<FJsonObject>();
						OutObj->SetStringField(TEXT("itemId"), ResId);
						OutObj->SetNumberField(TEXT("amount"), OutAmt);
						OutArr.Add(MakeShared<FJsonValueObject>(OutObj));

						const FString ResName = UFGItemDescriptor::GetItemName(ResClass).ToString();
						TSharedPtr<FJsonObject> RecObj = MakeShared<FJsonObject>();
						RecObj->SetStringField(TEXT("id"), ExtRecId);
						RecObj->SetStringField(TEXT("name"), FString::Printf(TEXT("Extract %s (%s)"), *ResName, *MachName));
						RecObj->SetStringField(TEXT("machineId"), MachineId);
						RecObj->SetNumberField(TEXT("durationSec"), static_cast<double>(CycleSec));
						RecObj->SetBoolField(TEXT("isAlternate"), false);
						RecObj->SetNumberField(TEXT("tier"), 0);
						RecObj->SetArrayField(TEXT("inputs"), EmptyInputs);
						RecObj->SetArrayField(TEXT("outputs"), OutArr);
						RecipesMap.Add(ExtRecId, RecObj);
					}
				}
			}
			continue;
		}

		// Fuel Power Generators (Coal, Fuel, Nuclear, Biomass, modded generators)
		if (Cls->IsChildOf(AFGBuildableGeneratorFuel::StaticClass()) && bHasBuildRecipe)
		{
			if (const AFGBuildableGeneratorFuel* GenCDO = Cast<AFGBuildableGeneratorFuel>(BuildableCDO))
			{
				const double PowerMW = static_cast<double>(GenCDO->GetDefaultPowerProductionCapacity());
				if (PowerMW > 0.0)
				{
					const FString MachineId = RegisterMachine(Cls, TEXT("power"));
					const FString GenName = GenCDO->mDisplayName.ToString();
					const TArray<TSoftClassPtr<UFGItemDescriptor>> FuelSofts = GenCDO->GetDefaultFuelClasses();

					for (const TSoftClassPtr<UFGItemDescriptor>& FuelSoft : FuelSofts)
					{
						UClass* LoadedFuel = FuelSoft.LoadSynchronous();
						TSubclassOf<UFGItemDescriptor> FuelClass(LoadedFuel);
						if (!FuelClass || !IsValidRuntimeClass(FuelClass.Get()))
						{
							continue;
						}
						const EResourceForm FuelForm = UFGItemDescriptor::GetForm(FuelClass);
						const double RawEnergy = static_cast<double>(UFGItemDescriptor::GetEnergyValue(FuelClass));
						const double EnergyPerUnitMJ = IsFluidOrGasForm(FuelForm) ? (RawEnergy * 1000.0) : RawEnergy;
						if (EnergyPerUnitMJ <= 0.0001)
						{
							continue;
						}
						const FString FuelId = RegisterItem(FuelClass);
						if (FuelId.IsEmpty())
						{
							continue;
						}
						const double DurationSec = EnergyPerUnitMJ / PowerMW;

						TArray<TSharedPtr<FJsonValue>> InpArr;
						TSharedPtr<FJsonObject> FuelInp = MakeShared<FJsonObject>();
						FuelInp->SetStringField(TEXT("itemId"), FuelId);
						FuelInp->SetNumberField(TEXT("amount"), 1.0);
						InpArr.Add(MakeShared<FJsonValueObject>(FuelInp));

						if (GenCDO->GetRequiresSupplementalResource())
						{
							TSubclassOf<UFGItemDescriptor> SuppClass = GenCDO->GetSupplementalResourceClass();
							const FString SuppId = RegisterItem(SuppClass);
							const double SuppPerSec = static_cast<double>(GenCDO->GetSupplementalConsumptionRateMaximum());
							if (!SuppId.IsEmpty() && SuppPerSec > 0.0)
							{
								TSharedPtr<FJsonObject> SuppInp = MakeShared<FJsonObject>();
								SuppInp->SetStringField(TEXT("itemId"), SuppId);
								SuppInp->SetNumberField(TEXT("amount"), SuppPerSec * DurationSec);
								InpArr.Add(MakeShared<FJsonValueObject>(SuppInp));
							}
						}

						TArray<TSharedPtr<FJsonValue>> EmptyOutputs;
						const FString GenRecId = FString::Printf(TEXT("Power_%s_%s"), *MachineId, *FuelId);
						const FString FuelName = UFGItemDescriptor::GetItemName(FuelClass).ToString();

						TSharedPtr<FJsonObject> RecObj = MakeShared<FJsonObject>();
						RecObj->SetStringField(TEXT("id"), GenRecId);
						RecObj->SetStringField(TEXT("name"), FString::Printf(TEXT("%s (%s)"), *GenName, *FuelName));
						RecObj->SetStringField(TEXT("machineId"), MachineId);
						RecObj->SetNumberField(TEXT("durationSec"), FMath::RoundToDouble(DurationSec * 10000.0) / 10000.0);
						RecObj->SetBoolField(TEXT("isAlternate"), false);
						RecObj->SetNumberField(TEXT("tier"), 0);
						RecObj->SetArrayField(TEXT("inputs"), InpArr);
						RecObj->SetArrayField(TEXT("outputs"), EmptyOutputs);
						RecObj->SetNumberField(TEXT("powerGeneratedMW"), PowerMW);
						RecipesMap.Add(GenRecId, RecObj);
					}
				}
			}
			continue;
		}

		// Logistics buildings (Splitter, Smart Splitter, Merger, Priority Merger, AWESOME Sink, Storage)
		if (bHasBuildRecipe && !SeenMachineClasses.Contains(Cls))
		{
			const std::string Role = ForgeCore::InferLogisticsRole(
				TCHAR_TO_UTF8(*Cls->GetName()),
				TCHAR_TO_UTF8(*BuildableCDO->mDisplayName.ToString())
			);
			if (!Role.empty())
			{
				RegisterMachine(Cls, TEXT("logistics"), false, UTF8_TO_TCHAR(Role.c_str()));
			}
		}
	}

	// Sort belt and pipe tiers ascending by ratePerMin (with clean fallbacks if none found)
	BeltTiers.Sort([](const FLogisticsTierEntry& A, const FLogisticsTierEntry& B) {
		return A.RatePerMin < B.RatePerMin;
	});
	PipeTiers.Sort([](const FLogisticsTierEntry& A, const FLogisticsTierEntry& B) {
		return A.RatePerMin < B.RatePerMin;
	});
	if (BeltTiers.Num() == 0)
	{
		BeltTiers.Add({ TEXT("belt_mk1"), TEXT("Conveyor Belt Mk.1"), 60.0 });
		BeltTiers.Add({ TEXT("belt_mk5"), TEXT("Conveyor Belt Mk.5"), 780.0 });
		BeltTiers.Add({ TEXT("belt_mk6"), TEXT("Conveyor Belt Mk.6"), 1200.0 });
	}
	if (PipeTiers.Num() == 0)
	{
		PipeTiers.Add({ TEXT("pipe_mk1"), TEXT("Pipeline Mk.1"), 300.0 });
		PipeTiers.Add({ TEXT("pipe_mk2"), TEXT("Pipeline Mk.2"), 600.0 });
	}

	// Count enabled mod plugins for display
	int32 ActiveModCount = 0;
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
	{
		if (Plugin->GetLoadedFrom() == EPluginLoadedFrom::Project)
		{
			++ActiveModCount;
		}
	}

	const FString SessionName = GetCurrentSessionName(World);

	// Assemble final ModProfile JSON
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("id"), TEXT("live"));
	Root->SetStringField(
		TEXT("name"),
		ActiveModCount > 1
			? FString::Printf(TEXT("Live: %s (%d mods)"), *SessionName, ActiveModCount)
			: FString::Printf(TEXT("Live: %s"), *SessionName)
	);
	Root->SetStringField(TEXT("version"), TEXT("1.2-live"));

	TSharedPtr<FJsonObject> ThemeObj = MakeShared<FJsonObject>();
	ThemeObj->SetStringField(TEXT("primary"), TEXT("#f97316"));
	ThemeObj->SetStringField(TEXT("surface"), TEXT("#161b24"));
	ThemeObj->SetStringField(TEXT("accent"), TEXT("#38bdf8"));
	Root->SetObjectField(TEXT("theme"), ThemeObj);

	TSharedPtr<FJsonObject> LiveMetaObj = MakeShared<FJsonObject>();
	LiveMetaObj->SetStringField(TEXT("sessionName"), SessionName);
	LiveMetaObj->SetNumberField(TEXT("unlockedTier"), HighestUnlockedTier);
	LiveMetaObj->SetNumberField(TEXT("activeModCount"), ActiveModCount);
	Root->SetObjectField(TEXT("liveMeta"), LiveMetaObj);

	TSharedPtr<FJsonObject> ItemsJson = MakeShared<FJsonObject>();
	for (const auto& Pair : ItemsMap)
	{
		ItemsJson->SetObjectField(Pair.Key, Pair.Value);
	}
	Root->SetObjectField(TEXT("items"), ItemsJson);

	TSharedPtr<FJsonObject> MachinesJson = MakeShared<FJsonObject>();
	for (const auto& Pair : MachinesMap)
	{
		MachinesJson->SetObjectField(Pair.Key, Pair.Value);
	}
	Root->SetObjectField(TEXT("machines"), MachinesJson);

	TSharedPtr<FJsonObject> RecipesJson = MakeShared<FJsonObject>();
	for (const auto& Pair : RecipesMap)
	{
		RecipesJson->SetObjectField(Pair.Key, Pair.Value);
	}
	Root->SetObjectField(TEXT("recipes"), RecipesJson);

	TSharedPtr<FJsonObject> LogisticsJson = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> BeltsJson;
	for (const FLogisticsTierEntry& B : BeltTiers)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("id"), B.Id);
		Obj->SetStringField(TEXT("name"), B.Name);
		Obj->SetNumberField(TEXT("ratePerMin"), B.RatePerMin);
		BeltsJson.Add(MakeShared<FJsonValueObject>(Obj));
	}
	TArray<TSharedPtr<FJsonValue>> PipesJson;
	for (const FLogisticsTierEntry& P : PipeTiers)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("id"), P.Id);
		Obj->SetStringField(TEXT("name"), P.Name);
		Obj->SetNumberField(TEXT("ratePerMin"), P.RatePerMin);
		PipesJson.Add(MakeShared<FJsonValueObject>(Obj));
	}
	LogisticsJson->SetArrayField(TEXT("belts"), BeltsJson);
	LogisticsJson->SetArrayField(TEXT("pipes"), PipesJson);
	Root->SetObjectField(TEXT("logistics"), LogisticsJson);

	FString OutputJson;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutputJson);
	FJsonSerializer::Serialize(Root, Writer);

	UE_LOG(
		LogSatisfactoryForge,
		Log,
		TEXT("Exported live profile '%s': %d items, %d machines, %d recipes, %d belts, %d pipes (Tier <= %d)"),
		*SessionName,
		ItemsMap.Num(),
		MachinesMap.Num(),
		RecipesMap.Num(),
		BeltTiers.Num(),
		PipeTiers.Num(),
		HighestUnlockedTier
	);

	return OutputJson;
}

bool FForgeProfileExporter::GetOrEncodeIconPng(const FString& IconKey, TArray<uint8>& OutPngBytes)
{
	check(IsInGameThread());

	if (const TArray<uint8>* Cached = EncodedPngCache.Find(IconKey))
	{
		OutPngBytes = *Cached;
		return OutPngBytes.Num() > 0;
	}

	const TWeakObjectPtr<UTexture2D>* TexPtr = IconTexturesByKey.Find(IconKey);
	if (!TexPtr || !TexPtr->IsValid())
	{
		return false;
	}

	if (!RenderTextureToPng(TexPtr->Get(), OutPngBytes))
	{
		return false;
	}

	EncodedPngCache.Add(IconKey, OutPngBytes);
	return true;
}

bool FForgeProfileExporter::RenderTextureToPng(UTexture2D* Texture, TArray<uint8>& OutPngBytes)
{
	if (!IsValid(Texture))
	{
		return false;
	}

	// Ensure GPU texture resource is ready before drawing
	if (!Texture->GetResource())
	{
		Texture->UpdateResource();
		if (!Texture->GetResource())
		{
			return false;
		}
	}

	constexpr int32 IconSize = 96;
	UTextureRenderTarget2D* RT = ScratchRenderTarget.Get();
	if (!IsValid(RT))
	{
		RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
		RT->RenderTargetFormat = RTF_RGBA8;
		RT->ClearColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
		RT->bAutoGenerateMips = false;
		RT->InitAutoFormat(IconSize, IconSize);
		RT->UpdateResourceImmediate(true);
		FSatisfactoryForgeModule::KeepAssetAlive(RT);
		ScratchRenderTarget = RT;
	}

	FTextureRenderTargetResource* RTResource = RT->GameThread_GetRenderTargetResource();
	if (!RTResource)
	{
		return false;
	}

	FCanvas Canvas(RTResource, nullptr, FGameTime::CreateUndilated(0.f, 0.f), GMaxRHIFeatureLevel);
	Canvas.Clear(FLinearColor(0.f, 0.f, 0.f, 0.f));

	FCanvasTileItem TileItem(
		FVector2D::ZeroVector,
		Texture->GetResource(),
		FVector2D(IconSize, IconSize),
		FLinearColor::White
	);
	TileItem.BlendMode = SE_BLEND_AlphaBlend;
	Canvas.DrawItem(TileItem);
	Canvas.Flush_GameThread();

	TArray<FColor> Pixels;
	Pixels.Reserve(IconSize * IconSize);
	FReadSurfaceDataFlags ReadFlags(RCM_UNorm, CubeFace_MAX);
	ReadFlags.SetLinearToGamma(false);
	if (!RTResource->ReadPixels(Pixels, ReadFlags) || Pixels.Num() != IconSize * IconSize)
	{
		return false;
	}

	IImageWrapperModule& ImageWrapperModule =
		FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> PngWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	if (!PngWrapper.IsValid())
	{
		return false;
	}

	if (!PngWrapper->SetRaw(
			Pixels.GetData(),
			Pixels.Num() * sizeof(FColor),
			IconSize,
			IconSize,
			ERGBFormat::BGRA,
			8))
	{
		return false;
	}

	const TArray64<uint8>& Compressed = PngWrapper->GetCompressed(0);
	OutPngBytes.SetNumUninitialized(static_cast<int32>(Compressed.Num()));
	FMemory::Memcpy(OutPngBytes.GetData(), Compressed.GetData(), Compressed.Num());
	return OutPngBytes.Num() > 0;
}

int32 FForgeProfileExporter::PushBuildingsToTodoList(
	UWorld* World,
	const TArray<FForgeTodoEntry>& Entries,
	FString& OutMessage
)
{
	check(IsInGameThread());

	if (!World)
	{
		OutMessage = TEXT("No active game session");
		return 0;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	UFGShoppingListComponent* ShoppingList = PC ? UFGShoppingListComponent::GetShoppingListComponent(PC) : nullptr;
	if (!ShoppingList)
	{
		OutMessage = TEXT("To-Do List component unavailable");
		return 0;
	}

	int32 AddedTypes = 0;
	int32 TotalCount = 0;

	for (const FForgeTodoEntry& Entry : Entries)
	{
		if (Entry.Count <= 0)
		{
			continue;
		}
		const TWeakObjectPtr<UClass>* RecClassPtr = MachineBuildRecipeByMachineId.Find(Entry.MachineId);
		if (!RecClassPtr || !RecClassPtr->IsValid())
		{
			continue;
		}
		TSubclassOf<UObject> TargetClass(RecClassPtr->Get());
		bool bFound = false;
		if (UFGShoppingListObject* Existing = ShoppingList->GetShoppingListObjectFromClass(TargetClass, bFound);
			bFound && Existing)
		{
			Existing->IncreaseAmount(Entry.Count);
		}
		else
		{
			UFGShoppingListObject_Class* NewObj = NewObject<UFGShoppingListObject_Class>(ShoppingList);
			NewObj->Init(TargetClass, Entry.Count);
			ShoppingList->UpdateShoppingListObjectClass(NewObj);
		}
		++AddedTypes;
		TotalCount += Entry.Count;
	}

	OutMessage = AddedTypes > 0
		? FString::Printf(TEXT("Added %d buildings (%d types) to To-Do List!"), TotalCount, AddedTypes)
		: TEXT("No matching buildable recipes found for To-Do List");
	return AddedTypes;
}

#else

FForgeProfileExporter& FForgeProfileExporter::Get()
{
	static FForgeProfileExporter Instance;
	return Instance;
}

UWorld* FForgeProfileExporter::FindGameWorld() { return nullptr; }
FString FForgeProfileExporter::GetCurrentSessionName(UWorld*) { return TEXT("DedicatedServer"); }
FString FForgeProfileExporter::ExportLiveProfileJson(UWorld*) { return TEXT("{}"); }
bool FForgeProfileExporter::GetOrEncodeIconPng(const FString&, TArray<uint8>&) { return false; }
int32 FForgeProfileExporter::PushBuildingsToTodoList(UWorld*, const TArray<FForgeTodoEntry>&, FString& OutMessage)
{
	OutMessage = TEXT("Server build");
	return 0;
}
void FForgeProfileExporter::ResetCache() {}

#endif
