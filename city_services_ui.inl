// Included after shared drawing helpers and gameplay definitions in main.cpp.
// This screen has independent controls and never consumes gameplay clicks.
[[maybe_unused]] static void DrawCityServicesPanel() {
    const int W=GetScreenWidth(), H=GetScreenHeight();
    const float z=Cl(std::min(W/1280.f,H/720.f),.50f,1.25f);
    const float m=20.f*z, x=m, y=m, w=W-2*m, h=H-2*m;
    const Color light=C(227,240,247), secondary=C(143,171,189), card=C(29,48,66,249),
        gold=C(255,201,101), green=C(122,232,168), red=C(255,126,104),
        action=C(37,103,112), muted=C(72,81,91);
    const bool authorized=g_mayor&&pl.wanted==0;
    DrawRectangle(0,0,W,H,C(7,15,27,249));
    DrawRectangleRounded({x,y,w,h},.045f,8,C(16,29,44));
    Txt("ЛИПЕЦК / ЖКХ И ГОРОДСКИЕ СЛУЖБЫ",x+18*z,y+13*z,27*z,light,false);
    Txt("Управление коммунальными услугами, экстренными службами и обращениями жителей",x+20*z,y+48*z,15*z,secondary,false);
    if(Btn(x+w-208*z,y+15*z,190*z,40*z,"Назад в мэрию",18*z,C(45,76,98))) {
        g_servicesPanel=false; g_servicesNotice.clear();
    }
    char b[160];
    const float my=y+77*z,mh=64*z,mw=(w-62*z)/3.f;
    auto metric=[&](int i,const char* caption,const char* value,Color color) {
        const float mx=x+18*z+i*(mw+13*z);
        DrawRectangleRounded({mx,my,mw,mh},.15f,5,card);
        Txt(caption,mx+12*z,my+7*z,15*z,secondary,false);
        Txt(Ell(value,mw-24*z,25*z).c_str(),mx+12*z,my+27*z,25*z,color,false);
    };
    snprintf(b,sizeof(b),"%.0f ₽",g_cityGov.treasury);metric(0,"ДОСТУПНЫЙ БЮДЖЕТ",b,green);
    snprintf(b,sizeof(b),"%.0f%% • %d сбоя",g_cityServices.averageAvailability(),g_cityServices.outages());metric(1,"ДОСТУПНОСТЬ ЖКХ",b,g_cityServices.outages()?gold:green);
    snprintf(b,sizeof(b),"%.0f%% • %.0f/100",g_cityGov.approval,g_cityServices.complaints);metric(2,"РЕЙТИНГ / ОБРАЩЕНИЯ",b,g_cityServices.complaints>40?gold:light);
    const float top=my+mh+14*z, bottom=y+h-55*z, bodyH=bottom-top,
        lx=x+18*z, lw=w*.52f-22*z, rx=lx+lw+14*z, rw=x+w-18*z-rx;
    DrawRectangleRounded({lx,top,lw,bodyH},.06f,6,card);
    Txt("КОММУНАЛЬНАЯ ИНФРАСТРУКТУРА",lx+15*z,top+10*z,20*z,light,false);
    snprintf(b,sizeof(b),"Расход ЖКХ и экстренных служб: %.1f ₽/с",g_cityServices.runningCost());
    Txt(Ell(b,lw-28*z,14*z).c_str(),lx+15*z,top+34*z,14*z,secondary,false);
    static const char* utilityNames[]={"Электроснабжение","Водоснабжение","Теплоснабжение","Вывоз отходов"};
    static const char* teamNames[]={"Скорая помощь","Пожарная охрана","МЧС / спасатели"};
    static const char* funding[]={"Мало","Норма","Больше"};
    auto approved=[&]() {
        if(authorized)return true;
        g_servicesNotice="Сначала вступите в должность мэра.";
        return false;
    };
    auto button=[&](float bx,float by,float bw,float bh,const std::string& label,Color bg) {
        return Btn(bx,by,bw,bh,Ell(label,bw-8*z,14*z).c_str(),14*z,bg);
    };
    const float ry0=top+54*z, rh=(bottom-ry0-8*z)/4.f;
    for(int i=0;i<city::CityServices::utilityCount;++i) {
        auto& u=g_cityServices.utilities[i];
        float ry=ry0+i*rh;
        if(i>0)DrawLineEx({lx+14*z,ry-3*z},{lx+lw-14*z,ry-3*z},1.f,C(54,73,91));
        Txt(utilityNames[i],lx+15*z,ry+1*z,18*z,light,false);
        snprintf(b,sizeof(b),"%.0f%% · сеть %d/3",g_cityServices.availability(i),u.upgrade);
        TxtR(b,lx+lw-15*z,ry+2*z,15*z,u.outage>0?red:green,false);
        float barY=ry+25*z, barW=lw-30*z;
        DrawRectangleRounded({lx+15*z,barY,barW,7*z},1.f,4,C(65,84,102));
        DrawRectangleRounded({lx+15*z,barY,barW*Cl(g_cityServices.availability(i)/100.f,0.f,1.f),7*z},1.f,4,u.outage>0?red:green);
        if(u.outage>0)snprintf(b,sizeof(b),"Сбой: восстановление %.0f с · всего сбоев %d",u.outage,u.incidents);
        else snprintf(b,sizeof(b),"В работе · всего сбоев %d",u.incidents);
        Txt(Ell(b,lw-28*z,13*z).c_str(),lx+15*z,ry+36*z,13*z,u.outage>0?gold:secondary,false);
        float buttonY=ry+rh-35*z,bw=(lw-38*z)/3.f;
        snprintf(b,sizeof(b),"Бюджет: %s",funding[u.funding]);
        if(button(lx+15*z,buttonY,bw,28*z,b,authorized?action:muted)&&approved()) {
            g_cityServices.setUtilityFunding(i,(u.funding+1)%3);g_servicesNotice="Бюджет коммунальной службы изменён.";
        }
        snprintf(b,sizeof(b),"Ремонт %d ₽",city::CityServices::repairCost(i));
        if(button(lx+15*z+bw+4*z,buttonY,bw,28*z,b,authorized&&u.outage>0?C(145,84,52):muted)&&approved()) {
            g_servicesNotice=g_cityServices.repair(i,g_cityGov)?"Аварийное восстановление завершено.":"Ремонт не требуется или не хватает бюджета.";
        }
        if(u.upgrade>=3)snprintf(b,sizeof(b),"Сеть обновлена");
        else snprintf(b,sizeof(b),"Обновить %d ₽",city::CityServices::upgradeCost(u.upgrade));
        if(button(lx+15*z+2*(bw+4*z),buttonY,bw,28*z,b,authorized&&u.upgrade<3?action:muted)&&approved()) {
            g_servicesNotice=g_cityServices.upgradeUtility(i,g_cityGov)?"Инфраструктура модернизирована.":"Достигнут лимит модернизации или не хватает бюджета.";
        }
    }
    // Existing dispatch/gameplay engine uses this real service capacity.
    const float teamH=std::min(bodyH*.43f,196*z);
    DrawRectangleRounded({rx,top,rw,teamH},.06f,6,card);
    Txt("ЭКСТРЕННЫЕ СЛУЖБЫ",rx+14*z,top+10*z,20*z,light,false);
    const float tr0=top+40*z, trh=(top+teamH-tr0-6*z)/3.f;
    for(int i=0;i<city::CityServices::emergencyCount;++i) {
        auto& t=g_cityServices.teams[i];
        float ty=tr0+i*trh,bw=rw*.35f;
        const int cap=g_cityServices.capacity(i,g_cityGov), active=CountService(i+6);
        Txt(teamNames[i],rx+14*z,ty+1*z,17*z,light,false);
        snprintf(b,sizeof(b),"Свободно %d/%d · вызовов %d · выполнено %d",std::max(0,cap-active),cap,t.calls,t.completed);
        Txt(Ell(b,rw-bw-34*z,12*z).c_str(),rx+14*z,ty+22*z,12*z,secondary,false);
        if(button(rx+rw-bw-14*z,ty+4*z,bw,std::min(32*z,trh-5*z),funding[t.funding],authorized?action:muted)&&approved()) {
            g_cityServices.setTeamFunding(i,(t.funding+1)%3);g_servicesNotice="Изменена доступная мощность экстренной службы.";
        }
    }
    const float cy=top+teamH+12*z,ch=bottom-cy;
    DrawRectangleRounded({rx,cy,rw,ch},.06f,6,card);
    Txt("ОБРАЩЕНИЯ ЖИТЕЛЕЙ / МИТИНГИ",rx+14*z,cy+10*z,20*z,light,false);
    snprintf(b,sizeof(b),"Недовольство %.0f/100 · жалобы %d · событий %d",g_cityServices.pressure,g_cityServices.civicClaims,g_cityServices.demonstrations);
    Txt(Ell(b,rw-28*z,14*z).c_str(),rx+14*z,cy+35*z,14*z,g_cityServices.pressure>48?gold:secondary,false);
    if(g_cityServices.protestActive)
        snprintf(b,sizeof(b),"Мирное собрание · оценка участников %d · %d с",g_cityServices.participants,(int)g_cityServices.protestTimer);
    else snprintf(b,sizeof(b),"Активных акций нет · обращения отслеживаются");
    Txt(Ell(b,rw-28*z,17*z).c_str(),rx+14*z,cy+57*z,17*z,g_cityServices.protestActive?gold:green,false);
    const float ar0=cy+84*z, arh=(ch-84*z-10*z)/3.f;
    auto decision=[&](int row, city::CivicDecision d,const char* label,Color color,const char* result) {
        const bool available=authorized&&g_cityServices.protestActive;
        float ay=ar0+row*arh;
        if(button(rx+14*z,ay,rw-28*z,std::max(20*z,arh-5*z),label,available?color:muted)&&approved()) {
            if(g_cityServices.choose(d,g_cityGov)) { ConcludeMunicipalRally();g_servicesNotice=result; }
            else g_servicesNotice="Нет активной акции или не хватает бюджета.";
        }
    };
    decision(0,city::CivicDecision::Dialogue,"Диалог · 900 ₽ · рейтинг +6",C(28,123,111),"Диалог завершил акцию; обращения уменьшились.");
    decision(1,city::CivicDecision::Renewal,"Вложить в ЖКХ · 5200 ₽ · рейтинг +9",C(39,112,117),"Слабейшая коммунальная сеть получила финансирование.");
    decision(2,city::CivicDecision::EndEvent,"Жёсткое решение · 2600 ₽ · рейтинг −18",C(146,76,64),"Акция завершена административно; жалобы и недовольство выросли.");
    std::string footer=g_servicesNotice.empty()?
        (authorized?"Финансирование влияет на бюджет, состояние сети и вызовы служб в игровом мире.":"В должности мэра доступны все решения."):
        g_servicesNotice;
    Txt(Ell(footer,w-36*z,15*z).c_str(),x+18*z,bottom+15*z,15*z,authorized?secondary:gold,false);
}
