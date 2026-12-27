#include "LipetskGameMode.h"
#include "LipetskCityWorld.h"
#include "LipetskCharacter.h"
#include "LipetskPlayerController.h"
#include "LipetskHUD.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
ALipetskGameMode::ALipetskGameMode(){DefaultPawnClass=ALipetskCharacter::StaticClass();PlayerControllerClass=ALipetskPlayerController::StaticClass();HUDClass=ALipetskHUD::StaticClass();}
void ALipetskGameMode::StartPlay(){FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;GetWorld()->SpawnActor<ALipetskCityWorld>(ALipetskCityWorld::StaticClass(),FVector::ZeroVector,FRotator::ZeroRotator,P);Super::StartPlay();
 if(auto* PC=GetWorld()->GetFirstPlayerController()){if(!PC->GetPawn())RestartPlayerAtTransform(PC,FTransform(ALipetskCityWorld::SpawnPosition()));if(auto* Pawn=PC->GetPawn()){Pawn->SetActorLocation(ALipetskCityWorld::SpawnPosition(),false);PC->SetControlRotation(FRotator(-7,10,0));}}
}
