// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoGameMode.h"

#include "Demo/TcnDemoArenaActor.h"
#include "Demo/TcnDemoCameraPawn.h"
#include "Demo/TcnDemoHud.h"
#include "Demo/TcnDemoPlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ATcnDemoGameMode::ATcnDemoGameMode()
{
	DefaultPawnClass = ATcnDemoCameraPawn::StaticClass();
	PlayerControllerClass = ATcnDemoPlayerController::StaticClass();
	HUDClass = ATcnDemoHud::StaticClass();
}

void ATcnDemoGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ATcnDemoArenaActor* Arena = nullptr;
	for (TActorIterator<ATcnDemoArenaActor> It(World); It; ++It)
	{
		Arena = *It;
		break;
	}

	if (!Arena)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Arena = World->SpawnActor<ATcnDemoArenaActor>(ATcnDemoArenaActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	}

	if (Arena)
	{
		if (ATcnDemoPlayerController* DemoPC = Cast<ATcnDemoPlayerController>(World->GetFirstPlayerController()))
		{
			DemoPC->BindArenaActor(Arena);
		}
	}
}
