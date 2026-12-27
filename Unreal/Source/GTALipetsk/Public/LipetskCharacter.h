#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "LipetskCharacter.generated.h"
class USpringArmComponent;class UCameraComponent;class UStaticMeshComponent;
UCLASS()
class GTALIPETSK_API ALipetskCharacter:public ACharacter{
 GENERATED_BODY()
public: ALipetskCharacter();void SetupPlayerInputComponent(UInputComponent* Input)override;
private:
 UPROPERTY() USpringArmComponent* Arm;
 UPROPERTY() UCameraComponent* Camera;
 UPROPERTY() UStaticMeshComponent* Torso;
 UPROPERTY() UStaticMeshComponent* Head;
 void Forward(float V);void Right(float V);void Turn(float V);void Look(float V);void DoJump();
 bool CanMove()const;
};
