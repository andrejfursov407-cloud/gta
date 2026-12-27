#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LipetskHUD.generated.h"
UCLASS()
class GTALIPETSK_API ALipetskHUD:public AHUD{
 GENERATED_BODY()
public:void DrawHUD()override;
};
