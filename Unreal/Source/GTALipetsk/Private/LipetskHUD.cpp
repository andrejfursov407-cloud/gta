#include "LipetskHUD.h"
#include "LipetskCityWorld.h"
#include "LipetskPlayerController.h"
#include "LipetskVehicle.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "Kismet/GameplayStatics.h"
void ALipetskHUD::DrawHUD(){Super::DrawHUD();if(!Canvas||!GEngine)return;
 auto* C=Cast<ALipetskCityWorld>(UGameplayStatics::GetActorOfClass(this,ALipetskCityWorld::StaticClass()));auto* PC=Cast<ALipetskPlayerController>(GetOwningPlayerController());if(!C||!PC)return;
 float W=Canvas->ClipX,H=Canvas->ClipY;auto Text=[&](const FString& S,float X,float Y,float Scale,FLinearColor Color=FLinearColor::White){FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(S),GEngine->GetSmallFont(),Color);Item.Scale={Scale,Scale};Item.EnableShadow(FLinearColor::Black);Canvas->DrawItem(Item);};
 DrawRect(FLinearColor(.025,.04,.055,.86),15,12,FMath::Min(W-30,820.f),56);Text(C->Summary(),25,20,1.15,{.7,1,.85});Text(TEXT("F — сесть/выйти | U — АЗС | M — GPS | L — мэрия"),25,42,.95);
 if(auto* V=Cast<ALipetskVehicle>(PC->GetPawn())){DrawRect(FLinearColor(.02,.04,.065,.88),W-260,H-94,245,80);Text(FString::Printf(TEXT("%.0f км/ч | %.1f л"),FMath::Abs(V->SpeedMps())*3.6,V->FuelLitres()),W-248,H-80,1.25);Text(PC->RadioStatus(),20,H-42,1.f,{.5,.9,.8});}
 auto Notice=C->Notice();if(!Notice.IsEmpty())Text(Notice,25,78,1.1,{1,.85,.4});
 auto Route=PC->Route();if(Route.Num()>1){const float X=W-224,Y=88,S=205;DrawRect({.02,.04,.06,.85},X,Y,S,S);for(int I=1;I<Route.Num();++I){auto Map=[&](const FVector& P){return FVector2D(X+S*(P.X/109000.+.5),Y+S*(P.Y/82000.+.5));};auto A=Map(Route[I-1]),B=Map(Route[I]);DrawLine(A.X,A.Y,B.X,B.Y,{.2,1,.78,1},2);}Text(TEXT("GPS / объезд"),X+10,Y+10,.9);}
 if(PC->IsPanelOpen()){DrawRect({.025,.045,.065,.96},0,0,W,H);float X=30,Y=35,Scale=FMath::Clamp(W/980.f,.75f,1.25f);for(const FString& Line:C->PanelLines(PC->ActivePage())){Text(Line,X,Y,Scale,FLinearColor(.84,.94,.97));Y+=27*Scale;}if(!Notice.IsEmpty())Text(Notice,X,Y+8,Scale,FLinearColor(1,.75,.35));Text(TEXT("Прототип Unreal: клавиатурное управление. Рабочая Raylib-версия сохранена."),X,H-40,Scale*.8f,FLinearColor(.6,.7,.8));}
}
