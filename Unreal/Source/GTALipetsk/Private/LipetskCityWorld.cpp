#include "LipetskCityWorld.h"
#include "LipetskVehicle.h"
#include "CityLayout.generated.inl"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/SkyAtmosphere.h"
#include "Engine/ExponentialHeightFog.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "city_economy.hpp"
#include "city_roadworks.hpp"
#include "city_services.hpp"
#include <iterator>
#include <cfloat>
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace layout=lipetsk_layout;
namespace {
FVector ToUE(double X,double Y,double Z=0) {return FVector(X,Y,Z)*100.0;}
FVector2D Metres(const FVector& V){return FVector2D(V.X,V.Y)*.01;}
FVector2D Point(int I){return {layout::Points[I].x,layout::Points[I].y};}
float SegDist(FVector2D P,FVector2D A,FVector2D B) {
    const FVector2D V=B-A;double D=V.SizeSquared();double T=D>0?FMath::Clamp(FVector2D::DotProduct(P-A,V)/D,0.0,1.0):0.;return (P-A-V*T).Size();
}
const TCHAR* Level(int L){return L==0?TEXT("мало"):L==1?TEXT("норма"):TEXT("больше");}
}
struct FLipetskSimulation {
    city::Municipal Gov;
    city::CityServices Services;
    city::Roadworks Works;
    bool Mayor=false;
    int Cash=4500, SelectedRepair=0, SelectedUtility=0, SelectedTeam=0;
    FString Message=TEXT("Добро пожаловать в Липецк. L — мэрия, F — автомобиль.");
    float MessageTime=8.f;
    float SalaryTimer=0.f;
    FLipetskSimulation(){Works.reset(std::size(layout::Roads));}
    city::Graph Graph(int Omit=-1) const {
        city::Graph G(std::size(layout::Points));
        for(int I=0;I<(int)std::size(layout::Roads);++I){
            if(I==Omit||Works.closed(I))continue; const auto& R=layout::Roads[I];G[R.a].push_back({R.b,R.length});G[R.b].push_back({R.a,R.length});
        }return G;
    }
};
ALipetskCityWorld::ALipetskCityWorld(){
    PrimaryActorTick.bCanEverTick=true;
    Root=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));SetRootComponent(Root);
    Sim=MakeUnique<FLipetskSimulation>();
}
ALipetskCityWorld::~ALipetskCityWorld()=default;
FVector ALipetskCityWorld::SpawnPosition(){return ToUE(layout::SpawnX,layout::SpawnY,1.1);}
UInstancedStaticMeshComponent* ALipetskCityWorld::Batch(const FString& Name,UStaticMesh* Mesh,FLinearColor Color,bool Solid){
    if(auto** Found=Batches.Find(Name))return *Found;
    if(!Mesh)return nullptr;
    auto* C=NewObject<UInstancedStaticMeshComponent>(this,*Name);
    C->SetupAttachment(Root);C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(Mesh);
    C->SetCollisionEnabled(Solid?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    if(Solid)C->SetCollisionProfileName(TEXT("BlockAll"));
    C->SetCastShadow(FParse::Param(FCommandLine::Get(),TEXT("HighVisuals")) && Solid); // low-end defaults avoid thousands of shadows
    if(auto* Base=Mesh->GetMaterial(0))if(auto* M=UMaterialInstanceDynamic::Create(Base,C)){
        M->SetVectorParameterValue(TEXT("Color"),Color);M->SetVectorParameterValue(TEXT("BaseColor"),Color);C->SetMaterial(0,M);
    }
    AddInstanceComponent(C);C->RegisterComponent();Batches.Add(Name,C);return C;
}
void ALipetskCityWorld::Box(UInstancedStaticMeshComponent* C,FVector P,FVector S,double Yaw){
    if(C) C->AddInstance(FTransform(FRotator(0,Yaw,0),P*100.0,S));
}
void ALipetskCityWorld::BeginPlay(){
    Super::BeginPlay();BuildCity();
}
void ALipetskCityWorld::BuildCity(){
    Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    const bool High=FParse::Param(FCommandLine::Get(),TEXT("HighVisuals"));
    if(!Cube){Report(TEXT("Не удалось загрузить базовую геометрию UE."));return;}
    auto* Ground=Batch(TEXT("Ground"),Cube,FLinearColor(.16,.24,.13),true);
    Box(Ground,{0,0,-.65},{1100,830,1});
    // Invisible engine collision remains in the ground, roofs and building batches.
    auto* Asphalt=Batch(TEXT("Asphalt"),Cube,FLinearColor(.095,.09,.08),false);
    auto* Walk=Batch(TEXT("Pavement"),Cube,FLinearColor(.43,.39,.33),false);
    auto* Paint=Batch(TEXT("LaneMarkings"),Cube,FLinearColor(.76,.72,.56),false);
    auto* Glass=Batch(TEXT("Glass"),Cube,FLinearColor(.025,.055,.07),false);
    auto* Roof=Batch(TEXT("Roof"),Cube,FLinearColor(.12,.115,.10),false);
    auto* Metal=Batch(TEXT("Metal"),Cube,FLinearColor(.16,.17,.18),false);
    auto* Light=Batch(TEXT("Lights"),Cube,FLinearColor(.92,.78,.45),false);
    for(const auto& R:layout::Roads){
        FVector2D A=Point(R.a),B=Point(R.b),M=(A+B)*.5,D=(B-A).GetSafeNormal();FVector2D N(-D.Y,D.X);
        double Yaw=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
        Box(Asphalt,{M.X,M.Y,-.015},{R.length+0.5,R.halfWidth*2,.24},Yaw);
        for(int Side:{-1,1}){
            auto Q=M+N*(R.halfWidth+1.05)*Side;Box(Walk,{Q.X,Q.Y,.08},{R.length,2.1,.20},Yaw);
        }
        if(R.cls<3){
            for(float S=5;S<R.length-5;S+=9){auto Q=A+D*S;Box(Paint,{Q.X,Q.Y,.111},{3,.13,.025},Yaw);}
            if(R.length>42)for(float S=16;S<R.length-10;S+=42){auto Q=A+D*S+N*(R.halfWidth+1.1);Box(Metal,{Q.X,Q.Y,3.8},{.18,.18,7.6});Box(Light,{Q.X,Q.Y,7.6},{.9,.35,.18},Yaw);}
        }
    }
    for(const auto& B:layout::Buildings){
        // Palette batching uses the actual generated layout and avoids an actor per building.
        auto Key=FString::Printf(TEXT("Building_%d_%d_%d"),B.r/25,B.g/25,B.b/25);
        auto* Walls=Batch(Key,Cube,FLinearColor::FromSRGBColor(FColor(B.r,B.g,B.b)),true);
        const double Yaw=-FMath::RadiansToDegrees(B.yaw);
        Box(Walls,{B.x,B.y,B.h*.5},{B.w,B.d,B.h},Yaw);
        Box(Roof,{B.x,B.y,B.h+.20},{B.w+.30,B.d+.30,.4},Yaw);
        auto Local=[&](double X,double Y,double Z){return FVector(B.x+X*FMath::Cos(B.yaw)+Y*FMath::Sin(B.yaw),B.y-X*FMath::Sin(B.yaw)+Y*FMath::Cos(B.yaw),Z);};
        // Sparse near-scale facade details, grouped into one instanced mesh.
        for(double Z=2.2;Z<B.h-1.;Z+=(High?3.4:6.8)){
            for(double X=-B.w*.5+2.;X<B.w*.5-1.0;X+=(High?3.5:7.0))for(int Sign:{-1,1})Box(Glass,Local(X,Sign*(B.d*.5+.02),Z),{1.35,.055,1.7},Yaw);
            for(double Y=-B.d*.5+2.;Y<B.d*.5-1.;Y+=(High?3.5:7.0))for(int Sign:{-1,1})Box(Glass,Local(Sign*(B.w*.5+.02),Y,Z),{.055,1.35,1.7},Yaw);
        }
    }
    auto* Trunks=Batch(TEXT("Trunks"),Cylinder,FLinearColor(.18,.10,.045),false);
    auto* Foliage=Batch(TEXT("Foliage"),Sphere,FLinearColor(.07,.22,.05),false);
    int TreeIndex=0;for(const auto& T:layout::Trees){if(!High&&(TreeIndex++%3)!=0)continue;Box(Trunks,{T.x,T.y,T.h*.28},{.36,.36,T.h*.56});Box(Foliage,{T.x,T.y,T.h*.75},{T.h*.57,T.h*.57,T.h*.65});}
    auto* Canopy=Batch(TEXT("Canopies"),Cube,FLinearColor(.58,.65,.63),false);
    auto* Pillars=Batch(TEXT("FuelPumps"),Cube,FLinearColor(.0,.32,.28),true);
    for(const auto& S:layout::Stations){double Yaw=-FMath::RadiansToDegrees(S.yaw);Box(Canopy,{S.x,S.y,4.6},{19,16,.55},Yaw);
        for(int X:{-1,1})for(int Y:{-1,1})Box(Pillars,{S.x+X*8.6*FMath::Cos(S.yaw)+Y*6.6*FMath::Sin(S.yaw),S.y-X*8.6*FMath::Sin(S.yaw)+Y*6.6*FMath::Cos(S.yaw),2.1},{.38,.38,4.2},Yaw);
        for(int X:{-1,0,1})Box(Pillars,{S.x+X*6.*FMath::Cos(S.yaw),S.y-X*6.*FMath::Sin(S.yaw),1},{.92,1.28,2},Yaw);}
    Closures=Batch(TEXT("Roadworks"),Cube,FLinearColor(.80,.20,.02),false);
    Finished=Batch(TEXT("RepairedRoad"),Cube,FLinearColor(.055,.055,.05),false);RefreshWorks();
    Box(Metal,{layout::MonumentX,layout::MonumentY,4.5},{2.5,2.5,9});
    if(auto* Sun=GetWorld()->SpawnActor<ADirectionalLight>()){
        Sun->SetActorRotation(FRotator(-32,-115,0));auto* L=Sun->GetLightComponent();L->SetMobility(EComponentMobility::Movable);L->SetIntensity(5.f);L->SetLightColor(FLinearColor::FromSRGBColor(FColor(255,218,162)));L->SetCastShadows(High);
    }
    GetWorld()->SpawnActor<ASkyAtmosphere>();
    if(auto* Sky=GetWorld()->SpawnActor<ASkyLight>()){auto* L=Sky->GetLightComponent();L->SetMobility(EComponentMobility::Movable);L->SetIntensity(1.0f);L->RecaptureSky();}
    GetWorld()->SpawnActor<AExponentialHeightFog>();
    // Parked vehicles use the same road network. A small population suits the low configuration.
    int Count=0;for(int I=0;I<(int)std::size(layout::Roads)&&Count<(High?18:8);++I){auto& R=layout::Roads[I];if(R.cls!=2||R.length<30)continue;
        auto A=Point(R.a),B=Point(R.b),D=(B-A).GetSafeNormal(),N=FVector2D(-D.Y,D.X),P=A+D*(R.length*.46)+N*(R.halfWidth-1.2);
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(auto* V=GetWorld()->SpawnActor<ALipetskVehicle>(ALipetskVehicle::StaticClass(),ToUE(P.X,P.Y,1.0),FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X)),0),Params)){Vehicles.Add(V);++Count;}
    }
}
void ALipetskCityWorld::RefreshWorks(){
    if(Closures)Closures->ClearInstances();if(Finished)Finished->ClearInstances();
    for(int I=0;I<(int)std::size(layout::Roads);++I){const auto& R=layout::Roads[I];auto State=Sim->Works.sites[I].state;if(State==city::RepairState::Available)continue;
        auto A=Point(R.a),B=Point(R.b),D=(B-A).GetSafeNormal(),N=FVector2D(-D.Y,D.X),M=(A+B)*.5;double Y=FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));
        if(State==city::RepairState::Complete)Box(Finished,{M.X,M.Y,.14},{R.length-10,R.halfWidth*1.8,.035},Y);
        else for(double S:{8.0,double(R.length)-8.0})for(int Sign:{-1,1}){auto P=A+D*S+N*Sign*(R.halfWidth*.67);Box(Closures,{P.X,P.Y,.5},{.22,2.0,1.0},Y);}
    }
}
int ALipetskCityWorld::NearestPoint(const FVector& W) const {auto P=Metres(W);int K=0;double B=DBL_MAX;for(int I=0;I<(int)std::size(layout::Points);++I){double D=(P-Point(I)).SizeSquared();if(D<B){B=D;K=I;}}return K;}
int ALipetskCityWorld::NearestRoad(const FVector& W) const {auto P=Metres(W);int K=0;float Best=1e9;for(int I=0;I<(int)std::size(layout::Roads);++I){const auto& R=layout::Roads[I];float D=SegDist(P,Point(R.a),Point(R.b));if(D<Best){Best=D;K=I;}}return K;}
bool ALipetskCityWorld::CanClose(int I) const {if(I<0||I>=(int)std::size(layout::Roads)||I==layout::LotEdge||Sim->Works.closed(I))return false;auto& R=layout::Roads[I];if(R.length<45||layout::Points[R.a].border||layout::Points[R.b].border)return false;
    for(auto& S:layout::Stations)if(SegDist({S.x,S.y},Point(R.a),Point(R.b))<R.halfWidth+19)return false;return !city::shortestRoute(Sim->Graph(I),R.a,R.b).nodes.empty();}
bool ALipetskCityWorld::InClosedRoad(const FVector& W) const {auto P=Metres(W);for(int I=0;I<(int)std::size(layout::Roads);++I)if(Sim->Works.closed(I)){auto& R=layout::Roads[I];auto A=Point(R.a),B=Point(R.b),D=(B-A).GetSafeNormal();double U=FVector2D::DotProduct(P-A,D);if(U>8&&U<R.length-8&&SegDist(P,A,B)<R.halfWidth)return true;}return false;}
TArray<FVector> ALipetskCityWorld::Detour(const FVector& A,const FVector& B) const {TArray<FVector> Out;auto Route=city::shortestRoute(Sim->Graph(),NearestPoint(A),NearestPoint(B));for(auto N:Route.nodes){auto P=Point(N);Out.Add(ToUE(P.X,P.Y,.2));}return Out;}
void ALipetskCityWorld::Report(const FString& T){Sim->Message=T;Sim->MessageTime=5.f;}
FString ALipetskCityWorld::Notice()const{return Sim->MessageTime>0?Sim->Message:FString();}
bool ALipetskCityWorld::IsMayor()const{return Sim->Mayor;}
int ALipetskCityWorld::Cash()const{return Sim->Cash;}
FString ALipetskCityWorld::Summary()const{return FString::Printf(TEXT("ЛИПЕЦК | %d ₽ | бюджет %.0f ₽ | рейтинг %.0f%% | бензин %d ₽/л"),Sim->Cash,Sim->Gov.treasury,Sim->Gov.approval,Sim->Gov.unitPrice());}
void ALipetskCityWorld::Tick(float D){Super::Tick(D);D=FMath::Clamp(D,0.f,.1f);Sim->Gov.tick(D);auto Change=Sim->Services.tick(D,Sim->Gov);
    if(Change.newOutages)Report(TEXT("ЖКХ: зарегистрирован сбой."));if(Change.newProtest)Report(TEXT("В городе выросло недовольство."));
    for(int I=0;I<(int)std::size(layout::Roads);++I)Sim->Works.tick(I,layout::Roads[I].length,D);
    if(Sim->Mayor&&(Sim->SalaryTimer+=D)>=60){Sim->SalaryTimer=0;if(Sim->Gov.treasury>=450){Sim->Gov.treasury-=450;Sim->Cash+=450;}}
    Sim->MessageTime=FMath::Max(0.f,Sim->MessageTime-D);
}
bool ALipetskCityWorld::Refuel(ALipetskVehicle* V){if(!V||FMath::Abs(V->SpeedMps())>.5)return false;auto P=Metres(V->GetActorLocation());int K=-1;float Best=24;for(int I=0;I<3;++I){auto S=layout::Stations[I];float Dist=(P-FVector2D(S.x,S.y)).Size();if(Dist<Best){Best=Dist;K=I;}}if(K<0){Report(TEXT("Остановитесь около АЗС."));return false;}auto F=city::refuel(Sim->Gov,K,50.f,V->FuelLitres(),Sim->Cash);if(F.liters<=0)return false;V->AddFuel(F.liters);Sim->Cash-=F.cost;Report(FString::Printf(TEXT("Заправка %.1f л, %d ₽"),F.liters,F.cost));return true;}
TArray<FString> ALipetskCityWorld::PanelLines(int Page)const{TArray<FString> L;auto& G=Sim->Gov;auto& S=Sim->Services;L.Add(Summary());L.Add(TEXT("L — закрыть | Tab — раздел | 1–9 — действие | [ ] — выбор"));L.Add(Sim->Mayor?TEXT("ДОЛЖНОСТЬ: мэр"):TEXT("ДОЛЖНОСТЬ: 1 — стать мэром"));
    if(Page==0){L.Add(TEXT("МЭРИЯ / ЭКОНОМИКА"));L.Add(TEXT("1 — занять/покинуть должность"));L.Add(FString::Printf(TEXT("2 — налоги: %s    3 — городской транспорт: %s"),Level(G.taxes),Level(G.transit)));L.Add(FString::Printf(TEXT("4 — цена бензина: %d ₽/л    5 — поставки: %d/3"),G.unitPrice(),(int)G.supply+1));L.Add(FString::Printf(TEXT("6 — пополнить АЗС (6500 ₽), осталось %.0f л"),G.fuelTotal()));L.Add(TEXT("7 — благоустройство · 4000 ₽"));L.Add(TEXT("8 — бюджет служб   9 — содержание города"));}
    if(Page==1){const TCHAR* U[]={TEXT("Электроснабжение"),TEXT("Вода"),TEXT("Отопление"),TEXT("Отходы")};int I=Sim->SelectedUtility;L.Add(TEXT("ЖКХ / СЛУЖБЫ / ОБРАЩЕНИЯ"));L.Add(FString::Printf(TEXT("[ ] — %s | доступ %.0f%% | сеть %d/3"),U[I],S.availability(I),S.utilities[I].upgrade));L.Add(TEXT("2 — финансирование | 3 — восстановить | 4 — улучшить"));L.Add(FString::Printf(TEXT("5 — скорая: %d экип.  6 — пожарные: %d  7 — МЧС: %d"),S.capacity(0,G),S.capacity(1,G),S.capacity(2,G)));L.Add(FString::Printf(TEXT("Жалобы %.0f/100 | митинг %s | %d жителей"),S.complaints,S.protestActive?TEXT("активен"):TEXT("нет"),S.participants));L.Add(TEXT("1 — диалог, 8 — вложения в ЖКХ, 9 — административное завершение"));}
    if(Page==2){int I=Sim->SelectedRepair;auto& R=layout::Roads[I];const auto& W=Sim->Works.sites[I];L.Add(TEXT("ДОРОЖНЫЕ РАБОТЫ / ДПС"));L.Add(FString::Printf(TEXT("Участок %d (%.0f м) | стадия %d | готовность %.0f%%"),I+1,R.length,(int)W.state,W.progress*100));L.Add(FString::Printf(TEXT("[ ] — выбрать участок | 1 — ближайший | 2 — начать, %.0f ₽"),city::Roadworks::price(R.length)));L.Add(TEXT("3 — пауза | 4 — продолжить | 5 — открыть после приёмки | 6 — отменить"));L.Add(FString::Printf(TEXT("Закрыто: %d/3 | доступный объезд %s"),Sim->Works.closedCount(),CanClose(I)?TEXT("есть"):TEXT("проверьте участок")));}
    return L;}
void ALipetskCityWorld::MayorAction(int Page,int Key,const FVector& P){auto& G=Sim->Gov;auto& S=Sim->Services;
    if(Page==0&&Key==1){Sim->Mayor=!Sim->Mayor;Report(Sim->Mayor?TEXT("Вы стали мэром"):TEXT("Вы покинули мэрию"));return;}
    if(Page==1&&(Key==-1||Key==-2)){Sim->SelectedUtility=(Sim->SelectedUtility+(Key==-1?3:1))%4;return;}
    if(Page==2&&(Key==-1||Key==-2)){int N=(int)std::size(layout::Roads);Sim->SelectedRepair=(Sim->SelectedRepair+(Key==-1?N-1:1))%N;return;}
    if(Page==2&&Key==1){Sim->SelectedRepair=NearestRoad(P);return;}
    if(!Sim->Mayor){Report(TEXT("Сначала займите должность мэра."));return;}
    bool Ok=true;
    if(Page==0){switch(Key){case 2:G.taxes=(G.taxes+1)%3;break;case 3:G.transit=(G.transit+1)%3;break;case 4:G.priceLevel=(G.priceLevel+1)%3;break;case 5:G.setSupply((city::Supply)(((int)G.supply+1)%3));break;case 6:Ok=G.restock();break;case 7:Ok=G.investUpkeep();break;case 8:G.services=(G.services+1)%3;break;case 9:G.upkeep=(G.upkeep+1)%3;break;default:Ok=false;}}
    if(Page==1){int I=Sim->SelectedUtility;switch(Key){case 2:Ok=S.setUtilityFunding(I,(S.utilities[I].funding+1)%3);break;case 3:Ok=S.repair(I,G);break;case 4:Ok=S.upgradeUtility(I,G);break;case 5:case 6:case 7:Ok=S.setTeamFunding(Key-5,(S.teams[Key-5].funding+1)%3);break;case 1:Ok=S.choose(city::CivicDecision::Dialogue,G);break;case 8:Ok=S.choose(city::CivicDecision::Renewal,G);break;case 9:Ok=S.choose(city::CivicDecision::EndEvent,G);break;default:Ok=false;}}
    if(Page==2){int I=Sim->SelectedRepair;auto& W=Sim->Works;switch(Key){case 2:Ok=W.begin(I,layout::Roads[I].length,CanClose(I),G.treasury,G.approval);break;case 3:Ok=W.pause(I,G.approval);break;case 4:Ok=W.resume(I);break;case 5:Ok=W.release(I,G.approval);break;case 6:Ok=W.cancel(I,G.approval);break;default:Ok=false;}RefreshWorks();}
    Report(Ok?TEXT("Решение принято."):TEXT("Действие недоступно: проверьте бюджет и состояние."));
}
