#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "LipetskVehicle.generated.h"
class UBoxComponent;class UStaticMeshComponent;class USpringArmComponent;class UCameraComponent;
UCLASS()
class GTALIPETSK_API ALipetskVehicle : public APawn {
    GENERATED_BODY()
public:
    ALipetskVehicle();
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    float FuelLitres()const{return Fuel;}
    float SpeedMps()const{return Speed;}
    void AddFuel(float Litres){Fuel=FMath::Clamp(Fuel+Litres,0.f,50.f);}
private:
    UPROPERTY() UBoxComponent* Collision;
    UPROPERTY() UStaticMeshComponent* Body;
    UPROPERTY() UStaticMeshComponent* Cabin;
    UPROPERTY() USpringArmComponent* Arm;
    UPROPERTY() UCameraComponent* Camera;
    float Fuel=30.f,Speed=0.f,Throttle=0.f,Steer=0.f;
    void SetThrottle(float V){Throttle=V;}void SetSteer(float V){Steer=V;}
    void Turn(float V);void LookUp(float V);
};
