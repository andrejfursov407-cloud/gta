#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LipetskGameMode.generated.h"
UCLASS()
class GTALIPETSK_API ALipetskGameMode:public AGameModeBase{
 GENERATED_BODY()
public: ALipetskGameMode();void StartPlay()override;
};
