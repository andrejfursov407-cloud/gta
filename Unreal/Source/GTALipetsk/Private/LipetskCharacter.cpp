#include "LipetskCharacter.h"
#include "LipetskPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
ALipetskCharacter::ALipetskCharacter(){
 bUseControllerRotationYaw=false;GetCharacterMovement()->bOrientRotationToMovement=true;GetCharacterMovement()->MaxWalkSpeed=450;GetCharacterMovement()->RotationRate={0,540,0};
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cube.Cube"));
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
 Torso=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProvisionalTorso"));Torso->SetupAttachment(GetRootComponent());Torso->SetStaticMesh(Body.Object);Torso->SetRelativeScale3D({.46,.30,.85});Torso->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Head=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProvisionalHead"));Head->SetupAttachment(GetRootComponent());Head->SetStaticMesh(Ball.Object);Head->SetRelativeLocation({0,0,56});Head->SetRelativeScale3D({.28,.25,.30});Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 for(int Sign:{-1,1}){auto Name=FString::Printf(TEXT("ProvisionalLeg_%d"),Sign);auto* Leg=CreateDefaultSubobject<UStaticMeshComponent>(*Name);Leg->SetupAttachment(GetRootComponent());Leg->SetStaticMesh(Body.Object);Leg->SetRelativeLocation({0,Sign*12.f,-65});Leg->SetRelativeScale3D({.18,.18,.65});Leg->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
 Arm=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));Arm->SetupAttachment(GetRootComponent());Arm->TargetArmLength=390;Arm->SetRelativeLocation({0,0,60});Arm->bUsePawnControlRotation=true;
 Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));Camera->SetupAttachment(Arm,USpringArmComponent::SocketName);
}
bool ALipetskCharacter::CanMove()const{auto* PC=Cast<ALipetskPlayerController>(GetController());return PC&&!PC->IsPanelOpen();}
void ALipetskCharacter::Forward(float V){if(CanMove()&&Controller){auto R=FRotator(0,Controller->GetControlRotation().Yaw,0);AddMovementInput(R.Vector(),V);}}
void ALipetskCharacter::Right(float V){if(CanMove()&&Controller){auto R=FRotator(0,Controller->GetControlRotation().Yaw+90,0);AddMovementInput(R.Vector(),V);}}
void ALipetskCharacter::Turn(float V){if(CanMove())AddControllerYawInput(V);}void ALipetskCharacter::Look(float V){if(CanMove())AddControllerPitchInput(V);}
void ALipetskCharacter::DoJump(){if(CanMove())Jump();}
void ALipetskCharacter::SetupPlayerInputComponent(UInputComponent* I){Super::SetupPlayerInputComponent(I);I->BindAxis(TEXT("MoveForward"),this,&ALipetskCharacter::Forward);I->BindAxis(TEXT("MoveRight"),this,&ALipetskCharacter::Right);I->BindAxis(TEXT("Turn"),this,&ALipetskCharacter::Turn);I->BindAxis(TEXT("LookUp"),this,&ALipetskCharacter::Look);I->BindAction(TEXT("Jump"),IE_Pressed,this,&ALipetskCharacter::DoJump);}
