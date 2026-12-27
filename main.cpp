// ============================================================================
//  GTA LIPETSK  -  3D игра с открытым миром на C++ / raylib (5.x)
//  Мир построен по скриншоту карты (район площади Победы), транспорт, пешеходы,
//  трафик, полиция, розыск, миникарта. Полноэкранный режим, меню и загрузка
//  используют ваши картинки из папки assets/.
// ============================================================================
#include "raylib.h"
#include "rlgl.h"
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <algorithm>
#include <initializer_list>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <limits>
#include "city_tools.hpp"
#include "city_audio.hpp"
#include "city_radio.hpp"
#include "city_economy.hpp"

#ifdef _WIN32
// Driver hints for switchable laptop graphics; the OS/driver can still override.
// Explicit exports work with MSVC and MinGW. No system settings are modified.
extern "C" {
__declspec(dllexport) unsigned long AmdPowerXpressRequestHighPerformance = 1UL;
__declspec(dllexport) unsigned long NvOptimusEnablement = 1UL;
}
#endif
#include "city_roadworks.hpp"
#include "city_services.hpp"

// ----------------------------------------------------------------------------
//  Математика
// ----------------------------------------------------------------------------
static inline float Cl(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float Lp(float a, float b, float t) { return a + (b - a) * t; }
static inline Vector2 operator+(Vector2 a, Vector2 b) { return Vector2{a.x + b.x, a.y + b.y}; }
static inline Vector2 operator-(Vector2 a, Vector2 b) { return Vector2{a.x - b.x, a.y - b.y}; }
static inline Vector2 operator*(Vector2 a, float s) { return Vector2{a.x * s, a.y * s}; }
static inline float Dot(Vector2 a, Vector2 b) { return a.x * b.x + a.y * b.y; }
static inline float Len(Vector2 a) { return sqrtf(a.x * a.x + a.y * a.y); }
static inline float Dist(Vector2 a, Vector2 b) { return Len(a - b); }
static inline Vector2 Norm(Vector2 a) { float l = Len(a); return l > 1e-6f ? Vector2{a.x / l, a.y / l} : Vector2{0.f, 1.f}; }
static inline Vector2 Fwd(float yaw) { return Vector2{sinf(yaw), cosf(yaw)}; }   // yaw=0 -> +Z
static inline Vector2 RightOf(Vector2 d) { return Vector2{-d.y, d.x}; }          // правая рука от направления d
static float WrapPi(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
static inline Color C(int r, int g, int b, int a = 255) { return Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a}; }
static Color Mix(Color a, Color b, float t) { return C((int)Lp(a.r, b.r, t), (int)Lp(a.g, b.g, t), (int)Lp(a.b, b.b, t), 255); }

static unsigned g_rng = 20261115u;
static float Rf() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (g_rng & 0xFFFFFF) / 16777216.0f; }
static float Rr(float a, float b) { return a + (b - a) * Rf(); }
static int Ri(int n) { return n <= 0 ? 0 : (int)(Rf() * n) % n; }

// ----------------------------------------------------------------------------
//  Масштаб карты: 1 пиксель скриншота = 2 метра
// ----------------------------------------------------------------------------
static const float MPP = 2.0f, MAPW = 549.f, MAPH = 412.f, MAPCX = 274.5f, MAPCY = 206.f;
static const float BX = 545.f, BZ = 408.f;  // границы игровой зоны (м)
static Vector2 M2W(float px, float py) { return Vector2{(px - MAPCX) * MPP, (py - MAPCY) * MPP}; }
static Vector2 W2M(Vector2 w) { return Vector2{w.x / MPP + MAPCX, w.y / MPP + MAPCY}; }

// ----------------------------------------------------------------------------
//  Данные мира
// ----------------------------------------------------------------------------
struct Link { int n; float hw; int cls; int e; };
struct Node { Vector2 p; std::vector<Link> adj; float maxhw = 0; bool border = false; };
struct Edge { int a, b; float hw; int cls; float len; Vector2 d; };
struct Building { Vector2 c; float w, d, h, yaw, cs, sn, r; Color col; int kind; };
struct Tree { Vector2 p; float h; int kind; };
struct Dash { Vector2 p; float yaw; int cls; float len; };
struct Pole { Vector2 p; float yaw; };
struct Poi { const char* name; float px, py; };

static std::vector<Node> nodes;
static std::vector<Edge> edges;
static Vector2 g_lotPos{0, 0}; static int g_lotEdge = -1;   // штрафстоянка (подъезд и точка эвакуатора)
static std::vector<int> g_edgeCnt;   // сколько мероприятий перекрыли участок дороги
static city::Roadworks g_roadworks;
static bool g_roadworksPanel=false;
static int g_roadworkSelected=-1;
static bool RoadRepairBlocked(int e) {return g_roadworks.closed(e);}
static bool EdgeBlocked(int e) { return RoadRepairBlocked(e)||(e >= 0 && e < (int)g_edgeCnt.size() && g_edgeCnt[e] > 0); }
static bool InLot(Vector2 p, float m) { Vector2 c{(508.f - 274.5f) * 2.f, (330.f - 206.f) * 2.f}; return fabsf(p.x - c.x) < 35.f + m && fabsf(p.y - c.y) < 22.f + m; }
static std::vector<Building> blds;
static std::vector<Tree> trees;
static std::vector<Dash> dashes;
static std::vector<Pole> poles;
struct StationPlace {Vector2 p{0,0}; float yaw=0; bool valid=false;};
static std::array<StationPlace,city::Municipal::stationCount> g_stations;
static city::Municipal g_cityGov;
static city::CityServices g_cityServices;
static bool g_servicesPanel=false;
static int g_municipalRally=-1, g_municipalRallyGeneration=0;
static std::string g_servicesNotice;
static bool g_mayor=false, g_mayorPanel=false;
static float g_transitTimer=0.f;
static const char* STATION_NAMES[]={"АЗС 01 • Южная","АЗС 02 • Центральная","АЗС 03 • Восточная"};
static const char* SUPPLY_NAMES[]={"Обычные поставки","Ограниченные поставки","Дефицит"};
static const char* LEVELS[]={"Экономный","Стандарт","Повышенный"};
static bool StationReserve(Vector2 p,float margin) {
    for(const auto& f:g_stations) if(f.valid&&Dist(f.p,p)<19.f+margin)return true;
    return false;
}
static int NearestFuelStation(Vector2 p) {
    int best=-1;float distance=1e9f;
    for(int i=0;i<city::Municipal::stationCount;++i)if(g_stations[i].valid){
        float d=Dist(g_stations[i].p,p);if(d<distance){distance=d;best=i;}
    }
    return best;
}

static Vector2 MON;                         // центр монумента «Великой Победе»
static const float MON_R = 7.5f;            // радиус столкновения монумента
static Vector2 W0;                          // малое кольцо (ул. Неделина / 8 Марта)

static const Poi POIS[] = {
    {"Великой Победе", 250, 200}, {"ТЦ «Европа»", 360, 128}, {"Преображенский храм", 112, 150},
    {"Гимназия №1", 340, 24}, {"Школа №72", 80, 322}, {"Банкрот центр", 205, 288},
    {"Мир табака", 270, 335}, {"Ситилаб", 365, 297}, {"Braubauer", 470, 184},
    {"Маяк", 148, 200}, {"Дуть", 215, 207}, {"Мы из 90х", 258, 178}, {"Штрафстоянка", 508, 330}};
static const int NPOIS = (int)(sizeof(POIS) / sizeof(POIS[0]));

static float ClsHW(int cls) { return cls == 1 ? 9.0f : (cls == 2 ? 6.5f : 4.5f); }

static int GetNode(float px, float py) {
    Vector2 w = M2W(px, py);
    for (size_t i = 0; i < nodes.size(); i++)
        if (fabsf(nodes[i].p.x - w.x) < 0.5f && fabsf(nodes[i].p.y - w.y) < 0.5f) return (int)i;
    Node n; n.p = w; n.border = (fabsf(w.x) > BX || fabsf(w.y) > BZ);
    nodes.push_back(n);
    return (int)nodes.size() - 1;
}
static void AddEdge(int a, int b, int cls) {
    for (auto& l : nodes[a].adj) if (l.n == b) return;
    float hw = ClsHW(cls);
    Edge e; e.a = a; e.b = b; e.hw = hw; e.cls = cls;
    e.len = Dist(nodes[a].p, nodes[b].p); e.d = Norm(nodes[b].p - nodes[a].p);
    edges.push_back(e);
    nodes[a].adj.push_back(Link{b, hw, cls, (int)edges.size() - 1});
    nodes[b].adj.push_back(Link{a, hw, cls, (int)edges.size() - 1});
    nodes[a].maxhw = std::max(nodes[a].maxhw, hw);
    nodes[b].maxhw = std::max(nodes[b].maxhw, hw);
}
static void AddRoad(int cls, std::initializer_list<Vector2> pts) {  // точки в пикселях карты
    int prev = -1;
    for (const Vector2& q : pts) {
        int id = GetNode(q.x, q.y);
        if (prev >= 0 && prev != id) AddEdge(prev, id, cls);
        prev = id;
    }
}
static Vector2 RP(int i) { float a = (float)i * PI / 4.f; return Vector2{250.f + 12.f * sinf(a), 207.f - 12.f * cosf(a)}; }

static void BuildRoads() {
    MON = M2W(250, 207);
    W0 = M2W(155, 138);
    // проспект Победы и ул. Московская (главные, 1)
    AddRoad(1, {{240, 0}, {240, 108}, {246, 165}, RP(0)});
    AddRoad(1, {RP(4), {249, 252}, {200, 300}, {160, 362}, {122, 412}});
    AddRoad(1, {{249, 252}, {330, 289}, {400, 328}, {470, 368}, {549, 410}});
    // кольцо вокруг монумента
    AddRoad(2, {RP(0), RP(1), RP(2), RP(3), RP(4), RP(5), RP(6), RP(7), RP(0)});
    // Советская, Первомайская, 8 Марта, Горького, Неделина (улицы, 2)
    AddRoad(2, {RP(1), {330, 196}, {400, 193}, {467, 190}, {549, 183}});
    AddRoad(2, {RP(3), {275, 230}, {330, 232}, {400, 232}, {470, 231}, {549, 224}});
    AddRoad(2, {{155, 138}, {200, 122}, {240, 108}, {330, 107}, {400, 102}, {462, 100}, {549, 95}});
    AddRoad(2, {{453, 0}, {462, 100}, {467, 190}, {470, 231}, {472, 330}, {470, 368}, {478, 412}});
    AddRoad(2, {{50, 0}, {90, 60}, {140, 115}, {155, 138}});
    AddRoad(2, {RP(7), {200, 165}, {155, 138}});
    // проезды (3)
    AddRoad(3, {{330, 107}, {330, 196}, {330, 232}, {330, 289}});
    AddRoad(3, {{400, 102}, {400, 193}, {400, 232}, {400, 328}});
    AddRoad(3, {RP(6), {200, 222}, {130, 250}, {60, 300}, {0, 365}});
    AddRoad(3, {{200, 222}, {200, 300}});
    AddRoad(3, {{0, 180}, {60, 215}, {130, 250}});
    AddRoad(3, {{472, 330}, {500, 330}});      // подъезд к штрафстоянке
    g_lotEdge = (int)edges.size() - 1; g_lotPos = M2W(500, 330);

    // разметка и фонари
    for (const Edge& e : edges) {
        if (e.cls > 2 || e.len < 25.f) continue;
        Vector2 a = nodes[e.a].p, b = nodes[e.b].p;
        float yaw = atan2f(e.d.x, e.d.y);
        if (e.cls == 1) {
            dashes.push_back(Dash{(a + b) * 0.5f, yaw, 1, e.len});  // сплошная двойная
        } else {
            for (float s = 7.f; s < e.len - 7.f; s += 8.f) dashes.push_back(Dash{a + e.d * s, yaw, 2, 3.f});
        }
        int side = 1;
        for (float s = 14.f; s < e.len - 14.f; s += 42.f) {
            Vector2 pp = a + e.d * s + RightOf(e.d) * ((e.hw + 1.4f) * (float)side);
            poles.push_back(Pole{pp, atan2f(-RightOf(e.d).x * side, -RightOf(e.d).y * side)});
            side = -side;
        }
    }
}

// ---- геометрия поиска -------------------------------------------------------
static float DistSeg(Vector2 p, Vector2 a, Vector2 b, float* tOut) {
    Vector2 ab = b - a; float l2 = Dot(ab, ab);
    float t = l2 > 0 ? Dot(p - a, ab) / l2 : 0.f; t = Cl(t, 0.f, 1.f);
    if (tOut) *tOut = t;
    return Dist(p, a + ab * t);
}
static float RoadMargin(Vector2 p, int* eOut) {   // расстояние до края ближайшей дороги
    float best = 1e9f; int be = -1;
    for (size_t i = 0; i < edges.size(); i++) {
        float d = DistSeg(p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr) - edges[i].hw;
        if (d < best) { best = d; be = (int)i; }
    }
    if (eOut) *eOut = be;
    return best;
}
static int NearestNode(Vector2 p) {
    int bi = 0; float bd = 1e9f;
    for (size_t i = 0; i < nodes.size(); i++) { float d = Dist(p, nodes[i].p); if (d < bd) { bd = d; bi = (int)i; } }
    return bi;
}
static float LinkHW(int a, int b) { for (auto& l : nodes[a].adj) if (l.n == b) return l.hw; return 4.5f; }

// ---- здания -----------------------------------------------------------------
static Vector2 L2W(const Building& b, float lx, float lz) {
    return Vector2{b.c.x + lx * b.cs + lz * b.sn, b.c.y - lx * b.sn + lz * b.cs};
}
static bool PointInOBB(Vector2 p, const Building& b, float margin) {
    float dx = p.x - b.c.x, dz = p.y - b.c.y;
    float lx = dx * b.cs - dz * b.sn, lz = dx * b.sn + dz * b.cs;
    return fabsf(lx) <= b.w * 0.5f + margin && fabsf(lz) <= b.d * 0.5f + margin;
}
// круг против OBB, выталкивает p; возвращает true при контакте
static bool CircleOBB(Vector2& p, float r, const Building& b) {
    float dx = p.x - b.c.x, dz = p.y - b.c.y;
    if (fabsf(dx) > b.r + r || fabsf(dz) > b.r + r) return false;
    float lx = dx * b.cs - dz * b.sn, lz = dx * b.sn + dz * b.cs;
    float hx = b.w * 0.5f, hz = b.d * 0.5f;
    float cx = Cl(lx, -hx, hx), cz = Cl(lz, -hz, hz);
    float ex = lx - cx, ez = lz - cz, d2 = ex * ex + ez * ez;
    if (d2 >= r * r) return false;
    float nlx, nlz, pen;
    if (d2 > 1e-8f) { float d = sqrtf(d2); nlx = ex / d; nlz = ez / d; pen = r - d; }
    else {
        float px = hx - fabsf(lx), pz = hz - fabsf(lz);
        if (px < pz) { nlx = lx > 0 ? 1.f : -1.f; nlz = 0; pen = px + r; }
        else { nlx = 0; nlz = lz > 0 ? 1.f : -1.f; pen = pz + r; }
    }
    p.x += (nlx * b.cs + nlz * b.sn) * pen;
    p.y += (-nlx * b.sn + nlz * b.cs) * pen;
    return true;
}
static bool CircleCircle(Vector2& p, float r, Vector2 c, float cr) {
    Vector2 d = p - c; float l = Len(d), m = r + cr;
    if (l >= m) return false;
    Vector2 n = l > 1e-5f ? d * (1.f / l) : Vector2{1.f, 0.f};
    p = p + n * (m - l);
    return true;
}
static void AddBuilding(float cx, float cz, float w, float d, float h, float yaw, Color col, int kind) {
    Building b; b.c = Vector2{cx, cz}; b.w = w; b.d = d; b.h = h; b.yaw = yaw;
    b.cs = cosf(yaw); b.sn = sinf(yaw); b.r = 0.5f * sqrtf(w * w + d * d); b.col = col; b.kind = kind;
    blds.push_back(b);
}
static bool BuildingFree(const Building& nb, float margin) {
    for (const Building& b : blds) {
        if (Dist(b.c, nb.c) > b.r + nb.r + margin) continue;
        for (int i = -2; i <= 2; i++) for (int j = -2; j <= 2; j++) {
            if (PointInOBB(L2W(nb, i * 0.5f * nb.w * 0.5f * 2.f * 0.5f, j * 0.25f * nb.d), b, margin)) return false;
            if (PointInOBB(L2W(b, i * 0.25f * b.w, j * 0.25f * b.d), nb, margin)) return false;
        }
    }
    return true;
}
static bool PointInAnyBuilding(Vector2 p, float margin) {
    for (const Building& b : blds) { if (Dist(p, b.c) > b.r + margin) continue; if (PointInOBB(p, b, margin)) return true; }
    return false;
}
static bool InPark(Vector2 p, float m) {   // парк возле ул. Неделина (зелёная зона на карте)
    Vector2 a = M2W(55, 35), b = M2W(232, 128);
    return p.x > a.x - m && p.x < b.x + m && p.y > a.y - m && p.y < b.y + m;
}

static void BuildFuelStations() {
    // All stations are fictional game locations chosen procedurally on game roads.
    const std::array<Vector2,3> anchors{{M2W(285,247),M2W(400,120),M2W(473,334)}};
    g_stations={};
    for(int st=0;st<city::Municipal::stationCount;++st){
        float best=1e9f;StationPlace result;
        for(const Edge& edge:edges) {
            if(edge.len<50.f||edge.cls>2)continue;
            for(float q:{.20f,.35f,.50f,.65f,.80f})for(int side:{-1,1}){
                Vector2 c=nodes[edge.a].p+edge.d*(edge.len*q)+RightOf(edge.d)*((edge.hw+17.5f)*side);
                if(fabsf(c.x)>BX-28||fabsf(c.y)>BZ-28||InPark(c,20)||InLot(c,28)||Dist(c,MON)<64||RoadMargin(c,nullptr)<13||StationReserve(c,100))continue;
                bool landmark=false;
                for(int i:{1,2,3,4}) if(Dist(c,M2W(POIS[i].px,POIS[i].py))<56.f)landmark=true;
                if(landmark)continue;
                float score=Dist(c,anchors[st]);
                if(score<best){best=score;result={c,atan2f(edge.d.x,edge.d.y),true};}
            }
        }
        g_stations[st]=result;
    }
}
static void BuildBuildings() {
    // здания-ориентиры по карте
    AddBuilding(M2W(360, 128).x, M2W(360, 128).y, 40, 70, 16, 0, C(210, 212, 222), 3);      // ТЦ «Европа»
    AddBuilding(M2W(112, 150).x, M2W(112, 150).y, 12, 14, 16, 0, C(236, 232, 220), 4);      // храм
    AddBuilding(M2W(340, 24).x, M2W(340, 24).y, 14, 50, 13, 0, C(226, 206, 150), 5);        // гимназия
    AddBuilding(M2W(80, 322).x, M2W(80, 322).y, 14, 40, 13, 0.4f, C(214, 190, 150), 5);     // школа 72
    // жилые кварталы по краям улиц
    for (int att = 0; att < 12000 && blds.size() < 430; att++) {
        Vector2 c{Rr(-BX + 25.f, BX - 25.f), Rr(-BZ + 25.f, BZ - 25.f)};
        int e; float m = RoadMargin(c, &e);
        if (m < 11.f || m > 70.f) continue;
        float k = Rf(), w, d, h; int kind;
        if (k < 0.52f) { w = Rr(11.f, 13.5f); d = Rr(32.f, 62.f); h = Rf() < 0.6f ? 15.f : 27.f; kind = 0; }
        else if (k < 0.76f) { w = Rr(17.f, 23.f); d = Rr(17.f, 23.f); h = Rr(36.f, 48.f); kind = 1; }
        else { w = Rr(10.f, 16.f); d = Rr(14.f, 28.f); h = Rr(5.f, 10.f); kind = 2; }
        float yaw = atan2f(edges[e].d.x, edges[e].d.y);
        if (Rf() < 0.5f) yaw += PI * 0.5f;
        Building nb; nb.c = c; nb.w = w; nb.d = d; nb.h = h; nb.yaw = yaw; nb.cs = cosf(yaw); nb.sn = sinf(yaw);
        nb.r = 0.5f * sqrtf(w * w + d * d); nb.kind = kind;
        bool ok = true;
        for (int i = -1; i <= 1 && ok; i++) for (int j = -2; j <= 2 && ok; j++) {
            Vector2 s = L2W(nb, i * 0.5f * w, j * 0.25f * d);
            if (RoadMargin(s, nullptr) < 9.f || InPark(s, 6.f) || fabsf(s.x) > BX - 10 || fabsf(s.y) > BZ - 10) ok = false;
            if (Dist(s, MON) < 40.f || InLot(s, 12.f)) ok = false;
        }
        if (!ok || StationReserve(nb.c, nb.r+3.f) || !BuildingFree(nb, 6.f)) continue;
        static const Color pal[] = {C(214, 208, 196), C(196, 200, 206), C(224, 212, 170), C(196, 174, 152), C(172, 188, 204), C(208, 178, 164), C(226, 226, 218)};
        nb.col = kind == 2 ? C(186 + Ri(30), 140 + Ri(30), 110 + Ri(20)) : pal[Ri(7)];
        blds.push_back(nb);
    }
    for(const auto& st:g_stations)if(st.valid){
        const Vector2 forward=Fwd(st.yaw), right=RightOf(forward);
        const auto solid=[&](float x,float z,float w,float d,float h){
            Vector2 q=st.p+right*x+forward*z;
            AddBuilding(q.x,q.y,w,d,h,st.yaw,C(0,0,0),98);
        };
        solid(0,-11.2f,14.f,4.8f,3.3f);
        for(int x:{-1,1})for(int z:{-1,1})solid(x*8.6f,z*6.6f,.38f,.38f,4.2f);
        for(int i:{-1,0,1})solid(i*6.f,0.f,.92f,1.28f,2.f);
    }
}

static void BuildTrees() {
    // вдоль улиц
    for (const Edge& e : edges) {
        if (e.cls == 1) continue;
        Vector2 a = nodes[e.a].p;
        for (float s = 12.f; s < e.len - 12.f; s += Rr(16.f, 26.f)) {
            for (int side = -1; side <= 1; side += 2) {
                if (Rf() < 0.35f) continue;
                Vector2 p = a + e.d * s + RightOf(e.d) * ((e.hw + 5.6f) * (float)side);
                if (PointInAnyBuilding(p, 1.5f) || fabsf(p.x) > BX || fabsf(p.y) > BZ || InLot(p, 6.f) || StationReserve(p, 4.f)) continue;
                trees.push_back(Tree{p, Rr(5.f, 8.f), Ri(3) == 0 ? 1 : 0});
            }
        }
    }
    // парк
    Vector2 pa = M2W(55, 35), pb = M2W(232, 128);
    for (int i = 0; i < 700 && trees.size() < 1500; i++) {
        Vector2 p{Rr(pa.x, pb.x), Rr(pa.y, pb.y)};
        if (RoadMargin(p, nullptr) < 4.f || StationReserve(p,4.f)) continue;
        trees.push_back(Tree{p, Rr(6.f, 10.f), Ri(3) == 0 ? 1 : 0});
    }
    // дворы
    for (int i = 0; i < 4000 && trees.size() < 1500; i++) {
        Vector2 p{Rr(-BX + 8, BX - 8), Rr(-BZ + 8, BZ - 8)};
        if (RoadMargin(p, nullptr) < 8.f || PointInAnyBuilding(p, 2.f) || Dist(p, MON) < 35.f || InLot(p, 6.f) || StationReserve(p, 4.f)) continue;
        trees.push_back(Tree{p, Rr(4.f, 8.f), Ri(4) == 0 ? 1 : 0});
    }
}

// ----------------------------------------------------------------------------
//  Транспорт, пешеходы, игрок
// ----------------------------------------------------------------------------
struct CarType { const char* name; float L, W, H, maxV, acc; };
static inline bool IsPol(int t) { return t == 3 || t == 9; }   // 3 — ДПС, 9 — ППС
static const CarType CT[11] = {
    {"ВАЗ-2107", 4.15f, 1.62f, 1.45f, 30.f, 8.f},   {"ВАЗ-2101", 4.05f, 1.60f, 1.40f, 28.f, 7.5f},
    {"Седан", 4.60f, 1.80f, 1.45f, 40.f, 11.f},     {"ДПС", 4.50f, 1.80f, 1.50f, 44.f, 13.f},
    {"Маршрутка", 5.40f, 1.95f, 2.30f, 26.f, 6.f},  {"Внедорожник", 4.80f, 1.95f, 1.80f, 42.f, 11.f},
    {"Скорая", 5.60f, 2.00f, 2.40f, 36.f, 10.f},    {"Пожарная", 7.50f, 2.40f, 3.20f, 28.f, 7.f},
    {"МЧС", 4.60f, 1.90f, 2.00f, 38.f, 10.f},       {"ППС", 4.70f, 1.90f, 1.90f, 40.f, 11.f},         {"Эвакуатор", 6.60f, 2.20f, 2.80f, 30.f, 8.f}};
enum { M_PARK = 0, M_TRAFFIC = 1, M_PLAYER = 2, M_CHASE = 3, M_EMERG = 4 };
struct Car {
    int type = 0; Vector2 p{0, 0}; float yaw = 0, speed = 0, steer = 0; int mode = M_PARK; Color col{200, 200, 200, 255};
    float hp = 100; float fuel = 30.f, lastRefuel = -1000.f; bool fuelWarned = false; int from = 0, to = 0; float lane = 3; float stuck = 0, wheel = 0, flash = 0, directT = 0, bump = 0; bool honk = false;
    Vector2 dest{0, 0}; std::vector<float> route; float routeT = 0, work = 0, shootT = 0, wreckT = 0; int targetPed = -1, destKind = 0; bool dead = false, hold = false; int evt = -1; float lift = 0; int carrying = -1, tow = -1; bool pull = false, violator = false, impound = false, serviced = false, jobCar = false, callTow = false; int doc = -1;
};
enum { P_WALK = 0, P_FLEE = 1, P_DOWN = 2, P_DEAD = 3, P_EVENT = 4 };
struct Ped {
    Vector2 p{0, 0}; float yaw = 0; int from = 0, to = 0, side = 1, state = P_WALK; float timer = 0, anim = 0, spd = 1.4f;
    Color shirt{200, 50, 50, 255}, pants{40, 40, 60, 255}, skin{230, 190, 160, 255}, hair{60, 40, 30, 255}; Vector2 flee{0, 0};
    float hp = 40, callT = 0, huntT = 0, unatt = 0, fleeRecalc = 0; int callStars = 0, nameIdx = 0; char num[20] = {0}; bool helped = false, thief = false; int doc = -1;
};
struct Pickup { Vector2 p; int val; float rot; };
struct Player {
    Vector2 p{0, 0}; float y = 0, vy = 0, yaw = 0, anim = 0, hp = 100; int money = 0, wanted = 0; float heat = 0;
    int car = -1; float punchT = 0, crimeCd = 0, bustT = 0, regenT = 0, hurtFlash = 0, armor = 0; int kills = 0;
};

static float TankCapacity(const Car& c){return c.type==4||c.type==6||c.type==7||c.type==10?75.f:50.f;}
static std::vector<Car> cars;
static std::vector<Ped> peds;
static std::vector<Pickup> picks;
static Player pl;
static std::vector<float> g_distP;
static float g_distT = 0;
static Vector2 SPAWN{22.f, 57.5f};

static void PlaceCarOnRoad(Car& c, bool farAway) {
    for (int tries = 0; tries < 60; tries++) {
        int eidx = Ri((int)edges.size()); const Edge& e = edges[eidx];
        if (e.len < 30.f || EdgeBlocked(eidx)) continue;
        bool rev = Rf() < 0.5f; int a = rev ? e.b : e.a, b = rev ? e.a : e.b;
        float t = Rr(0.15f, 0.85f);
        Vector2 pa = nodes[a].p, pb = nodes[b].p, dir = Norm(pb - pa);
        Vector2 pos = pa + (pb - pa) * t + RightOf(dir) * (e.hw * 0.5f);
        if (Dist(pos, pl.p) < (farAway ? 130.f : 30.f)) continue;
        bool ok = true;
        for (const Car& o : cars) if (&o != &c && Dist(o.p, pos) < 8.f) { ok = false; break; }
        if (!ok) continue;
        c.p = pos; c.yaw = atan2f(dir.x, dir.y); c.from = a; c.to = b; c.lane = e.hw * 0.5f; c.stuck = 0; c.speed = 6.f;
        return;
    }
}
static Color CarPaint() {
    static const Color p[] = {C(150, 30, 40), C(30, 60, 120), C(220, 220, 215), C(40, 40, 44), C(110, 120, 128), C(180, 150, 40), C(30, 100, 60), C(190, 90, 30), C(120, 130, 150)};
    return p[Ri(9)];
}
static void MakeCivil(Car& c) {
    float k = Rf();
    c.type = k < 0.28f ? 0 : (k < 0.42f ? 1 : (k < 0.78f ? 2 : (k < 0.9f ? 4 : 5)));
    c.col = c.type == 1 ? C(236, 236, 232) : (c.type == 4 ? C(230, 190, 50) : (c.type == 5 ? C(24, 24, 26) : CarPaint()));
}
static void BuildTraffic() {
    cars.clear(); cars.reserve(160);
    // машины у спавна
    int ea = -1;
    { int a = GetNode(275, 230), b = GetNode(330, 232); for (size_t i = 0; i < edges.size(); i++) if (edges[i].a == a && edges[i].b == b) ea = (int)i; }
    if (ea >= 0) {
        const Edge& e = edges[ea]; Vector2 a = nodes[e.a].p, b = nodes[e.b].p;
        const float ts[3] = {0.25f, 0.42f, 0.6f}; const int ty[3] = {0, 2, 1};
        SPAWN = a + (b - a) * 0.25f + RightOf(e.d) * (e.hw + 2.0f); SPAWN = SPAWN - e.d * 0.8f;
        for (int i = 0; i < 3; i++) {
            Car c; c.type = ty[i]; c.mode = M_PARK; c.p = a + (b - a) * ts[i] + RightOf(e.d) * (e.hw - 1.0f); c.yaw = atan2f(e.d.x, e.d.y);
            c.col = ty[i] == 1 ? C(236, 236, 232) : CarPaint(); cars.push_back(c);
        }
    }
    // припаркованные
    for (int i = 0; i < 70 && (int)cars.size() < 46; i++) {
        const Edge& e = edges[Ri((int)edges.size())];
        if (e.cls != 2 || e.len < 40.f) continue;
        bool rev = Rf() < 0.5f; int a = rev ? e.b : e.a, b = rev ? e.a : e.b;
        Vector2 pa = nodes[a].p, pb = nodes[b].p, dir = Norm(pb - pa);
        float s = Rr(20.f, e.len - 20.f);
        Vector2 pos = pa + dir * s + RightOf(dir) * (e.hw - 1.0f);
        bool ok = true; for (const Car& o : cars) if (Dist(o.p, pos) < 6.f) ok = false;
        if (!ok) continue;
        Car c; MakeCivil(c); if (c.type == 4) c.type = 0; c.mode = M_PARK; c.p = pos; c.yaw = atan2f(dir.x, dir.y); cars.push_back(c);
    }
    // движущийся трафик
    for (int i = 0; i < 52; i++) { Car c; MakeCivil(c); c.mode = M_TRAFFIC; PlaceCarOnRoad(c, false); cars.push_back(c); }
    // патрульные ДПС
    for (int i = 0; i < 4; i++) { Car c; c.type = 3; c.col = C(240, 240, 244); c.mode = M_TRAFFIC; PlaceCarOnRoad(c, false); cars.push_back(c); }
    // патрули ППС
    for (int i = 0; i < 3; i++) { Car c; c.type = 9; c.col = C(236, 238, 244); c.mode = M_TRAFFIC; PlaceCarOnRoad(c, false); cars.push_back(c); }
}

static void PlacePedOnSidewalk(Ped& p) {
    for (int tries = 0; tries < 40; tries++) {
        int eidx = Ri((int)edges.size()); const Edge& e = edges[eidx];
        if (e.len < 20.f || EdgeBlocked(eidx)) continue;
        bool rev = Rf() < 0.5f; int a = rev ? e.b : e.a, b = rev ? e.a : e.b;
        Vector2 pa = nodes[a].p, pb = nodes[b].p, dir = Norm(pb - pa);
        p.side = Rf() < 0.5f ? 1 : -1;
        p.p = pa + (pb - pa) * Rr(0.1f, 0.9f) + RightOf(dir) * ((e.hw + 2.2f) * (float)p.side);
        if (Dist(p.p, pl.p) < 15.f) continue;
        p.from = a; p.to = b; p.yaw = atan2f(dir.x, dir.y); return;
    }
}
static const char* NAMES[] = {"Андрей", "Дмитрий", "Сергей", "Алексей", "Иван", "Максим", "Никита", "Игорь", "Олег", "Артём", "Анна", "Мария", "Елена", "Ольга", "Наталья", "Татьяна", "Ирина", "Светлана", "Юлия", "Екатерина", "Павел", "Владимир", "Виктор", "Роман"};
static const int NNAMES = (int)(sizeof(NAMES) / sizeof(NAMES[0]));
static void MakePed(Ped& p) {
    static const Color sh[] = {C(190, 50, 50), C(50, 90, 170), C(230, 230, 225), C(60, 140, 80), C(220, 170, 40), C(120, 70, 150), C(40, 40, 46), C(200, 110, 60)};
    static const Color pa[] = {C(35, 40, 60), C(60, 60, 66), C(30, 30, 30), C(90, 80, 60), C(50, 70, 110)};
    static const Color sk[] = {C(235, 196, 165), C(222, 178, 140), C(205, 160, 120), C(244, 210, 185)};
    static const Color hr[] = {C(50, 35, 25), C(25, 20, 18), C(150, 110, 60), C(120, 120, 120), C(180, 60, 40)};
    p.shirt = sh[Ri(8)]; p.pants = pa[Ri(5)]; p.skin = sk[Ri(4)]; p.hair = hr[Ri(5)];
    p.spd = Rr(1.1f, 1.7f); p.state = P_WALK; p.anim = Rr(0, 6); p.hp = 40; p.callT = 0; p.huntT = 0; p.unatt = 0; p.helped = false;
    p.nameIdx = Ri(NNAMES);
    snprintf(p.num, sizeof(p.num), "+7 9%02d %03d-%02d-%02d", Ri(100), Ri(1000), Ri(100), Ri(100));
    PlacePedOnSidewalk(p);
}
static void BuildPeds() {
    peds.clear(); peds.resize(120);
    for (Ped& p : peds) MakePed(p);
}
static void BuildPickups() {
    picks.clear();
    for (int i = 0; i < 45; i++) {
        const Edge& e = edges[Ri((int)edges.size())];
        Vector2 a = nodes[e.a].p;
        int side = Rf() < 0.5f ? 1 : -1;
        picks.push_back(Pickup{a + e.d * (e.len * Rr(0.1f, 0.9f)) + RightOf(e.d) * ((e.hw + 2.4f) * (float)side), 50 + 50 * Ri(6), Rr(0, 6)});
    }
}

// ----------------------------------------------------------------------------
//  Рендер-помощники (граненые кубы с затенением, без шейдеров)
// ----------------------------------------------------------------------------
static float g_yaw = 0;
static const Color FOG = {206, 219, 236, 255};
static Vector2 g_cam2{0, 0}, g_camF{0, 1};
static Texture2D g_menuTex, g_loadTex, g_mapTex, g_menuBlur, g_loadBlur, g_facade;
static Texture2D g_facadeBrick, g_facadeOffice, g_texAsphalt, g_texPaving, g_texGrass, g_texContact, g_texCloud;
static Font g_font;

static city::Settings g_settings;
static city::audio::CityAudio g_audio;
static city::radio::Radio g_radio;
static int g_quality = 0;    // low / balanced / high
static int g_weather = 0;    // clear / overcast / rain (visual only)
static float g_weatherMix = 0.f, g_rainMix = 0.f;
static const char* QUALITY_NAMES[] = {"Низкая", "Средняя", "Высокая"};
static const char* WEATHER_NAMES[] = {"Ясно", "Облачно", "Дождь"};
static float DetailScale() { return city::detailScale(g_quality); }
static bool SaveSettings() {
    std::ofstream out("lipetsk-settings.ini", std::ios::trunc);
    if (!out) return false;
    city::writeSettings(out, g_settings);
    out.flush();
    return bool(out);
}
static bool g_shaderOn = false, g_shadowPass = false;   // шейдерное освещение включено / идёт проход теней
static float g_night = 0.f;                              // 0 — день, 1 — ночь
static float g_clockOff = 0.f;                           // сдвиг игровых часов (клавиша T)
static bool g_lightsOn = false, g_kasko = false;         // мигалки служебной машины на вызове / полис КАСКО
static float g_osago = 0.f;                              // сколько секунд ещё действует ОСАГО
static int g_ownCar = -1;                                // последняя машина игрока (для эвакуации)
static void CycleQuality();
static void LoadFancyAssets();
enum { MT_EMIS = 1, MT_GLASS = 2, MT_PAINT = 3, MT_WALK = 6, MT_ASPH = 7, MT_GRASS = 8, MT_FOL = 9, MT_METAL = 10 };   // материал кодируется в альфе вершины
static inline Color Mt(Color c, int code) { c.a = (unsigned char)(255 - code); return c; }
static inline float hash01(int i) { unsigned x = (unsigned)i * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (float)(x & 0xFFFF) / 65535.f; }
static inline float ShadeN(float nx, float nz) { if (g_shaderOn) return 1.f; return 0.74f + 0.26f * (nx * 0.6f + nz * 0.8f); }
static Color Fogged(Color c, float d) { if (g_shaderOn) return c; float t = Cl((d - (g_quality==0?105.f:170.f)) / (g_quality==0?110.f:260.f), 0.f, 1.f); return t <= 0 ? c : Mix(c, FOG, t); }

static void CubeS(float w, float h, float d, Color c) {
    float x = w * 0.5f, y = h * 0.5f, z = d * 0.5f, cg = cosf(g_yaw), sg = sinf(g_yaw);
    float spx = ShadeN(cg, -sg), snx = ShadeN(-cg, sg), spz = ShadeN(sg, cg), snz = ShadeN(-sg, -cg);
    rlBegin(RL_QUADS);
    auto Q = [&](float s, float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz, float dx, float dy, float dz) {
        rlColor4ub((unsigned char)(c.r * s), (unsigned char)(c.g * s), (unsigned char)(c.b * s), c.a);
        rlVertex3f(ax, ay, az); rlVertex3f(bx, by, bz); rlVertex3f(cx, cy, cz); rlVertex3f(dx, dy, dz);
    };
    Q(1.00f, -x, y, -z, -x, y, z, x, y, z, x, y, -z);
    Q(g_shaderOn ? 1.f : 0.45f, -x, -y, -z, x, -y, -z, x, -y, z, -x, -y, z);
    Q(spz, -x, -y, z, x, -y, z, x, y, z, -x, y, z);
    Q(snz, -x, -y, -z, -x, y, -z, x, y, -z, x, -y, -z);
    Q(spx, x, -y, -z, x, y, -z, x, y, z, x, -y, z);
    Q(snx, -x, -y, -z, -x, -y, z, -x, y, z, -x, y, -z);
    rlEnd();
}
static void BoxW(float x, float y, float z, float yaw, float w, float h, float d, Color c) {
    rlPushMatrix(); rlTranslatef(x, y, z); rlRotatef(yaw * RAD2DEG, 0, 1, 0); g_yaw = yaw; CubeS(w, h, d, c); rlPopMatrix();
}
static void Part(float x, float y, float z, float w, float h, float d, Color c) {
    rlPushMatrix(); rlTranslatef(x, y, z); CubeS(w, h, d, c); rlPopMatrix();
}
static void PartR(float x, float y, float z, float rx, float w, float h, float d, Color c) {   // деталь, повёрнутая вокруг оси X
    rlPushMatrix(); rlTranslatef(x, y, z); rlRotatef(rx, 1, 0, 0); CubeS(w, h, d, c); rlPopMatrix();
}
// Flat textured world surfaces avoid thousands of geometry tiles. Repeated UVs
// remain in metres; the road length and physics geometry do not change.
static void GroundQuad(float x, float y, float z, float yaw, float w, float d, Texture2D texture, float repeat, Color color, bool continuousUV = false) {
    float ax = w * 0.5f, az = d * 0.5f;
    float cs = cosf(yaw), sn = sinf(yaw);
    rlSetTexture(texture.id?texture.id:rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    rlColor4ub(color.r, color.g, color.b, color.a);
    const Vector2 corners[] = {{-ax,-az},{-ax,az},{ax,az},{ax,-az}};
    for (Vector2 local : corners) {
        float wx=x+local.x*cs+local.y*sn, wz=z-local.x*sn+local.y*cs;
        float u = continuousUV ? wx/repeat : (local.x+ax)/repeat;
        float v = continuousUV ? wz/repeat : (local.y+az)*((w/repeat)/d);
        // For scenery tiling use world coordinates; for the shadow use a single UV quad.
        rlTexCoord2f(u,v);
        rlVertex3f(wx,y,wz);
    }
    rlEnd(); rlSetTexture(0);
}
static void GroundSurface(float x, float y, float z, float yaw, float w, float h, float d, Color color, Texture2D texture, float repeat) {
    if (g_quality == 0) {
        // One top quad rather than all six sides of a flat road/ground box.
        GroundQuad(x,y+h*.5f+.001f,z,yaw,w,d,Texture2D{},repeat,color,true);
        return;
    }
    if (!texture.id) {BoxW(x,y,z,yaw,w,h,d,color);return;}
    GroundQuad(x,y+h*0.5f+0.001f,z,yaw,w,d,texture,repeat,color,true);
}
static void ContactShadow(float x,float z,float yaw,float w,float d,float opacity=1.f) {
    if (g_shadowPass || g_quality==0 || !g_texContact.id) return;
    opacity *= (1.f - 0.38f*g_weatherMix);
    GroundQuad(x,0.158f,z,yaw,w,d,g_texContact,w,C(0,0,0,(int)Cl(90.f*opacity,0.f,120.f)));
}
// Curved, low-poly volume in local coordinates for small nearby meshes.
static void Ellipsoid(float x,float y,float z,float w,float h,float d,Color c,int rings=6,int slices=10) {
    rlPushMatrix(); rlTranslatef(x,y,z); rlScalef(w*0.5f,h*0.5f,d*0.5f);
    DrawSphereEx(Vector3{0,0,0},1.f,rings,slices,c);
    rlPopMatrix();
}
static void BevelPart(float x,float y,float z,float w,float h,float d,Color color,float bevel) {
    // Chamfered body from two octagons, a shoulder band and a top plate.
    if(g_quality==0 || g_shadowPass || h<0.10f) { Part(x,y,z,w,h,d,color); return; }
    float hx=w*0.5f,hz=d*0.5f,hy=h*0.5f,b=std::min(bevel,std::min(hx,hz)*0.4f);
    const Vector2 ring[]={{-hx+b,-hz},{hx-b,-hz},{hx,-hz+b},{hx,hz-b},{hx-b,hz},{-hx+b,hz},{-hx,hz-b},{-hx,-hz+b}};
    auto pt=[&](int i,float yy,float scale) {
        rlVertex3f(x+ring[i%8].x*scale,y+yy,z+ring[i%8].y*scale);
    };
    float shoulder=hy-std::min(h*0.20f,b*0.50f);
    rlBegin(RL_QUADS); rlColor4ub(color.r,color.g,color.b,color.a);
    for(int i=0;i<8;i++){pt(i,-hy,1.f);pt(i,shoulder,1.f);pt(i+1,shoulder,1.f);pt(i+1,-hy,1.f);}
    for(int i=0;i<8;i++){pt(i,shoulder,1.f);pt(i,hy,.91f);pt(i+1,hy,.91f);pt(i+1,shoulder,1.f);}
    rlEnd(); rlBegin(RL_TRIANGLES); rlColor4ub(color.r,color.g,color.b,color.a);
    for(int i=0;i<8;i++){rlVertex3f(x,y+hy,z);pt(i+1,hy,.91f);pt(i,hy,.91f);}
    rlEnd();
}
static bool Visible(Vector2 p, float r) {
    if (g_shadowPass) return true;
    Vector2 d = p - g_cam2; float dist = Len(d);
    if (dist < r + 6.f) return true;
    // On the oldest GPUs avoid issuing calls for scenery outside a conservative
    // horizontal view cone. The radius allowance keeps large blocks from popping.
    return Dot(d,g_camF)/dist > (g_quality==0 ? .25f-r/dist : -.2f);
}

static void DrawBuilding(const Building& b, float dist) {
    if(b.kind==98)return; // fuel-station collision geometry is drawn separately
    if (b.kind >= 100) {      // барьер оцепления
        rlPushMatrix(); rlTranslatef(b.c.x, 0, b.c.y); rlRotatef(b.yaw * RAD2DEG, 0, 1, 0); g_yaw = b.yaw;
        Part(0, 0.55f, 0, b.w, 1.1f, b.d, C(236, 236, 238)); Part(0, 0.9f, 0, b.w * 1.01f, 0.28f, b.d * 1.2f, C(212, 44, 44)); rlPopMatrix(); return;
    }
    Color col = Fogged(b.col, dist);
    rlPushMatrix(); rlTranslatef(b.c.x, 0, b.c.y); rlRotatef(b.yaw * RAD2DEG, 0, 1, 0); g_yaw = b.yaw;
    float x = b.w * 0.5f, z = b.d * 0.5f, h = b.h;
    float cg = cosf(g_yaw), sg = sinf(g_yaw);
    float spx = ShadeN(cg, -sg), snx = ShadeN(-cg, sg), spz = ShadeN(sg, cg), snz = ShadeN(-sg, -cg);
    float period = (b.kind==2 ? 5.f : 6.f);
    float uw = b.w / period, ud = b.d / period, v = h / 6.f;
    Texture2D facade = g_facade;
    if(g_quality>0 && !g_shadowPass) {
        float variation=hash01((int)(b.c.x*13+b.c.y*7));
        if((b.kind==2 || (b.kind<2 && variation>.60f)) && g_facadeBrick.id) {
            facade=g_facadeBrick;
            if(b.kind<2) col=Mix(col,C(160,102,72),.68f);
        } else if(b.kind==3 && g_facadeOffice.id) facade=g_facadeOffice;
    }
    rlSetTexture(facade.id);
    rlBegin(RL_QUADS);
    auto Side = [&](float s, float x0, float z0, float x1, float z1, float u) {
        rlColor4ub((unsigned char)(col.r * s), (unsigned char)(col.g * s), (unsigned char)(col.b * s), 255);
        rlTexCoord2f(0, v); rlVertex3f(x0, 0, z0);
        rlTexCoord2f(u, v); rlVertex3f(x1, 0, z1);
        rlTexCoord2f(u, 0); rlVertex3f(x1, h, z1);
        rlTexCoord2f(0, 0); rlVertex3f(x0, h, z0);
    };
    Side(spz, -x, z, x, z, uw);
    Side(snz, x, -z, -x, -z, uw);
    Side(spx, x, z, x, -z, ud);
    Side(snx, -x, -z, -x, z, ud);
    rlEnd();
    rlSetTexture(0);
    Part(0, h + 0.25f, 0, b.w + 0.5f, 0.5f, b.d + 0.5f, Fogged(C(96, 96, 100), dist));
    if (b.kind <= 2 && dist < (g_quality==0?35.f:120.f*DetailScale())) {
        Color dk = C(70, 72, 78), cn = C(176, 174, 168);
        Part(0, h + 0.75f, z + 0.1f, b.w + 0.7f, 0.6f, 0.18f, cn); Part(0, h + 0.75f, -z - 0.1f, b.w + 0.7f, 0.6f, 0.18f, cn);
        Part(x + 0.1f, h + 0.75f, 0, 0.18f, 0.6f, b.d + 0.7f, cn); Part(-x - 0.1f, h + 0.75f, 0, 0.18f, 0.6f, b.d + 0.7f, cn);
        float seed = b.c.x * 0.37f + b.c.y * 0.91f;
        for (int k = 0; k < 3; k++) Part(sinf(seed + k * 2.1f) * x * 0.5f, h + 1.1f, cosf(seed * 1.3f + k) * z * 0.6f, 1.4f, 0.9f, 1.2f, Mt(C(150, 152, 158), MT_METAL));
        Part(x * 0.3f, h + 2.6f, z * 0.2f, 0.08f, 3.f, 0.08f, dk);
        if (b.kind <= 1) { Part(0, 1.2f, z + 0.06f, 1.7f, 2.4f, 0.1f, C(60, 50, 44)); Part(0, 2.6f, z + 0.6f, 2.8f, 0.14f, 1.3f, cn); }
        if (b.kind == 0 && g_quality>0 && dist < 80.f * DetailScale()) {
            int floors = (int)(h / 3.f);
            for (int f = 1; f < floors; f += 2) for (float zz = -z + 3.f; zz < z - 2.f; zz += 6.f) {
                Part(x + 0.5f, f * 3.f + 0.1f, zz, 1.0f, 0.12f, 2.6f, cn);
                Part(x + 1.0f, f * 3.f + 0.65f, zz, 0.05f, 1.0f, 2.6f, Mt(C(96, 100, 110), MT_METAL));
            }
        }
    }
    if (g_quality > 0 && !g_shadowPass && b.kind <= 3 && dist < (g_quality==2 ? 82.f : 55.f)) {
        Color stone=Mix(b.col,C(115,120,125),.32f), trim=Mix(b.col,C(240,239,231),.42f);
        Part(0,.35f,0,b.w+.12f,.70f,b.d+.12f,stone);
        // Raised horizontal concrete sills and parapet trim; only near buildings.
        for(float floor=3.f;floor<h-.7f;floor+=3.f) {
            Part(0,floor-.13f,z+.08f,b.w+.08f,.18f,.15f,trim);
            Part(0,floor-.13f,-z-.08f,b.w+.08f,.18f,.15f,trim);
            if(g_quality==2) {
                Part(x+.08f,floor-.13f,0,.15f,.18f,b.d,trim);
                Part(-x-.08f,floor-.13f,0,.15f,.18f,b.d,trim);
            }
        }
        if (b.kind<3 && dist<48.f && g_quality==2) {
            // Concrete shopfront bays, weathered lintels and rainwater pipes.
            Color plinth=Mix(stone,C(80,77,69),.5f);
            Color frame=Mt(C(72,73,64),MT_METAL);
            for (float xx=-x+2.4f; xx<x-1.6f; xx+=4.5f) {
                if (b.kind==2) {
                    Part(xx,1.58f,z+.14f,3.8f,2.4f,.13f,plinth);
                    Part(xx,1.65f,z+.23f,3.44f,2.0f,.07f,Mt(C(35,42,42),MT_GLASS));
                    Part(xx,1.65f,z+.28f,.07f,2.06f,.08f,frame);
                    Part(xx,2.7f,z+.31f,3.72f,.24f,.27f,trim);
                } else {
                    Part(xx,1.52f,z+.11f,3.15f,.12f,.29f,trim);
                    // Ornamental metal grille under the ground-floor window.
                    Part(xx,1.19f,z+.23f,1.45f,.65f,.04f,plinth);
                    for(int i=-5;i<=5;i++)
                        Part(xx+i*.12f,1.19f,z+.27f,.025f,.62f,.04f,frame);
                }
            }
            Part(-x+.19f,h*.5f,z+.12f,.11f,h,.12f,frame);
            Part(x-.19f,h*.5f,-z-.12f,.11f,h,.12f,frame);
            for(float q=3.f;q<h;q+=3.f)
                Part(-x+.19f,q,z+.16f,.18f,.12f,.18f,trim);
        }
        if(b.kind<=2) {
            Color door=Mt(C(59,73,82),MT_GLASS);
            Part(0,1.15f,z+.09f,1.95f,2.3f,.14f,stone);
            Part(0,1.16f,z+.18f,1.40f,2.05f,.12f,door);
            Part(-.08f,1.06f,z+.26f,.032f,.13f,.06f,Mt(C(214,211,197),MT_METAL));
            Part(0,.11f,z+.55f,2.24f,.22f,1.02f,stone);
            Part(0,2.55f,z+.62f,2.65f,.14f,1.7f,trim);
        }
    }
    if (b.kind == 4) {   // храм: купола и колокольня
        Color gold = C(232, 190, 50);
        Part(0, h + 2.5f, 0, 5, 4, 5, col); Part(0, h + 5.8f, 0, 3.2f, 2.6f, 3.2f, gold); Part(0, h + 8.0f, 0, 0.5f, 2.4f, 0.5f, gold);
        Part(x - 2, h + 1.6f, z - 2, 3, 2.4f, 3, gold); Part(-x + 2, h + 1.6f, z - 2, 3, 2.4f, 3, gold);
        Part(0, h + 7.0f, 5.0f, 3.f, 14.f, 3.f, col); Part(0, h + 15.0f, 5.0f, 3.6f, 2.f, 3.6f, gold);
    } else if (b.kind == 3) {   // «Европа»: вывеска
        Part(0, h + 1.6f, z + 0.1f, 22, 2.6f, 0.4f, C(30, 120, 220)); Part(0, h + 1.6f, -z - 0.1f, 22, 2.6f, 0.4f, C(30, 120, 220));
    }
    rlPopMatrix();
}

static void DrawHuman(Vector3 pos, float yaw, float anim, float lie, float punch, Color shirt, Color pants, Color skin, Color hair, Color jacket, bool hasJacket, bool phone = false, int wk = -1) {
    bool smooth = g_quality > 0 && !g_shadowPass &&
                  Dist(Vector2{pos.x,pos.z},g_cam2) < (g_quality==2 ? 35.f : 20.f);
    if (smooth && lie <= 0.01f) ContactShadow(pos.x,pos.z,yaw,0.95f,0.95f);
    rlPushMatrix(); rlTranslatef(pos.x, pos.y, pos.z); rlRotatef(yaw * RAD2DEG, 0, 1, 0); g_yaw = yaw;
    if (lie > 0) { rlTranslatef(0, 0.25f * lie, 0); rlRotatef(-88.f * lie, 1, 0, 0); }
    float sw = sinf(anim) * 34.f;
    if(g_quality==0&&!hasJacket&&wk<0&&!phone&&lie<.01f&&punch<.01f&&Dist({pos.x,pos.z},g_cam2)>25.f) {
        Part(0,1.18f,0,.49f,.65f,.29f,shirt);
        Part(0,1.65f,0,.24f,.31f,.24f,skin);
        for(int k:{-1,1})PartR(k*.13f,.46f,0,sw*k,.20f,.83f,.22f,pants);
        rlPopMatrix();return;
    }
    for (int s = -1; s <= 1; s += 2) {
        rlPushMatrix(); rlTranslatef(0.13f*s,0.88f,0); rlRotatef(sw*s,1,0,0);
        if(smooth) {
            DrawCylinderEx({0,-.43f,0},{0,-.045f,0},.083f,.115f,8,pants);
            rlTranslatef(0,-.43f,0); rlRotatef(std::max(0.f,-sw*s)*.45f,1,0,0);
            DrawCylinderEx({0,-.37f,0},{0,.01f,0},.063f,.084f,8,pants);
            Ellipsoid(0,-.38f,.06f,.19f,.15f,.34f,C(33,34,36));
            Part(0,-.43f,.07f,.17f,.035f,.25f,C(99,98,94));
        } else { rlTranslatef(0,-.42f,0); CubeS(.2f,.84f,.22f,pants); Part(0,-.40f,.05f,.21f,.12f,.32f,C(24,24,26)); }
        rlPopMatrix();
    }
    Color coat=hasJacket?jacket:shirt;
    if(smooth) {
        Ellipsoid(0,1.17f,0,.46f,.61f,.31f,coat,7,12);
        Ellipsoid(0,1.32f,0,.49f,.31f,.30f,coat,7,12);
        // Jacket hem, back yoke seam, collar and softly shaded waist.
        Color seam=Mix(coat,C(36,32,28),.25f);
        Ellipsoid(0,.96f,0,.43f,.15f,.29f,seam);
        if(hasJacket) {
            Part(0,1.29f,-.155f,.27f,.014f,.012f,seam);
            Part(0,1.12f,-.147f,.012f,.28f,.011f,seam);
            Ellipsoid(0,1.46f,0,.21f,.12f,.22f,seam);
        }
        if(hasJacket) {
            Part(0,1.25f,.148f,.13f,.41f,.022f,shirt);
            Part(-.079f,1.25f,.161f,.018f,.37f,.012f, Mix(jacket,C(190,190,184),.25f));
            Part(.079f,1.25f,.161f,.018f,.37f,.012f, Mix(jacket,C(190,190,184),.25f));
        }
        Part(0,0.92f,0,.40f,.10f,.26f,Mix(pants,C(30,31,34),.22f));
        DrawCylinder({0,1.40f,0},.08f,.075f,.13f,9,skin);
        Ellipsoid(0,1.65f,.004f,.245f,.302f,.242f,skin,8,12);
        Ellipsoid(0,1.762f,-.025f,.255f,.137f,.249f,hair,6,12);
        Ellipsoid(0,1.678f,-.103f,.215f,.22f,.086f,hair,6,10);
        for(int side=-1;side<=1;side+=2) {
            Ellipsoid(side*.122f,1.64f,.005f,.045f,.084f,.052f,skin);
            Ellipsoid(side*.048f,1.68f,.112f,.035f,.022f,.015f,C(33,43,51),4,7);
            Part(side*.048f,1.705f,.108f,.041f,.012f,.02f,hair);
        }
        Ellipsoid(0,1.64f,.127f,.03f,.065f,.045f,skin);
        Part(0,1.592f,.109f,.052f,.009f,.019f,C(129,76,66));
    } else {
        Part(0,1.19f,0,.52f,.62f,.28f,coat);
        if(hasJacket) Part(0,1.2f,.145f,.2f,.4f,.02f,shirt);
        Part(0,1.65f,0,.26f,.28f,.26f,skin);
        Part(0,1.82f,-.01f,.28f,.1f,.29f,hair);
    }
    for (int s = -1; s <= 1; s += 2) {
        float a = -sw * s;
        float glen = 0;
        if (s == 1) { switch (wk) { case 3: glen = 0.28f; break; case 4: glen = 0.9f; break; case 5: glen = 0.5f; break; case 6: glen = 0.8f; break; case 7: glen = 1.1f; break; case 8: glen = 1.0f; break; case 11: glen = 0.9f; break; default: break; } }
        if (s == 1 && punch > 0) a = -95.f * sinf(punch * PI);
        else if (s == 1 && phone) a = -100.f;
        else if (s == 1 && glen > 0) a = -88.f;
        rlPushMatrix(); rlTranslatef((smooth ? .26f : .35f)*s,1.43f,0); rlRotatef(a,1,0,0); rlTranslatef(0,-.28f,0);
        if(smooth) {
            Ellipsoid(0,.25f,0,.18f,.21f,.18f,coat);
            DrawCylinderEx({0,-.23f,0},{0,.24f,0},.062f,.085f,8,coat);
            Part(0,-.22f,0,.134f,.055f,.14f,Mix(coat,C(20,25,32),.25f));
            Ellipsoid(0,-.31f,.012f,.13f,.17f,.14f,skin);
        } else CubeS(.14f,.58f,.16f,coat);
        if (s == 1 && phone) Part(0, -0.3f, 0.07f, 0.09f, 0.17f, 0.02f, C(18, 18, 22));
        else if (s == 1 && glen > 0) Part(0, -0.29f - glen * 0.5f + 0.12f, 0, 0.08f, glen, 0.1f, C(30, 30, 34));
        rlPopMatrix();
    }
    rlPopMatrix();
}

static void Wheel(float x, float z, float r, float wd, bool detail) {
    if (!detail) { Part(x, r, z, wd, r * 2.f, r * 2.f, C(22, 22, 24)); return; }
    rlPushMatrix(); rlTranslatef(x, r, z); rlRotatef(90.f, 0, 0, 1);
    DrawCylinder(Vector3{0, -wd * 0.5f, 0}, r, r, wd, 14, C(24, 24, 26));
    DrawCylinder(Vector3{0, -wd * 0.5f - 0.01f, 0}, r * 0.58f, r * 0.58f, wd + 0.02f, 10, Mt(C(176, 178, 184), MT_METAL));
    rlPopMatrix();
}

static void DrawCar(const Car& c, float dist, double t) {
    const CarType& T = CT[c.type];
    Color paint = Mt(Fogged(c.dead ? C(30, 30, 32) : c.col, dist), MT_PAINT);
    bool det = dist < (g_quality==0 ? 19.f : 85.f*DetailScale());
    if(g_quality==0 && dist>48.f) {
        float L=T.L,W=T.W,H=T.H;
        rlPushMatrix();rlTranslatef(c.p.x,.1f+c.lift,c.p.y);rlRotatef(c.yaw*RAD2DEG,0,1,0);g_yaw=c.yaw;
        Part(0,.35f+H*.22f,0,W,H*.44f,L,paint);
        bool tall=c.type==4||c.type==6||c.type==7||c.type==8||c.type==10;
        Part(0,.35f+H*.63f,-L*.04f,W*.85f,H*.38f,L*(tall?.72f:.48f),C(35,47,56));
        for(int sx:{-1,1})for(int sz:{-1,1})Part(sx*W*.43f,.27f,sz*L*.33f,.24f,.52f,.52f,C(30,29,30));
        if(IsPol(c.type)||c.type==6||c.type==7||c.type==8)
            Part(0,.40f+H*.85f,0,W*.52f,.13f,.24f,Mt(C(55,105,202),MT_EMIS));
        rlPopMatrix();return;
    }
    if (c.lift < .15f && dist < 90.f*DetailScale()) ContactShadow(c.p.x,c.p.y,c.yaw,T.W*1.35f,T.L*1.15f,1.f);
    rlPushMatrix(); rlTranslatef(c.p.x, 0.1f + c.lift, c.p.y); rlRotatef(c.yaw * RAD2DEG, 0, 1, 0); g_yaw = c.yaw;
    float L = T.L, W = T.W, H = T.H;
    Color glass = Mt(C(26, 38, 52), MT_GLASS), dark = C(28, 28, 32), chrome = Mt(C(186, 188, 194), MT_METAL);
    bool van = (c.type == 4 || (c.type >= 6 && c.type <= 8)), tow = (c.type == 10);
    float wr = (van || tow) ? 0.42f : (c.type == 5 || c.type == 9 ? 0.38f : 0.32f);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        if (tow && sz < 0) { Wheel(sx * (W * 0.5f - 0.12f), -L * 0.36f, wr, 0.3f, det); Wheel(sx * (W * 0.5f - 0.12f), -L * 0.22f, wr, 0.3f, det); }
        else Wheel(sx * (W * 0.5f - 0.1f), sz * L * (tow ? 0.34f : 0.33f), wr, 0.26f, det);
    }
    bool flash = fmod(t * (c.mode == M_EMERG || c.mode == M_CHASE || (c.mode == M_PLAYER && g_lightsOn) ? 6.0 : 2.0), 1.0) < 0.5 && !c.dead;
    float by = 0.3f;
    if (van) {
        BevelPart(0,by+H*.4f,0,W,H*.76f,L,paint,.105f);
        Part(0, by + H * 0.04f, 0, W * 0.98f, 0.18f, L * 1.01f, dark);
        for (int sx = -1; sx <= 1; sx += 2) Part(sx * (W * 0.5f + 0.006f), by + H * 0.58f, -L * 0.06f, 0.012f, H * 0.28f, L * 0.52f, glass);
        PartR(0, by + H * 0.6f, L * 0.5f + 0.02f, -14.f, W * 0.9f, H * 0.3f, 0.04f, glass);
        Part(0, by + H * 0.8f + 0.03f, 0, W * 0.96f, 0.06f, L * 0.96f, paint);
        if (c.type == 6) { Part(0, by + H * 0.3f, 0, W * 1.01f, H * 0.1f, L * 0.99f, C(214, 40, 40)); Part(0, by + H * 0.5f, -L * 0.2f, W * 1.01f, H * 0.14f, 0.02f, C(214, 40, 40)); }
        if (c.type == 7) { Part(0, by + H * 0.88f, -L * 0.12f, 0.6f, 0.16f, L * 0.62f, Mt(C(205, 205, 210), MT_METAL)); Part(0, by + H * 0.3f, 0, W * 1.01f, H * 0.08f, L * 0.99f, C(240, 240, 240)); }
        if (c.type == 8) Part(0, by + H * 0.3f, 0, W * 1.01f, H * 0.14f, L * 0.99f, C(30, 80, 190));
        if (c.type >= 6) {
            Part(-0.4f, by + H * 0.82f + 0.08f, L * 0.3f, 0.5f, 0.14f, 0.3f, Mt(flash ? C(255, 40, 40) : C(110, 20, 20), MT_EMIS));
            Part(0.4f, by + H * 0.82f + 0.08f, L * 0.3f, 0.5f, 0.14f, 0.3f, Mt(flash ? C(40, 70, 170) : C(80, 120, 255), MT_EMIS));
        }
    } else if (tow) {      // эвакуатор: кабина и платформа
        Part(0, by + 0.5f, 0, W, 0.7f, L, Mt(C(236, 140, 30), MT_PAINT));
        Part(0, by + 1.4f, L * 0.3f, W * 0.95f, 1.5f, L * 0.26f, Mt(C(236, 140, 30), MT_PAINT));
        PartR(0, by + 1.6f, L * 0.44f, -14.f, W * 0.86f, 0.9f, 0.05f, glass);
        for (int sx = -1; sx <= 1; sx += 2) Part(sx * (W * 0.475f + 0.006f), by + 1.6f, L * 0.3f, 0.012f, 0.8f, L * 0.2f, glass);
        Part(0, by + 0.92f, -L * 0.14f, W * 0.98f, 0.12f, L * 0.56f, dark);
        Part(0, by + 2.2f, L * 0.3f, 0.9f, 0.14f, 0.3f, Mt(flash ? C(255, 170, 30) : C(140, 80, 10), MT_EMIS));
    } else {
        bool suv = (c.type == 5 || c.type == 9);
        float hb = H * 0.42f, hc = H * 0.40f;
        float cl = L * (suv ? 0.56f : 0.42f), cz = -L * 0.06f;
        BevelPart(0,by+hb*.5f,0,W,hb,L,paint,.18f);
        Part(0, by + 0.1f, 0, W * 0.99f, 0.16f, L * 1.01f, dark);
        BevelPart(0,by+hb+hc*.5f,cz,W*.9f,hc,cl,glass,.095f);
        PartR(0, by + hb + hc * 0.5f, cz + cl * 0.5f + hc * 0.31f, -32.f, W * 0.9f, hc * 1.12f, 0.05f, glass);
        PartR(0, by + hb + hc * 0.5f, cz - cl * 0.5f - hc * 0.28f, 28.f, W * 0.9f, hc * 1.1f, 0.05f, glass);
        Part(0, by + hb + hc + 0.03f, cz, W * 0.9f, 0.07f, cl + hc * 0.35f, paint);
        for (int sx = -1; sx <= 1; sx += 2) {
            Part(sx * W * 0.45f, by + hb + hc * 0.5f, cz - cl * 0.12f, 0.06f, hc, 0.09f, paint);
            Part(sx * (W * 0.5f + 0.05f), by + hb + 0.06f, L * 0.16f, 0.1f, 0.09f, 0.16f, paint);
        }
        if (det) for (int sx = -1; sx <= 1; sx += 2) { Part(sx * (W * 0.5f + 0.004f), by + hb * 0.6f, L * 0.1f, 0.01f, hb * 0.8f, 0.02f, dark); Part(sx * (W * 0.5f + 0.004f), by + hb * 0.6f, -L * 0.16f, 0.01f, hb * 0.8f, 0.02f, dark); }
        if (c.type == 1) Part(0, by + hb * 0.25f, 0, W * 1.005f, hb * 0.4f, L * 1.002f, C(200, 40, 40));
        if (IsPol(c.type)) {
            Part(0, by + hb * 0.5f, 0, W * 1.005f, hb * 0.34f, L * 0.7f, C(30, 80, 190));
            Part(-0.3f, by + hb + hc + 0.12f, cz, 0.5f, 0.14f, 0.3f, Mt(flash ? C(255, 40, 40) : C(120, 20, 20), MT_EMIS));
            Part(0.3f, by + hb + hc + 0.12f, cz, 0.5f, 0.14f, 0.3f, Mt(flash ? C(40, 70, 170) : C(70, 110, 255), MT_EMIS));
        }
        Part(0, by + 0.34f, L * 0.5f + 0.035f, W * 0.98f, 0.22f, 0.12f, dark); Part(0, by + 0.34f, -L * 0.5f - 0.035f, W * 0.98f, 0.22f, 0.12f, dark);
    }
    if(det && g_quality>0 && !g_shadowPass && dist<40.f) {
        float y = by+H*.19f;
        Part(0,y+.045f,L*.5f+.045f,W*.40f,.16f,.045f, dark);
        for(int n=-2;n<=2;n++) Part(n*.064f*W,y+.045f,L*.5f+.072f,.016f,.12f,.018f,chrome);
        for(int side=-1;side<=1;side+=2) {
            Part(side*(W*.46f+.06f),by+H*.65f,L*.16f,.19f,.14f,.26f,paint);
            Part(side*(W*.46f+.11f),by+H*.65f,L*.16f-.125f,.12f,.08f,.019f,glass);
        }
    }
    if (g_quality>0 && !g_shadowPass && det && dist<45.f && !van && !tow) {
        float bodyY=by+H*.40f;
        Color seam=Mix(c.col,C(35,33,31),.65f), rubber=C(28,27,25);
        Part(0,bodyY+.012f,L*.37f,W*.78f,.013f,.02f,seam); // bonnet shutline
        Part(0,bodyY+.012f,-L*.38f,W*.78f,.013f,.02f,seam);
        Part(0,by+H*.23f,-L*.5f-.049f,W*.47f,.055f,.025f,chrome);
        for(int side:{-1,1}) {
            float x=side*(W*.5f+.009f);
            Part(x,by+H*.31f,-L*.14f,.014f,.045f,L*.21f,rubber);
            Part(x,by+H*.35f,L*.055f,.026f,.045f,.17f,chrome);
            Part(x,by+H*.35f,-L*.24f,.026f,.045f,.17f,chrome);
            Part(side*W*.39f,by+.14f,-L*.51f,.12f,.075f,.13f,C(66,63,59));
        }
    }
    float ly = by + (van ? H * 0.2f : H * 0.2f);
    Color hl = Mt(C(255, 246, 205), MT_EMIS), tl = Mt(C(205, 26, 26), MT_EMIS);
    Part(-W * 0.34f, ly, L * 0.5f + 0.012f, 0.34f, 0.17f, 0.05f, hl); Part(W * 0.34f, ly, L * 0.5f + 0.012f, 0.34f, 0.17f, 0.05f, hl);
    Part(-W * 0.34f, ly, -L * 0.5f - 0.012f, 0.30f, 0.15f, 0.05f, tl); Part(W * 0.34f, ly, -L * 0.5f - 0.012f, 0.30f, 0.15f, 0.05f, tl);
    if (det) { Part(0, ly - 0.02f, L * 0.5f + 0.03f, 0.5f, 0.12f, 0.02f, C(236, 236, 230)); Part(0, ly - 0.02f, -L * 0.5f - 0.03f, 0.5f, 0.12f, 0.02f, C(236, 236, 230)); (void)chrome; }
    if (g_night > 0.25f && !c.dead && !g_shadowPass && dist < 120.f && c.mode != M_PARK) {      // лучи фар на асфальте
        Part(-W * 0.3f, 0.025f, L * 0.5f + 6.f, 1.7f, 0.01f, 11.f, C(255, 240, 190, 36)); Part(W * 0.3f, 0.025f, L * 0.5f + 6.f, 1.7f, 0.01f, 11.f, C(255, 240, 190, 36));
    }
    rlPopMatrix();
}

static void DrawTree(const Tree& t, float dist) {
    bool det = g_quality>0 && dist < 75.f*DetailScale();
    Color trunk = Fogged(C(92, 66, 44), dist);
    if (t.kind == 0) {
        Color g1 = Mt(Fogged(C(70, 130, 60), dist), MT_FOL), g2 = Mt(Fogged(C(92, 152, 70), dist), MT_FOL), g3 = Mt(Fogged(C(58, 112, 52), dist), MT_FOL);
        if (det) {
            bool detailed = g_quality>0 && !g_shadowPass && dist<(g_quality==2 ? 55.f : 32.f);
            if(detailed) ContactShadow(t.p.x,t.p.y,0,t.h*.95f,t.h*.95f,.65f);
            DrawCylinder(Vector3{t.p.x, 0.f, t.p.y}, 0.16f, 0.27f, t.h * 0.52f, detailed?10:7, trunk);
            DrawSphereEx(Vector3{t.p.x, t.h * 0.62f, t.p.y}, t.h * 0.30f, 5, 7, g1);
            DrawSphereEx(Vector3{t.p.x + t.h * 0.13f, t.h * 0.78f, t.p.y + t.h * 0.05f}, t.h * 0.22f, 5, 6, g2);
            DrawSphereEx(Vector3{t.p.x - t.h * 0.11f, t.h * 0.72f, t.p.y - t.h * 0.1f}, t.h * 0.2f, 5, 6, g3);
            if(detailed) {
                int seed=(int)(t.p.x*19.f+t.p.y*31.f);
                int clusters=g_quality==2?7:4;
                for(int i=0;i<clusters;i++) {
                    float ang=hash01(seed+i*73)*2*PI, r=t.h*(.10f+.13f*hash01(seed+i*31+1));
                    Vector3 cl{t.p.x+cosf(ang)*r,t.h*(.55f+hash01(seed+i*37+2)*.24f),t.p.y+sinf(ang)*r};
                    float size=t.h*(.12f+hash01(seed+i*43+3)*.07f);
                    DrawSphereEx(cl,size,6,9,(i%3==0)?g1:(i%3==1?g2:g3));
                    if(i<3) DrawCylinderEx({t.p.x,t.h*.36f,t.p.y},{cl.x,cl.y-.15f,cl.z},.11f,.038f,6,trunk);
                }
            }
        } else {
            BoxW(t.p.x, t.h * 0.2f, t.p.y, 0, 0.4f, t.h * 0.4f, 0.4f, trunk);
            BoxW(t.p.x, t.h * 0.58f, t.p.y, 0.6f, t.h * 0.5f, t.h * 0.46f, t.h * 0.5f, g1);
            BoxW(t.p.x, t.h * 0.84f, t.p.y, 1.1f, t.h * 0.3f, t.h * 0.3f, t.h * 0.3f, g2);
        }
    } else {
        Color g1 = Mt(Fogged(C(36, 92, 58), dist), MT_FOL), g2 = Mt(Fogged(C(48, 112, 70), dist), MT_FOL);
        if (det) {
            DrawCylinder(Vector3{t.p.x, 0.f, t.p.y}, 0.14f, 0.24f, t.h * 0.3f, 6, trunk);
            DrawCylinder(Vector3{t.p.x, t.h * 0.16f, t.p.y}, 0.f, t.h * 0.26f, t.h * 0.40f, 8, g1);
            DrawCylinder(Vector3{t.p.x, t.h * 0.40f, t.p.y}, 0.f, t.h * 0.20f, t.h * 0.34f, 8, g2);
            DrawCylinder(Vector3{t.p.x, t.h * 0.62f, t.p.y}, 0.f, t.h * 0.14f, t.h * 0.32f, 8, g1);
        } else {
            BoxW(t.p.x, t.h * 0.12f, t.p.y, 0, 0.35f, t.h * 0.24f, 0.35f, trunk);
            BoxW(t.p.x, t.h * 0.38f, t.p.y, 0.3f, t.h * 0.4f, t.h * 0.3f, t.h * 0.4f, g1);
            BoxW(t.p.x, t.h * 0.66f, t.p.y, 0.8f, t.h * 0.28f, t.h * 0.28f, t.h * 0.28f, g2);
        }
    }
}

// ----------------------------------------------------------------------------
//  Текст
// ----------------------------------------------------------------------------
static void Txt(const char* s, float x, float y, float sz, Color c, bool shadow = true) {
    if (shadow) DrawTextEx(g_font, s, Vector2{x + 2, y + 2}, sz, 1, C(0, 0, 0, 170));
    DrawTextEx(g_font, s, Vector2{x, y}, sz, 1, c);
}
static float TxtW(const char* s, float sz) { return MeasureTextEx(g_font, s, sz, 1).x; }
static void TxtC(const char* s, float cx, float y, float sz, Color c, bool sh = true) { Txt(s, cx - TxtW(s, sz) * 0.5f, y, sz, c, sh); }
static void TxtR(const char* s, float rx, float y, float sz, Color c, bool sh = true) { Txt(s, rx - TxtW(s, sz), y, sz, c, sh); }
static std::string Ell(const std::string& s, float maxW, float fs);

// ----------------------------------------------------------------------------
//  Состояние игры
// ----------------------------------------------------------------------------
enum Scene { SC_LOADING, SC_MENU, SC_CONTROLS, SC_SETTINGS, SC_PLAY, SC_WASTED, SC_BUSTED };
static Scene g_scene = SC_LOADING;
static bool g_inGame = false, g_quit = false, g_bigMap = false, g_help = false;
static float g_camYaw = 0, g_camPitch = 0.3f, g_idleT = 0, g_sceneT = 0, g_msgT = 0, g_time = 0;
static char g_msg[160] = "";
static int g_skipMouse = 0;
static Camera3D g_cam;
// GPS and peaceful courier assignments use only the fictional road graph.
// They never change the city simulation or route around police.
static city::Graph g_navGraph;
static city::Route g_navRoute;
static int g_navTarget = -1, g_navStart = -1, g_fuelTarget = -1;
static bool g_delivery = false;
static int g_deliveryReward = 0, g_deliveries = 0;
static float g_navRefresh = 0.f;
static void ResetNavigation() {
    g_navTarget = -1; g_navStart = -1; g_fuelTarget=-1; g_navRoute = {};
    g_delivery = false; g_deliveryReward = 0; g_deliveries = 0;
    g_bigMap = false; g_navRefresh = 0.f;
}
static city::Graph RepairGraph(int omit=-1,bool accountEvents=false) {
    city::Graph graph(nodes.size());
    for(int i=0;i<(int)edges.size();++i) {
        if(i==omit||RoadRepairBlocked(i)||(accountEvents&&i<(int)g_edgeCnt.size()&&g_edgeCnt[i]>0))continue;
        const Edge& e=edges[i];
        graph[e.a].push_back({e.b,e.len});
        graph[e.b].push_back({e.a,e.len});
    }
    return graph;
}
static void BuildNavGraph() {g_navGraph=RepairGraph();}
static bool RoadworkEligible(int i) {
    if(i<0||i>=(int)edges.size()||i==g_lotEdge||EdgeBlocked(i))return false;
    const Edge& e=edges[i];
    if(e.len<45.f||nodes[e.a].border||nodes[e.b].border)return false;
    // Keep fuel outlets accessible, and only close an edge on an existing alternative loop.
    for(const auto& st:g_stations)if(st.valid&&DistSeg(st.p,nodes[e.a].p,nodes[e.b].p,nullptr)<e.hw+19.f)return false;
    return !city::shortestRoute(RepairGraph(i,true),e.a,e.b).nodes.empty();
}
static void UpdateNavigation(float dt);
static void ToggleMap(bool open) {
    g_bigMap = open;
    if (open) EnableCursor();
    else { DisableCursor(); g_skipMouse = 3; }
}
static bool HasWaypoint() { return g_navTarget >= 0 && g_navTarget < (int)nodes.size(); }
static Vector2 NavTargetPos(){return g_fuelTarget>=0&&g_fuelTarget<city::Municipal::stationCount?g_stations[g_fuelTarget].p:nodes[g_navTarget].p;}
static void ToggleMayorPanel(bool open) {
    g_mayorPanel=open;
    if(!open){g_roadworksPanel=false;g_servicesPanel=false;g_servicesNotice.clear();}
    if(open)EnableCursor();
    else {DisableCursor(); g_skipMouse=3;}
}
static Color NavColor() { return C(40, 223, 195); }
static Vector2 NavPlayer() { return pl.car >= 0 ? cars[pl.car].p : pl.p; }
static void RecalculateNavigation() {
    if (!HasWaypoint() || g_navGraph.empty()) { g_navRoute = {}; return; }
    g_navStart = NearestNode(NavPlayer());
    g_navRoute = city::shortestRoute(g_navGraph, g_navStart, g_navTarget);
}
static void ClearWaypoint() {
    g_navTarget = -1; g_navStart = -1; g_fuelTarget=-1; g_navRoute = {}; g_navRefresh = 0;
}
static bool SetWaypoint(int target) {
    if (target < 0 || target >= (int)nodes.size() || nodes[target].border) return false;
    g_navTarget = target; g_fuelTarget=-1; g_navRefresh = 0.f;
    RecalculateNavigation();
    if (g_navRoute.nodes.empty()) { ClearWaypoint(); return false; }
    return true;
}
static float NavDistance() {
    if (!HasWaypoint()) return 0.f;
    if (g_navRoute.nodes.empty()) return Dist(NavPlayer(), nodes[g_navTarget].p);
    return Dist(NavPlayer(), nodes[g_navRoute.nodes.front()].p) + g_navRoute.length + Dist(nodes[g_navTarget].p,NavTargetPos());
}
static int NearestDestination(Vector2 p) {
    int best = -1; float distance = std::numeric_limits<float>::max();
    for (int i = 0; i < (int)nodes.size(); ++i) {
        if (nodes[i].border || nodes[i].adj.empty()) continue;
        float d = Dist(p, nodes[i].p);
        if (d < distance) { distance = d; best = i; }
    }
    return best;
}
static bool SetFuelWaypoint(int station) {
    if(g_delivery||station<0||station>=city::Municipal::stationCount||!g_stations[station].valid)return false;
    if(!SetWaypoint(NearestDestination(g_stations[station].p)))return false;
    g_fuelTarget=station;
    return true;
}
static void Msg(const char* s, float t = 3.f) { snprintf(g_msg, sizeof(g_msg), "%s", s); g_msgT = t; }
static void AddHeat(int stars) {
    if (pl.crimeCd > 0) return;
    pl.crimeCd = 2.5f; pl.wanted = std::min(6, std::max(pl.wanted, 0) + stars); pl.heat = 20.f + 8.f * pl.wanted;
}

static void ComputePlayerDist() {
    g_distP.assign(nodes.size(), 1e9f);
    g_distP[NearestNode(pl.p)] = 0;
    for (size_t it = 0; it < nodes.size(); it++) {
        bool ch = false;
        for (const Edge& e : edges) {
            float da = g_distP[e.a] + e.len, db = g_distP[e.b] + e.len;
            if (da < g_distP[e.b]) { g_distP[e.b] = da; ch = true; }
            if (db < g_distP[e.a]) { g_distP[e.a] = db; ch = true; }
        }
        if (!ch) break;
    }
}

static void ResetPlayer() {
    pl.p = SPAWN; pl.y = 0; pl.vy = 0; pl.yaw = 0.6f; pl.hp = 100; pl.car = -1; pl.wanted = 0; pl.heat = 0; pl.punchT = 0; pl.bustT = 0;
    g_camYaw = 0.6f; g_camPitch = 0.3f;
}
static void ResetFeatures();
static void ResetCity();
static void ResetJobs();
static void NewGame() {
    pl = Player(); ResetPlayer(); pl.money = 0; ResetFeatures();
    g_roadworks.reset(edges.size()); g_roadworksPanel=false; g_roadworkSelected=-1;
    ResetCity(); ResetJobs();
    ResetNavigation(); BuildNavGraph(); g_clockOff = 0;
    g_cityGov=city::Municipal{}; g_cityServices=city::CityServices{}; g_municipalRally=-1; g_municipalRallyGeneration=0; g_servicesPanel=false; g_servicesNotice.clear(); g_mayor=false; g_mayorPanel=false; g_transitTimer=12.f;
    BuildTraffic(); BuildPeds(); BuildPickups();
    ComputePlayerDist();
    g_inGame = true; g_msg[0] = 0; g_time = 0;
    Msg("Добро пожаловать в Липецк! Подойдите к машине и нажмите F", 6.f);
}

// ============================================================================
//  ОРУЖИЕ, ВЗРЫВЫ, СЛУЖБЫ (СКОРАЯ / ПОЖАРНЫЕ / МЧС), БПЛА, КАМЕРЫ, КОРРУПЦИЯ
// ============================================================================
static void HurtPlayer(float amt);
static inline Vector3 operator+(Vector3 a, Vector3 b) { return Vector3{a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vector3 operator-(Vector3 a, Vector3 b) { return Vector3{a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vector3 operator*(Vector3 a, float s) { return Vector3{a.x * s, a.y * s, a.z * s}; }
static inline float Len3(Vector3 a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
static inline Vector3 Norm3(Vector3 a) { float l = Len3(a); return l > 1e-6f ? a * (1.f / l) : Vector3{0.f, 0.f, 1.f}; }
static inline float Dist3(Vector3 a, Vector3 b) { return Len3(a - b); }
struct Officer { Vector2 p{0, 0}; float yaw = 0, anim = 0, hp = 60, timer = 0, shootT = 0, spd = 1.4f; int mode = 0, from = 0, to = 0, side = 1, evt = -1, kind = 0; Vector2 post{0, 0}; float postYaw = 0; };   // mode: 0 патруль, 1 погоня, 2 пост/оцепление, 3 лежит
struct Evt { int id = 0, type = 0; Vector2 c{0, 0}; float r = 48, t = 0, dur = 140, pre = 30, fw = 0; bool active = false, user = false; std::vector<int> peds; };
struct Accident { int id = 0; Vector2 p{0, 0}; int a = -1, b = -1, state = 0, dps = -1; float t = 0, procT = 0; bool culprit = false; };   // state: 0 ждём вызов, 1 ДПС едет, 2 оформляют, 3 конец
static std::vector<Officer> g_off;
static void DamageOfficer(int i, float dmg, bool byPlayer);
static void EventPanic(Vector2 where);
static void AccidentDpsArrived(int carIdx);

struct SecCam { Vector2 p; bool alive; };
struct Fire { Vector2 p; float life; bool claimed, big; };
struct Fx { Vector3 p; float life, maxLife, size; int kind; };
struct Tracer { Vector3 a, b; float life; Color c; };
struct Proj { Vector3 p, v; int kind; float life; bool byPlayer; };
struct Drone { Vector3 p; float yaw, hp, t, ang; int state; };
struct Sms { bool out; std::string text; };
struct Thread { std::string num, name; std::vector<Sms> msgs; bool unread = false; };
struct Reply { int th; std::string text; float t; };

static std::vector<SecCam> g_cams;
static std::vector<Fire> g_fires;
static std::vector<Fx> g_fx;
static std::vector<Tracer> g_tracers;
static std::vector<Proj> g_projs;
static std::vector<Drone> g_drones;
static std::vector<Thread> g_threads;
static std::vector<Reply> g_replies;
static std::string g_notif; static float g_notifT = 0;
static int g_prevWanted = 0; static bool g_sent3 = false, g_sent6 = false;
static float g_shotRepT = 0, g_droneCd = 0, g_svcT = 0;
static int g_pick = 0;        // 0 — нет, 1 — заказать преследование (взятка), 2 — сообщить в полицию
static int g_rayIgnoreCar = -1;
static bool g_phone = false, g_selfie = false; static int g_app = 0; static int g_evtPickType = 0;   // телефон (приложение 5 = камера)
static void UpdatePhoneLogic(float dt);

// ---- оружие ----------------------------------------------------------------
enum { WK_MELEE, WK_GUN, WK_ROCKET, WK_GRENADE, WK_MOLOTOV, WK_MANPADS };
struct Weapon { const char* name; int kind; float dmg, cd; int pel; float spread, range; bool autof; };
static const Weapon WP[12] = {
    {"Кулаки", WK_MELEE, 25, 0.45f, 1, 0, 1.9f, false},      {"Бита", WK_MELEE, 55, 0.6f, 1, 0, 2.4f, false},
    {"Нож", WK_MELEE, 40, 0.35f, 1, 0, 1.8f, false},         {"ПМ", WK_GUN, 22, 0.28f, 1, 0.012f, 90, false},
    {"Дробовик МР-153", WK_GUN, 14, 0.9f, 8, 0.07f, 45, false}, {"ПП «Кедр»", WK_GUN, 14, 0.075f, 1, 0.03f, 70, true},
    {"АК-74", WK_GUN, 24, 0.1f, 1, 0.014f, 220, true},       {"СВД", WK_GUN, 130, 1.1f, 1, 0.0f, 450, false},
    {"РПГ-7", WK_ROCKET, 260, 1.6f, 1, 0, 500, false},       {"Граната РГД-5", WK_GRENADE, 160, 0.8f, 1, 0, 0, false},
    {"Коктейль Молотова", WK_MOLOTOV, 0, 0.8f, 1, 0, 0, false}, {"ПЗРК «Игла»", WK_MANPADS, 240, 2.0f, 1, 0, 700, false}};
static int g_ammo[12]; static int g_wsel = 0; static float g_fireCd = 0;
static const int AMMO_FULL[12] = {-1, -1, -1, 60, 40, 200, 240, 30, 6, 8, 6, 4};

// ---- SMS --------------------------------------------------------------------
static int FindThread(const std::string& num, const std::string& name) {
    for (size_t i = 0; i < g_threads.size(); i++) if (g_threads[i].num == num) return (int)i;
    Thread t; t.num = num; t.name = name.empty() ? num : name; g_threads.push_back(t);
    return (int)g_threads.size() - 1;
}
static void PushSms(const char* from, const char* text) {
    int i = FindThread(from, from);
    g_threads[i].msgs.push_back(Sms{false, text}); g_threads[i].unread = true;
    g_notif = std::string(from) + ": " + text; g_notifT = 6.f;
}

// ---- помощники ----------------------------------------------------------------
static std::vector<float> DistFrom(Vector2 p) {
    std::vector<float> d(nodes.size(), 1e9f);
    d[NearestNode(p)] = 0;
    for (size_t it = 0; it < nodes.size(); it++) {
        bool ch = false;
        for (const Edge& e : edges) {
            float da = d[e.a] + e.len, db = d[e.b] + e.len;
            if (da < d[e.b]) { d[e.b] = da; ch = true; }
            if (db < d[e.a]) { d[e.a] = db; ch = true; }
        }
        if (!ch) break;
    }
    return d;
}
static Vector2 PlayerPos() { return pl.car >= 0 ? cars[pl.car].p : pl.p; }

static void BuildCams() {   // «Безопасный город»: камеры на перекрёстках
    g_cams.clear();
    for (const Node& n : nodes) {
        if (n.adj.size() < 3 || n.border) continue;
        Vector2 p = n.p + Vector2{1.f, 1.f} * ((n.maxhw + 3.5f) * 0.7071f);
        if (PointInAnyBuilding(p, 1.f)) continue;
        g_cams.push_back(SecCam{p, true});
    }
}

// ---- преступления и свидетели ---------------------------------------------------
static bool CamSees(Vector2 p) { for (const SecCam& c : g_cams) if (c.alive && Dist(c.p, p) < 65.f) return true; return false; }
static void Report(int stars, Vector2 where, const char* what) {
    if (CamSees(where)) {
        char b[160]; snprintf(b, sizeof(b), "Камера «Безопасный город» зафиксировала: %s", what); Msg(b, 3.5f);
        AddHeat(stars); return;
    }
    for (const Car& c : cars) if (IsPol(c.type) && c.mode != M_PLAYER && !c.dead && Dist(c.p, where) < 45.f) { AddHeat(stars); return; }
    for (const Officer& o : g_off) if (o.mode != 3 && Dist(o.p, where) < 45.f) { AddHeat(stars); return; }
    for (const Ped& p : peds) if (p.callT > 0 && Dist(p.p, where) < 40.f) return;     // уже звонят
    for (Ped& p : peds) {
        if ((p.state == P_WALK || p.state == P_FLEE) && Dist(p.p, where) < 32.f) {
            p.callT = 4.5f; p.callStars = stars; p.state = P_WALK;
            Msg("Прохожий звонит в полицию! Заставьте его замолчать или скройтесь", 3.5f);
            return;
        }
    }
}
static void OnWantedChanged() {
    if (pl.wanted >= 3 && !g_sent3) { g_sent3 = true; PushSms("112 · МЧС", "Желтый уровень \"Воздушная опасность\" по Липецкой области."); }
    if (pl.wanted >= 6 && !g_sent6) { g_sent6 = true; PushSms("112 · МЧС", "Красный уровень \"Угроза атаки БПЛА\"."); Msg("УГРОЗА АТАКИ БПЛА!", 4.f); }
    if (pl.wanted == 0) { g_sent3 = false; g_sent6 = false; }
}

// ---- урон, взрывы, пожары ---------------------------------------------------------
static void HurtPlayer(float amt) {
    if (amt <= 0) return;
    if (pl.armor > 0) { float ab = std::min(pl.armor, amt * 0.7f); pl.armor -= ab; amt -= ab; }
    pl.hp -= amt; pl.hurtFlash = 0.5f;
}
static void DamagePed(int i, float dmg, Vector2 from, bool byPlayer) {
    Ped& p = peds[i]; if (p.state == P_DEAD) return;
    p.hp -= dmg; p.callT = 0;
    if (p.hp <= 0) {
        p.state = P_DEAD; p.timer = 25.f; p.huntT = 0; p.unatt = 0; p.helped = false;
        if (byPlayer) { pl.money += 30 + Ri(150); pl.kills++; Report(2, p.p, "убийство"); }
    } else {
        if (p.state == P_WALK || p.state == P_EVENT) { p.state = P_FLEE; p.timer = 5.f; p.flee = Norm(p.p - from); }
        if (byPlayer) Report(1, p.p, "нападение на человека");
    }
}
static void Wreck(int i, bool byPlayer);
static void Explode(Vector3 pos, float r, float dmg, bool byPlayer, bool fire, bool big);
static void DamageCar(int i, float dmg, bool byPlayer) {
    Car& c = cars[i]; if (c.dead) return;
    c.hp -= dmg;
    if (byPlayer && c.mode != M_PLAYER) {
        if (IsPol(c.type)) Report(2, c.p, "нападение на полицию");
        else if (c.mode != M_PARK) Report(1, c.p, "стрельба по автомобилю");
    }
    if (c.hp <= 0) Wreck(i, byPlayer);
}
static void Wreck(int i, bool byPlayer) {
    Car& c = cars[i]; if (c.dead) return;
    c.dead = true; c.hp = 0; c.wreckT = 70.f; c.speed = 0; c.targetPed = -1;
    if (i == g_ownCar && g_kasko) { g_kasko = false; pl.money += 15000; PushSms("ЛипецкСтрах", "Страховой случай по КАСКО: выплата 15000 ₽."); }
    if (pl.car == i) {
        pl.p = c.p + Fwd(c.yaw + PI * 0.5f) * 3.2f; pl.car = -1; pl.y = 0; HurtPlayer(45.f);
    }
    c.mode = M_PARK;
    Explode(Vector3{c.p.x, 1.f, c.p.y}, 7.f, 70.f, byPlayer, true, false);
}
static void Explode(Vector3 pos, float r, float dmg, bool byPlayer, bool fire, bool big) {
    g_fx.push_back(Fx{pos, 0.7f, 0.7f, r, 0});
    Vector2 p2{pos.x, pos.z};
    for (size_t i = 0; i < peds.size(); i++) {
        float d = Dist(peds[i].p, p2);
        if (d < r && peds[i].state != P_DEAD) DamagePed((int)i, dmg * (1.f - d / r) * 1.5f, p2, byPlayer);
    }
    for (size_t i = 0; i < cars.size(); i++) {
        float d = Dist(cars[i].p, p2);
        if (d < r + 2.f && !cars[i].dead) DamageCar((int)i, dmg * (1.f - Cl(d / (r + 2.f), 0.f, 1.f)), byPlayer);
    }
    { float d = Dist(PlayerPos(), p2); if (d < r) HurtPlayer(dmg * (1.f - d / r) * 0.8f); }
    for (size_t i = 0; i < g_off.size(); i++) { float d = Dist(g_off[i].p, p2); if (d < r && g_off[i].mode != 3) DamageOfficer((int)i, dmg * (1.f - d / r) * 1.5f, byPlayer); }
    if (byPlayer) EventPanic(p2);
    for (Drone& dr : g_drones) if (Dist3(dr.p, pos) < r + 3.f) dr.hp -= dmg;
    for (SecCam& c : g_cams) if (c.alive && Dist(c.p, p2) < r) c.alive = false;
    if (fire || big) g_fires.push_back(Fire{p2, big ? 40.f : 16.f, false, big});
    if (byPlayer) Report(big ? 3 : 2, p2, "взрыв");
}

// ---- лучи (стрельба) -----------------------------------------------------------------
enum { RH_NONE, RH_GROUND, RH_BLD, RH_PED, RH_CAR, RH_DRONE, RH_CAM, RH_MON, RH_OFF };
struct RayHit { int type = RH_NONE; int idx = -1; Vector3 p{0, 0, 0}; float t = 0; };
static RayHit RayCast(Vector3 o, Vector3 d, float maxD, float startT) {
    RayHit h;
    for (float t = startT; t <= maxD; t += (t < 150.f ? 0.35f : 0.7f)) {
        Vector3 p{o.x + d.x * t, o.y + d.y * t, o.z + d.z * t};
        h.p = p; h.t = t;
        if (p.y < 0.05f) { h.type = RH_GROUND; return h; }
        if (fabsf(p.x) > BX + 80.f || fabsf(p.z) > BZ + 80.f) break;
        for (size_t i = 0; i < peds.size(); i++) {
            const Ped& q = peds[i];
            if (fabsf(q.p.x - p.x) > 0.5f || fabsf(q.p.y - p.z) > 0.5f) continue;
            float top = (q.state == P_DOWN || q.state == P_DEAD) ? 0.5f : 1.95f;
            if (p.y < top && Dist(q.p, Vector2{p.x, p.z}) < 0.48f) { h.type = RH_PED; h.idx = (int)i; return h; }
        }
        for (size_t i = 0; i < g_off.size(); i++) {
            const Officer& q = g_off[i];
            if (fabsf(q.p.x - p.x) > 0.5f || fabsf(q.p.y - p.z) > 0.5f) continue;
            if (p.y < (q.mode == 3 ? 0.5f : 1.95f) && Dist(q.p, Vector2{p.x, p.z}) < 0.48f) { h.type = RH_OFF; h.idx = (int)i; return h; }
        }
        for (size_t i = 0; i < cars.size(); i++) {
            const Car& c = cars[i];
            if ((int)i == g_rayIgnoreCar || fabsf(c.p.x - p.x) > 4.5f || fabsf(c.p.y - p.z) > 4.5f) continue;
            const CarType& T = CT[c.type];
            float dx = p.x - c.p.x, dz = p.z - c.p.y, sy = sinf(c.yaw), cy = cosf(c.yaw);
            float lx = dx * cy - dz * sy, lz = dx * sy + dz * cy;
            if (fabsf(lx) < T.W * 0.5f + 0.1f && fabsf(lz) < T.L * 0.5f + 0.1f && p.y > 0.1f && p.y < T.H + 0.3f) { h.type = RH_CAR; h.idx = (int)i; return h; }
        }
        for (const Building& b : blds) {
            if (fabsf(p.x - b.c.x) > b.r || fabsf(p.z - b.c.y) > b.r) continue;
            if (p.y < b.h && PointInOBB(Vector2{p.x, p.z}, b, 0.f)) { h.type = RH_BLD; return h; }
        }
        if (Dist(Vector2{p.x, p.z}, MON) < 3.f && p.y < 40.f) { h.type = RH_MON; return h; }
        for (size_t i = 0; i < g_drones.size(); i++) if (Dist3(g_drones[i].p, p) < 2.4f) { h.type = RH_DRONE; h.idx = (int)i; return h; }
        for (size_t i = 0; i < g_cams.size(); i++) {
            if (!g_cams[i].alive || fabsf(g_cams[i].p.x - p.x) > 1.f || fabsf(g_cams[i].p.y - p.z) > 1.f) continue;
            if (Dist3(Vector3{g_cams[i].p.x, 6.2f, g_cams[i].p.y}, p) < 0.9f) { h.type = RH_CAM; h.idx = (int)i; return h; }
        }
    }
    h.type = RH_NONE; h.p = Vector3{o.x + d.x * maxD, o.y + d.y * maxD, o.z + d.z * maxD}; h.t = maxD;
    return h;
}

static Vector3 CamDir() { return Norm3(g_cam.target - g_cam.position); }
static Vector3 MuzzlePos() {
    if (pl.car >= 0) { const Car& c = cars[pl.car]; Vector2 f = Fwd(c.yaw); return Vector3{c.p.x + f.x * 1.2f, 1.3f, c.p.y + f.y * 1.2f}; }
    return Vector3{pl.p.x, pl.y + 1.35f, pl.p.y};
}
static void Puff(Vector3 p, Color c) { g_fx.push_back(Fx{p, 0.25f, 0.25f, 0.3f, 1}); (void)c; }

static void ApplyHit(const RayHit& h, float dmg, Vector3 from) {
    switch (h.type) {
    case RH_PED: DamagePed(h.idx, dmg, Vector2{from.x, from.z}, true); break;
    case RH_CAR: DamageCar(h.idx, dmg * 0.7f, true); break;
    case RH_OFF: DamageOfficer(h.idx, dmg, true); break;
    case RH_DRONE: g_drones[h.idx].hp -= dmg; break;
    case RH_CAM: g_cams[h.idx].alive = false; Msg("Камера «Безопасный город» уничтожена", 2.f); Report(1, Vector2{h.p.x, h.p.z}, "вандализм"); break;
    default: break;
    }
    Puff(h.p, WHITE);
}

static void SpawnProj(Vector3 p, Vector3 v, int kind, float life) { g_projs.push_back(Proj{p, v, kind, life, true}); }

static void FireWeapon() {
    const Weapon& w = WP[g_wsel];
    if (g_fireCd > 0) return;
    if (w.kind == WK_MELEE) {
        if (pl.car >= 0) return;
        g_fireCd = w.cd; pl.punchT = 1.f;
        Vector2 fw = Fwd(pl.yaw);
        for (size_t i = 0; i < peds.size(); i++) {
            Ped& p = peds[i]; if (p.state == P_DEAD) continue;
            Vector2 d = p.p - pl.p; float ah = Dot(d, fw);
            if (ah > 0 && ah < w.range && fabsf(Dot(d, RightOf(fw))) < 1.0f) DamagePed((int)i, w.dmg, pl.p, true);
        }
        return;
    }
    if (g_ammo[g_wsel] <= 0) { Msg("Нет патронов! Купите в магазине (телефон → Интернет)", 2.f); g_fireCd = 0.3f; return; }
    g_ammo[g_wsel]--; g_fireCd = w.cd;
    Vector3 cd = CamDir(), mz = MuzzlePos();
    g_rayIgnoreCar = pl.car;
    RayHit aim = RayCast(g_cam.position, cd, 260.f, 3.f);
    Vector3 dir = Norm3(aim.p - mz);
    if (Dist3(aim.p, mz) < 2.f) dir = cd;
    if (w.kind == WK_GUN) {
        for (int k = 0; k < w.pel; k++) {
            Vector3 d = Norm3(dir + Vector3{Rr(-1.f, 1.f), Rr(-1.f, 1.f), Rr(-1.f, 1.f)} * w.spread);
            RayHit h = RayCast(mz, d, w.range, 0.6f);
            g_tracers.push_back(Tracer{mz + d * 1.f, h.p, 0.07f, C(255, 230, 140)});
            ApplyHit(h, w.dmg, mz);
        }
        if (g_shotRepT <= 0) { g_shotRepT = 1.5f; Report(1, PlayerPos(), "стрельба"); }
        EventPanic(PlayerPos());
    } else if (w.kind == WK_ROCKET) SpawnProj(mz, dir * 70.f, WK_ROCKET, 6.f);
    else if (w.kind == WK_MANPADS) SpawnProj(mz, dir * 85.f, WK_MANPADS, 8.f);
    else if (w.kind == WK_GRENADE) SpawnProj(mz, dir * 17.f + Vector3{0, 5.f, 0}, WK_GRENADE, 2.2f);
    else if (w.kind == WK_MOLOTOV) SpawnProj(mz, dir * 15.f + Vector3{0, 5.f, 0}, WK_MOLOTOV, 6.f);
    g_rayIgnoreCar = -1;
}
static void HandleWeapons(float dt) {
    g_fireCd = std::max(0.f, g_fireCd - dt); g_shotRepT = std::max(0.f, g_shotRepT - dt);
    float wh = GetMouseWheelMove();
    if (wh > 0.5f) g_wsel = (g_wsel + 11) % 12; else if (wh < -0.5f) g_wsel = (g_wsel + 1) % 12;
    static const int keys[12] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT, KEY_NINE, KEY_ZERO, KEY_MINUS, KEY_EQUAL};
    for (int i = 0; i < 12; i++) if (IsKeyPressed(keys[i])) g_wsel = i;
    const Weapon& w = WP[g_wsel];
    bool trig = w.autof ? IsMouseButtonDown(MOUSE_BUTTON_LEFT) : IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (trig) FireWeapon();
}
static void UpdateProjs(float dt) {
    for (size_t i = 0; i < g_projs.size();) {
        Proj& q = g_projs[i]; bool dead = false;
        q.life -= dt;
        if (q.kind == WK_GRENADE || q.kind == WK_MOLOTOV) {
            q.v.y -= 14.f * dt;
            Vector3 np = q.p + q.v * dt;
            if (np.y < 0.12f) { np.y = 0.12f; q.v.y = fabsf(q.v.y) * 0.3f; q.v.x *= 0.6f; q.v.z *= 0.6f; if (q.kind == WK_MOLOTOV) dead = true; }
            if (PointInAnyBuilding(Vector2{np.x, np.z}, 0.f) && np.y < 10.f) { q.v.x *= -0.4f; q.v.z *= -0.4f; np = q.p; if (q.kind == WK_MOLOTOV) dead = true; }
            q.p = np;
            if (dead) { Explode(q.p, 5.f, 25.f, true, true, false); }
            else if (q.life <= 0) { if (q.kind == WK_GRENADE) Explode(q.p, 9.f, 170.f, true, false, false); else Explode(q.p, 5.f, 25.f, true, true, false); dead = true; }
        } else {
            if (q.kind == WK_MANPADS && !g_drones.empty()) {
                int bi = 0; float bd = 1e9f;
                for (size_t k = 0; k < g_drones.size(); k++) { float d = Dist3(g_drones[k].p, q.p); if (d < bd) { bd = d; bi = (int)k; } }
                Vector3 want = Norm3(g_drones[bi].p - q.p), cur = Norm3(q.v);
                q.v = Norm3(cur + (want - cur) * Cl(4.f * dt, 0.f, 1.f)) * 85.f;
            }
            float len = Len3(q.v) * dt;
            g_rayIgnoreCar = -1;
            RayHit h = RayCast(q.p, Norm3(q.v), len + 0.5f, 0.f);
            if (h.type != RH_NONE) { Explode(h.p, q.kind == WK_ROCKET ? 11.f : 9.f, q.kind == WK_ROCKET ? 260.f : 240.f, true, false, false); dead = true; }
            else { q.p = q.p + q.v * dt; if (q.life <= 0) { Explode(q.p, 8.f, 120.f, true, false, false); dead = true; } }
            g_tracers.push_back(Tracer{q.p, q.p - Norm3(q.v) * 2.f, 0.08f, C(255, 160, 60)});
        }
        if (dead) g_projs.erase(g_projs.begin() + i); else i++;
    }
    for (size_t i = 0; i < g_tracers.size();) { g_tracers[i].life -= dt; if (g_tracers[i].life <= 0) g_tracers.erase(g_tracers.begin() + i); else i++; }
    for (size_t i = 0; i < g_fx.size();) { g_fx[i].life -= dt; if (g_fx[i].life <= 0) g_fx.erase(g_fx.begin() + i); else i++; }
}
static void UpdateFires(float dt) {
    Vector2 pp = PlayerPos();
    for (size_t i = 0; i < g_fires.size();) {
        Fire& f = g_fires[i]; f.life -= dt;
        if (Dist(pp, f.p) < 3.f && pl.hurtFlash <= 0.f) HurtPlayer(6.f);
        for (size_t k = 0; k < peds.size(); k++) if (peds[k].state != P_DEAD && Dist(peds[k].p, f.p) < 3.f) DamagePed((int)k, 14.f * dt, f.p, false);
        if (f.life <= 0) g_fires.erase(g_fires.begin() + i); else i++;
    }
}

// ---- БПЛА ----------------------------------------------------------------------------
static void UpdateDrones(float dt) {
    Vector2 pp = PlayerPos(); bool want = pl.wanted >= 6;
    g_droneCd -= dt;
    if (want && (int)g_drones.size() < 3 && g_droneCd <= 0.f) {
        float a = Rr(0.f, 2.f * PI);
        g_drones.push_back(Drone{Vector3{pp.x + cosf(a) * 420.f, 75.f, pp.y + sinf(a) * 420.f}, 0.f, 90.f, 0.f, a, 0});
        g_droneCd = 6.f;
    }
    bool anyDive = false; for (const Drone& d : g_drones) if (d.state == 1) anyDive = true;
    for (size_t i = 0; i < g_drones.size();) {
        Drone& d = g_drones[i]; bool rem = false; d.t += dt;
        if (d.hp <= 0) {
            Explode(Vector3{d.p.x, 0.6f, d.p.z}, 9.f, 70.f, false, true, false);
            pl.money += 400; Msg("БПЛА уничтожен! +400 ₽", 2.5f); rem = true;
        } else if (!want) {
            Vector2 f = Fwd(d.yaw); d.p.x += f.x * 40.f * dt; d.p.z += f.y * 40.f * dt; d.p.y += 8.f * dt;
            if (d.t > 14.f) rem = true;
        } else if (d.state == 0) {
            d.ang += 0.4f * dt;
            Vector2 tg = pp + Vector2{cosf(d.ang), sinf(d.ang)} * 100.f, p2{d.p.x, d.p.z}, dd = tg - p2;
            float l = Len(dd), step = std::min(46.f * dt, l);
            if (l > 0.01f) { Vector2 n = dd * (1.f / l); d.p.x += n.x * step; d.p.z += n.y * step; d.yaw = atan2f(n.x, n.y); }
            d.p.y += (70.f - d.p.y) * Cl(1.5f * dt, 0.f, 1.f);
            if (!anyDive && d.t > 7.f) { d.state = 1; d.t = 0; anyDive = true; Msg("БПЛА пикирует на вас!", 2.5f); }
        } else {
            Vector2 lead = pp; if (pl.car >= 0) lead = lead + Fwd(cars[pl.car].yaw) * (cars[pl.car].speed * 0.7f);
            Vector3 tp{lead.x, 1.2f, lead.y}, dv = Norm3(tp - d.p);
            d.p = d.p + dv * (58.f * dt); d.yaw = atan2f(dv.x, dv.z);
            if (Dist3(d.p, tp) < 4.f || d.p.y < 1.f) { Explode(Vector3{d.p.x, 1.f, d.p.z}, 14.f, 140.f, false, false, true); rem = true; }
        }
        if (rem) g_drones.erase(g_drones.begin() + i); else i++;
    }
}

// ---- экстренные службы -----------------------------------------------------------------
static int CountService(int type) { int n = 0; for (const Car& c : cars) if (c.type == type && c.mode == M_EMERG) n++; return n; }
static bool Dispatch(int type, Vector2 dest, int kind, int pedIdx) {
    const int limit=(type>=6&&type<=8)?g_cityServices.capacity(type-6,g_cityGov):2;
    if (CountService(type) >= limit || cars.size() > 170) return false;
    Car c; c.type = type; c.mode = M_EMERG; c.dest = dest; c.destKind = kind; c.targetPed = pedIdx;
    c.col = type == 3 ? C(240, 240, 244) : (type == 6 ? C(240, 240, 242) : (type == 7 ? C(200, 30, 30) : C(236, 120, 30)));
    for (int tries = 0; tries < 30; tries++) { PlaceCarOnRoad(c, true); if (Dist(c.p, dest) < 280.f) break; }      // выезжает не слишком далеко от места вызова
    c.route = DistFrom(dest);
    if (c.route.size() == nodes.size() && c.from >= 0 && c.to >= 0 && c.route[c.to] > c.route[c.from] + 1.f) {      // едем в сторону вызова, а не от него
        Vector2 dir = Norm(nodes[c.to].p - nodes[c.from].p);
        std::swap(c.from, c.to); c.p = c.p - RightOf(dir) * (2.f * c.lane); c.yaw = atan2f(-dir.x, -dir.y);
    }
    cars.push_back(c);
    if(type>=6&&type<=8)g_cityServices.called(type-6);
    return true;
}
static void ServiceAction(Car& c) {
    if(c.type>=6&&c.type<=8)g_cityServices.completed(c.type-6);
    Vector2 pp = PlayerPos();
    if (c.type == 3) { AccidentDpsArrived((int)(&c - &cars[0])); return; }
    if (c.type == 6) {
        if (c.destKind == 1 && c.targetPed >= 0 && c.targetPed < (int)peds.size()) {
            Ped& p = peds[c.targetPed];
            if (p.state == P_DEAD) { MakePed(p); Msg("Скорая увезла погибшего", 2.f); }
            else if (p.state == P_DOWN) { p.state = P_WALK; p.hp = 40; p.helped = false; p.unatt = 0; Msg("Скорая помогла пострадавшему", 2.f); }
        } else if (Dist(pp, c.p) < 22.f) { pl.hp = 100; Msg("Врачи оказали вам помощь: здоровье восстановлено", 3.f); }
    } else if (c.type == 7 || c.type == 8) {
        for (Fire& f : g_fires) if (Dist(f.p, c.p) < 35.f) f.life = 0;
        if (c.type == 8 && Dist(pp, c.p) < 22.f) {
            pl.hp = std::min(100.f, pl.hp + 40.f); pl.armor = std::max(pl.armor, 40.f);
            if (pl.car >= 0) cars[pl.car].hp = 100;
            Msg("МЧС оказал помощь: аптечка, броня, ремонт", 3.f);
        }
    }
}
static void UpdateServices(float dt) {
    g_svcT -= dt; if (g_svcT > 0) return; g_svcT = 2.f;
    Vector2 pp = PlayerPos();
    for (Fire& f : g_fires) {
        if (f.claimed || f.life < 6.f || Dist(f.p, pp) > 400.f) continue;
        if (Dispatch(7, f.p, 2, -1)) { f.claimed = true; if (f.big) Dispatch(8, f.p, 2, -1); }
    }
    for (size_t i = 0; i < peds.size(); i++) {
        Ped& p = peds[i];
        if (p.state != P_DOWN && p.state != P_DEAD) { p.unatt = 0; continue; }
        p.unatt += 2.f;
        if (p.unatt > 8.f && !p.helped && Dist(p.p, pp) < 350.f) { if (Dispatch(6, p.p, 1, (int)i)) { p.helped = true; Msg("К пострадавшему выехала скорая", 2.f); } }
    }
    // лишние служебные машины превращаем в обычные
    int extra = 0; for (const Car& c : cars) if (((c.type >= 6 && c.type <= 8) || c.type == 10) && c.mode == M_TRAFFIC) extra++;
    for (Car& c : cars) if (extra > 3 && ((c.type >= 6 && c.type <= 8) || c.type == 10) && c.mode == M_TRAFFIC && Dist(c.p, pp) > 120.f) { MakeCivil(c); extra--; }
}

// ---- преследование указанного человека, взятки -----------------------------------------------
static void SpawnPoliceFor(int idx) {
    Car c; c.type = 3; c.col = C(240, 240, 244); c.mode = M_CHASE; c.targetPed = idx; PlaceCarOnRoad(c, true); c.speed = 10.f; cars.push_back(c);
}
static void HuntPed(int idx) {
    if (idx < 0 || idx >= (int)peds.size()) return;
    Ped& p = peds[idx]; p.huntT = 60.f; p.state = P_FLEE; p.timer = 3.f; p.callT = 0;
    int n = 0;
    for (Car& c : cars) if (IsPol(c.type) && c.mode == M_TRAFFIC && Dist(c.p, p.p) < 450.f && n < 3) { c.mode = M_CHASE; c.targetPed = idx; c.routeT = 0; n++; }
    while (n < 2 && cars.size() < 170) { SpawnPoliceFor(idx); n++; }
    Msg("Полиция начала преследование указанного человека", 3.f);
}
static void UpdateHunts(float dt) {
    for (size_t i = 0; i < peds.size(); i++) {
        Ped& p = peds[i]; if (p.huntT <= 0) continue;
        p.huntT -= dt;
        bool caught = false;
        if (p.state == P_DEAD) p.huntT = 0;
        for (const Car& c : cars) if (c.mode == M_CHASE && c.targetPed == (int)i && Dist(c.p, p.p) < 6.f) caught = true;
        if (caught) { Msg("Полиция задержала указанного человека", 3.f); p.huntT = 0; MakePed(p); }
        if (p.huntT <= 0) for (Car& c : cars) if (c.mode == M_CHASE && c.targetPed == (int)i) { c.mode = M_TRAFFIC; c.targetPed = -1; }
    }
}
static int BribePrice() { return 2500 * std::max(1, pl.wanted) + (pl.wanted >= 5 ? 4000 : 0); }
static bool BribePolice(bool inPerson) {
    if (pl.wanted <= 0) { Msg("Вы не в розыске", 2.f); return false; }
    if (pl.wanted >= 6) { Msg("Угроза атаки БПЛА — полицейские такое не покрывают!", 3.f); return false; }
    if (inPerson) { bool copNear = false; for (const Car& c : cars) if (IsPol(c.type) && c.mode == M_CHASE && c.targetPed < 0 && Dist(c.p, PlayerPos()) < 25.f) copNear = true; if (!copNear) { Msg("Рядом нет полицейских", 2.f); return false; } }
    int price = BribePrice();
    if (pl.money < price) { char b[96]; snprintf(b, sizeof(b), "Не хватает денег: нужно %d ₽", price); Msg(b, 2.5f); return false; }
    pl.money -= price; pl.wanted = 0; pl.heat = 0; pl.bustT = 0;
    for (Car& c : cars) if (c.mode == M_CHASE && c.targetPed < 0) c.mode = M_TRAFFIC;
    Msg("Полицейский взял деньги — преследование прекращено", 3.f);
    return true;
}

static void ResetFeatures() {
    for (int i = 0; i < 12; i++) g_ammo[i] = AMMO_FULL[i];
    g_wsel = 3; g_fireCd = 0; g_fires.clear(); g_fx.clear(); g_tracers.clear(); g_projs.clear(); g_drones.clear(); g_replies.clear();
    g_threads.clear(); g_notif.clear(); g_notifT = 0; g_prevWanted = 0; g_sent3 = g_sent6 = false; g_pick = 0; g_droneCd = 0; g_svcT = 0;
    FindThread("+7 900 000-00-02", "Капитан Петров (ДПС)");
    g_threads[0].msgs.push_back(Sms{false, "Если проблемы с законом — пиши. Решим вопрос. Не по телефону."});
    for (SecCam& c : g_cams) c.alive = true;
}

// ============================================================================
//  ДПС / ППС (патрули, ДТП, розыск скрывшихся), мероприятия, оцепления
// ============================================================================
static std::vector<Evt> g_evts;
static std::vector<Accident> g_acc;
static int g_evtId = 1, g_accId = 1;
static float g_evtSched = 75.f;
static const char* EVT_NAMES[3] = {"Праздник города", "Митинг", "Концерт"};
static const int EVT_COST[3] = {5000, 3000, 8000};

static void ReattachCar(Car& c) {
    int bi = 0; float bd = 1e9f;
    for (size_t i = 0; i < edges.size(); i++) { float d = DistSeg(c.p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr); if (d < bd) { bd = d; bi = (int)i; } }
    const Edge& e = edges[bi]; bool fwd = Dot(Fwd(c.yaw), e.d) >= 0;
    c.from = fwd ? e.a : e.b; c.to = fwd ? e.b : e.a; c.lane = e.hw * 0.5f; c.stuck = 0;
}
static void ReattachPed(Ped& p) {
    int bi = 0; float bd = 1e9f;
    for (size_t i = 0; i < edges.size(); i++) { float d = DistSeg(p.p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr); if (d < bd) { bd = d; bi = (int)i; } }
    const Edge& e = edges[bi]; bool toB = Dist(p.p, nodes[e.b].p) < Dist(p.p, nodes[e.a].p);
    p.from = toB ? e.a : e.b; p.to = toB ? e.b : e.a; p.state = P_WALK;
}
static void ReattachOfficer(Officer& o) {
    int bi = 0; float bd = 1e9f;
    for (size_t i = 0; i < edges.size(); i++) { float d = DistSeg(o.p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr); if (d < bd) { bd = d; bi = (int)i; } }
    const Edge& e = edges[bi]; bool toB = Dist(o.p, nodes[e.b].p) < Dist(o.p, nodes[e.a].p);
    o.from = toB ? e.a : e.b; o.to = toB ? e.b : e.a; o.mode = 0;
}

// ---- сотрудники на улицах (ППС пешком) --------------------------------------------------------
static void PlaceOfficer(Officer& o) {
    for (int tries = 0; tries < 40; tries++) {
        int ei = Ri((int)edges.size()); const Edge& e = edges[ei];
        if (e.len < 20.f || EdgeBlocked(ei)) continue;
        bool rev = Rf() < 0.5f; int a = rev ? e.b : e.a, b = rev ? e.a : e.b;
        Vector2 pa = nodes[a].p, pb = nodes[b].p, dir = Norm(pb - pa);
        o.side = Rf() < 0.5f ? 1 : -1;
        o.p = pa + (pb - pa) * Rr(0.1f, 0.9f) + RightOf(dir) * ((e.hw + 2.2f) * (float)o.side);
        if (Dist(o.p, pl.p) < 15.f) continue;
        o.from = a; o.to = b; o.yaw = atan2f(dir.x, dir.y); return;
    }
}
static void BuildOfficers() {
    g_off.clear();
    for (int k = 0; k < 5; k++) {
        Officer a; a.kind = 0; PlaceOfficer(a); a.spd = Rr(1.2f, 1.5f);
        Officer b = a; b.p = a.p - Fwd(a.yaw) * 1.7f; g_off.push_back(a); g_off.push_back(b);
    }
}
static void DamageOfficer(int i, float dmg, bool byPlayer) {
    Officer& o = g_off[i]; if (o.mode == 3) return;
    o.hp -= dmg;
    if (o.hp <= 0) { o.mode = 3; o.timer = 30.f; if (byPlayer) { pl.crimeCd = 0; AddHeat(2); Msg("Убийство сотрудника полиции!", 3.f); } }
    else if (byPlayer && pl.wanted == 0) { pl.crimeCd = 0; AddHeat(1); }
}
static void UpdateOfficers(float dt) {
    Vector2 pp = PlayerPos();
    for (size_t i = 0; i < g_off.size(); i++) {
        Officer& o = g_off[i];
        if (o.mode == 3) { o.timer -= dt; if (o.timer <= 0 && o.evt == -1) { o.hp = 60; ReattachOfficer(o); } continue; }
        float dpl = Dist(o.p, pp);
        o.anim += dt * (o.mode == 1 ? 10.f : 5.f);
        if (o.mode == 2) {
            Vector2 d = o.post - o.p; float l = Len(d);
            if (l > 0.6f) { o.p = o.p + d * (1.f / l) * (3.2f * dt); o.yaw = atan2f(d.x, d.y); }
            else { o.yaw += WrapPi(o.postYaw - o.yaw) * Cl(6.f * dt, 0.f, 1.f); o.anim = 0; }
        } else {
            if (pl.wanted > 0 && dpl < 160.f) o.mode = 1; else if (o.mode == 1) ReattachOfficer(o);
            if (o.mode == 1) {
                Vector2 d = pp - o.p; float l = Len(d);
                if (l > 2.f) { o.p = o.p + d * (1.f / l) * (6.4f * dt); o.yaw = atan2f(d.x, d.y); }
            } else {
                Vector2 a = nodes[o.from].p, b = nodes[o.to].p, dir = Norm(b - a);
                Vector2 aim = b + RightOf(dir) * ((LinkHW(o.from, o.to) + 2.2f) * (float)o.side);
                Vector2 d = aim - o.p; float dd = Len(d);
                if (dd < 2.f) {
                    std::vector<int> cand; for (const Link& l : nodes[o.to].adj) if (l.n != o.from && !EdgeBlocked(l.e)) cand.push_back(l.n);
                    int prev = o.from; o.from = o.to; o.to = cand.empty() ? prev : cand[Ri((int)cand.size())];
                } else { Vector2 v = d * (1.f / dd); o.p = o.p + v * (o.spd * dt); o.yaw = atan2f(v.x, v.y); }
            }
        }
        if (pl.wanted >= 2 && dpl < 35.f) {
            o.shootT -= dt;
            if (o.shootT <= 0.f) {
                o.shootT = Rr(0.7f, 1.4f);
                g_tracers.push_back(Tracer{Vector3{o.p.x, 1.3f, o.p.y}, Vector3{pp.x + Rr(-0.6f, 0.6f), 1.2f, pp.y + Rr(-0.6f, 0.6f)}, 0.08f, C(255, 240, 160)});
                if (Rf() < 0.15f + 0.03f * (float)pl.wanted) HurtPlayer(2.f + 0.5f * (float)pl.wanted);
            }
        }
        for (const Building& b : blds) CircleOBB(o.p, 0.4f, b);
        CircleCircle(o.p, 0.4f, MON, MON_R);
        for (const Car& c : cars) if (c.mode != M_PARK && fabsf(c.speed) > 4.f && Dist(c.p, o.p) < 2.0f) { DamageOfficer((int)i, 30.f + fabsf(c.speed) * 4.f, c.mode == M_PLAYER); break; }
    }
}

// ---- ДТП: ДПС оформляет, ищет скрывшихся -----------------------------------------------------------------
static float g_accCd = 0;
static void MaybeAccident(int a, int b, float imp) {
    if (imp < 6.f || a < 0) return;
    if (IsPol(cars[a].type) || cars[a].type >= 6) return;
    if (b >= 0 && (IsPol(cars[b].type) || cars[b].type >= 6)) return;
    bool culprit = (pl.car == a) || (b >= 0 && pl.car == b);
    if (!culprit && (b < 0 || g_accCd > 0 || imp < 8.f)) return;
    if (!culprit) g_accCd = 45.f;
    int active = 0;
    for (const Accident& x : g_acc) { if (x.state < 3) active++; if (x.state < 3 && Dist(x.p, cars[a].p) < 30.f) return; }
    if (active >= 3) return;
    Accident ac; ac.id = g_accId++; ac.p = cars[a].p; ac.a = a; ac.b = b; ac.culprit = culprit;
    g_acc.push_back(ac);
    if (culprit) Msg("ДТП! Дождитесь ДПС, иначе вас объявят в розыск", 4.f);
}
static void AccidentDpsArrived(int carIdx) {
    for (Accident& ac : g_acc) {
        if (ac.dps != carIdx || ac.state != 1) continue;
        ac.state = 2; ac.procT = 22.f;
        Vector2 left = Fwd(cars[carIdx].yaw + PI * 0.5f);
        for (int k = 0; k < 2; k++) {
            Officer o; o.kind = 1; o.p = cars[carIdx].p + left * 2.2f; o.mode = 2; o.evt = -(1000 + ac.id);
            o.post = ac.p + left * (k == 0 ? 3.5f : -3.5f); o.postYaw = atan2f(ac.p.x - o.post.x, ac.p.y - o.post.y);
            if (PointInAnyBuilding(o.post, 0.6f)) o.post = o.p;
            g_off.push_back(o);
        }
    }
}
static void FinishAccident(Accident& ac) {
    ac.state = 3;
    if (ac.a >= 0) cars[ac.a].hold = false;
    if (ac.b >= 0) cars[ac.b].hold = false;
    if (ac.dps >= 0 && ac.dps < (int)cars.size() && cars[ac.dps].mode == M_PARK && cars[ac.dps].destKind == 3) { cars[ac.dps].mode = M_TRAFFIC; cars[ac.dps].destKind = 0; ReattachCar(cars[ac.dps]); }
    int evt = -(1000 + ac.id);
    g_off.erase(std::remove_if(g_off.begin(), g_off.end(), [&](const Officer& o) { return o.evt == evt; }), g_off.end());
}
static void UpdateAccidents(float dt) {
    g_accCd = std::max(0.f, g_accCd - dt);
    Vector2 pp = PlayerPos();
    for (Accident& ac : g_acc) {
        if (ac.state >= 3) continue;
        ac.t += dt;
        if (ac.a >= 0 && pl.car != ac.a && !cars[ac.a].dead && cars[ac.a].mode != M_PARK) cars[ac.a].hold = true;
        if (ac.b >= 0 && pl.car != ac.b && !cars[ac.b].dead && cars[ac.b].mode != M_PARK) cars[ac.b].hold = true;
        if (ac.culprit && Dist(pp, ac.p) > 90.f) {    // скрылся с места ДТП
            pl.crimeCd = 0; AddHeat(2);
            Msg("Вы скрылись с места ДТП — ДПС объявила розыск!", 4.f);
            PushSms("ДПС", "Объявлен розыск водителя, скрывшегося с места ДТП.");
            FinishAccident(ac); continue;
        }
        if (ac.state == 1 && ac.t > 25.f && ac.dps >= 0 && ac.dps < (int)cars.size()) {      // ДПС застряла в пробке — «прибывает» на место
            Car& dc = cars[ac.dps]; dc.p = ac.p + Fwd(cars[ac.a >= 0 ? ac.a : 0].yaw) * -9.f; dc.mode = M_PARK; dc.speed = 0; dc.destKind = 3; dc.route.clear();
            AccidentDpsArrived(ac.dps);
        }
        if (ac.state == 0 && ac.t > 4.f) {
            if (Dispatch(3, ac.p, 3, -1)) { ac.dps = (int)cars.size() - 1; ac.state = 1; }
        } else if (ac.state == 2) {
            ac.procT -= dt;
            if (ac.procT <= 0) {
                if (ac.culprit) { if (g_osago > 0.f) Msg("ДПС оформила ДТП. Ущерб покрыт полисом ОСАГО", 3.5f); else { int f = std::min(pl.money, 1500); pl.money -= f; Msg("ДПС оформила ДТП. Штраф 1500 ₽ (нет ОСАГО)", 3.5f); } }
                else Msg("ДПС оформила ДТП", 2.5f);
                FinishAccident(ac);
            }
        }
    }
    for (size_t i = 0; i < g_acc.size();) { if (g_acc[i].state >= 3) g_acc.erase(g_acc.begin() + i); else i++; }
}

// ---- мероприятия и оцепление ----------------------------------------------------------------------------------
static const float EVT_RB = 90.f;    // радиус перекрытия дорог
static const char* NearestPoi(Vector2 c) {
    Vector2 m = W2M(c); int bi = 0; float bd = 1e9f;
    for (int i = 0; i < NPOIS; i++) { float d = Dist(m, Vector2{POIS[i].px, POIS[i].py}); if (d < bd) { bd = d; bi = i; } }
    return POIS[bi].name;
}
static void PlaceBarrier(Evt& e, int ei, Vector2 p, int nb) {
    const Edge& ed = edges[ei]; float yaw = atan2f(ed.d.x, ed.d.y), hw = ed.hw;
    int nseg = (int)ceilf(2.f * hw / 2.8f); float segW = 2.f * hw / (float)nseg;
    for (int k = 0; k < nseg; k++) {
        Vector2 q = p + RightOf(ed.d) * (-hw + (k + 0.5f) * segW);
        AddBuilding(q.x, q.y, segW + 0.1f, 0.5f, 1.1f, yaw, C(235, 235, 235), 100 + e.id);
    }
    float s = Dot(e.c - p, ed.d) > 0 ? 1.f : -1.f;
    if (cars.size() < 190) {
        Car pc; pc.type = (nb & 1) ? 3 : 9; pc.mode = M_PARK; pc.evt = e.id; pc.col = C(240, 240, 244);
        pc.p = p + ed.d * (4.f * s); pc.yaw = yaw + PI * 0.5f;
        cars.push_back(pc);
    }
    for (int k = 0; k < 2; k++) {
        Officer o; o.kind = k; o.evt = e.id; o.mode = 2;
        float sd = k == 0 ? 1.f : -1.f;
        o.post = p + RightOf(ed.d) * (sd * (hw + 1.4f)) + ed.d * (2.2f * s); o.postYaw = atan2f(-s * ed.d.x, -s * ed.d.y) + PI;
        if (PointInAnyBuilding(o.post, 0.6f)) continue;
        o.p = o.post + ed.d * (-s * 18.f); if (Dist(o.p, pl.p) < 30.f) o.p = o.post;
        g_off.push_back(o);
    }
}
static void ActivateEvent(Evt& e) {
    e.active = true; e.t = 0;
    for (size_t i = 0; i < edges.size(); i++) {
        Vector2 m = (nodes[edges[i].a].p + nodes[edges[i].b].p) * 0.5f;
        if (Dist(m, e.c) < EVT_RB) g_edgeCnt[i]++;
    }
    int nb = 0;
    for (size_t i = 0; i < edges.size() && nb < 10; i++) {
        const Edge& ed = edges[i]; Vector2 a = nodes[ed.a].p;
        bool prevIn = Dist(a, e.c) < EVT_RB;
        for (float s = 2.f; s <= ed.len && nb < 10; s += 2.f) {
            Vector2 q = a + ed.d * s; bool in = Dist(q, e.c) < EVT_RB;
            if (in != prevIn) { PlaceBarrier(e, (int)i, q, nb); nb++; break; }
            prevIn = in;
        }
    }
    int n = std::min(22, (int)(2.f * PI * e.r / 11.f));
    for (int k = 0; k < n; k++) {
        float a = (float)k * 2.f * PI / (float)n; Vector2 pos = e.c + Vector2{sinf(a), cosf(a)} * e.r;
        if (PointInAnyBuilding(pos, 0.6f) || fabsf(pos.x) > BX || fabsf(pos.y) > BZ) continue;
        Officer o; o.kind = k & 1; o.evt = e.id; o.mode = 2; o.post = pos; o.postYaw = a; o.p = pos + Fwd(a) * 25.f;
        if (Dist(o.p, pl.p) < 30.f || PointInAnyBuilding(o.p, 0.6f)) o.p = pos;
        g_off.push_back(o);
    }
    int want = e.type == 1 ? 22 : 28, got = 0;
    for (size_t i = 0; i < peds.size() && got < want; i++) {
        Ped& p = peds[i];
        if (p.state != P_WALK || p.callT > 0 || p.huntT > 0 || Dist(p.p, PlayerPos()) < 40.f) continue;
        float a = Rr(0.f, 2.f * PI), r = Rr(4.f, e.r * 0.6f); Vector2 q = e.c + Vector2{sinf(a), cosf(a)} * r;
        if (PointInAnyBuilding(q, 1.f) || Dist(q, MON) < MON_R + 2.f) continue;
        p.p = q; p.state = P_EVENT; p.yaw = atan2f(e.c.x - q.x, e.c.y - q.y); p.timer = 0;
        e.peds.push_back((int)i); got++;
    }
    char b[160]; snprintf(b, sizeof(b), "%s у «%s»: улицы перекрыты, территория оцеплена", EVT_NAMES[e.type], NearestPoi(e.c)); Msg(b, 4.f);
}
static void DeactivateEvent(Evt& e) {
    for (size_t i = 0; i < edges.size(); i++) {
        Vector2 m = (nodes[edges[i].a].p + nodes[edges[i].b].p) * 0.5f;
        if (Dist(m, e.c) < EVT_RB && g_edgeCnt[i] > 0) g_edgeCnt[i]--;
    }
    int bk = 100 + e.id;
    blds.erase(std::remove_if(blds.begin(), blds.end(), [&](const Building& b) { return b.kind == bk; }), blds.end());
    for (Car& c : cars) if (c.evt == e.id) { c.evt = -1; if (!c.dead) { c.mode = M_TRAFFIC; ReattachCar(c); } }
    g_off.erase(std::remove_if(g_off.begin(), g_off.end(), [&](const Officer& o) { return o.evt == e.id; }), g_off.end());
    for (int i : e.peds) if (i >= 0 && i < (int)peds.size() && peds[i].state == P_EVENT) ReattachPed(peds[i]);
    e.active = false;
}
static bool CreateEvent(int type, Vector2 c, bool user) {
    if (PointInAnyBuilding(c, 2.f) || RoadMargin(c, nullptr) > 40.f) c = nodes[NearestNode(c)].p;
    for (const Evt& x : g_evts) if (Dist(x.c, c) < 160.f) { if (user) Msg("Рядом уже проходит мероприятие", 2.5f); return false; }
    if (g_evts.size() >= 2) { if (user) Msg("В городе уже идут мероприятия", 2.5f); return false; }
    Evt e; e.id = g_evtId++; e.type = type; e.c = c; e.r = 48.f; e.dur = user ? 150.f : 140.f; e.pre = user ? 8.f : 30.f; e.user = user;
    g_evts.push_back(e);
    char b[200];
    if (user) { snprintf(b, sizeof(b), "Заявка согласована: «%s». Через %d с полиция оцепит территорию", EVT_NAMES[type], (int)e.pre); Msg(b, 4.f); }
    else {
        snprintf(b, sizeof(b), "Через 30 секунд в районе «%s»: %s. Движение ограничено, территорию оцепят ДПС и ППС.", NearestPoi(c), EVT_NAMES[type]);
        PushSms("Администрация Липецка", b);
    }
    return true;
}
static void EventPanic(Vector2 where) {
    for (Evt& e : g_evts) {
        if (!e.active || Dist(e.c, where) > e.r + 30.f) continue;
        for (int i : e.peds) if (i >= 0 && i < (int)peds.size() && peds[i].state == P_EVENT) { peds[i].state = P_FLEE; peds[i].timer = 6.f; peds[i].flee = Norm(peds[i].p - where); }
        e.t = std::max(e.t, e.dur - 5.f);
    }
}
static void UpdateEvents(float dt) {
    g_evtSched -= dt;
    if (g_evtSched <= 0.f) {
        g_evtSched = Rr(170.f, 280.f);
        if (g_evts.empty()) {
            Vector2 c = MON;
            if (Rf() > 0.4f) { for (int tries = 0; tries < 30; tries++) { const Node& n = nodes[Ri((int)nodes.size())]; if (!n.border && n.adj.size() >= 2) { c = n.p; break; } } }
            CreateEvent(Ri(3), c, false);
        }
    }
    for (size_t i = 0; i < g_evts.size();) {
        Evt& e = g_evts[i];
        if (!e.active) { e.pre -= dt; if (e.pre <= 0) ActivateEvent(e); i++; continue; }
        e.t += dt;
        if (e.type != 1) { e.fw -= dt; if (e.fw <= 0) { e.fw = Rr(1.5f, 3.f); g_fx.push_back(Fx{Vector3{e.c.x + Rr(-25.f, 25.f), Rr(35.f, 55.f), e.c.y + Rr(-25.f, 25.f)}, 1.3f, 1.3f, (float)Ri(5), 2}); } }
        if (e.t >= e.dur) { DeactivateEvent(e); g_evts.erase(g_evts.begin() + i); continue; }
        i++;
    }
}
static void ResetCity() {
    for (Evt& e : g_evts) if (e.active) DeactivateEvent(e);
    g_evts.clear(); g_acc.clear(); g_evtSched = 75.f;
    blds.erase(std::remove_if(blds.begin(), blds.end(), [](const Building& b) { return b.kind >= 100; }), blds.end());
    g_edgeCnt.assign(edges.size(), 0);
    if (g_lotEdge >= 0) g_edgeCnt[g_lotEdge] = 1000;
    BuildOfficers();
}

// ============================================================================
//  РАБОТА (скорая / пожарная / ДПС / ППС), проверка документов, эвакуатор, страховка
// ============================================================================
enum { JOB_NONE = 0, JOB_AMB = 1, JOB_FIRE = 2, JOB_DPS = 3, JOB_PPS = 4 };
static const char* JOB_NAMES[5] = {"Безработный", "Фельдшер скорой помощи", "Пожарный", "Инспектор ДПС", "Сотрудник ППС"};
static const char* JOB_SHORT[5] = {"", "Скорая помощь", "Пожарная охрана", "ДПС", "ППС"};
static const int JOB_CAR[5] = {0, 6, 7, 3, 9};
enum { TK_NONE = 0, TK_TREAT, TK_FIRE, TK_ACC, TK_SPEEDER, TK_THIEF, TK_SUSPECT };
struct JobTask { int kind = TK_NONE; Vector2 pos{0, 0}; int ref = -1, ref2 = -1; float t = 0, limit = 120, prog = 0; int reward = 0; bool active = false; char text[192] = {0}; };
struct DocCheck { bool open = false; int kind = 0, idx = -1, flags = 0; char name[64] = {0}, plate[24] = {0}; };
struct PCheck { int state = 0; float t = 0, cd = 80.f, stopT = 0; int car = -1; bool foot = false; };
static int g_job = JOB_NONE; static bool g_duty = false;
static JobTask g_task; static float g_taskCd = 8.f;
static int g_shiftEarn = 0, g_shiftDone = 0, g_jobDoneTotal = 0;
static DocCheck g_doc; static PCheck g_pc;
static float g_illegalT = 0.f, g_towT = 0.f; static bool g_towWarned = false;
static int g_lotUsed = 0;
enum { DF_LICENSE = 1, DF_INSUR = 2, DF_STOLEN = 4, DF_DRUNK = 8, DF_WANTED = 16 };
static const char* SURNAMES[] = {"Иванов", "Петров", "Сидоров", "Кузнецов", "Попов", "Соколов", "Лебедев", "Козлов", "Новиков", "Морозов", "Волков", "Орлов"};

static void LookFor(Color& shirt, Color& pants, Color& jacket) {      // форма игрока на смене
    shirt = C(120, 120, 126); pants = C(57, 57, 51); jacket = C(96, 70, 50);
    if (!g_duty) return;
    if (g_job == JOB_AMB) { jacket = C(232, 96, 44); shirt = C(240, 240, 240); pants = C(40, 50, 70); }
    else if (g_job == JOB_FIRE) { jacket = C(196, 168, 46); shirt = C(200, 170, 50); pants = C(46, 46, 52); }
    else if (g_job == JOB_DPS) { jacket = C(44, 68, 128); shirt = C(205, 225, 70); pants = C(30, 34, 52); }
    else if (g_job == JOB_PPS) { jacket = C(44, 68, 128); shirt = C(120, 140, 190); pants = C(30, 34, 52); }
}
static void MakePlate(char* o, size_t n, int seed) {
    static const char L[] = "ABEKMHOPCTYX"; unsigned x = (unsigned)seed * 2654435761u + 12345u;
    snprintf(o, n, "%c%03d%c%c 48", L[(x >> 3) % 12], (int)((x >> 8) % 1000), L[(x >> 15) % 12], L[(x >> 20) % 12]);
}
static int RollFlags(unsigned seed, bool isCar) {
    unsigned x = seed * 2654435761u + 97u; x ^= x >> 13; x *= 2246822519u; x ^= x >> 15; int f = 0;
    float r1 = (x & 1023) / 1023.f, r2 = ((x >> 10) & 1023) / 1023.f, r3 = ((x >> 20) & 1023) / 1023.f;
    if (r1 < 0.10f) f |= DF_LICENSE;
    if (isCar && r2 < 0.22f) f |= DF_INSUR;
    if (isCar && r3 < 0.06f) f |= DF_STOLEN;
    if (((x >> 5) & 255) < 13) f |= DF_DRUNK;
    if (((x >> 12) & 255) < 14) f |= DF_WANTED;
    return f;
}

// ---- страховка -------------------------------------------------------------------------------------------
static void BuyOsago() { if (pl.money < 3000) { Msg("Не хватает денег: ОСАГО 3000 ₽", 2.f); return; } pl.money -= 3000; g_osago = std::min(g_osago + 1200.f, 3600.f); PushSms("ЛипецкСтрах", "Полис ОСАГО оформлен на 20 минут. Хорошей дороги!"); }
static void BuyKasko() { if (g_kasko) { Msg("КАСКО уже оформлено", 2.f); return; } if (pl.money < 9000) { Msg("Не хватает денег: КАСКО 9000 ₽", 2.f); return; } pl.money -= 9000; g_kasko = true; PushSms("ЛипецкСтрах", "Полис КАСКО оформлен. Выплата 15000 ₽ при уничтожении вашего автомобиля."); }

// ---- штрафстоянка и эвакуатор ------------------------------------------------------------------------
static bool TowArrive(Car& c) {
    if (c.destKind == 4) {
        if (c.tow < 0 || c.tow >= (int)cars.size() || cars[c.tow].mode == M_PLAYER || Dist(cars[c.tow].p, c.p) > 22.f) { c.tow = -1; return false; }
        Car& t = cars[c.tow]; c.carrying = c.tow; t.hold = true; t.speed = 0; t.mode = M_PARK; t.lift = 1.15f;
        if (c.tow == g_ownCar) {
            char b[200]; snprintf(b, sizeof(b), "Ваш автомобиль («%s») эвакуируется на штрафстоянку. Выдача — 2000 ₽ (метка на карте).", CT[t.type].name);
            PushSms("Эвакуатор", b);
        }
        c.destKind = 5; c.dest = g_lotPos; c.route = DistFrom(g_lotPos); c.work = 0; return true;
    }
    if (c.destKind == 5) {
        if (c.carrying >= 0 && c.carrying < (int)cars.size()) {
            Car& t = cars[c.carrying]; t.lift = 0.f; t.hold = false;
            bool own = (c.carrying == g_ownCar);
            if (own || t.mode == M_PARK) {
                int slot = g_lotUsed++ % 15; Vector2 lc = M2W(508, 330);
                t.p = Vector2{lc.x - 20.f + (slot % 5) * 10.f, lc.y - 12.f + (slot / 5) * 12.f}; t.yaw = PI * 0.5f; t.speed = 0; t.mode = M_PARK;
                if (own) { t.impound = true; t.serviced = c.callTow; if (t.dead) { t.dead = false; t.hp = 100; } }
                else { t.dead = false; t.hp = 100; MakeCivil(t); t.mode = M_TRAFFIC; PlaceCarOnRoad(t, true); }
            }
            c.carrying = -1;
        }
        c.destKind = 0; return false;
    }
    return false;
}
static bool DispatchTow(int target) {
    if (target < 0 || target >= (int)cars.size() || !Dispatch(10, cars[target].p, 4, -1)) return false;
    cars.back().tow = target; return true;
}
static void UpdateTow(float dt) {
    g_towT -= dt; if (g_towT > 0) return; g_towT = 2.f;
    Vector2 pp = PlayerPos();
    // машина игрока на запрещённой стоянке
    if (g_ownCar >= 0 && g_ownCar < (int)cars.size() && pl.car != g_ownCar) {
        Car& oc = cars[g_ownCar];
        if (!oc.impound && oc.mode == M_PARK && oc.lift == 0.f && Dist(oc.p, pp) > 25.f) {
            int bi = 0; float bd = 1e9f;
            for (size_t i = 0; i < edges.size(); i++) { float d = DistSeg(oc.p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr); if (d < bd) { bd = d; bi = (int)i; } }
            bool illegal = bd < edges[bi].hw + 0.6f && (edges[bi].cls == 1 || EdgeBlocked(bi));
            if (illegal) {
                g_illegalT += 2.f;
                if (g_illegalT > 10.f && !g_towWarned) { g_towWarned = true; PushSms("Эвакуатор", "Ваш автомобиль припаркован в запрещённом месте. Через 15 секунд он будет эвакуирован."); }
                if (g_illegalT > 25.f) { if (DispatchTow(g_ownCar)) g_illegalT = -60.f; }
            } else { g_illegalT = 0; g_towWarned = false; }
        } else if (oc.mode != M_PARK) g_illegalT = 0;
    }
    // обломки и машины в зоне оцепления
    for (size_t i = 0; i < cars.size(); i++) {
        Car& c = cars[i];
        if ((int)i == pl.car || c.mode != M_PARK || c.lift != 0.f || c.impound || Dist(c.p, pp) > 300.f) continue;
        bool wreck = c.dead && c.wreckT < 48.f;
        bool zone = false;
        if (!wreck && !c.dead && (int)i != g_ownCar) for (const Evt& e : g_evts) if (e.active && Dist(e.c, c.p) < EVT_RB) zone = true;
        if (!(wreck || zone)) continue;
        bool busy = false; for (const Car& t : cars) if (t.type == 10 && t.tow == (int)i) busy = true;
        if (busy) continue;
        if (DispatchTow((int)i)) break;
    }
}

// ---- проверка документов (полномочия ДПС / ППС) ---------------------------------------------------------------------
static void OpenDoc(int kind, int idx) {
    g_doc.open = true; g_doc.kind = kind; g_doc.idx = idx;
    if (kind == 0) {
        Car& c = cars[idx]; if (c.doc < 0) c.doc = RollFlags((unsigned)idx * 7 + 3, true) | (c.violator ? (Rf() < 0.5f ? DF_LICENSE : DF_INSUR) : 0);
        g_doc.flags = c.doc; MakePlate(g_doc.plate, sizeof(g_doc.plate), idx * 31 + 5);
        snprintf(g_doc.name, sizeof(g_doc.name), "%s %s", NAMES[(idx * 5) % NNAMES], SURNAMES[(idx * 3) % 12]);
    } else {
        Ped& p = peds[idx]; if (p.doc < 0) p.doc = RollFlags((unsigned)idx * 11 + 1, false) | (p.thief ? DF_WANTED : 0);
        g_doc.flags = p.doc; g_doc.plate[0] = 0; snprintf(g_doc.name, sizeof(g_doc.name), "%s %s", NAMES[p.nameIdx], SURNAMES[(idx * 7) % 12]);
    }
}
static void DocDecide(int action) {       // 0 — отпустить, 1 — штраф, 2 — задержать
    int fl = g_doc.flags; bool crim = (fl & (DF_STOLEN | DF_DRUNK | DF_WANTED)) != 0, viol = (fl & (DF_LICENSE | DF_INSUR)) != 0;
    int reward = 0; const char* msg = "";
    if (crim) { if (action == 2) { reward = 1000; msg = "Правильно: нарушитель задержан. +1000 ₽"; } else { reward = 0; msg = "Преступник ушёл! Нужно было задержать."; } }
    else if (viol) { if (action == 1) { reward = 450; msg = "Составлен протокол. +450 ₽"; } else if (action == 2) { reward = -800; msg = "Задержан без оснований — жалоба. −800 ₽"; } else msg = "Нарушение осталось без последствий."; }
    else { if (action == 0) { reward = 120; msg = "Документы в порядке. +120 ₽"; } else { reward = -800; msg = "Штраф/задержание без оснований — жалоба. −800 ₽"; } }
    int kind = g_doc.kind, idx = g_doc.idx; g_doc.open = false;
    if (reward < 0) pl.money -= std::min(pl.money, -reward); else { pl.money += reward; g_shiftEarn += reward; }
    Msg(msg, 3.f);
    bool taskHit = g_task.active && ((kind == 0 && g_task.ref == idx && (g_task.kind == TK_SPEEDER)) || (kind == 1 && g_task.ref == idx && (g_task.kind == TK_SUSPECT || g_task.kind == TK_THIEF)));
    if (kind == 0 && idx >= 0 && idx < (int)cars.size()) {
        Car& c = cars[idx]; c.pull = false; c.hold = false; c.violator = false; c.doc = -1;
        if (action == 2) { MakeCivil(c); c.mode = M_TRAFFIC; PlaceCarOnRoad(c, true); } else { c.mode = M_TRAFFIC; ReattachCar(c); }
    } else if (kind == 1 && idx >= 0 && idx < (int)peds.size()) {
        Ped& p = peds[idx]; p.thief = false; p.doc = -1; if (action == 2) MakePed(p); else ReattachPed(p);
    }
    if (taskHit) { pl.money += g_task.reward; g_shiftEarn += g_task.reward; g_shiftDone++; g_jobDoneTotal++; char b[96]; snprintf(b, sizeof(b), "Вызов выполнен! +%d ₽", g_task.reward); Msg(b, 3.f); g_task.active = false; g_taskCd = Rr(10.f, 18.f); }
}
static void AuthorityInput() {
    if (!g_duty || (g_job != JOB_DPS && g_job != JOB_PPS)) { g_doc.open = false; return; }
    if (g_doc.open) {
        if (IsKeyPressed(KEY_ONE)) DocDecide(0); else if (IsKeyPressed(KEY_TWO)) DocDecide(1); else if (IsKeyPressed(KEY_THREE)) DocDecide(2);
        return;
    }
    if (!IsKeyPressed(KEY_E)) return;
    g_rayIgnoreCar = pl.car; RayHit h = RayCast(g_cam.position, CamDir(), 30.f, 3.f); g_rayIgnoreCar = -1;
    if (h.type == RH_CAR) {
        Car& c = cars[h.idx];
        if (IsPol(c.type) || c.type >= 6 || c.dead) { Msg("Служебный транспорт проверке не подлежит", 2.f); return; }
        if (c.hold && !c.pull && Dist(c.p, PlayerPos()) < 7.f) { OpenDoc(0, h.idx); return; }
        if (c.mode == M_TRAFFIC) { c.pull = true; Msg("Водителю подан сигнал остановиться", 2.f); return; }
        if (c.mode == M_PARK && Dist(c.p, PlayerPos()) < 7.f) { OpenDoc(0, h.idx); return; }
        Msg("Подойдите к остановленной машине (до 7 м) и нажмите E", 2.5f);
    } else if (h.type == RH_PED) {
        Ped& p = peds[h.idx];
        if (Dist(p.p, PlayerPos()) > 4.5f) { Msg("Подойдите ближе (до 4 м)", 2.f); return; }
        if (p.thief && g_job == JOB_PPS) { if (g_task.active && g_task.kind == TK_THIEF && g_task.ref == h.idx) { OpenDoc(1, h.idx); return; } }
        if (p.state == P_WALK || p.state == P_EVENT || (p.thief)) { p.state = P_EVENT; p.timer = 30.f; p.yaw = atan2f(PlayerPos().x - p.p.x, PlayerPos().y - p.p.y); OpenDoc(1, h.idx); }
    }
}
static void UpdatePullCars(float dt) {
    for (Car& c : cars) {
        if (!c.pull) continue;
        c.speed -= c.speed * Cl(2.6f * dt, 0.f, 1.f) + 3.f * dt * (c.speed > 0 ? 1.f : 0.f);
        if (c.speed < 0.f) c.speed = 0.f;
        c.p = c.p + Fwd(c.yaw) * (c.speed * dt);
        if (c.speed < 0.4f) { c.pull = false; c.hold = true; c.speed = 0; }
    }
}

// ---- проверка документов у игрока (патрули ДПС/ППС) -----------------------------------------------------------------
static void CancelCheck(bool disobey) {
    g_off.erase(std::remove_if(g_off.begin(), g_off.end(), [](const Officer& o) { return o.evt == -5; }), g_off.end());
    if (g_pc.car >= 0 && g_pc.car < (int)cars.size()) { Car& c = cars[g_pc.car]; c.evt = -1; c.mode = M_TRAFFIC; ReattachCar(c); }
    g_pc.state = 0; g_pc.car = -1; g_pc.cd = Rr(90.f, 160.f);
    if (disobey) { pl.crimeCd = 0; AddHeat(1); Msg("Неповиновение сотруднику полиции — вы в розыске!", 3.5f); }
}
static void UpdatePlayerCheck(float dt) {
    Vector2 pp = PlayerPos(); g_pc.cd -= dt;
    if (g_pc.state == 0) {
        bool busy = g_duty || pl.wanted > 0 || !g_evts.empty() || g_phone || !g_acc.empty() || g_doc.open;
        if (g_pc.cd > 0 || busy) return;
        if (pl.car >= 0 && fabsf(cars[pl.car].speed) > 6.f && !IsPol(cars[pl.car].type)) {
            Vector2 f = Fwd(cars[pl.car].yaw), tgt = pp + f * 85.f; int bi = 0; float bd = 1e9f, bt = 0;
            for (size_t i = 0; i < edges.size(); i++) { float t; float d = DistSeg(tgt, nodes[edges[i].a].p, nodes[edges[i].b].p, &t); if (d < bd) { bd = d; bi = (int)i; bt = t; } }
            const Edge& e = edges[bi];
            if (bd > 30.f || EdgeBlocked(bi) || e.len < 40.f) { g_pc.cd = 12.f; return; }
            Vector2 pos = nodes[e.a].p + (nodes[e.b].p - nodes[e.a].p) * bt;
            Car pc; pc.type = Rf() < 0.5f ? 3 : 9; pc.col = C(240, 240, 244); pc.mode = M_PARK; pc.evt = -5;
            pc.p = pos + RightOf(e.d) * (e.hw - 1.4f); pc.yaw = atan2f(e.d.x, e.d.y);
            if (cars.size() > 190) { g_pc.cd = 20.f; return; }
            cars.push_back(pc); g_pc.car = (int)cars.size() - 1;
            Officer o; o.kind = pc.type == 3 ? 1 : 0; o.evt = -5; o.mode = 2; o.p = pos + RightOf(e.d) * (e.hw - 3.2f); o.post = o.p; o.postYaw = atan2f(-f.x, -f.y);
            g_off.push_back(o);
            g_pc.state = 1; g_pc.t = 16.f; g_pc.foot = false; g_pc.stopT = 0.f;
            Msg(pc.type == 3 ? "ДПС: остановитесь для проверки документов!" : "ППС: остановитесь для проверки документов!", 4.f);
        } else if (pl.car < 0) {
            for (Officer& o : g_off) if (o.mode == 0 && o.evt == -1 && Dist(o.p, pp) < 7.f) {
                o.evt = -5; o.mode = 2; o.post = pp + Fwd(o.yaw) * 1.9f; o.postYaw = atan2f(pp.x - o.post.x, pp.y - o.post.y);
                g_pc.state = 2; g_pc.t = 6.f; g_pc.foot = true; Msg("ППС: предъявите документы. Не двигайтесь!", 3.5f); break;
            }
            if (g_pc.state == 0) g_pc.cd = 6.f;
        } else g_pc.cd = 5.f;
        return;
    }
    Officer* o = nullptr; for (Officer& q : g_off) if (q.evt == -5) { o = &q; break; }
    if (!o) { g_pc.state = 0; g_pc.cd = 60.f; return; }
    float d = Dist(pp, o->p); g_pc.t -= dt;
    if (g_pc.state == 1) {
        float spd = pl.car >= 0 ? fabsf(cars[pl.car].speed) : 0.f;
        Vector2 pf = Fwd(pl.car >= 0 ? cars[pl.car].yaw : pl.yaw);
        g_pc.stopT = spd < 2.5f ? g_pc.stopT + dt : 0.f;
        if (g_pc.stopT > 1.0f) {
            if (d > 18.f && g_pc.car >= 0) {      // наряд подъезжает к остановившемуся водителю
                o->p = pp + Fwd(pl.car >= 0 ? cars[pl.car].yaw : pl.yaw) * 3.5f + RightOf(Fwd(pl.car >= 0 ? cars[pl.car].yaw : pl.yaw)) * 2.2f; o->post = o->p;
                cars[g_pc.car].p = pp + Fwd(pl.car >= 0 ? cars[pl.car].yaw : pl.yaw) * 11.f; cars[g_pc.car].yaw = pl.car >= 0 ? cars[pl.car].yaw : pl.yaw;
            }
            g_pc.state = 2; g_pc.t = 6.f; Msg("Проверка документов...", 2.f);
        }
        else if (g_pc.t <= 0 || (Dot(pp - o->p, pf) > 8.f && d < 40.f)) CancelCheck(true);
    } else {
        if (d > (g_pc.foot ? 10.f : 24.f) || (pl.wanted > 0)) { CancelCheck(pl.wanted == 0); return; }
        if (g_pc.t <= 0) {
            if (!g_pc.foot && g_osago <= 0.f) { int f = std::min(pl.money, 2000); pl.money -= f; Msg("Штраф 2000 ₽: нет полиса ОСАГО. Оформите на сайте «ЛипецкСтрах» (телефон → Интернет)", 4.5f); }
            else Msg("Документы в порядке. Счастливого пути!", 3.f);
            CancelCheck(false);
        }
    }
}

// ---- работа: вызовы и смены ------------------------------------------------------------------------------------------------
static bool PickPed(float rmin, float rmax, int& out) {
    Vector2 pp = PlayerPos();
    for (int tries = 0; tries < 60; tries++) {
        int i = Ri((int)peds.size()); const Ped& p = peds[i]; float d = Dist(p.p, pp);
        if (p.state == P_WALK && p.callT <= 0 && p.huntT <= 0 && d > rmin && d < rmax) { out = i; return true; }
    }
    return false;
}
static int PickTrafficCar(float rmin, float rmax, int avoid) {
    Vector2 pp = PlayerPos();
    for (int tries = 0; tries < 80; tries++) {
        int i = Ri((int)cars.size()); const Car& c = cars[i];
        if (i != avoid && c.mode == M_TRAFFIC && !IsPol(c.type) && c.type < 6 && !c.hold && !c.dead && Dist(c.p, pp) > rmin && Dist(c.p, pp) < rmax) return i;
    }
    return -1;
}
static void EndTask(bool ok, const char* why) {
    if (!g_task.active) return;
    if (!ok) {
        if (g_task.kind == TK_TREAT && g_task.ref >= 0 && g_task.ref < (int)peds.size()) { Ped& p = peds[g_task.ref]; if (p.state == P_DOWN) { p.helped = false; } }
        if (g_task.kind == TK_ACC) { if (g_task.ref >= 0) cars[g_task.ref].hold = false; if (g_task.ref2 >= 0) cars[g_task.ref2].hold = false; }
        if (g_task.kind == TK_THIEF && g_task.ref >= 0 && g_task.ref < (int)peds.size()) { peds[g_task.ref].thief = false; peds[g_task.ref].state = P_FLEE; peds[g_task.ref].timer = 4.f; }
        if (g_task.kind == TK_SPEEDER && g_task.ref >= 0 && g_task.ref < (int)cars.size()) cars[g_task.ref].violator = false;
        Msg(why, 3.f);
    }
    g_task.active = false; g_taskCd = Rr(12.f, 22.f);
}
static void NewTask() {
    JobTask t; t.active = true; t.t = 0; t.prog = 0;
    Vector2 pp = PlayerPos();
    if (g_job == JOB_AMB) {
        int i; if (!PickPed(90.f, 320.f, i)) { g_taskCd = 4.f; return; }
        Ped& p = peds[i]; p.state = P_DOWN; p.timer = 170.f; p.hp = 20.f; p.helped = true; p.unatt = 0;
        t.kind = TK_TREAT; t.ref = i; t.pos = p.p; t.limit = 150.f; t.reward = 900; snprintf(t.text, sizeof(t.text), "Вызов скорой: пострадавший. Подойдите пешком и окажите помощь");
    } else if (g_job == JOB_FIRE) {
        for (int tries = 0; tries < 40; tries++) {
            const Edge& e = edges[Ri((int)edges.size())]; Vector2 q = nodes[e.a].p + e.d * (e.len * Rr(0.2f, 0.8f)) + RightOf(e.d) * (e.hw + 4.f);
            float d = Dist(q, pp); if (d < 100.f || d > 330.f || PointInAnyBuilding(q, 1.f)) continue;
            g_fires.push_back(Fire{q, 75.f, true, false}); t.kind = TK_FIRE; t.pos = q; t.limit = 120.f; t.reward = 1100;
            snprintf(t.text, sizeof(t.text), "Вызов пожарной: возгорание. Тушите из шланга (ЛКМ)"); break;
        }
        if (t.kind == TK_NONE) { g_taskCd = 4.f; return; }
    } else if (g_job == JOB_DPS) {
        if (Rf() < 0.5f) {
            int a = PickTrafficCar(120.f, 320.f, -1), b = PickTrafficCar(150.f, 1000.f, a);
            if (a < 0 || b < 0) { g_taskCd = 4.f; return; }
            cars[b].p = cars[a].p - Fwd(cars[a].yaw) * 5.6f; cars[b].yaw = cars[a].yaw + 0.35f; cars[a].hold = cars[b].hold = true; cars[a].speed = cars[b].speed = 0;
            t.kind = TK_ACC; t.ref = a; t.ref2 = b; t.pos = cars[a].p; t.limit = 150.f; t.reward = 1200; snprintf(t.text, sizeof(t.text), "ДТП: прибыть на место и оформить (стойте рядом 15 с)");
        } else {
            int a = PickTrafficCar(120.f, 300.f, -1); if (a < 0) { g_taskCd = 4.f; return; }
            cars[a].violator = true; cars[a].doc = RollFlags((unsigned)a, true) | DF_INSUR;
            t.kind = TK_SPEEDER; t.ref = a; t.pos = cars[a].p; t.limit = 140.f; t.reward = 800; snprintf(t.text, sizeof(t.text), "Нарушитель превышает скорость: остановите (E), проверьте документы");
        }
    } else if (g_job == JOB_PPS) {
        int i; if (!PickPed(60.f, 220.f, i)) { g_taskCd = 4.f; return; }
        Ped& p = peds[i];
        if (Rf() < 0.5f) { p.thief = true; p.state = P_FLEE; p.timer = 999.f; p.huntT = 0; t.kind = TK_THIEF; t.limit = 120.f; t.reward = 1000; snprintf(t.text, sizeof(t.text), "Вор убегает! Догоните и нажмите E рядом (до 4 м)"); }
        else { p.doc = DF_WANTED | DF_LICENSE; t.kind = TK_SUSPECT; t.limit = 140.f; t.reward = 900; snprintf(t.text, sizeof(t.text), "Подозрительный гражданин: проверьте документы (E)"); }
        t.ref = i; t.pos = p.p;
    }
    g_task = t;
    Msg("Новый вызов! Метка на карте", 3.f);
}
static void SpawnServiceCar() {
    int type = JOB_CAR[g_job]; if (!type) return;
    for (Car& c : cars) if (c.jobCar && c.type == type && c.mode == M_PARK && Dist(c.p, PlayerPos()) < 60.f) { Msg("Служебная машина уже рядом — садитесь (F)", 3.f); return; }
    Vector2 pp = PlayerPos(); int bi = 0; float bd = 1e9f, bt = 0;
    for (size_t i = 0; i < edges.size(); i++) { float t; float d = DistSeg(pp, nodes[edges[i].a].p, nodes[edges[i].b].p, &t); if (d - edges[i].hw < bd && edges[i].len > 30.f && !EdgeBlocked((int)i)) { bd = d - edges[i].hw; bi = (int)i; bt = t; } }
    const Edge& e = edges[bi]; Vector2 pos = nodes[e.a].p + (nodes[e.b].p - nodes[e.a].p) * bt;
    Car c; c.type = type; c.mode = M_PARK; c.jobCar = true; c.yaw = atan2f(e.d.x, e.d.y); c.p = pos + RightOf(e.d) * (e.hw * 0.55f);
    c.col = type == 6 ? C(240, 240, 242) : (type == 7 ? C(200, 30, 30) : C(240, 240, 244));
    if (cars.size() > 195) return;
    cars.push_back(c);
    char b[120]; snprintf(b, sizeof(b), "Служебная машина подана: %s. Садитесь (F)", CT[type].name); Msg(b, 4.f);
}
static void StartShift() { if(g_mayor){Msg("Сначала завершите работу мэра",3.f);return;} if (!g_job) return; g_duty = true; g_shiftEarn = 0; g_shiftDone = 0; g_taskCd = 6.f; SpawnServiceCar(); }
static void EndShift() {
    if (!g_duty) return;
    EndTask(false, "Смена закончена, вызов отменён"); g_duty = false;
    char b[140]; snprintf(b, sizeof(b), "Смена закончена. Вызовов: %d, заработано: %d ₽", g_shiftDone, g_shiftEarn); Msg(b, 4.f);
}
static void HireJob(int job) {
    if(g_mayor){Msg("Сначала завершите работу мэра",3.f);return;}
    if (g_job == job) return;
    if (pl.wanted > 0) { PushSms("Отдел кадров", "Отказ: вы находитесь в розыске."); Msg("Отказ: вы в розыске", 3.f); return; }
    if ((job == JOB_DPS || job == JOB_PPS) && pl.kills > 0) { PushSms("Отдел кадров", "Отказ: служба безопасности выявила причастность к насилию."); Msg("Отказ службы безопасности", 3.f); return; }
    if (g_duty) EndShift();
    g_job = job; char b[160]; snprintf(b, sizeof(b), "Поздравляем! Вы приняты: %s. Начните смену в разделе «Работа».", JOB_NAMES[job]); PushSms("Отдел кадров", b);
    Msg("Вы приняты на работу!", 3.f);
}
static void QuitJob() { if (g_duty) EndShift(); g_job = JOB_NONE; Msg("Вы уволились", 2.5f); }
static void HandleHose(float dt) {
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return;
    Vector3 mz = MuzzlePos(); g_rayIgnoreCar = pl.car; RayHit h = RayCast(g_cam.position, CamDir(), 45.f, 3.f); g_rayIgnoreCar = -1;
    Vector2 hp{h.p.x, h.p.z};
    for (Fire& f : g_fires) if (Dist(f.p, hp) < 5.5f && Dist(f.p, PlayerPos()) < 38.f) f.life -= 34.f * dt;
    for (int k = 0; k < 3; k++) g_tracers.push_back(Tracer{mz, Vector3{h.p.x + Rr(-0.4f, 0.4f), h.p.y + Rr(-0.2f, 0.4f), h.p.z + Rr(-0.4f, 0.4f)}, 0.09f, C(120, 185, 255)});
}
static void UpdateJob(float dt) {
    if (!g_duty) return;
    Vector2 pp = PlayerPos();
    if (!g_task.active) { g_taskCd -= dt; if (g_taskCd <= 0) NewTask(); return; }
    g_task.t += dt;
    if (g_task.t > g_task.limit) { EndTask(false, "Время вызова вышло — задание провалено"); return; }
    bool done = false;
    switch (g_task.kind) {
    case TK_TREAT: {
        if (g_task.ref < 0 || g_task.ref >= (int)peds.size() || peds[g_task.ref].state != P_DOWN) { EndTask(false, "Пострадавшего уже забрали — вызов отменён"); return; }
        Ped& p = peds[g_task.ref]; g_task.pos = p.p; p.timer = std::max(p.timer, 20.f);
        if (pl.car < 0 && Dist(pp, p.p) < 3.5f) { g_task.prog += dt; if (g_task.prog >= 4.f) { p.state = P_WALK; p.hp = 40; p.helped = false; ReattachPed(p); done = true; } } else g_task.prog = std::max(0.f, g_task.prog - dt);
    } break;
    case TK_FIRE: {
        bool any = false; for (const Fire& f : g_fires) if (Dist(f.p, g_task.pos) < 4.f && f.life > 0.5f) any = true;
        if (!any) done = true;
    } break;
    case TK_ACC: {
        if (Dist(pp, g_task.pos) < 13.f && (pl.car < 0 || fabsf(cars[pl.car].speed) < 2.f)) { g_task.prog += dt; if (g_task.prog >= 15.f) { if (g_task.ref >= 0) cars[g_task.ref].hold = false; if (g_task.ref2 >= 0) cars[g_task.ref2].hold = false; done = true; } } else g_task.prog = std::max(0.f, g_task.prog - dt * 0.5f);
    } break;
    case TK_SPEEDER:
        if (g_task.ref < 0 || g_task.ref >= (int)cars.size() || !cars[g_task.ref].violator) { if (g_task.ref >= 0 && g_task.ref < (int)cars.size() && cars[g_task.ref].hold) g_task.pos = cars[g_task.ref].p; else { EndTask(false, "Нарушитель скрылся"); return; } }
        else g_task.pos = cars[g_task.ref].p;
        break;
    case TK_THIEF: case TK_SUSPECT:
        if (g_task.ref < 0 || g_task.ref >= (int)peds.size() || peds[g_task.ref].state == P_DEAD) { EndTask(false, "Задержание сорвалось"); return; }
        g_task.pos = peds[g_task.ref].p; break;
    default: break;
    }
    if (done) { pl.money += g_task.reward; g_shiftEarn += g_task.reward; g_shiftDone++; g_jobDoneTotal++; char b[96]; snprintf(b, sizeof(b), "Вызов выполнен! +%d ₽", g_task.reward); Msg(b, 3.f); g_task.active = false; g_taskCd = Rr(10.f, 18.f); }
}
static void DrawJobHud() {
    int W = GetScreenWidth(), H = GetScreenHeight(); char b[160];
    if (g_duty) {
        snprintf(b, sizeof(b), "НА СМЕНЕ: %s   ·   вызовов %d   ·   %d ₽", JOB_NAMES[g_job], g_shiftDone, g_shiftEarn);
        DrawRectangle(W / 2 - 330, H - 38, 660, 30, C(10, 20, 40, 190)); TxtC(b, W * 0.5f, H - 36, 20, C(130, 190, 255), false);
    }
    if (g_duty && g_task.active) {
        DrawRectangleRounded(Rectangle{W * 0.5f - 330, 64, 660, 74}, 0.15f, 6, C(20, 24, 40, 220));
        TxtC(Ell(g_task.text, 630, 20).c_str(), W * 0.5f, 70, 20, C(255, 232, 100));
        float left = g_task.limit - g_task.t; snprintf(b, sizeof(b), "осталось %d с   ·   %d м   ·   награда %d ₽", (int)left, (int)Dist(PlayerPos(), g_task.pos), g_task.reward);
        TxtC(b, W * 0.5f, 98, 19, WHITE);
        if (g_task.prog > 0.f && (g_task.kind == TK_TREAT || g_task.kind == TK_ACC)) { float lim = g_task.kind == TK_TREAT ? 4.f : 15.f; DrawRectangle(W / 2 - 150, 128, 300, 8, C(60, 60, 70)); DrawRectangle(W / 2 - 150, 128, (int)(300.f * Cl(g_task.prog / lim, 0.f, 1.f)), 8, C(90, 220, 120)); }
        Vector3 wp{g_task.pos.x, 3.f, g_task.pos.y}, cf = Norm3(g_cam.target - g_cam.position), v = wp - g_cam.position;
        if (v.x * cf.x + v.y * cf.y + v.z * cf.z > 0) { Vector2 s = GetWorldToScreen(wp, g_cam); DrawCircle((int)s.x, (int)s.y, 13, C(255, 220, 60)); TxtC("!", s.x, s.y - 14, 26, C(30, 30, 30), false); }
    }
    if (g_pc.state > 0) { snprintf(b, sizeof(b), g_pc.state == 1 ? "Остановитесь у сотрудника полиции: %d с" : "Проверка документов... %d с", (int)g_pc.t + 1); TxtC(b, W * 0.5f, H * 0.22f, 28, C(130, 175, 255)); }
    if (g_doc.open) {
        float pw = 560, ph = 330, px = W * 0.5f - pw / 2, py = H * 0.5f - ph / 2;
        DrawRectangleRounded(Rectangle{px, py, pw, ph}, 0.06f, 8, C(16, 20, 34, 242));
        TxtC("ПРОВЕРКА ДОКУМЕНТОВ", W * 0.5f, py + 12, 28, C(255, 220, 90));
        float y = py + 56;
        snprintf(b, sizeof(b), "%s: %s", g_doc.kind == 0 ? "Водитель" : "Гражданин", g_doc.name); Txt(b, px + 24, y, 21, WHITE, false); y += 30;
        if (g_doc.kind == 0) { snprintf(b, sizeof(b), "Автомобиль: %s, номер %s", CT[cars[g_doc.idx].type].name, g_doc.plate); Txt(b, px + 24, y, 21, WHITE, false); y += 30; }
        int f = g_doc.flags;
        snprintf(b, sizeof(b), g_doc.kind == 0 ? "Водительские права: %s" : "Паспорт: %s", (f & DF_LICENSE) ? "ПРОСРОЧЕНЫ" : "действительны"); Txt(b, px + 24, y, 21, (f & DF_LICENSE) ? C(255, 110, 100) : C(150, 230, 150), false); y += 30;
        if (g_doc.kind == 0) {
            snprintf(b, sizeof(b), "Полис ОСАГО: %s", (f & DF_INSUR) ? "ОТСУТСТВУЕТ" : "есть"); Txt(b, px + 24, y, 21, (f & DF_INSUR) ? C(255, 110, 100) : C(150, 230, 150), false); y += 30;
            snprintf(b, sizeof(b), "Автомобиль в угоне: %s", (f & DF_STOLEN) ? "ДА" : "нет"); Txt(b, px + 24, y, 21, (f & DF_STOLEN) ? C(255, 110, 100) : C(150, 230, 150), false); y += 30;
        }
        snprintf(b, sizeof(b), "Состояние: %s", (f & DF_DRUNK) ? "ПРИЗНАКИ ОПЬЯНЕНИЯ" : "трезв"); Txt(b, px + 24, y, 21, (f & DF_DRUNK) ? C(255, 110, 100) : C(150, 230, 150), false); y += 30;
        snprintf(b, sizeof(b), "Розыск: %s", (f & DF_WANTED) ? "ДА" : "нет"); Txt(b, px + 24, y, 21, (f & DF_WANTED) ? C(255, 110, 100) : C(150, 230, 150), false);
        TxtC("[1] Отпустить     [2] Штраф 450 ₽     [3] Задержать", W * 0.5f, py + ph - 44, 22, C(255, 220, 90));
    }
}
static void ResetJobs() {
    g_job = JOB_NONE; g_duty = false; g_task = JobTask(); g_taskCd = 8.f; g_shiftEarn = g_shiftDone = 0; g_doc = DocCheck(); g_pc = PCheck(); g_osago = 0.f; g_kasko = false;
    g_ownCar = -1; g_illegalT = 0.f; g_towT = 0.f; g_towWarned = false; g_lotUsed = 0;
}

// ---- ИИ автомобилей ----------------------------------------------------------
static void NextNode(Car& c) {
    Node& n = nodes[c.to];
    std::vector<const Link*> cand;
    bool routed = (c.mode == M_CHASE || c.mode == M_EMERG);
    for (const Link& l : n.adj) if (l.n != c.from && (routed || !EdgeBlocked(l.e))) cand.push_back(&l);
    if (cand.empty()) {
        if (!routed) {
            for(const Link& l:n.adj)if(!EdgeBlocked(l.e))cand.push_back(&l);
            if(cand.empty()){PlaceCarOnRoad(c,true);return;}
        } else for (const Link& l : n.adj) cand.push_back(&l);
    }
    const Link* pick = cand[Ri((int)cand.size())];
    const std::vector<float>* rt = nullptr;
    if (c.mode == M_CHASE) rt = (c.targetPed >= 0) ? &c.route : &g_distP; else if (c.mode == M_EMERG) rt = &c.route;
    if (rt && rt->size() == nodes.size()) {
        float best = 1e9f;
        for (const Link* l : cand) if ((*rt)[l->n] < best) { best = (*rt)[l->n]; pick = l; }
    }
    c.from = c.to; c.to = pick->n; c.lane = pick->hw * 0.5f;
}

static float AheadGap(const Car& c, size_t self) {
    Vector2 f = Fwd(c.yaw), r = RightOf(f);
    float gap = 999.f; const CarType& T = CT[c.type];
    for (size_t i = 0; i < cars.size(); i++) {
        if (i == self) continue;
        const Car& o = cars[i]; Vector2 d = o.p - c.p;
        if (c.mode == M_EMERG && (o.hold || o.mode == M_PARK)) continue;      // скорые и ДПС объезжают заторы
        float ah = Dot(d, f);
        if (ah <= 0 || ah > 26.f) continue;
        float lat = fabsf(Dot(d, r));
        if (lat < (T.W + CT[o.type].W) * 0.5f + 0.15f) gap = std::min(gap, ah - (T.L + CT[o.type].L) * 0.5f);
    }
    for (const Ped& p : peds) {
        if (p.state == P_DOWN || p.state == P_DEAD) continue;
        Vector2 d = p.p - c.p; float ah = Dot(d, f);
        if (ah <= 0 || ah > 18.f) continue;
        if (fabsf(Dot(d, r)) < T.W * 0.5f + 0.7f) gap = std::min(gap, ah - T.L * 0.5f);
    }
    if (pl.car < 0) {
        Vector2 d = pl.p - c.p; float ah = Dot(d, f);
        if (ah > 0 && ah < 18.f && fabsf(Dot(d, r)) < T.W * 0.5f + 0.8f) gap = std::min(gap, ah - T.L * 0.5f);
    }
    return gap;
}

static void DriveAI(Car& c, float dt, size_t idx) {
    const CarType& T = CT[c.type];
    bool chase = (c.mode == M_CHASE), emerg = (c.mode == M_EMERG), routed = chase || emerg;
    if (c.from < 0 || c.to < 0 || c.from >= (int)nodes.size() || c.to >= (int)nodes.size()) { PlaceCarOnRoad(c, true); return; }
    Vector2 pp = PlayerPos(), goal = pp;
    if (chase && c.targetPed >= 0) {
        if (c.targetPed >= (int)peds.size() || peds[c.targetPed].huntT <= 0) { c.mode = M_TRAFFIC; c.targetPed = -1; return; }
        goal = peds[c.targetPed].p;
        c.routeT -= dt; if (c.routeT <= 0) { c.route = DistFrom(goal); c.routeT = 1.5f; }
    } else if (emerg) goal = c.dest;
    Vector2 a = nodes[c.from].p, b = nodes[c.to].p, dir = Norm(b - a), aim = b + RightOf(dir) * c.lane, target;
    float cruise = chase ? T.maxV * 0.92f : (emerg ? T.maxV * 0.8f : Cl(T.maxV * 0.42f, 9.f, 14.f));
    if (c.violator && !routed) cruise = std::max(cruise, 24.f);
    c.directT -= dt;
    float dp = Dist(c.p, goal);
    bool direct = routed && dp < (emerg ? 40.f : 55.f) && c.directT <= 0.f;
    if (direct) target = goal;
    else {
        if (Dist(c.p, aim) < 9.f) {
            if (nodes[c.to].border && !routed) { PlaceCarOnRoad(c, true); return; }
            NextNode(c);
            a = nodes[c.from].p; b = nodes[c.to].p; dir = Norm(b - a); aim = b + RightOf(dir) * c.lane;
        }
        target = aim;
    }
    float want = atan2f(target.x - c.p.x, target.y - c.p.y);
    float diff = WrapPi(want - c.yaw);
    float desired = cruise;
    if (fabsf(diff) > 0.5f && !direct) desired = std::min(desired, 6.5f);
    if (direct && chase && dp < 9.f) desired = std::min(desired, std::max(4.f, 0.5f * T.maxV * (dp / 20.f)));
    float gap = AheadGap(c, idx);
    if (gap < 999.f && !(chase && direct && dp < 14.f)) desired = std::min(desired, std::max(0.f, (gap - 5.f) * 1.1f));
    if (c.mode == M_TRAFFIC && gap < 5.f) desired = 0.f;
    if (emerg && direct && dp < 10.f) {      // приехали на место вызова
        desired = 0.f;
        if (fabsf(c.speed) < 0.6f) {
            c.work += dt;
            if (c.work > 5.f) {
                if (c.type == 10 && TowArrive(c)) return;
                bool atAcc = (c.type == 3 && c.destKind == 3);
                ServiceAction(c); c.work = 0; c.route.clear(); c.targetPed = -1;
                if (atAcc) { c.mode = M_PARK; c.speed = 0; } else c.mode = M_TRAFFIC;
                return;
            }
        }
    }
    float dv = desired - c.speed;
    c.speed += Cl(dv, -14.f * dt, T.acc * dt);
    float maxTurn = Cl(0.35f + fabsf(c.speed) * 0.12f, 0.f, 1.5f);
    c.yaw += Cl(diff * 2.6f, -maxTurn, maxTurn) * dt;
    Vector2 f = Fwd(c.yaw);
    c.p = c.p + f * (c.speed * dt);
    c.wheel += c.speed * dt;
    // полиция стреляет по игроку
    if (chase && c.targetPed < 0 && pl.wanted >= 2 && Dist(c.p, pp) < 40.f) {
        c.shootT -= dt;
        if (c.shootT <= 0.f) {
            c.shootT = Rr(0.5f, 1.1f);
            g_tracers.push_back(Tracer{Vector3{c.p.x, 1.4f, c.p.y}, Vector3{pp.x + Rr(-0.6f, 0.6f), 1.2f, pp.y + Rr(-0.6f, 0.6f)}, 0.08f, C(255, 240, 160)});
            if (Rf() < 0.2f + 0.04f * (float)pl.wanted) HurtPlayer(3.f + (float)pl.wanted);
        }
    }
    if (c.speed < 0.4f && !(emerg && direct && dp < 10.f)) c.stuck += dt; else c.stuck = std::max(0.f, c.stuck - dt);
    if (c.stuck > (routed ? 3.0f : 8.0f)) {
        c.stuck = 0;
        if (routed) { c.directT = 3.5f; c.yaw += PI * 0.6f; c.speed = -3.f; }
        else if (Dist(c.p, pl.p) > 60.f) PlaceCarOnRoad(c, true);
    }
}

// ---- Управление игроком ------------------------------------------------------
static void KnockPed(Ped& p, Vector2 from, bool byPlayer, float speed) {
    if (p.state == P_DOWN || p.state == P_DEAD) return;
    int idx = (int)(&p - &peds[0]);
    if (speed > 13.f) { DamagePed(idx, 100.f, from, byPlayer); return; }
    p.state = P_DOWN; p.timer = 45.f; p.hp -= 15.f; p.callT = 0;
    Vector2 d = Norm(p.p - from); p.p = p.p + d * 0.6f;
    if (byPlayer) { Report(1, p.p, "наезд на человека"); pl.money += 20 + Ri(60); }
}
static int FindEnterCar() {
    int best = -1; float bd = 4.2f;
    for (size_t i = 0; i < cars.size(); i++) {
        if (cars[i].mode == M_PLAYER || cars[i].dead || cars[i].lift > 0.f) continue;
        float d = Dist(cars[i].p, pl.p);
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}
static void EnterCar(int i) {
    if (cars[i].lift > 0.f) return;
    if (cars[i].impound) {
        if (!cars[i].serviced) { if (pl.money < 2000) { Msg("Выдача со штрафстоянки — 2000 ₽ (не хватает денег)", 3.f); return; } pl.money -= 2000; Msg("Оплачена выдача со штрафстоянки: −2000 ₽", 3.f); }
        cars[i].impound = false;
    }
    g_ownCar = i; g_illegalT = 0.f; g_towWarned = false;
    Car& c = cars[i];
    if (c.mode == M_TRAFFIC || c.mode == M_CHASE) {
        Vector2 left = Fwd(c.yaw + PI * 0.5f);
        Ped d; MakePed(d); d.p = c.p + left * 2.2f; d.state = P_FLEE; d.timer = 7.f; d.flee = left; peds.push_back(d);
        if (IsPol(c.type)) Report(2, c.p, "угон полицейской машины"); else Report(1, c.p, "угон автомобиля");
    }
    c.mode = M_PLAYER; pl.car = i; c.stuck = 0;
}
static void ExitCar() {
    Car& c = cars[pl.car];
    Vector2 left = Fwd(c.yaw + PI * 0.5f);
    pl.p = c.p + left * (CT[c.type].W * 0.5f + 0.9f); pl.yaw = c.yaw; pl.y = 0;
    c.mode = M_PARK; pl.car = -1;
    g_camYaw = c.yaw;
}

// Local game-space closure envelope; let vehicles already on site leave safely.
// This is only enforced on civilian player driving; emergency access is unaffected.
static bool EntersRepairZone(Vector2 before,Vector2 after) {
    for(int i=0;i<(int)edges.size();++i)if(RoadRepairBlocked(i)) {
        const Edge& e=edges[i]; Vector2 a=nodes[e.a].p, r=RightOf(e.d);
        auto inside=[&](Vector2 p) {
            Vector2 v=p-a; float u=Dot(v,e.d), lateral=fabsf(Dot(v,r));
            return u>10.f&&u<e.len-10.f&&lateral<e.hw+1.f;
        };
        if(!inside(before)&&inside(after))return true;
    }
    return false;
}
static void DrivePlayer(Car& c, float dt) {
    const CarType& T = CT[c.type];
    float thr = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP) ? 1.f : 0.f) - (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN) ? 1.f : 0.f);
    float str = (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT) ? 1.f : 0.f) - (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT) ? 1.f : 0.f);
    bool hb = IsKeyDown(KEY_SPACE);
    if(c.fuel<=0.f){
        c.fuel=0.f;
        if((thr>0 && c.speed>=-.5f)||(thr<0 && c.speed<=.5f))thr=0.f;
        if(!c.fuelWarned){Msg("Топливо закончилось. Найдите АЗС на карте",4.f);c.fuelWarned=true;}
    }
    float boost = IsKeyDown(KEY_LEFT_SHIFT) ? 1.15f : 1.f;
    if (thr > 0) { if (c.speed < -0.5f) c.speed += 24.f * dt; else c.speed += T.acc * boost * thr * (1.f - Cl(c.speed / (T.maxV * boost), 0.f, 1.f)) * dt; }
    else if (thr < 0) { if (c.speed > 0.5f) c.speed -= 22.f * dt; else c.speed += thr * T.acc * 0.6f * dt; }
    else { float fr = 3.0f * dt; if (fabsf(c.speed) < fr) c.speed = 0; else c.speed -= (c.speed > 0 ? 1.f : -1.f) * fr; }
    c.speed -= c.speed * 0.04f * dt;
    c.speed = Cl(c.speed, -9.f, T.maxV * boost);
    if (hb) c.speed -= c.speed * Cl(2.6f * dt, 0.f, 1.f);
    float steerTarget = str * 0.6f * (hb ? 1.5f : 1.f);
    c.steer += (steerTarget - c.steer) * Cl(8.f * dt, 0.f, 1.f);
    float grip = 1.f / (1.f + fabsf(c.speed) * 0.045f);
    c.yaw += c.steer * grip * (c.speed / 4.2f) * dt * 2.1f * (fabsf(c.speed) < 0.2f ? 0.f : 1.f);
    Vector2 f = Fwd(c.yaw);
    Vector2 next=c.p+f*(c.speed*dt);
    if(!IsPol(c.type)&&c.type!=6&&c.type!=7&&c.type!=8&&EntersRepairZone(c.p,next)) {
        c.speed=0.f;
        if(g_msgT<=0)Msg("ДПС: ремонт дороги, следуйте объезду",3.f);
    } else c.p=next;
    c.wheel += c.speed * dt;
    if(c.fuel>0.f){
        c.fuel=std::max(0.f,c.fuel-city::fuelUse(c.speed,thr,dt));
        if(c.fuel<5.f&&!c.fuelWarned){Msg("Мало топлива — заправьтесь на АЗС",3.f);c.fuelWarned=true;}
        if(c.fuel<=0.f) c.fuelWarned=false;
    }
    c.honk = IsKeyDown(KEY_H) && false;
}

static void UpdateOnFoot(float dt) {
    Vector2 f = Fwd(g_camYaw), l = Fwd(g_camYaw + PI * 0.5f), mv{0, 0};
    if (IsKeyDown(KEY_W)) mv = mv + f;
    if (IsKeyDown(KEY_S)) mv = mv - f;
    if (IsKeyDown(KEY_A)) mv = mv + l;
    if (IsKeyDown(KEY_D)) mv = mv - l;
    float len = Len(mv); bool moving = len > 0.01f;
    float spd = IsKeyDown(KEY_LEFT_SHIFT) ? 8.2f : 4.6f;
    if (moving) {
        mv = mv * (1.f / len);
        pl.p = pl.p + mv * (spd * dt);
        float want = atan2f(mv.x, mv.y);
        pl.yaw += WrapPi(want - pl.yaw) * Cl(12.f * dt, 0.f, 1.f);
        pl.anim += spd * dt * 2.2f;
    } else pl.anim *= 0.9f;
    // прыжок и гравитация
    if (IsKeyPressed(KEY_SPACE) && pl.y <= 0.001f) pl.vy = 6.2f;
    pl.vy -= 18.f * dt; pl.y += pl.vy * dt;
    if (pl.y < 0) { pl.y = 0; pl.vy = 0; }
    pl.punchT = std::max(0.f, pl.punchT - dt * 2.8f);
    // посадка
    if (IsKeyPressed(KEY_F)) { int i = FindEnterCar(); if (i >= 0) EnterCar(i); }
}

static void ClampToWorld(Vector2& p, float mx, float mz) { p.x = Cl(p.x, -mx, mx); p.y = Cl(p.y, -mz, mz); }

static void CarCircles(const Car& c, Vector2 out[2], float& r) {
    const CarType& T = CT[c.type]; Vector2 f = Fwd(c.yaw); r = T.W * 0.52f;
    float off = std::max(0.1f, T.L * 0.5f - r);
    out[0] = c.p + f * off; out[1] = c.p - f * off;
}

static void CollideCars(float dt) {
    (void)dt;
    // со статикой
    for (size_t i = 0; i < cars.size(); i++) {
        Car& c = cars[i]; Vector2 cc[2]; float r; CarCircles(c, cc, r);
        bool hit = false; float impact = fabsf(c.speed);
        Vector2 before = c.p;
        for (int k = 0; k < 2; k++) {
            Vector2 q = cc[k];
            for (const Building& b : blds) { if (b.kind >= 100 && (c.mode == M_EMERG || c.mode == M_CHASE)) continue; if (CircleOBB(q, r, b)) hit = true; }
            if (CircleCircle(q, r, MON, MON_R)) hit = true;
            for (const Tree& t : trees) { if (fabsf(t.p.x - q.x) > 2.f || fabsf(t.p.y - q.y) > 2.f) continue; if (CircleCircle(q, r, t.p, 0.45f)) hit = true; }
            c.p = c.p + (q - cc[k]);
        }
        if (c.mode == M_PLAYER) ClampToWorld(c.p, BX - 3, BZ - 3);
        (void)before;
        if (hit) {
            c.speed *= 0.55f;
            if (c.mode == M_PLAYER && impact > 9.f) { HurtPlayer((impact - 9.f) * 1.5f); c.bump = 0.3f; }
            if (c.mode == M_TRAFFIC) c.stuck += 0.3f;
        }
    }
    // между собой
    for (size_t i = 0; i < cars.size(); i++) for (size_t j = i + 1; j < cars.size(); j++) {
        Car& a = cars[i]; Car& b = cars[j];
        if (Dist(a.p, b.p) > 7.f || a.carrying == (int)j || b.carrying == (int)i) continue;
        Vector2 ca[2], cb[2]; float ra, rb; CarCircles(a, ca, ra); CarCircles(b, cb, rb);
        bool hit = false; float imp = std::max(fabsf(a.speed), fabsf(b.speed));
        for (int x = 0; x < 2; x++) for (int y = 0; y < 2; y++) {
            Vector2 d = ca[x] - cb[y]; float l = Len(d), m = ra + rb;
            if (l < m) {
                Vector2 n = l > 1e-5f ? d * (1.f / l) : Vector2{1.f, 0.f}; float pen = (m - l) * 0.5f;
                bool aHeavy = a.mode == M_PARK, bHeavy = b.mode == M_PARK;
                float wa = aHeavy ? 0.2f : (bHeavy ? 1.8f : 1.f), wb = bHeavy ? 0.2f : (aHeavy ? 1.8f : 1.f);
                a.p = a.p + n * (pen * wa); b.p = b.p - n * (pen * wb); hit = true;
            }
        }
        if (hit) {
            MaybeAccident((int)i, (int)j, imp);
            a.speed *= 0.7f; b.speed *= 0.7f;
            bool pa = a.mode == M_PLAYER, pb = b.mode == M_PLAYER;
            if ((pa || pb) && imp > 8.f) HurtPlayer((imp - 8.f) * 1.2f);
            if ((pa && (b.mode == M_CHASE || IsPol(b.type))) || (pb && (a.mode == M_CHASE || IsPol(a.type)))) AddHeat(1);
        }
    }
    // игрок пешком
    if (pl.car < 0) {
        for (const Building& b : blds) CircleOBB(pl.p, 0.45f, b);
        CircleCircle(pl.p, 0.45f, MON, MON_R);
        for (const Tree& t : trees) { if (fabsf(t.p.x - pl.p.x) > 2.f || fabsf(t.p.y - pl.p.y) > 2.f) continue; CircleCircle(pl.p, 0.45f, t.p, 0.45f); }
        for (const Car& c : cars) {
            if (Dist(c.p, pl.p) > 6.f) continue;
            Vector2 cc[2]; float r; CarCircles(c, cc, r);
            for (int k = 0; k < 2; k++) if (CircleCircle(pl.p, 0.45f, cc[k], r)) { if (fabsf(c.speed) > 5.f && c.mode != M_PARK && pl.hurtFlash <= 0.f) HurtPlayer(fabsf(c.speed) * 1.2f); }
        }
        ClampToWorld(pl.p, BX, BZ);
    }
}

static void UpdatePeds(float dt) {
    for (Ped& p : peds) {
        p.anim += dt * (p.state == P_FLEE ? 11.f : 6.f);
        if (p.state == P_DEAD) { p.timer -= dt; if (p.timer <= 0) MakePed(p); continue; }
        if (p.state == P_DOWN) { p.timer -= dt; if (p.timer <= 0) MakePed(p); continue; }
        if (p.state == P_EVENT) { p.anim += dt * 2.f; if (p.timer > 0.f) { p.timer -= dt; if (p.timer <= 0.f && !g_doc.open) ReattachPed(p); } continue; }
        if (p.callT > 0) {      // звонит в полицию
            p.callT -= dt; p.anim *= 0.9f;
            if (p.callT <= 0) { AddHeat(p.callStars); Msg("Свидетель сообщил о правонарушении в полицию!", 3.f); }
            continue;
        }
        if (p.thief && p.state == P_FLEE) {      // вор убегает от игрока
            p.timer = 3.f; p.fleeRecalc -= dt;
            if (p.fleeRecalc <= 0.f) { p.fleeRecalc = 0.4f; p.flee = Norm(p.p - PlayerPos()); }
        }
        if (p.state == P_FLEE && p.huntT > 0) {      // скрывается от полиции
            p.timer = 3.f; p.fleeRecalc -= dt;
            if (p.fleeRecalc <= 0.f) {
                p.fleeRecalc = 0.4f; float bd = 1e9f; Vector2 cp = p.p + Vector2{1.f, 0.f};
                for (const Car& c : cars) if (c.mode == M_CHASE && c.targetPed >= 0) { float d = Dist(c.p, p.p); if (d < bd) { bd = d; cp = c.p; } }
                p.flee = Norm(p.p - cp);
            }
        }
        if (p.state == P_FLEE) {
            p.timer -= dt; p.p = p.p + p.flee * (6.2f * dt); p.yaw = atan2f(p.flee.x, p.flee.y);
            if (p.timer <= 0) {
                p.state = P_WALK; int bi = 0; float bd = 1e9f;
                for (size_t i = 0; i < edges.size(); i++) { float d = DistSeg(p.p, nodes[edges[i].a].p, nodes[edges[i].b].p, nullptr); if (d < bd) { bd = d; bi = (int)i; } }
                const Edge& e = edges[bi]; bool toB = Dist(p.p, nodes[e.b].p) < Dist(p.p, nodes[e.a].p);
                p.from = toB ? e.a : e.b; p.to = toB ? e.b : e.a;
            }
        } else {
            Vector2 a = nodes[p.from].p, b = nodes[p.to].p, dir = Norm(b - a);
            float hw = LinkHW(p.from, p.to);
            Vector2 aim = b + RightOf(dir) * ((hw + 2.2f) * (float)p.side);
            Vector2 d = aim - p.p; float dd = Len(d);
            if (dd < 2.0f) {
                std::vector<int> cand; for (const Link& l : nodes[p.to].adj) if (l.n != p.from) cand.push_back(l.n);
                int prev = p.from; p.from = p.to;
                p.to = cand.empty() ? prev : cand[Ri((int)cand.size())];
            } else { Vector2 v = d * (1.f / dd); p.p = p.p + v * (p.spd * dt); p.yaw = atan2f(v.x, v.y); }
        }
        for (const Building& b : blds) CircleOBB(p.p, 0.4f, b);
        CircleCircle(p.p, 0.4f, MON, MON_R);
        ClampToWorld(p.p, BX + 4, BZ + 4);
    }
    // реакция на машины
    for (const Car& c : cars) {
        if (fabsf(c.speed) < 3.f) continue;
        Vector2 f = Fwd(c.yaw), r = RightOf(f); const CarType& T = CT[c.type];
        for (Ped& p : peds) {
            Vector2 d = p.p - c.p; if (fabsf(d.x) > 12.f || fabsf(d.y) > 12.f) continue;
            float ah = Dot(d, f), lat = Dot(d, r);
            if (p.state == P_WALK && p.callT <= 0 && fabsf(c.speed) > 8.f && Len(d) < 8.f) {
                p.state = P_FLEE; p.timer = 3.f; p.flee = Norm(Vector2{-d.x, -d.y}); if (fabsf(lat) > 0.01f) p.flee = Norm(r * (lat > 0 ? 1.f : -1.f));
            }
            if (p.state != P_DOWN && p.state != P_DEAD && fabsf(lat) < T.W * 0.5f + 0.35f && ah > -T.L * 0.5f - 0.1f && ah < T.L * 0.5f + 0.6f) { KnockPed(p, c.p, c.mode == M_PLAYER, fabsf(c.speed)); if (c.mode == M_PLAYER) MaybeAccident((int)(&c - &cars[0]), -1, fabsf(c.speed)); }
        }
    }
    // на пешего игрока рядом бегущие — паника при ударе
    if (pl.punchT > 0.9f) for (Ped& p : peds) if (p.state == P_WALK && Dist(p.p, pl.p) < 9.f) { p.state = P_FLEE; p.timer = 4.f; p.flee = Norm(p.p - pl.p); }
}

static int CountChase() { int n = 0; for (const Car& c : cars) if (c.mode == M_CHASE && c.targetPed < 0) n++; return n; }

static void UpdatePolice(float dt) {
    pl.crimeCd = std::max(0.f, pl.crimeCd - dt);
    g_distT -= dt;
    if (g_distT <= 0) { ComputePlayerDist(); g_distT = 0.7f; }
    Vector2 pp = pl.car >= 0 ? cars[pl.car].p : pl.p;
    if (pl.wanted > 0) {
        bool copNear = false;
        for (const Car& c : cars) if (IsPol(c.type) && c.mode != M_PLAYER && Dist(c.p, pp) < 70.f) copNear = true;
        pl.heat -= dt * (copNear ? 1.f : 3.f);
        if (pl.heat <= 0) { pl.wanted--; pl.heat = pl.wanted > 0 ? 14.f : 0.f; if (pl.wanted == 0) Msg("Розыск снят", 3.f); }
        for (Car& c : cars) if (IsPol(c.type) && c.mode == M_TRAFFIC && Dist(c.p, pp) < 380.f) { c.mode = M_CHASE; c.directT = 0; c.targetPed = -1; }
        int need = pl.wanted * 2;
        if (CountChase() < need && cars.size() < 150) {
            Car c; c.type = 3; c.col = C(240, 240, 244); c.mode = M_CHASE; c.targetPed = -1; PlaceCarOnRoad(c, true); c.speed = 12.f; cars.push_back(c);
        }
    } else {
        int extra = 0;
        for (Car& c : cars) if (IsPol(c.type) && c.mode == M_CHASE && c.targetPed < 0) c.mode = M_TRAFFIC;
        for (Car& c : cars) if (IsPol(c.type) && c.mode == M_TRAFFIC) extra++;
        for (Car& c : cars) if (extra > 5 && IsPol(c.type) && c.mode == M_TRAFFIC && Dist(c.p, pp) > 120.f) { MakeCivil(c); extra--; }
    }
    // арест
    bool cop = false;
    if (pl.wanted > 0) for (const Car& c : cars) if (c.mode == M_CHASE && c.targetPed < 0 && Dist(c.p, pp) < 7.5f) cop = true;
    if (pl.wanted > 0) for (const Officer& o : g_off) if (o.mode == 1 && Dist(o.p, pp) < 3.5f) cop = true;
    float myspeed = pl.car >= 0 ? fabsf(cars[pl.car].speed) : 0.f;
    if (cop && myspeed < 4.f) pl.bustT += dt; else pl.bustT = std::max(0.f, pl.bustT - dt);
    if (pl.bustT > 3.0f) { g_scene = SC_BUSTED; g_sceneT = 0; }
}

static void UpdatePickups(float dt) {
    Vector2 pp = pl.car >= 0 ? cars[pl.car].p : pl.p;
    for (Pickup& k : picks) {
        k.rot += dt * 2.f;
        if (Dist(k.p, pp) < 2.3f) {
            pl.money += k.val; char b[64]; snprintf(b, sizeof(b), "+%d ₽", k.val); Msg(b, 1.5f);
            const Edge& e = edges[Ri((int)edges.size())]; Vector2 a = nodes[e.a].p; int side = Rf() < 0.5f ? 1 : -1;
            k.p = a + e.d * (e.len * Rr(0.1f, 0.9f)) + RightOf(e.d) * ((e.hw + 2.4f) * (float)side); k.val = 50 + 50 * Ri(6);
        }
    }
}

static void RespawnPlayer(bool wasted) {
    g_mayorPanel=false; g_roadworksPanel=false; g_roadworkSelected=-1; g_servicesPanel=false; g_servicesNotice.clear(); g_delivery = false; g_deliveryReward = 0; ClearWaypoint();
    if (pl.car >= 0) { cars[pl.car].mode = M_PARK; }
    int fine = wasted ? 500 : 300; pl.money -= std::min(pl.money, fine);
    ResetPlayer();
}

static void UpdateCamera(float dt) {
    Vector2 md = GetMouseDelta();
    if (g_skipMouse > 0) { g_skipMouse--; md = Vector2{0, 0}; }
    float sens = 0.0026f * (g_settings.mouseSensitivity / 100.f);
    g_camYaw -= md.x * sens; g_camPitch = Cl(g_camPitch + md.y * sens, 0.03f, 1.35f);
    bool inCar = pl.car >= 0;
    if (g_phone && g_app == 5) {      // камера телефона: от первого лица или селфи
        Vector3 pos, tg; float fov = 62.f;
        if (g_selfie && !inCar) {
            Vector2 ff = Fwd(pl.yaw); tg = Vector3{pl.p.x, pl.y + 1.55f, pl.p.y}; pos = Vector3{tg.x + ff.x * 1.9f, tg.y + 0.15f, tg.z + ff.y * 1.9f}; fov = 58.f;
        } else {
            Vector2 f2 = Fwd(g_camYaw);
            Vector3 eye = inCar ? Vector3{cars[pl.car].p.x + Fwd(cars[pl.car].yaw).x * 0.4f, 1.45f, cars[pl.car].p.y + Fwd(cars[pl.car].yaw).y * 0.4f} : Vector3{pl.p.x, pl.y + 1.62f, pl.p.y};
            float lp = Cl(0.3f - g_camPitch, -1.3f, 1.3f);
            pos = eye; tg = Vector3{eye.x + f2.x * cosf(lp), eye.y + sinf(lp), eye.z + f2.y * cosf(lp)};
        }
        g_cam.position = pos; g_cam.target = tg; g_cam.up = Vector3{0, 1, 0}; g_cam.fovy = fov; g_cam.projection = CAMERA_PERSPECTIVE;
        g_cam2 = Vector2{pos.x, pos.z}; g_camF = Norm(Vector2{tg.x - pos.x, tg.z - pos.z});
        return;
    }
    float dist = g_quality > 0 ? 4.1f : 5.2f; Vector3 tg;
    if (inCar) {
        const Car& c = cars[pl.car];
        if (fabsf(md.x) + fabsf(md.y) < 0.5f) g_idleT += dt; else g_idleT = 0;
        if (g_idleT > 0.6f && c.speed > 1.5f) g_camYaw += WrapPi(c.yaw - g_camYaw) * Cl(2.6f * dt, 0.f, 1.f);
        dist = 8.6f + fabsf(c.speed) * 0.06f; tg = Vector3{c.p.x, 1.6f, c.p.y};
    } else tg = Vector3{pl.p.x, pl.y + (g_quality > 0 ? 1.12f : 1.45f), pl.p.y};
    Vector2 f = Fwd(g_camYaw);
    float hd = dist * cosf(g_camPitch), vd = dist * sinf(g_camPitch);
    Vector3 pos{tg.x - f.x * hd, tg.y + vd, tg.z - f.y * hd};
    // камера не должна залезать в здания
    for (int it = 0; it < 7; it++) {
        bool bad = pos.y < 0.4f;
        for (const Building& b : blds) if (b.h > pos.y && PointInOBB(Vector2{pos.x, pos.z}, b, 0.6f)) { bad = true; break; }
        if (!bad) break;
        pos.x = Lp(tg.x, pos.x, 0.75f); pos.y = Lp(tg.y, pos.y, 0.75f); pos.z = Lp(tg.z, pos.z, 0.75f);
    }
    pos.y = std::max(pos.y, 0.35f);
    g_cam.position = pos; g_cam.target = tg; g_cam.up = Vector3{0, 1, 0}; g_cam.fovy = g_quality > 0 && !inCar ? 59.f : 65.f; g_cam.projection = CAMERA_PERSPECTIVE;
    g_cam2 = Vector2{pos.x, pos.z}; g_camF = Norm(Vector2{tg.x - pos.x, tg.z - pos.z});
}

static void UpdateCameraApp(float dt);
static void StartCourier() {
    if (g_delivery) {
        g_delivery = false; g_deliveryReward = 0; ClearWaypoint();
        Msg("Заказ курьера отменён", 2.5f); return;
    }
    if (g_duty || g_mayor) { Msg("Сначала завершите текущую смену", 2.5f); return; }
    if (pl.wanted > 0) { Msg("Задания курьера доступны без розыска", 3.f); return; }
    std::vector<std::pair<int, float>> candidates;
    const int start = NearestNode(NavPlayer());
    for (int i = 0; i < (int)nodes.size(); ++i) {
        if (nodes[i].border || Dist(NavPlayer(), nodes[i].p) < 180.f) continue;
        city::Route path = city::shortestRoute(g_navGraph, start, i);
        if (!path.nodes.empty() && path.length >= 220.f && path.length <= 750.f)
            candidates.push_back({i, path.length});
    }
    if (candidates.empty()) { Msg("Нет доступных заказов поблизости", 2.5f); return; }
    auto chosen = candidates[Ri((int)candidates.size())];
    if (!SetWaypoint(chosen.first)) return;
    g_delivery = true; g_deliveryReward = city::courierReward(chosen.second);
    Msg("Доставка принята. Следуйте по бирюзовому маршруту", 4.f);
}
static bool RefuelPlayer(bool announce=true) {
    if(pl.car<0){if(announce)Msg("Сначала сядьте в автомобиль",2.5f);return false;}
    Car& car=cars[pl.car];
    int i=NearestFuelStation(car.p);
    if(i<0||Dist(car.p,g_stations[i].p)>18.f){if(announce)Msg("Подъедьте к АЗС",2.5f);return false;}
    if(fabsf(car.speed)>1.f){if(announce)Msg("Для заправки полностью остановитесь",2.5f);return false;}
    if(g_time-car.lastRefuel<g_cityGov.cooldown()){if(announce)Msg("Лимит заправки: немного подождите",2.5f);return false;}
    auto fill=city::refuel(g_cityGov,i,TankCapacity(car),car.fuel,pl.money);
    if(fill.liters<=0){
        if(announce)Msg(car.fuel>=TankCapacity(car)-.15f?"Бак уже полный":g_cityGov.fuel[i]<.1f?"На АЗС нет топлива":"Недостаточно денег на заправку",3.f);
        return false;
    }
    car.fuel=std::min(TankCapacity(car),car.fuel+fill.liters);car.lastRefuel=g_time;car.fuelWarned=false;pl.money-=fill.cost;
    if(announce){char b[120];snprintf(b,sizeof(b),"Заправлено %.1f л • %d ₽",fill.liters,fill.cost);Msg(b,3.f);}
    return true;
}
static void MayorToggleJob() {
    if(g_mayor){g_mayor=false;Msg("Вы прекратили работу мэра",3.f);return;}
    if(pl.wanted>0||g_duty||g_delivery){Msg("Для работы мэра завершите смену или заказ и снимите розыск",4.f);return;}
    if(g_job)QuitJob();
    g_mayor=true;g_cityGov.salaryTimer=0.f;
    Msg("Вы заняли должность мэра. Управляйте бюджетом и поставками",4.f);
}
static bool ApplyRoadwork(int i,int action) {
    if(!g_mayor||pl.wanted||!g_roadworks.valid(i))return false;
    bool ok=false;
    switch(action) {
        case 0:ok=g_roadworks.begin(i,edges[i].len,RoadworkEligible(i),g_cityGov.treasury,g_cityGov.approval);break;
        case 1:ok=g_roadworks.pause(i,g_cityGov.approval);break;
        case 2:ok=g_roadworks.resume(i);break;
        case 3:ok=g_roadworks.release(i,g_cityGov.approval);break;
        case 4:ok=g_roadworks.cancel(i,g_cityGov.approval);break;
    }
    if(ok){BuildNavGraph();RecalculateNavigation();}
    return ok;
}
// Only event duration/administrative status is affected. Existing cleanup
// removes barriers and returns peaceful event participants to normal life.
static void ConcludeMunicipalRally() {
    for(auto it=g_evts.begin();it!=g_evts.end();++it) {
        if(it->id!=g_municipalRally||it->type!=1)continue;
        if(it->active)it->dur=std::min(it->dur,it->t+3.f);
        else { g_evts.erase(it);g_municipalRally=-1; }
        return;
    }
}
static void SyncMunicipalRally(bool activeWorld) {
    if(g_municipalRally>=0) {
        bool exists=false;
        for(const auto& e:g_evts)if(e.id==g_municipalRally&&e.type==1)exists=true;
        if(!exists) {
            g_municipalRally=-1;
            if(g_municipalRallyGeneration==g_cityServices.demonstrations)g_cityServices.concludeNaturally();
        }
    }
    if(!activeWorld||g_municipalRally>=0)return;
    for(const auto& e:g_evts)if(e.type==1) {
        if(!g_cityServices.protestActive)g_cityServices.openProtest();
        g_municipalRally=e.id;
        g_municipalRallyGeneration=g_cityServices.demonstrations;
        return;
    }
    if(g_cityServices.protestActive&&g_evts.empty()&&CreateEvent(1,MON,false)) {
        g_municipalRally=g_evts.back().id;
        g_municipalRallyGeneration=g_cityServices.demonstrations;
    }
}
static void UpdateMunicipal(float dt,bool activeWorld) {
    g_cityGov.tick(dt);
    auto changes=g_cityServices.tick(dt,g_cityGov);
    if(changes.naturalConclusion)ConcludeMunicipalRally();
    SyncMunicipalRally(activeWorld);
    if(g_mayor) {
        if(changes.newOutages>0)Msg("ЖКХ: зарегистрирован сбой городской услуги",4.f);
        else if(changes.newProtest)Msg("В городе выросло недовольство. Откройте раздел ЖКХ и службы",4.f);
    }
    for(int i=0;i<(int)g_roadworks.sites.size();++i) {
        auto old=g_roadworks.sites[i].state;
        g_roadworks.tick(i,edges[i].len,dt);
        if(old==city::RepairState::Active&&g_roadworks.sites[i].state==city::RepairState::Ready)
            Msg("Ремонт завершён. Откройте дорогу в мэрии",4.f);
    }
    if(g_mayor&&pl.wanted==0){
        g_cityGov.salaryTimer+=dt;
        if(g_cityGov.salaryTimer>=60.f){g_cityGov.salaryTimer=0;if(g_cityGov.treasury>=450.f){g_cityGov.treasury-=450.f;pl.money+=450;Msg("Зарплата мэра: +450 ₽",2.5f);}}
    }
    if(!activeWorld)return;
    g_transitTimer-=dt;
    if(g_transitTimer<=0.f){
        g_transitTimer=18.f;
        int buses=0;for(const Car& c:cars)if(c.type==4&&c.mode==M_TRAFFIC&&!c.dead)buses++;
        if(buses<g_cityGov.busTarget()&&cars.size()<145){
            Car bus;bus.type=4;bus.mode=M_TRAFFIC;bus.col=C(232,188,47);
            PlaceCarOnRoad(bus,true);if(Dist(bus.p,PlayerPos())>80.f)cars.push_back(bus);
        } else if(buses>g_cityGov.busTarget()){
            for(Car& c:cars)if(c.type==4&&c.mode==M_TRAFFIC&&!c.dead&&!c.hold&&!c.jobCar&&Dist(c.p,PlayerPos())>150.f&&c.doc<0){
                c.type=2;c.col=CarPaint();break;
            }
        }
    }
}
static void UpdateNavigation(float dt) {
    if (!HasWaypoint()) return;
    if (g_delivery && (g_duty || pl.wanted > 0 || pl.hp <= 0)) {
        g_delivery = false; g_deliveryReward = 0; ClearWaypoint();
        Msg("Заказ курьера отменён", 3.f); return;
    }
    g_navRefresh -= dt;
    if (g_navRefresh <= 0.f) {
        g_navRefresh = 0.5f;
        if (NearestNode(NavPlayer()) != g_navStart) RecalculateNavigation();
    }
    if (Dist(NavPlayer(), NavTargetPos()) < 13.f) {
        if (g_delivery) {
            if (pl.car >= 0 && fabsf(cars[pl.car].speed) > 1.8f) return;
            pl.money += g_deliveryReward; g_deliveries++;
            char msg[100]; snprintf(msg, sizeof(msg), "Доставка выполнена! +%d ₽", g_deliveryReward);
            Msg(msg, 4.f); g_delivery = false; g_deliveryReward = 0;
        } else Msg(g_fuelTarget>=0?"Вы у АЗС. Остановитесь и нажмите U":"Вы прибыли к отмеченной точке", 3.f);
        ClearWaypoint();
    }
}
static void UpdatePlay(float dt) {
    g_time += dt; UpdateMunicipal(dt,true);
    pl.hurtFlash = std::max(0.f, pl.hurtFlash - dt);
    g_msgT = std::max(0.f, g_msgT - dt); g_notifT = std::max(0.f, g_notifT - dt);
    if (IsKeyPressed(KEY_H)) g_help = !g_help;
    if (!g_phone && !g_doc.open && !g_pick && IsKeyPressed(KEY_J)) StartCourier();
    if (!g_phone && IsKeyPressed(KEY_Y)) {
        g_weather = (g_weather + 1) % 3;
        char weatherMessage[80]; snprintf(weatherMessage, sizeof(weatherMessage), "Погода: %s", WEATHER_NAMES[g_weather]);
        Msg(weatherMessage, 2.f);
    }
    g_weatherMix = Lp(g_weatherMix, g_weather ? 1.f : 0.f, Cl(dt * 1.4f, 0.f, 1.f));
    g_rainMix = Lp(g_rainMix, g_weather == 2 ? 1.f : 0.f, Cl(dt * 1.2f, 0.f, 1.f));
    if (IsKeyPressed(KEY_G)) CycleQuality();
    if (IsKeyPressed(KEY_T)) { g_clockOff += 60.f; Msg("Прошёл час", 1.5f); }
    bool camApp = g_phone && g_app == 5;
    if (pl.wanted != g_prevWanted) { g_prevWanted = pl.wanted; OnWantedChanged(); }
    if (pl.car < 0) UpdateOnFoot(dt);
    else {
        Car& c = cars[pl.car];
        DrivePlayer(c, dt);
        if (!g_phone && !g_doc.open && IsKeyPressed(KEY_U)) RefuelPlayer();
        if (IsKeyPressed(KEY_F)) { if (fabsf(c.speed) < 9.f) ExitCar(); else Msg("Слишком быстро, чтобы выйти!", 1.5f); }
    }
    if (camApp) UpdateCameraApp(dt);
    else if (g_pick == 3) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            g_rayIgnoreCar = pl.car; RayHit h = RayCast(g_cam.position, CamDir(), 300.f, 3.f); g_rayIgnoreCar = -1;
            if (h.type == RH_NONE) Msg("Наведите прицел на место и нажмите ЛКМ", 2.f);
            else if (pl.money < EVT_COST[g_evtPickType]) { Msg("Не хватает денег", 2.5f); g_pick = 0; }
            else { if (CreateEvent(g_evtPickType, Vector2{h.p.x, h.p.z}, true)) pl.money -= EVT_COST[g_evtPickType]; g_pick = 0; }
        }
    } else if (g_pick) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            g_rayIgnoreCar = pl.car; RayHit h = RayCast(g_cam.position, CamDir(), 220.f, 3.f); g_rayIgnoreCar = -1;
            int price = g_pick == 1 ? 2000 : 0;
            if (h.type != RH_PED) Msg("Наведите прицел на человека и нажмите ЛКМ", 2.f);
            else if (pl.money < price) { Msg("Не хватает денег: нужно 2000 ₽", 2.5f); g_pick = 0; }
            else {
                pl.money -= price; HuntPed(h.idx);
                if (g_pick == 1) PushSms("Капитан Петров (ДПС)", "Принято. Ребята выехали, человек сам не рад будет.");
                else PushSms("102 · Полиция", "Заявление принято. Наряд направлен.");
                g_pick = 0;
            }
        }
    } else if (g_doc.open || (g_duty && g_job == JOB_AMB)) {}
    else if (g_duty && g_job == JOB_FIRE) HandleHose(dt);
    else HandleWeapons(dt);
    AuthorityInput();
    if (IsKeyPressed(KEY_B)) BribePolice(true);
    for (size_t i = 0; i < cars.size(); i++) {
        Car& c = cars[i];
        if (c.dead) {
            c.wreckT -= dt;
            if (c.wreckT <= 0 && pl.car != (int)i && Dist(c.p, PlayerPos()) > 90.f) { c.dead = false; c.hp = 100; MakeCivil(c); c.mode = M_TRAFFIC; PlaceCarOnRoad(c, true); }
            continue;
        }
        if (c.pull) continue;
        if (c.hold && c.mode != M_PLAYER) { c.speed = 0; continue; }
        if (c.mode == M_TRAFFIC || c.mode == M_CHASE || c.mode == M_EMERG) DriveAI(c, dt, i);
        else if (c.mode == M_PARK) {
            c.speed -= c.speed * Cl(5.f * dt, 0.f, 1.f);
            if (fabsf(c.speed) > 0.05f) c.p = c.p + Fwd(c.yaw) * (c.speed * dt); else c.speed = 0;
        }
    }
    UpdatePullCars(dt);
    for (Car& tw : cars) if (tw.type == 10 && tw.carrying >= 0 && tw.carrying < (int)cars.size()) { Car& q = cars[tw.carrying]; q.p = tw.p - Fwd(tw.yaw) * 1.2f; q.yaw = tw.yaw; q.speed = 0; q.hold = true; q.lift = 1.15f; q.mode = M_PARK; }
    CollideCars(dt);
    UpdatePeds(dt);
    UpdatePolice(dt);
    UpdatePickups(dt);
    UpdateProjs(dt); UpdateFires(dt); UpdateDrones(dt); UpdateServices(dt); UpdateHunts(dt);
    UpdateOfficers(dt); UpdateEvents(dt); UpdateAccidents(dt);
    UpdateJob(dt); UpdateTow(dt); UpdatePlayerCheck(dt);
    g_lightsOn = g_duty && g_task.active; if (g_osago > 0.f) g_osago -= dt;
    UpdatePhoneLogic(dt);
    // регенерация и смерть
    if (pl.hurtFlash <= 0) { pl.regenT += dt; if (pl.regenT > 1.f) { pl.regenT = 0; pl.hp = std::min(100.f, pl.hp + 1.f); } } else pl.regenT = 0;
    if (pl.hp <= 0) { g_scene = SC_WASTED; g_sceneT = 0; g_pick = 0; }
    UpdateNavigation(dt);
    UpdateCamera(dt);
}

// ----------------------------------------------------------------------------
//  Отрисовка мира
// ----------------------------------------------------------------------------
static void DrawDrone(const Drone& d, double t) {
    rlPushMatrix(); rlTranslatef(d.p.x, d.p.y, d.p.z); rlRotatef(d.yaw * RAD2DEG, 0, 1, 0); rlScalef(1.5f, 1.5f, 1.5f); g_yaw = d.yaw;
    Color body = C(96, 94, 88), dark = C(38, 38, 44);
    Part(0, 0, 0, 0.8f, 0.7f, 5.5f, body);
    Part(0, 0.12f, 2.9f, 0.5f, 0.45f, 1.3f, body);
    Part(0, -0.35f, 2.8f, 0.4f, 0.4f, 0.4f, C(30, 50, 110));
    for (int s = -1; s <= 1; s += 2) {
        rlPushMatrix(); rlTranslatef(1.9f * s, 0.05f, -0.2f); rlRotatef(38.f * s, 0, 1, 0); CubeS(4.4f, 0.12f, 0.85f, body); rlPopMatrix();
        Part(1.5f * s, 0.05f, -3.0f, 0.12f, 0.12f, 4.6f, dark);
        Part(1.5f * s, 0.45f, -5.1f, 0.1f, 0.9f, 0.8f, body);
    }
    Part(0, 0.8f, -5.0f, 3.2f, 0.1f, 0.8f, body);
    Part(0, 0.05f, -3.0f, 0.55f, 0.55f, 0.6f, dark);
    rlPushMatrix(); rlTranslatef(0, 0.05f, -3.35f); rlRotatef((float)(t * 900.0), 0, 0, 1); CubeS(1.8f, 0.08f, 0.04f, C(60, 60, 64)); rlPopMatrix();
    if (fmod(t, 0.8) < 0.4) Part(0, 0.5f, 0, 0.2f, 0.2f, 0.2f, C(255, 40, 40));
    rlPopMatrix();
}

static void DrawEventDecor(const Evt& e, double t) {
    Vector2 c = e.c;
    if (!e.active || Dist(c, g_cam2) > 280.f) return;
    Color back = e.type == 1 ? C(200, 40, 40) : C(40, 120, 220);
    BoxW(c.x, 0.6f, c.y, 0, 10.f, 1.2f, 5.f, C(96, 66, 44));
    BoxW(c.x, 3.6f, c.y - 2.6f, 0, 10.f, 4.8f, 0.3f, back);
    BoxW(c.x - 6.2f, 1.4f, c.y, 0, 1.2f, 2.4f, 1.2f, C(30, 30, 34)); BoxW(c.x + 6.2f, 1.4f, c.y, 0, 1.2f, 2.4f, 1.2f, C(30, 30, 34));
    if (e.type == 1) {
        BoxW(c.x, 1.9f, c.y + 1.f, 0, 1.2f, 1.1f, 0.8f, C(60, 60, 70));
        static const Color fc[3] = {C(240, 240, 240), C(40, 80, 200), C(210, 40, 40)};
        for (int k = 0; k < 10; k++) {
            float a = k * 0.628f, r = 13.f + (k & 1) * 4.f; float fx = c.x + sinf(a) * r, fz = c.y + cosf(a) * r;
            BoxW(fx, 2.2f, fz, 0, 0.1f, 4.4f, 0.1f, C(80, 80, 86));
            BoxW(fx + 0.7f, 3.8f, fz, (float)sin(t + k) * 0.2f, 1.4f, 0.9f, 0.05f, fc[k % 3]);
        }
    } else {
        static const Color bc[5] = {C(230, 60, 60), C(250, 200, 40), C(60, 170, 230), C(90, 200, 100), C(220, 90, 200)};
        for (int k = 0; k < 16; k++) {
            float a = k * 1.7f, r = 4.f + (k % 5) * 3.f;
            BoxW(c.x + sinf(a) * r, 5.f + 1.2f * sinf((float)t * 1.3f + k), c.y + cosf(a) * r, (float)t, 0.6f, 0.7f, 0.6f, bc[k % 5]);
        }
    }
}

static void DrawFuelStation(const StationPlace& station,int index,float distance) {
    const Vector2 p=station.p;const float yaw=station.yaw;
    if(!Visible(p,22.f))return;
    Color trim=g_cityGov.fuel[index]<.1f?C(221,91,58):C(24,181,160);
    rlPushMatrix();rlTranslatef(p.x,0.f,p.y);rlRotatef(yaw*RAD2DEG,0,1,0);g_yaw=yaw;
    Part(0,.035f,0,32,.07f,29,Mt(C(92,99,106),MT_ASPH));
    Part(0,4.6f,0,21,.58f,17,Mt(C(220,229,232),MT_PAINT));
    Part(0,4.52f,8.52f,21.1f,.42f,.18f,Mt(trim,MT_EMIS));
    Part(0,4.52f,-8.52f,21.1f,.42f,.18f,Mt(trim,MT_EMIS));
    for(int x:{-1,1})for(int z:{-1,1})Part(x*8.6f,2.1f,z*6.6f,.38f,4.2f,.38f,Mt(C(218,225,230),MT_METAL));
    for(int pump:{-1,0,1}){
        float x=pump*6.f;
        Part(x,.16f,0,2.5f,.3f,3.8f,Mt(C(194,197,196),MT_WALK));
        Part(x,1.05f,0,.92f,1.8f,1.28f,Mt(C(238,240,240),MT_PAINT));
        Part(x,1.5f,.73f,.61f,.48f,.05f,Mt(C(22,45,58),MT_GLASS));
        Part(x,1.85f,0,1.05f,.24f,1.4f,Mt(trim,MT_EMIS));
        if(distance<90.f) { Part(x+.54f,.85f,.24f,.06f,1.18f,.07f,Mt(C(29,35,38),MT_METAL)); Part(x+.54f,.32f,.11f,.07f,.06f,.32f,C(29,35,38)); }
    }
    Part(0,1.65f,-11.2f,14.f,3.3f,4.8f,Mt(C(202,211,219),MT_WALK));
    Part(0,2.f,-8.75f,10,1.45f,.08f,Mt(C(38,63,78),MT_GLASS));
    Part(0,3.08f,-8.72f,14,.34f,.09f,Mt(trim,MT_EMIS));
    Part(13.2f,3.6f,7.f,.28f,7.2f,.28f,Mt(C(92,107,117),MT_METAL));
    Part(13.2f,6.1f,7.f,3.5f,1.7f,.8f,Mt(trim,MT_PAINT));
    if(g_quality>0 && !g_shadowPass && distance<115.f) {
        Color dark=Mt(C(50,53,51),MT_METAL);
        // Ribbed canopy underside, window divisions, hose loop, kerb protectors.
        for(int k=-4;k<=4;k++)Part(k*2.15f,4.27f,0,.12f,.09f,16.3f,dark);
        for(int k=-3;k<=3;k++)Part(k*1.35f,2.f,-8.69f,.10f,1.48f,.10f,dark);
        Part(0,1.1f,-8.66f,1.6f,2.12f,.10f,Mt(C(44,55,57),MT_GLASS));
        for(int n=-1;n<=1;n++) {
            float x=n*6.f;
            for(int side:{-1,1})
                Part(x+side*1.0f,.68f,1.8f,.17f,1.0f,.17f,Mt(C(206,179,73),MT_PAINT));
            for(int k=0;k<6;k++)
                Part(x,1.50f+(k%2)*.10f,.764f,.09f,.055f,.012f,Mt(C(151,192,161),MT_EMIS));
            Color hose=C(38,35,32);
            DrawCylinderEx({x+.5f,1.6f,-.16f},{x+.78f,.68f,-.18f},.036f,.036f,5,hose);
            DrawCylinderEx({x+.78f,.68f,-.18f},{x+.58f,.24f,-.18f},.036f,.036f,5,hose);
            DrawCylinderEx({x+.58f,.24f,-.18f},{x+.50f,.85f,.12f},.036f,.036f,5,hose);
        }
    }
    if(g_night>.35f&&!g_shadowPass){
        for(int x:{-1,1})Part(x*5.f,4.24f,0,1.8f,.08f,5.f,Mt(C(255,244,208),MT_EMIS));
    }
    rlPopMatrix();
}
// Decorative urban infrastructure. Anchored to existing road edges, never changes
// navigation, collisions, traffic or station stock. Segments remain above vehicles.
static void DrawStreetDetail(const Edge& e, Vector2 cam, bool shadow) {
    if(g_quality==0 || e.cls>2 || e.len<32.f) return;
    Vector2 a=nodes[e.a].p, r=RightOf(e.d);
    const float yaw=atan2f(e.d.x,e.d.y), range=g_quality==2?140.f:85.f;
    float along=Cl(Dot(cam-a,e.d),0.f,e.len);
    if(Dist(cam,a+e.d*along)>range) return;
    int count=std::max(1,(int)ceilf((e.len-20.f)/42.f));
    float stride=(e.len-20.f)/count;
    // Keep poles off the carriageway and away from intersections.
    for(int k=0;k<=count;k++) {
        float u=10.f+stride*k;
        Vector2 q=a+e.d*u+r*(e.hw+2.9f);
        if(Dist(q,cam)>range)continue;
        DrawCylinder({q.x,.10f,q.y},.085f,.13f,8.2f,6,Mt(C(92,88,77),MT_METAL));
        BoxW(q.x,.22f,q.y,yaw,.38f,.44f,.38f,Mt(C(143,135,118),MT_WALK));
        BoxW(q.x,8.0f,q.y,yaw,.92f,.12f,.15f,Mt(C(89,84,75),MT_METAL));
        if(k==count)continue;
        for(int wire=-1;wire<=1;wire+=2) {
            Vector2 start=q+r*(wire*.32f);
            Color cable=Mt(C(36,35,32),MT_METAL);
            const int segments=g_quality==2?6:3;
            Vector3 prev{start.x,8.1f,start.y};
            for(int j=1;j<=segments;j++) {
                float t=j/(float)segments;
                Vector2 v=start+e.d*(stride*t);
                Vector3 next{v.x,8.1f-.62f*4.f*t*(1.f-t),v.y};
                if(g_quality==2) DrawCylinderEx(prev,next,.026f,.026f,4,cable);
                else DrawLine3D(prev,next,C(36,35,32));
                prev=next;
            }
        }
        if(!shadow && g_quality==2 && Dist(q,cam)<62.f) {
            Vector2 drain=a+e.d*u+r*(e.hw-.28f);
            BoxW(drain.x,.11f,drain.y,yaw,.46f,.014f,.68f,C(41,40,37));
            for(int j=-4;j<=4;j++) {
                Vector2 v=drain+e.d*(j*.073f);
                BoxW(v.x,.12f,v.y,yaw,.41f,.012f,.027f,Mt(C(108,105,95),MT_METAL));
            }
            Vector2 q2=q+e.d*2.f;
            BoxW(q2.x,.043f,q2.y,yaw,.6f,.012f,.6f,Mt(C(100,96,86),MT_WALK));
        }
    }
}
// Visible roadworks and municipal traffic-control staff. These models are purely
// fictional decoration; closure/traffic decisions use the road graph above.
static void DrawRoadworksDecor(Vector2 cam,bool shadow,double time) {
    for(int i=0;i<(int)g_roadworks.sites.size();++i) {
        const auto& job=g_roadworks.sites[i];
        if(job.state==city::RepairState::Available)continue;
        const Edge& e=edges[i];Vector2 a=nodes[e.a].p, mid=a+e.d*(e.len*.5f), r=RightOf(e.d);
        if(Dist(mid,cam)>150.f+e.len*.5f)continue;
        float yaw=atan2f(e.d.x,e.d.y);
        float len=e.len-22.f;
        if(!shadow) {
            // Repair surface is deliberately visual only; old geometry remains the same.
            GroundSurface(mid.x,.106f,mid.y,yaw,e.hw*1.72f,.009f,len,
                Mt(job.state==city::RepairState::Complete?C(86,83,79):C(155,113,73),MT_ASPH),g_texAsphalt,4.0f);
            if(g_roadworks.closed(i)&&job.progress>0) {
                float done=len*job.progress;
                Vector2 q=a+e.d*(11.f+done*.5f);
                GroundSurface(q.x,.118f,q.y,yaw,e.hw*1.72f,.008f,done,
                    Mt(C(76,73,71),MT_ASPH),g_texAsphalt,4.0f);
            }
        }
        if(!g_roadworks.closed(i))continue;
        for(int end:{-1,1}) {
            float u=end<0?10.f:e.len-10.f;
            Vector2 gate=a+e.d*u;
            // Traffic gates on the sides leave a clearly marked access lane for the emergency simulation.
            for(int side:{-1,1}) {
                Vector2 p=gate+r*(side*e.hw*.66f);
                BoxW(p.x,.17f,p.y,yaw,1.10f,.34f,.52f,C(86,89,90));
                BoxW(p.x,.72f,p.y,yaw,1.3f,.21f,.09f,C(236,233,220));
                for(int n=-2;n<=2;n+=2){
                    Vector2 stripe=p+r*(n*.25f);
                    BoxW(stripe.x,.72f,stripe.y,yaw,.24f,.22f,.11f,C(244,115,31));
                }
                BoxW(p.x,1.04f,p.y,yaw,.18f,.18f,.18f,Mt(C(253,193,52),MT_EMIS));
            }
            Vector2 post=gate+r*(e.hw+1.6f);
            BoxW(post.x,.8f,post.y,yaw,.1f,1.6f,.10f,Mt(C(90,91,93),MT_METAL));
            BoxW(post.x,1.45f,post.y,yaw,1.3f,.62f,.13f,C(36,80,170));
            BoxW(post.x,1.56f,post.y,yaw,.78f,.12f,.15f,C(245,245,230));
            BoxW(post.x,1.32f,post.y,yaw,.48f,.10f,.15f,C(245,245,230));
            if(!shadow&&Dist(post,cam)<74.f) {
                Vector2 officer=post+r*.48f;
                DrawHuman({officer.x,.1f,officer.y},yaw+(end>0?0.f:PI),0,0,0,
                          C(215,225,66),C(35,45,65),C(230,193,159),C(25,34,53),C(216,225,66),false);
            }
        }
        const int cones=std::min(16,(int)(len/5.f));
        for(int k=0;k<cones;k++){
            Vector2 p=a+e.d*(11.f+(k+.5f)*len/cones)+r*(e.hw*.9f);
            if(Dist(p,cam)>140.f)continue;
            DrawCylinder({p.x,.11f,p.y},.15f,.27f,.55f,g_quality==0?5:8,C(245,102,24));
            DrawCylinder({p.x,.40f,p.y},.17f,.20f,.1f,6,C(232,232,224));
        }
        if(!shadow&&Dist(mid,cam)<95.f) {
            // Parked traffic-control prop near the closed span, well outside driving lanes.
            Vector2 p=mid+r*(e.hw+2.1f);
            if(!PointInAnyBuilding(p,1.5f)) {
                Car marker;marker.p=p;marker.yaw=yaw;marker.type=3;marker.mode=M_PARK;marker.col=C(224,227,229);
                DrawCar(marker,Dist(p,cam),time);
            }
        }
    }
}
static void DrawWorld(bool shadow) {
    double t = GetTime();
    Vector2 cam = shadow ? Vector2{g_cam.target.x, g_cam.target.z} : g_cam2;
    g_shadowPass = shadow;
    auto LIM = [&](float v) { return shadow ? std::min(v, 125.f) : v * DetailScale(); };
    const float roadRange = g_quality==0?210.f:420.f*DetailScale();
    const int roadSides=g_quality==0?9:20;
    if (!shadow) {
        GroundSurface(0,-.05f,0,0,3200,.1f,2800,Mt(C(124,133,91),MT_GRASS),g_texGrass,5.f);
        { Vector2 a = M2W(55, 35), b = M2W(232, 128);
          GroundSurface((a.x+b.x)*.5f,.015f,(a.y+b.y)*.5f,0,b.x-a.x,.03f,b.y-a.y,Mt(C(112,139,92),MT_GRASS),g_texGrass,5.f); }
        Color fence = Mt(C(170, 170, 172), MT_WALK);
        BoxW(0, 1.5f, -BZ - 6, 0, 2 * BX + 40, 3, 1, fence); BoxW(0, 1.5f, BZ + 6, 0, 2 * BX + 40, 3, 1, fence);
        BoxW(-BX - 6, 1.5f, 0, 0, 1, 3, 2 * BZ + 40, fence); BoxW(BX + 6, 1.5f, 0, 0, 1, 3, 2 * BZ + 40, fence);
        Color walk = Mt(Mix(C(174, 166, 147), C(106, 110, 113), g_rainMix), MT_WALK),
              asph = Mt(Mix(C(111, 106, 98), C(47, 53, 56), g_rainMix), MT_ASPH);
        for (const Edge& e : edges) {
            Vector2 m = (nodes[e.a].p + nodes[e.b].p) * 0.5f;
            if (Dist(m, cam) > roadRange + e.len * 0.5f) continue;
            GroundSurface(m.x,.02f,m.y,atan2f(e.d.x,e.d.y),2*(e.hw+4.f),.04f,e.len+.2f,walk,g_texPaving,2.4f);
        }
        for (const Node& n : nodes) if (n.adj.size() >= 3 && Dist(n.p, cam) < roadRange) DrawCylinder(Vector3{n.p.x, 0.f, n.p.y}, n.maxhw + 4.f, n.maxhw + 4.f, 0.04f, roadSides, walk);
        DrawCylinder(Vector3{MON.x, 0.f, MON.y}, 34.5f, 34.5f, 0.04f, 36, walk);
        for (const Edge& e : edges) {
            Vector2 m = (nodes[e.a].p + nodes[e.b].p) * 0.5f;
            if (Dist(m, cam) > roadRange + e.len * 0.5f) continue;
            GroundSurface(m.x,.05f,m.y,atan2f(e.d.x,e.d.y),2*e.hw,.1f,e.len+.1f,asph,g_texAsphalt,5.0f);
            // Maintenance changes decorative pavement repair patches, never collision or traffic safety.
            if(g_cityGov.upkeep<2&&e.len>28.f&&Dist(m,cam)<135.f*DetailScale()){
                int patches=g_cityGov.upkeep==0?3:1;
                for(int k=0;k<patches;k++){
                    Vector2 q=nodes[e.a].p+e.d*(e.len*(.26f+.21f*k))+RightOf(e.d)*((k&1)?e.hw*.4f:-e.hw*.4f);
                    BoxW(q.x,.106f,q.y,atan2f(e.d.x,e.d.y),1.6f+.35f*k,.004f,2.1f+.2f*k,Mt(C(45,50,59),MT_ASPH));
                }
            }
        }
        for (const Node& n : nodes) if (n.adj.size() >= 3 && Dist(n.p, cam) < roadRange) DrawCylinder(Vector3{n.p.x, 0.f, n.p.y}, n.maxhw + 0.3f, n.maxhw + 0.3f, 0.1f, roadSides, asph);
        DrawCylinder(Vector3{MON.x, 0.f, MON.y}, 30.5f, 30.5f, 0.1f, 36, asph);
        DrawCylinder(Vector3{MON.x, 0.f, MON.y}, 11.5f, 11.5f, 0.26f, 28, Mt(C(120, 170, 96), MT_GRASS));
        DrawCylinder(Vector3{W0.x, 0.f, W0.y}, 11.f, 11.f, 0.1f, roadSides, asph);
        DrawCylinder(Vector3{W0.x, 0.1f, W0.y}, 4.f, 4.f, 0.2f, 16, Mt(C(120, 170, 96), MT_GRASS));
        // бордюры вдоль дорог (обрываются у перекрёстков)
        for (const Edge& e : edges) {
            Vector2 m = (nodes[e.a].p + nodes[e.b].p) * 0.5f;
            if (Dist(m, cam) > 260.f * DetailScale() + e.len * 0.5f) continue;
            float a0 = nodes[e.a].adj.size() >= 3 ? nodes[e.a].maxhw + 0.6f : 0.f, a1 = nodes[e.b].adj.size() >= 3 ? nodes[e.b].maxhw + 0.6f : 0.f, len = e.len - a0 - a1;
            if (len < 3.f) continue;
            Vector2 c0 = nodes[e.a].p + e.d * (a0 + len * 0.5f); float yaw = atan2f(e.d.x, e.d.y);
            for (int sd = -1; sd <= 1; sd += 2) { Vector2 q = c0 + RightOf(e.d) * ((float)sd * (e.hw + 0.12f)); BoxW(q.x, 0.075f, q.y, yaw, 0.26f, 0.15f, len, Mt(C(182, 182, 178), MT_WALK)); }
        }
        // пешеходные переходы
        for (const Node& n : nodes) {
            if (n.adj.size() < 3 || n.border || Dist(n.p, cam) > (g_quality==0?65.f:150.f) || Dist(n.p, MON) < 40.f) continue;
            for (const Link& l : n.adj) {
                Vector2 d = Norm(nodes[l.n].p - n.p), c0 = n.p + d * (n.maxhw + 3.0f); float yaw = atan2f(d.x, d.y); int N = (int)l.hw;
                for (int k = -N; k <= N; k++) { Vector2 q = c0 + RightOf(d) * ((float)k * 0.95f); if(g_quality==0) GroundQuad(q.x,.118f,q.y,yaw,.5f,3.2f,Texture2D{},1.f,C(232,232,226)); else BoxW(q.x,0.108f,q.y,yaw,.5f,.012f,3.2f,C(232,232,226)); }
            }
        }
        { Vector2 lc = M2W(508, 330); Color fc = Mt(C(150, 152, 156), MT_METAL);       // штрафстоянка
          BoxW(lc.x, 0.05f, lc.y, 0, 70, 0.1f, 44, asph);
          BoxW(lc.x, 1.1f, lc.y - 22.15f, 0, 70.6f, 2.2f, 0.3f, fc); BoxW(lc.x, 1.1f, lc.y + 22.15f, 0, 70.6f, 2.2f, 0.3f, fc); BoxW(lc.x + 35.15f, 1.1f, lc.y, 0, 0.3f, 2.2f, 44.f, fc);
          BoxW(lc.x - 35.15f, 1.1f, lc.y - 13.5f, 0, 0.3f, 2.2f, 17.f, fc); BoxW(lc.x - 35.15f, 1.1f, lc.y + 13.5f, 0, 0.3f, 2.2f, 17.f, fc);
          BoxW(lc.x - 35.f, 3.4f, lc.y - 8.f, 0, 0.4f, 1.4f, 7.f, Mt(C(40, 90, 200), MT_PAINT)); }
        // разметка
        for (const Dash& d : dashes) {
            if (Dist(d.p, cam) > 220.f * DetailScale()) continue;
            if (d.cls == 1) {
                BoxW(d.p.x, 0.105f, d.p.y, d.yaw, 0.18f, 0.012f, d.len - 24.f, C(230, 200, 60));
                Vector2 r = RightOf(Fwd(d.yaw)) * 0.3f;
                BoxW(d.p.x + r.x, 0.105f, d.p.y + r.y, d.yaw, 0.18f, 0.012f, d.len - 24.f, C(230, 200, 60));
            } else BoxW(d.p.x, 0.105f, d.p.y, d.yaw, 0.2f, 0.012f, d.len, C(226, 226, 220));
        }
    }
    DrawRoadworksDecor(cam,shadow,t);
    if(g_quality>0) for(const Edge& e:edges) DrawStreetDetail(e,cam,shadow);
    // фонари: сбой электроснабжения отражается на освещении игрового города
    const bool cityLightsPowered=g_cityServices.utilities[0].outage<=0.f;
    for (const Pole& p : poles) {
        if (Dist(p.p, cam) > LIM(170.f) || !Visible(p.p, 4)) continue;
        BoxW(p.p.x, 4.f, p.p.y, 0, 0.18f, 8.f, 0.18f, Mt(C(80, 82, 88), MT_METAL));
        Vector2 o = Fwd(p.yaw) * 1.1f;
        BoxW(p.p.x + o.x, 8.0f, p.p.y + o.y, p.yaw, 0.3f, 0.2f, 1.4f, Mt(C(90, 92, 98), MT_METAL));
        BoxW(p.p.x + o.x * 1.7f, 7.85f, p.p.y + o.y * 1.7f, p.yaw, 0.45f, 0.12f, 0.6f, cityLightsPowered?Mt(C(255, 240, 190), MT_EMIS):Mt(C(85, 88, 91), MT_METAL));
        if (cityLightsPowered && !shadow && g_night > 0.25f) {
            DrawCylinder(Vector3{p.p.x + o.x * 1.7f, 0.118f, p.p.y + o.y * 1.7f}, 6.5f, 6.5f, 0.01f, 18, C(255, 214, 150, 22));
            DrawCylinder(Vector3{p.p.x + o.x * 1.7f, 0.122f, p.p.y + o.y * 1.7f}, 3.6f, 3.6f, 0.01f, 16, C(255, 214, 150, 26));
        }
    }
    for (const Tree& tr : trees) {
        float d = Dist(tr.p, cam); if (d > LIM(200.f) || !Visible(tr.p, 4)) continue;
        DrawTree(tr, d);
    }
    for (const Building& b : blds) {
        float d = Dist(b.c, cam); if (d > LIM(480.f) + b.r || !Visible(b.c, b.r)) continue;
        DrawBuilding(b, d);
    }
    if(g_quality>0||Dist(MON,cam)<240.f) {
        Color st = Mt(C(190, 190, 194), MT_WALK);
        BoxW(MON.x, 0.6f, MON.y, 0, 12, 1.2f, 12, Mt(C(150, 150, 156), MT_WALK));
        BoxW(MON.x, 2.4f, MON.y, 0, 7, 2.4f, 7, st);
        BoxW(MON.x, 5.0f, MON.y, 0, 4.6f, 3.f, 4.6f, Mt(C(170, 170, 176), MT_WALK));
        BoxW(MON.x, 22.f, MON.y, 0.785f, 2.6f, 34.f, 2.6f, Mt(C(200, 200, 204), MT_PAINT));
        BoxW(MON.x, 40.f, MON.y, 0, 3.4f, 4.f, 1.2f, Mt(C(214, 180, 70), MT_METAL));
        BoxW(MON.x, 40.5f, MON.y, 0, 1.2f, 5.f, 3.4f, Mt(C(214, 180, 70), MT_METAL));
    }
    if (!shadow) for (const Pickup& k : picks) {
        if (Dist(k.p, cam) > 140.f) continue;
        float bob = 0.9f + 0.15f * sinf((float)t * 3.f + k.rot);
        BoxW(k.p.x, bob, k.p.y, k.rot, 0.7f, 0.18f, 0.4f, Mt(C(60, 190, 80), MT_EMIS));
        BoxW(k.p.x, bob + 0.12f, k.p.y, k.rot, 0.3f, 0.08f, 0.16f, C(230, 235, 190));
    }
    for (size_t i = 0; i < cars.size(); i++) {
        float d = Dist(cars[i].p, cam); if (d > LIM(330.f) || !Visible(cars[i].p, 4)) continue;
        DrawCar(cars[i], d, t);
    }
    for (const SecCam& c : g_cams) {
        if (Dist(c.p, cam) > LIM(150.f) || !Visible(c.p, 2)) continue;
        BoxW(c.p.x, 3.f, c.p.y, 0, 0.2f, 6.f, 0.2f, Mt(C(80, 82, 88), MT_METAL));
        if (c.alive) {
            BoxW(c.p.x, 6.2f, c.p.y, (float)t * 0.5f, 0.5f, 0.4f, 0.9f, Mt(C(210, 210, 215), MT_PAINT));
            if (fmod(t, 1.0) < 0.5) BoxW(c.p.x, 6.5f, c.p.y, 0, 0.14f, 0.14f, 0.14f, Mt(C(255, 30, 30), MT_EMIS));
        } else BoxW(c.p.x, 5.8f, c.p.y, 0.8f, 0.4f, 0.3f, 0.7f, C(50, 50, 54));
    }
    if (!shadow) for (const Fire& f : g_fires) {
        if (Dist(f.p, cam) > 220.f || !Visible(f.p, 4)) continue;
        float k = Cl(f.life / 6.f, 0.2f, 1.f), sc = f.big ? 1.8f : 1.f;
        for (int i = 0; i < 4; i++) {
            float ph = (float)t * 7.f + i * 1.7f + f.p.x, h = (1.2f + 0.9f * sinf(ph) + i * 0.3f) * k * sc;
            BoxW(f.p.x + cosf(i * 2.1f) * 0.9f * sc, h * 0.5f, f.p.y + sinf(i * 2.1f) * 0.9f * sc, ph, 0.7f * sc, h, 0.7f * sc, Mt((i & 1) ? C(255, 150, 30) : C(255, 220, 60), MT_EMIS));
        }
        BoxW(f.p.x, 4.f + (float)fmod(t * 2.0, 3.0), f.p.y, 0.5f, 1.4f * sc, 1.4f * sc, 1.4f * sc, C(62, 62, 66));
    }
    for (const Ped& p : peds) {
        float d = Dist(p.p, cam); if (d > LIM(130.f) || !Visible(p.p, 1)) continue;
        float lie = (p.state == P_DOWN || p.state == P_DEAD) ? 1.f : 0.f;
        DrawHuman(Vector3{p.p.x, 0.06f, p.p.y}, p.yaw, p.anim, lie, 0, p.shirt, p.pants, p.skin, p.hair, p.shirt, false, p.callT > 0);
        if (!shadow && p.callT > 0 && fmod(t, 0.6) < 0.3) BoxW(p.p.x, 2.5f, p.p.y, 0, 0.25f, 0.25f, 0.25f, Mt(C(255, 40, 40), MT_EMIS));
        if (!shadow && p.huntT > 0) BoxW(p.p.x, 2.5f, p.p.y, (float)t * 3.f, 0.3f, 0.3f, 0.3f, Mt(C(60, 100, 255), MT_EMIS));
    }
    bool fpCam = g_phone && g_app == 5 && !g_selfie;
    if (pl.car < 0 && !fpCam)
    { Color sh, pa, ja; LookFor(sh, pa, ja);
      DrawHuman(Vector3{pl.p.x, pl.y + 0.06f, pl.p.y}, pl.yaw, pl.anim, 0, pl.punchT, sh, pa, C(232, 192, 160), C(70, 50, 36), ja, true, g_phone && g_app == 5, (g_duty && (g_job == JOB_AMB || g_job == JOB_FIRE)) ? -1 : g_wsel); }
    for (const Officer& o : g_off) {
        float d = Dist(o.p, cam); if (d > LIM(140.f) || !Visible(o.p, 1)) continue;
        Color sh = o.kind == 1 ? C(205, 225, 70) : C(44, 68, 128);
        DrawHuman(Vector3{o.p.x, 0.06f, o.p.y}, o.yaw, o.anim, o.mode == 3 ? 1.f : 0.f, 0, sh, C(30, 34, 52), C(230, 190, 160), C(24, 30, 62), sh, false, false, o.mode == 1 ? 3 : -1);
    }
    if (!shadow) for (const Accident& ac : g_acc) {
        if (ac.state >= 3 || Dist(ac.p, cam) > 200.f) continue;
        Vector2 f = Fwd(cars[ac.a].yaw);
        BoxW(ac.p.x - f.x * 9.f, 0.5f, ac.p.y - f.y * 9.f, 0.785f, 0.7f, 0.7f, 0.08f, Mt(C(220, 40, 40), MT_EMIS));
        for (int k = 0; k < 4; k++) BoxW(ac.p.x - f.x * (4.f + k * 1.5f) + 2.f, 0.3f, ac.p.y - f.y * (4.f + k * 1.5f), 0, 0.35f, 0.6f, 0.35f, C(250, 120, 20));
    }
    if (!shadow) for (const Evt& e : g_evts) DrawEventDecor(e, t);
    if (!shadow && g_task.active && g_task.kind == TK_ACC) { BoxW(g_task.pos.x, 0.5f, g_task.pos.y - 8.f, 0.785f, 0.7f, 0.7f, 0.08f, Mt(C(220, 40, 40), MT_EMIS)); for (int k = 0; k < 4; k++) BoxW(g_task.pos.x + 2.f, 0.3f, g_task.pos.y - 3.f - k * 1.5f, 0, 0.35f, 0.6f, 0.35f, C(250, 120, 20)); }
    for (const Drone& d : g_drones) DrawDrone(d, t);
    for (const Proj& q : g_projs) {
        if (q.kind == WK_ROCKET || q.kind == WK_MANPADS) BoxW(q.p.x, q.p.y, q.p.z, atan2f(q.v.x, q.v.z), 0.22f, 0.22f, 1.1f, C(225, 225, 205));
        else BoxW(q.p.x, q.p.y, q.p.z, (float)t * 5.f, 0.25f, 0.25f, 0.25f, q.kind == WK_GRENADE ? C(60, 100, 50) : C(240, 140, 30));
    }
    for(int i=0;i<city::Municipal::stationCount;i++)if(g_stations[i].valid){
        float df=Dist(g_stations[i].p,cam);
        if(df < LIM(240.f))DrawFuelStation(g_stations[i],i,df);
    }
    if (!shadow && HasWaypoint()) {
        const Vector2 p = NavTargetPos();
        if (Dist(p, cam) < 180.f) {
            DrawCylinder(Vector3{p.x, 0.1f, p.y}, 2.4f, 2.4f, 0.12f, 18, Mt(NavColor(), MT_EMIS));
            BoxW(p.x, 3.2f, p.y, (float)t * .45f, .35f, 6.f, .35f, Mt(NavColor(), MT_EMIS));
        }
    }
    g_shadowPass = false;
}

// ============================================================================
//  ГРАФИКА: время суток, шейдерное освещение, карта теней, небо
// ============================================================================
static const char* GFX_VS = R"GLSL(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor;
uniform mat4 mvp;
out vec3 fragPos; out vec2 fragTexCoord; out vec4 fragColor;
void main() { fragPos = vertexPosition; fragTexCoord = vertexTexCoord; fragColor = vertexColor; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)GLSL";
static const char* GFX_FS = R"GLSL(#version 330
in vec3 fragPos; in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform sampler2D shadowMap; uniform mat4 lightVP;
uniform vec3 sunDir; uniform vec3 sunCol; uniform vec3 ambSky; uniform vec3 ambGnd; uniform vec3 viewPos; uniform vec3 fogCol;
uniform float fogDen; uniform float night; uniform float shadowOn; uniform float texel;
out vec4 finalColor;
float hash21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p) { vec2 i = floor(p); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);
  float a = hash21(i), b = hash21(i + vec2(1.0, 0.0)), c = hash21(i + vec2(0.0, 1.0)), d = hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y); }
float shadowAt(vec3 p, vec3 N, float ndl) {
  vec4 lp = lightVP * vec4(p + N * 0.16, 1.0);
  vec3 pc = lp.xyz / lp.w * 0.5 + 0.5;
  if (pc.x < 0.0 || pc.x > 1.0 || pc.y < 0.0 || pc.y > 1.0 || pc.z > 1.0) return 1.0;
  float bias = 0.0016 + 0.0042 * (1.0 - ndl);
  float s = 0.0;
  for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) {
    float d = texture(shadowMap, pc.xy + vec2(float(x), float(y)) * texel * 1.4).r;
    s += (pc.z - bias > d) ? 0.0 : 1.0;
  }
  s /= 9.0;
  vec2 e = min(pc.xy, 1.0 - pc.xy);
  return mix(1.0, s, smoothstep(0.0, 0.08, min(e.x, e.y)));
}
void main() {
  vec4 tex = texture(texture0, fragTexCoord);
  vec4 base = tex * fragColor * colDiffuse;
  if (base.a < 0.6) { finalColor = base; return; }
  int code = int(floor((1.0 - base.a) * 255.0 + 0.5));
  vec3 alb = pow(base.rgb, vec3(2.2));
  vec3 N = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
  vec3 V = normalize(viewPos - fragPos);
  if (dot(N, V) < 0.0) N = -N;
  float ndl = max(dot(N, sunDir), 0.0);
  float sh = 1.0;
  if (shadowOn > 0.5 && ndl > 0.0) sh = shadowAt(fragPos, N, ndl);
  vec3 hemi = mix(ambGnd, ambSky, N.y * 0.5 + 0.5);
  float ao = (N.y < 0.6) ? mix(0.42, 1.0, smoothstep(0.0, 3.8, fragPos.y)) : 1.0;
  float n1 = vnoise(fragPos.xz * 0.9), n2 = vnoise(fragPos.xz * 5.0);
  if (code == 7) { alb *= (0.84 + 0.24 * n2) * (0.94 + 0.12 * n1); }
  else if (code == 6) { alb *= (0.90 + 0.15 * n2); }
  else if (code == 8) { alb *= (0.78 + 0.34 * n1) * (0.93 + 0.14 * n2); }
  else if (code == 9) { alb *= 0.74 + 0.42 * vnoise(fragPos.xz * 2.2 + vec2(fragPos.y * 1.7, 0.0)); }
  vec3 col = alb * (hemi * ao + sunCol * ndl * sh);
  float wmask = smoothstep(1.15, 1.6, tex.b / (tex.r + 0.02));
  if (wmask > 0.01) {
    vec3 cell = floor(fragPos / 3.0);
    float lit = step(0.42, hash21(cell.xz * 1.37 + vec2(cell.y * 7.1, 0.0)));
    vec3 refl = ambSky * 1.4 + sunCol * pow(max(dot(reflect(-V, N), sunDir), 0.0), 30.0) * sh;
    vec3 dayc = mix(col, refl * 0.48 + alb * 0.15, 0.35);
    vec3 nightc = mix(alb * 0.10, vec3(1.0, 0.78, 0.42) * 0.9, lit);
    col = mix(col, mix(dayc, nightc, night), wmask);
  }
  if (code == 1) { col = alb * (1.0 + 2.2 * night); }
  else if (code == 2 || code == 3 || code == 10) {
    vec3 H = normalize(sunDir + V);
    float sp = pow(max(dot(N, H), 0.0), code == 2 ? 75.0 : (code == 10 ? 60.0 : 38.0));
    float k = (code == 2) ? 1.0 : ((code == 10) ? 0.9 : 0.5);
    col += sunCol * sp * sh * k;
    float fr = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    col = mix(col, ambSky * 1.5 + vec3(0.03), fr * (code == 2 ? 0.55 : 0.22));
  }
  float dist = length(viewPos - fragPos);
  float f = 1.0 - exp(-pow(dist * fogDen, 2.0));
  col = mix(col, pow(fogCol, vec3(2.2)), clamp(f, 0.0, 1.0));
  // Warm filmic grade without flattening shadow colors.
  col *= vec3(0.94, 0.86, 0.72);
  float luminance = dot(col, vec3(0.2126, 0.7152, 0.0722));
  col = mix(vec3(luminance), col, 0.86 + night * 0.14);
  col = (col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14);
  col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2));
  finalColor = vec4(col, 1.0);
}
)GLSL";

static Shader g_shader;
static bool g_shaderLoaded = false, g_shadowOk = false, g_lightingAttempted=false, g_shadowAttempted=false;
static RenderTexture2D g_shadowRT;
static const int SHADOW_RES = 2048;
static const float SHADOW_SPAN = 170.f;
static int L_sunDir = -1, L_sunCol = -1, L_ambSky = -1, L_ambGnd = -1, L_view = -1, L_fogCol = -1, L_fogDen = -1, L_night = -1, L_shadowOn = -1, L_lightVP = -1, L_shadowMap = -1, L_texel = -1;
static float A_sun[3] = {0.3f, 0.9f, 0.3f}, A_sunCol[3], A_ambSky[3], A_ambGnd[3], A_fog[3], A_fogDen = 0.0022f;
static Vector3 A_sunRaw{0.3f, 0.9f, 0.3f};
static Color A_skyTop{86, 140, 214, 255}, A_skyHor{206, 219, 236, 255};
static float ClockMin() { float m = 16.f * 60.f + 20.f + g_time / 6.f + g_clockOff; return fmodf(m, 1440.f); }
static void ClockStr(char* b, size_t n) { int m = (int)ClockMin(); snprintf(b, n, "%02d:%02d", m / 60, m % 60); }
static float Sm(float a, float b, float x) { float t = Cl((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
static Vector3 V3Lerp(Vector3 a, Vector3 b, float t) { return Vector3{Lp(a.x, b.x, t), Lp(a.y, b.y, t), Lp(a.z, b.z, t)}; }

static void UpdateAtmosphere() {
    float h = ClockMin() / 60.f, ang = (h - 6.f) / 12.f * PI;
    Vector3 S = Norm3(Vector3{-cosf(ang) * 0.85f, sinf(ang) * 0.95f, 0.38f});
    A_sunRaw = S;
    float day = Sm(-0.06f, 0.25f, S.y), warm = (1.f - Sm(0.05f, 0.5f, S.y)) * day;
    g_night = 1.f - Sm(-0.14f, 0.12f, S.y);
    Vector3 L = S.y > 0.0f ? S : Vector3{-S.x, -S.y, -S.z};            // источник света: солнце или луна
    L.y = std::max(L.y, 0.20f); L = Norm3(L);
    A_sun[0] = L.x; A_sun[1] = L.y; A_sun[2] = L.z;
    Vector3 sunNoon{1.0f, 0.86f, 0.66f}, sunLow{1.0f, 0.60f, 0.31f}, moon{0.16f, 0.22f, 0.38f};
    Vector3 sc = V3Lerp(sunNoon, sunLow, warm); float si = day * 2.15f;
    A_sunCol[0] = sc.x * si + moon.x * g_night; A_sunCol[1] = sc.y * si + moon.y * g_night; A_sunCol[2] = sc.z * si + moon.z * g_night;
    Vector3 skyDay{0.36f, 0.40f, 0.45f}, skyDusk{0.32f, 0.29f, 0.30f}, skyNight{0.045f, 0.065f, 0.15f};
    Vector3 as = V3Lerp(V3Lerp(skyNight, skyDusk, Sm(-0.2f, 0.0f, S.y)), skyDay, Sm(0.0f, 0.4f, S.y));
    A_ambSky[0] = as.x; A_ambSky[1] = as.y; A_ambSky[2] = as.z;
    A_ambGnd[0] = as.x * 0.45f + 0.02f; A_ambGnd[1] = as.y * 0.42f + 0.02f; A_ambGnd[2] = as.z * 0.38f + 0.015f;
    // цвета неба (sRGB 0..255)
    Vector3 topD{115, 158, 191}, horD{235, 219, 185}, topK{58, 52, 108}, horK{248, 192, 132}, topN{5, 8, 26}, horN{22, 28, 52};
    Vector3 top = V3Lerp(V3Lerp(topN, topK, Sm(-0.25f, -0.02f, S.y)), topD, Sm(0.0f, 0.45f, S.y));
    Vector3 hor = V3Lerp(V3Lerp(horN, horK, Sm(-0.25f, -0.02f, S.y)), horD, Sm(0.02f, 0.5f, S.y));
    A_skyTop = C((int)top.x, (int)top.y, (int)top.z); A_skyHor = C((int)hor.x, (int)hor.y, (int)hor.z);
    A_fog[0] = hor.x / 255.f; A_fog[1] = hor.y / 255.f; A_fog[2] = hor.z / 255.f;
    Color overcast = Mix(C(113, 130, 149), C(32, 41, 58), g_night);
    A_skyTop = Mix(A_skyTop, overcast, g_weatherMix * .8f);
    A_skyHor = Mix(A_skyHor, Mix(overcast, C(177, 187, 200), .45f), g_weatherMix * .85f);
    A_fog[0] = A_skyHor.r / 255.f; A_fog[1] = A_skyHor.g / 255.f; A_fog[2] = A_skyHor.b / 255.f;
    for (int i = 0; i < 3; ++i) A_sunCol[i] *= 1.f - g_weatherMix * .55f;
    A_fogDen = Lp(0.00265f, 0.0030f, g_night) + .0021f * g_rainMix;
}
static bool InitLighting() {
    if(g_lightingAttempted)return g_shaderLoaded;
    g_lightingAttempted=true;
    // OpenGL 2.1 builds intentionally use Raylib's default shader (GLSL 120);
    // never try the optional GLSL 330 lighting shader on that renderer.
    if(rlGetVersion()<RL_OPENGL_33) {g_quality=0;return false;}
    g_shader = LoadShaderFromMemory(GFX_VS, GFX_FS);
    g_shaderLoaded = (g_shader.id != rlGetShaderIdDefault());
    if (!g_shaderLoaded) { g_quality = 0; return false; }
    L_sunDir = GetShaderLocation(g_shader, "sunDir"); L_sunCol = GetShaderLocation(g_shader, "sunCol"); L_ambSky = GetShaderLocation(g_shader, "ambSky");
    L_ambGnd = GetShaderLocation(g_shader, "ambGnd"); L_view = GetShaderLocation(g_shader, "viewPos"); L_fogCol = GetShaderLocation(g_shader, "fogCol");
    L_fogDen = GetShaderLocation(g_shader, "fogDen"); L_night = GetShaderLocation(g_shader, "night"); L_shadowOn = GetShaderLocation(g_shader, "shadowOn");
    L_lightVP = GetShaderLocation(g_shader, "lightVP"); L_shadowMap = GetShaderLocation(g_shader, "shadowMap"); L_texel = GetShaderLocation(g_shader, "texel");
    float tx=1.f/(float)SHADOW_RES;SetShaderValue(g_shader,L_texel,&tx,SHADER_UNIFORM_FLOAT);
    return true;
}
static bool InitShadows() {
    if(g_shadowAttempted)return g_shadowOk;
    g_shadowAttempted=true;
    if(!InitLighting())return false;
    // Only high quality allocates the shadow-map texture.
    g_shadowRT.id = rlLoadFramebuffer();
    g_shadowRT.texture.width = SHADOW_RES; g_shadowRT.texture.height = SHADOW_RES;
    if (g_shadowRT.id > 0) {
        rlEnableFramebuffer(g_shadowRT.id);
        g_shadowRT.depth.id = rlLoadTextureDepth(SHADOW_RES, SHADOW_RES, false);
        g_shadowRT.depth.width = SHADOW_RES; g_shadowRT.depth.height = SHADOW_RES; g_shadowRT.depth.mipmaps = 1;
        rlFramebufferAttach(g_shadowRT.id, g_shadowRT.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        g_shadowOk = rlFramebufferComplete(g_shadowRT.id);
        rlDisableFramebuffer();
    }
    return g_shadowOk;
}
static Matrix MatMul(Matrix l, Matrix r) {      // как MatrixMultiply в raymath: применить l, затем r
    Matrix m;
    m.m0 = l.m0 * r.m0 + l.m1 * r.m4 + l.m2 * r.m8 + l.m3 * r.m12;     m.m1 = l.m0 * r.m1 + l.m1 * r.m5 + l.m2 * r.m9 + l.m3 * r.m13;
    m.m2 = l.m0 * r.m2 + l.m1 * r.m6 + l.m2 * r.m10 + l.m3 * r.m14;    m.m3 = l.m0 * r.m3 + l.m1 * r.m7 + l.m2 * r.m11 + l.m3 * r.m15;
    m.m4 = l.m4 * r.m0 + l.m5 * r.m4 + l.m6 * r.m8 + l.m7 * r.m12;     m.m5 = l.m4 * r.m1 + l.m5 * r.m5 + l.m6 * r.m9 + l.m7 * r.m13;
    m.m6 = l.m4 * r.m2 + l.m5 * r.m6 + l.m6 * r.m10 + l.m7 * r.m14;    m.m7 = l.m4 * r.m3 + l.m5 * r.m7 + l.m6 * r.m11 + l.m7 * r.m15;
    m.m8 = l.m8 * r.m0 + l.m9 * r.m4 + l.m10 * r.m8 + l.m11 * r.m12;   m.m9 = l.m8 * r.m1 + l.m9 * r.m5 + l.m10 * r.m9 + l.m11 * r.m13;
    m.m10 = l.m8 * r.m2 + l.m9 * r.m6 + l.m10 * r.m10 + l.m11 * r.m14; m.m11 = l.m8 * r.m3 + l.m9 * r.m7 + l.m10 * r.m11 + l.m11 * r.m15;
    m.m12 = l.m12 * r.m0 + l.m13 * r.m4 + l.m14 * r.m8 + l.m15 * r.m12; m.m13 = l.m12 * r.m1 + l.m13 * r.m5 + l.m14 * r.m9 + l.m15 * r.m13;
    m.m14 = l.m12 * r.m2 + l.m13 * r.m6 + l.m14 * r.m10 + l.m15 * r.m14; m.m15 = l.m12 * r.m3 + l.m13 * r.m7 + l.m14 * r.m11 + l.m15 * r.m15;
    return m;
}
static void DrawWorld(bool shadow);
static void RenderShadowMap() {
    Vector3 foc{floorf(g_cam.target.x / 2.f) * 2.f, 0.f, floorf(g_cam.target.z / 2.f) * 2.f};
    Camera3D lc; lc.target = foc; lc.up = Vector3{0, 1, 0}; lc.fovy = SHADOW_SPAN; lc.projection = CAMERA_ORTHOGRAPHIC;
    lc.position = Vector3{foc.x + A_sun[0] * 160.f, foc.y + A_sun[1] * 160.f, foc.z + A_sun[2] * 160.f};
    rlDisableBackfaceCulling();
    BeginTextureMode(g_shadowRT);
    ClearBackground(WHITE);
    rlSetClipPlanes(10.0, 330.0);
    BeginMode3D(lc);
    Matrix lv = rlGetMatrixModelview(), lp = rlGetMatrixProjection();
    DrawWorld(true);
    EndMode3D();
    EndTextureMode();
    rlSetClipPlanes(0.4, 2500.0);
    rlEnableBackfaceCulling();
    SetShaderValueMatrix(g_shader, L_lightVP, MatMul(lv, lp));
}
static void GfxFrame() {
    UpdateAtmosphere();
    g_shaderOn = g_shaderLoaded && g_quality >= 1;
    if (!g_shaderOn) return;
    SetShaderValue(g_shader, L_sunDir, A_sun, SHADER_UNIFORM_VEC3); SetShaderValue(g_shader, L_sunCol, A_sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_shader, L_ambSky, A_ambSky, SHADER_UNIFORM_VEC3); SetShaderValue(g_shader, L_ambGnd, A_ambGnd, SHADER_UNIFORM_VEC3);
    float vp[3] = {g_cam.position.x, g_cam.position.y, g_cam.position.z}; SetShaderValue(g_shader, L_view, vp, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_shader, L_fogCol, A_fog, SHADER_UNIFORM_VEC3); SetShaderValue(g_shader, L_fogDen, &A_fogDen, SHADER_UNIFORM_FLOAT);
    SetShaderValue(g_shader, L_night, &g_night, SHADER_UNIFORM_FLOAT);
    float so = (g_shadowOk && g_quality >= 2) ? 1.f : 0.f; SetShaderValue(g_shader, L_shadowOn, &so, SHADER_UNIFORM_FLOAT);
    if (so > 0.5f) {
        RenderShadowMap();
        int slot = 10; rlActiveTextureSlot(slot); rlEnableTexture(g_shadowRT.depth.id);
        SetShaderValue(g_shader, L_shadowMap, &slot, SHADER_UNIFORM_INT);
    }
}
static void DrawSky() {
    int W = GetScreenWidth(), H = GetScreenHeight();
    Vector3 fwd = Norm3(g_cam.target - g_cam.position);
    Vector3 hp{g_cam.position.x + fwd.x * 4000.f, 0.f, g_cam.position.z + fwd.z * 4000.f};
    Vector2 hs = GetWorldToScreen(hp, g_cam);
    int hy = (int)Cl(hs.y, -50.f, (float)H + 50.f);
    if (hy > 0) DrawRectangleGradientV(0, 0, W, std::min(hy + 3, H), A_skyTop, A_skyHor);
    if (hy < H) DrawRectangle(0, std::max(hy, 0), W, H - std::max(hy, 0), A_skyHor);
    auto ProjDir = [&](Vector3 dir, Vector2& out) {
        if (Dot(Vector2{dir.x, dir.z}, Vector2{fwd.x, fwd.z}) * 1.f + dir.y * fwd.y <= 0.02f) return false;
        out = GetWorldToScreen(Vector3{g_cam.position.x + dir.x * 3000.f, g_cam.position.y + dir.y * 3000.f, g_cam.position.z + dir.z * 3000.f}, g_cam); return true; };
    if (g_quality>0 && g_texCloud.id && g_night<.85f) {
        const int count=g_quality==2?15:9;
        for(int i=0;i<count;i++) {
            float a=hash01(745+i*57)*2.f*PI+(float)GetTime()*.0015f;
            float e=.11f+hash01(439+i*31)*.54f;
            Vector3 dir{cosf(a)*cosf(e),sinf(e),sinf(a)*cosf(e)};
            Vector2 dst;
            if(!ProjDir(dir,dst)) continue;
            float scale=H*(.24f+.18f*hash01(i*47+721));
            if(dst.x< -scale||dst.x>W+scale||dst.y< -scale||dst.y>hy+scale) continue;
            int opacity=(int)Cl((1-g_night)*(100+g_weatherMix*120.f),0.f,225.f);
            Color tint=Mix(WHITE,C(145,152,167),g_weatherMix*.62f); tint.a=(unsigned char)opacity;
            DrawTexturePro(g_texCloud,Rectangle{0,0,(float)g_texCloud.width,(float)g_texCloud.height},
                           Rectangle{dst.x-scale,dst.y-scale*.28f,2*scale,scale*.56f},{0,0},0,tint);
        }
    }
    if (g_night > 0.2f) {       // звёзды
        for (int i = 0; i < 140; i++) {
            float a = hash01(i * 3 + 1) * 2.f * PI, e = 0.12f + hash01(i * 3 + 2) * 1.2f;
            Vector3 d{cosf(a) * cosf(e), sinf(e), sinf(a) * cosf(e)}; Vector2 s;
            if (ProjDir(d, s) && s.x > 0 && s.x < W && s.y > 0 && s.y < hy) DrawRectangle((int)s.x, (int)s.y, 2, 2, C(255, 255, 255, (int)(210.f * Cl(g_night - 0.1f, 0.f, 1.f))));
        }
    }
    Vector2 ss;
    if (A_sunRaw.y > -0.08f && ProjDir(A_sunRaw, ss)) {      // солнце
        float k = Cl(1.f - g_night, 0.f, 1.f) * (1.f - .92f * g_weatherMix);
        DrawCircle((int)ss.x, (int)ss.y, 90.f, C(255, 220, 160, (int)(26.f * k))); DrawCircle((int)ss.x, (int)ss.y, 45.f, C(255, 230, 180, (int)(60.f * k))); DrawCircle((int)ss.x, (int)ss.y, 17.f, C(255, 250, 230, (int)(255.f * k)));
    }
    Vector3 md{-A_sunRaw.x, -A_sunRaw.y, -A_sunRaw.z};
    if (md.y > 0.02f && ProjDir(md, ss)) {      // луна
        float k = Cl(g_night, 0.f, 1.f);
        DrawCircle((int)ss.x, (int)ss.y, 40.f, C(190, 210, 255, (int)(30.f * k))); DrawCircle((int)ss.x, (int)ss.y, 15.f, C(235, 240, 255, (int)(255.f * k)));
    }
}
static void DrawFx() {      // полупрозрачные эффекты (без шейдера освещения)
    for (const Tracer& tr : g_tracers) DrawLine3D(tr.a, tr.b, tr.c);
    for (const Fx& f : g_fx) {
        float k = 1.f - f.life / f.maxLife;
        if (f.kind == 0) DrawSphere(f.p, f.size * (0.35f + 0.65f * k), C(255, 170, 40, (int)(210.f * (1.f - k))));
        else if (f.kind == 2) { static const Color pc[5] = {C(255, 80, 80), C(255, 220, 60), C(80, 200, 255), C(120, 255, 120), C(255, 120, 230)}; Color cc = pc[(int)f.size % 5]; cc.a = (unsigned char)(220.f * (1.f - k)); DrawSphere(f.p, 3.f + 9.f * k, cc); }
        else DrawSphere(f.p, 0.2f + 0.3f * k, C(200, 200, 200, (int)(180.f * (1.f - k))));
    }
}
static void DrawWeather() {
    if (g_rainMix <= .01f) return;
    const int w = GetScreenWidth(), h = GetScreenHeight();
    DrawRectangle(0, 0, w, h, C(54, 72, 96, (int)(g_rainMix*23.f)));
    int drops = g_quality == 0 ? 26 : g_quality == 1 ? 110 : 175;
    for (int i=0; i<drops; ++i) {
        float speed = 440.f + hash01(i*5+10)*460.f;
        float x = fmodf(hash01(i*5+3)*w + g_time*(speed*.12f), (float)w);
        float y = fmodf(hash01(i*5+4)*h + g_time*speed, (float)h);
        DrawLineEx({x,y}, {x+3.5f,y+14.f+hash01(i*5+6)*14.f}, 1.f,
                   C(194,217,243,(int)(g_rainMix*(42.f+hash01(i*5+7)*48.f))));
    }
}
static void CycleQuality() {
    int next=(g_quality+1)%3;
    if(next>0) {
        if(!InitLighting())next=0;
        else {
            LoadFancyAssets();
            if(next==2&&!InitShadows())next=0;
        }
    }
    g_quality=next;
    static const char* nm[3] = {"Графика: классика", "Графика: освещение", "Графика: освещение и тени"};
    g_settings.quality = g_quality; SaveSettings();
    Msg(nm[g_quality], 2.f);
}

static void DrawLabels() {
    Vector3 cf{g_cam.target.x - g_cam.position.x, g_cam.target.y - g_cam.position.y, g_cam.target.z - g_cam.position.z};
    for (int i = 0; i < NPOIS; i++) {
        Vector2 w = M2W(POIS[i].px, POIS[i].py);
        float d = Dist(w,g_cam2); if(d>(g_quality==0?105.f:190.f))continue;
        Vector3 wp{w.x, i == 0 ? 46.f : 14.f, w.y};
        Vector3 v{wp.x - g_cam.position.x, wp.y - g_cam.position.y, wp.z - g_cam.position.z};
        if (v.x * cf.x + v.y * cf.y + v.z * cf.z <= 0) continue;
        Vector2 s = GetWorldToScreen(wp, g_cam);
        float sz = Cl(26.f - d * 0.06f, 15.f, 26.f);
        TxtC(POIS[i].name, s.x, s.y, sz, C(255, 255, 255, (int)Cl(255.f - d * 0.9f, 60.f, 255.f)));
    }
}

// ----------------------------------------------------------------------------
//  HUD
// ----------------------------------------------------------------------------
static void FuelLabels() {
    Vector3 forward=Norm3(g_cam.target-g_cam.position);
    for(int i=0;i<city::Municipal::stationCount;i++)if(g_stations[i].valid){
        const auto& f=g_stations[i];float d=Dist(f.p,g_cam2);
        if(d>145.f)continue;
        Vector3 wp{f.p.x,6.9f,f.p.y},v=wp-g_cam.position;
        if(v.x*forward.x+v.y*forward.y+v.z*forward.z<=0)continue;
        Vector2 screen=GetWorldToScreen(wp,g_cam);
        char info[110];snprintf(info,sizeof(info),"АЗС %02d  ·  %s",i+1,g_cityGov.fuel[i]<.1f?"НЕТ ТОПЛИВА":g_cityGov.fuel[i]<50.f?"МАЛО ТОПЛИВА":"ТОПЛИВО");
        TxtC(info,screen.x,screen.y,Cl(22.f-d*.06f,15.f,22.f),g_cityGov.fuel[i]>.1f?C(82,231,192):C(255,128,98));
    }
}
static Color FuelColor(int i){return g_cityGov.fuel[i]<.1f?C(235,78,67):g_cityGov.fuel[i]<50.f?C(255,184,63):C(66,206,159);}
static void DrawMiniMap(int x, int y, int sz) {
    Vector2 pp = pl.car >= 0 ? cars[pl.car].p : pl.p;
    Vector2 pm = W2M(pp);
    float S = 1.5f, rot = g_camYaw * RAD2DEG - 180.f;
    DrawRectangle(x - 4, y - 4, sz + 8, sz + 8, C(20, 20, 24, 230));
    BeginScissorMode(x, y, sz, sz);
    DrawRectangle(x, y, sz, sz, C(220, 222, 226));
    if (g_mapTex.id) {
        float cx = x + sz * 0.5f, cy = y + sz * 0.5f;
        DrawTexturePro(g_mapTex, Rectangle{0, 0, (float)g_mapTex.width, (float)g_mapTex.height},
                       Rectangle{cx, cy, g_mapTex.width * S, g_mapTex.height * S}, Vector2{pm.x * S, pm.y * S}, rot, WHITE);
    }
    float th = rot * DEG2RAD, cs = cosf(th), sn = sinf(th), cx = x + sz * 0.5f, cy = y + sz * 0.5f;
    auto Project = [&](Vector2 w) {
        Vector2 m = W2M(w); float dx = (m.x - pm.x) * S, dy = (m.y - pm.y) * S;
        return Vector2{cx + dx * cs - dy * sn, cy + dx * sn + dy * cs};
    };
    auto Mark = [&](Vector2 w, Color c, float r) {
        Vector2 p = Project(w); DrawCircleV(p, r, c);
    };
    if (HasWaypoint()) {
        Vector2 last = Project(NavPlayer());
        for (int node : g_navRoute.nodes) {
            Vector2 point = Project(nodes[node].p);
            DrawLineEx(last, point, 6.f, C(20,35,48)); DrawLineEx(last, point, 3.f, NavColor());
            last = point;
        }
        if(g_fuelTarget>=0)DrawLineEx(last,Project(NavTargetPos()),3.f,NavColor());
        Mark(NavTargetPos(), NavColor(), 7.f);
    }
    for(int i=0;i<(int)edges.size();++i)if(RoadRepairBlocked(i)) {
        const Edge& e=edges[i];Vector2 a=Project(nodes[e.a].p),b=Project(nodes[e.b].p);
        DrawLineEx(a,b,5.f,C(190,72,37)); DrawLineEx(a,b,2.f,C(245,186,63));
        DrawCircleV((a+b)*.5f,4.f,C(38,81,173));
    }
    for (const Pickup& k : picks) Mark(k.p, C(60, 200, 90), 3.f);
    for (const Evt& e : g_evts) Mark(e.c, C(255, 220, 60), 7.f);
    if (g_duty && g_task.active) Mark(g_task.pos, C(255, 230, 60), 7.f);
    Mark(g_lotPos, C(120, 140, 255), 5.f);
    for(int i=0;i<city::Municipal::stationCount;i++)if(g_stations[i].valid) {
        Vector2 st=Project(g_stations[i].p);DrawCircleV(st,7.f,C(24,40,52));DrawCircleV(st,4.f,FuelColor(i));
    }
    for (const Car& c : cars) if (IsPol(c.type) && (c.mode == M_CHASE || pl.wanted > 0)) Mark(c.p, ((int)(g_time * 4) & 1) ? C(255, 50, 50) : C(60, 90, 255), 4.5f);
    EndScissorMode();
    DrawTriangle(Vector2{cx, cy - 9}, Vector2{cx - 6, cy + 7}, Vector2{cx + 6, cy + 7}, C(255, 255, 255));
    DrawTriangle(Vector2{cx, cy - 9}, Vector2{cx + 6, cy + 7}, Vector2{cx - 6, cy + 7}, C(255, 255, 255));
    DrawRectangleLinesEx(Rectangle{(float)x - 4, (float)y - 4, (float)sz + 8, (float)sz + 8}, 3, C(240, 240, 240));
    Vector2 north{sn, -cs};
    DrawCircleV({cx + north.x*(sz*.44f), cy + north.y*(sz*.44f)}, 12.f, C(20,30,40,220));
    TxtC("С", cx + north.x*(sz*.44f), cy + north.y*(sz*.44f)-9.f, 16, WHITE, false);
}

static void DrawBigMap() {
    const int W = GetScreenWidth(), H = GetScreenHeight();
    DrawRectangle(0, 0, W, H, C(8, 13, 23, 249));
    auto layout = city::fitMap((float)W,(float)H,MAPW,MAPH);
    Rectangle map{layout.x,layout.y,layout.w,layout.h};
    auto Project = [&](Vector2 p) { Vector2 m=W2M(p); return Vector2{map.x+m.x/MAPW*map.width,map.y+m.y/MAPH*map.height}; };
    if (g_mapTex.id) DrawTexturePro(g_mapTex, {0,0,(float)g_mapTex.width,(float)g_mapTex.height}, map, {0,0},0,WHITE);
    else {
        DrawRectangleRec(map,C(31,43,56));
        for (const Edge& e:edges) DrawLineEx(Project(nodes[e.a].p),Project(nodes[e.b].p),2.f,C(105,128,143));
    }
    DrawRectangleLinesEx(map, 2, C(85,109,128));
    Vector2 mouse=GetMousePosition();
    if (city::mapContains(layout,mouse.x,mouse.y) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !g_delivery) {
        Vector2 p=M2W((mouse.x-map.x)/map.width*MAPW,(mouse.y-map.y)/map.height*MAPH);
        int station=NearestFuelStation(p);
        if(station>=0&&Dist(g_stations[station].p,p)<20.f)SetFuelWaypoint(station);
        else SetWaypoint(NearestDestination(p));
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !g_delivery) ClearWaypoint();
    BeginScissorMode((int)map.x, (int)map.y, (int)map.width, (int)map.height);
    if (HasWaypoint()) {
        Vector2 last=Project(NavPlayer());
        for (int n:g_navRoute.nodes) {
            Vector2 point=Project(nodes[n].p);
            DrawLineEx(last,point,8,C(15,35,48,230)); DrawLineEx(last,point,4,NavColor());
            last=point;
        }
        if(g_fuelTarget>=0)DrawLineEx(last,Project(NavTargetPos()),4,NavColor());
        Vector2 mark=Project(NavTargetPos());
        DrawCircleV(mark,11,C(13,45,52)); DrawCircleV(mark,7,NavColor()); DrawCircleLines((int)mark.x,(int)mark.y,11,WHITE);
    }
    for(int i=0;i<city::Municipal::stationCount;i++)if(g_stations[i].valid) {
        Vector2 q=Project(g_stations[i].p);DrawRectangleRounded({q.x-18,q.y-10,36,20},.35f,4,C(15,35,48));
        TxtC("АЗС",q.x,q.y-8,14,FuelColor(i),false);
    }
    for(int i=0;i<(int)edges.size();++i)if(RoadRepairBlocked(i)) {
        const Edge& e=edges[i];Vector2 a=Project(nodes[e.a].p),b=Project(nodes[e.b].p),q=(a+b)*.5f;
        DrawLineEx(a,b,7.f,C(122,40,25));DrawLineEx(a,b,4.f,C(237,118,53));
        DrawRectangleRounded({q.x-18,q.y-10,36,20},.35f,4,C(28,66,146));
        TxtC("ДПС",q.x,q.y-8,14,WHITE,false);
    }
    Vector2 pp=Project(NavPlayer()), f=Fwd(pl.car>=0?cars[pl.car].yaw:pl.yaw);
    DrawCircleV(pp,9,C(20,30,50)); DrawCircleV(pp,5,WHITE); DrawLineEx(pp,pp+f*20,3,C(255,170,55));
    EndScissorMode();
    Txt("ЛИПЕЦК / НАВИГАТОР", map.x, map.y-45, 28, WHITE, false);
    TxtR("ПАУЗА", map.x+map.width, map.y-40, 18, NavColor(), false);
    char info[110];
    if (HasWaypoint()) snprintf(info,sizeof(info),"%s • маршрут %.0f м%s",g_delivery?"ДОСТАВКА":g_fuelTarget>=0?"АЗС":"МЕТКА",NavDistance(),g_delivery?"  •  J — отменить после закрытия":"");
    else snprintf(info,sizeof(info),"Нажмите на карту, чтобы выбрать ближайшую дорогу");
    TxtC(Ell(info,(float)W-30,20).c_str(), W*.5f, map.y+map.height+12,20,NavColor(),false);
    TxtC(g_delivery?"M / Esc — вернуться к доставке":"ЛКМ — поставить метку   ·   ПКМ — убрать   ·   M / Esc — закрыть", W*.5f, map.y+map.height+38,18,WHITE,false);
}

static void DrawHUD() {
    int W = GetScreenWidth(), H = GetScreenHeight();
    if (pl.hurtFlash > 0) DrawRectangle(0, 0, W, H, C(200, 0, 0, (int)(pl.hurtFlash * 140)));
    // миникарта
    int ms = (int)Cl(H * 0.26f, 170.f, 300.f);
    DrawMiniMap(24, H - ms - 70, ms);
    char localClock[16]; ClockStr(localClock, sizeof(localClock));
    char weather[100]; snprintf(weather,sizeof(weather),"%s  •  %s",localClock, WEATHER_NAMES[g_weather]);
    DrawRectangleRounded({20.f,(float)(H-ms-106),(float)ms+8,28.f},.2f,4,C(18,27,42,235));
    Txt(weather,28,(float)(H-ms-103),17,WHITE,false);
    if (HasWaypoint()) {
        char nav[128];
        if (g_delivery) snprintf(nav,sizeof(nav),"Курьер • %.0f м • %d ₽",NavDistance(),g_deliveryReward);
        else snprintf(nav,sizeof(nav),"GPS • %.0f м",NavDistance());
        float panelW=std::min(350.f,(float)W*.43f);
        DrawRectangleRounded({20.f,(float)(H-ms-146),panelW,32.f},.2f,4,C(12,40,48,240));
        Txt(Ell(nav,panelW-16,18).c_str(),28,(float)(H-ms-142),18,NavColor(),false);
    }
    // здоровье
    float bw = (float)ms + 8;
    DrawRectangle(20, H - 56, (int)bw, 26, C(20, 20, 24, 220));
    DrawRectangle(24, H - 52, (int)((bw - 8) * Cl(pl.hp / 100.f, 0, 1)), 18, pl.hp > 35 ? C(70, 200, 90) : C(220, 60, 50));
    Txt("ЗДОРОВЬЕ", 30, H - 52, 16, WHITE, false);
    // деньги
    char b[96]; snprintf(b, sizeof(b), "%d ₽", pl.money);
    TxtR(b, W - 28, 20, 42, C(120, 230, 130));
    // звёзды розыска
    bool flash = pl.wanted > 0 && pl.bustT > 0 && ((int)(g_time * 6) & 1);
    for (int i = 0; i < 6; i++) {
        const char* gl = (i < pl.wanted) ? "★" : "☆";
        Color sc = i < pl.wanted ? (flash ? C(255, 80, 80) : C(255, 220, 60)) : C(200, 200, 200, 160);
        Txt(gl, (float)W - 28.f - (6 - i) * 40.f, 70, 38, sc);
    }
    // броня, оружие
    if (pl.armor > 0) { DrawRectangle(24, H - 24, (int)((bw - 8) * Cl(pl.armor / 100.f, 0, 1)), 8, C(80, 150, 240)); }
    {
        const Weapon& w = WP[g_wsel];
        if (w.kind == WK_MELEE) snprintf(b, sizeof(b), "%s", w.name); else snprintf(b, sizeof(b), "%s  %d", w.name, g_ammo[g_wsel]);
        TxtR(b, W - 28, 118, 28, g_wsel >= 3 && g_ammo[g_wsel] <= 0 ? C(255, 110, 100) : WHITE);
        TxtR("колесо мыши / 1-0 — смена", W - 28, 150, 16, C(210, 210, 220, 180));
    }
    if (g_wsel >= 3 || g_pick) {     // прицел
        Color cc = g_pick ? C(255, 220, 60) : C(255, 255, 255, 220);
        DrawRectangle(W / 2 - 14, H / 2 - 1, 9, 2, cc); DrawRectangle(W / 2 + 5, H / 2 - 1, 9, 2, cc);
        DrawRectangle(W / 2 - 1, H / 2 - 14, 2, 9, cc); DrawRectangle(W / 2 - 1, H / 2 + 5, 2, 9, cc);
    }
    if (g_pick) TxtC(g_pick == 3 ? "Укажите место: ЛКМ  (Esc — отмена)" : "Укажите человека: ЛКМ  (Esc — отмена)", W * 0.5f, H * 0.62f, 28, C(255, 220, 60));
    for (const Accident& ac : g_acc) if (ac.state == 2 && Dist(ac.p, PlayerPos()) < 60.f) { snprintf(b, sizeof(b), "ДПС оформляет ДТП: %d с", (int)ac.procT + 1); TxtC(b, W * 0.5f, H * 0.3f, 26, C(130, 175, 255)); break; }
    for (const Drone& d : g_drones) if (d.state == 1 && ((int)(g_time * 5) & 1)) { TxtC("УГРОЗА БПЛА!", W * 0.5f, H * 0.2f, 46, C(255, 60, 60)); break; }
    if (g_notifT > 0 && !g_phone) {
        float bw2 = std::min(760.f, W * 0.8f);
        DrawRectangleRounded(Rectangle{W * 0.5f - bw2 * 0.5f, 8, bw2, 50}, 0.25f, 6, C(20, 22, 30, 235));
        Txt(Ell("SMS  " + g_notif, bw2 - 30, 22).c_str(), W * 0.5f - bw2 * 0.5f + 16, 20, 22, WHITE, false);
    }
    // скорость и авто
    if (pl.car >= 0) {
        const Car& c = cars[pl.car];
        snprintf(b, sizeof(b), "%d км/ч", (int)(fabsf(c.speed) * 3.6f));
        float panelW = 242.f, panelH = 156.f, px = W-panelW-18.f, py=H-panelH-18.f;
        DrawRectangleRounded({px,py,panelW,panelH},.16f,7,C(15,24,39,235));
        TxtR(CT[c.type].name,px+panelW-13,py+8,18,C(186,201,220),false);
        TxtR(b,px+panelW-13,py+30,39,WHITE,false);
        DrawRectangleRounded({px+14,py+86,panelW-28,8},1.f,4,C(55,69,87));
        if (fabsf(c.speed) > .05f) DrawRectangleRounded({px+14,py+86,(panelW-28)*Cl(fabsf(c.speed)*3.6f/160.f,0.f,1.f),8},1.f,4,NavColor());
        snprintf(b,sizeof(b),"Состояние: %d%%",(int)Cl(c.hp,0.f,100.f));
        Txt(b,px+14,py+98,14,C(184,200,220),false);
        int fuelPercent=(int)(100.f*Cl(c.fuel/TankCapacity(c),0.f,1.f));
        snprintf(b,sizeof(b),"Топливо %.1f / %.0f л",c.fuel,TankCapacity(c));
        Color fc=fuelPercent<15?C(255,123,75):C(110,220,172);
        Txt(b,px+14,py+119,16,fc,false);
        DrawRectangleRounded({px+14,py+140,panelW-28,7},1.f,4,C(60,73,91));
        if(fuelPercent>0)DrawRectangleRounded({px+14,py+140,(panelW-28)*(fuelPercent/100.f),7},1.f,4,fc);
        int st=NearestFuelStation(c.p);
        if(st>=0&&Dist(c.p,g_stations[st].p)<20.f){
            char stationInfo[120];snprintf(stationInfo,sizeof(stationInfo),"АЗС %02d  •  %d ₽/л  •  %.0f л в наличии",st+1,g_cityGov.unitPrice(),g_cityGov.fuel[st]);
            TxtC(stationInfo,W*.5f,H*.68f,22,FuelColor(st));
            TxtC("U — заправить автомобиль",W*.5f,H*.72f,23,WHITE);
        }
    }
    // подсказки
    if (pl.car < 0) {
        int i = FindEnterCar();
        if (i >= 0) { snprintf(b, sizeof(b), "F — сесть в «%s»", CT[cars[i].type].name); TxtC(b, W * 0.5f, H * 0.78f, 30, WHITE); }
    } else TxtC("F — выйти из машины", W * 0.5f, H - 60, 22, C(230, 230, 230, 190));
    if (g_msgT > 0 && g_msg[0]) {
        float msgSize=std::min(34.f,W*.027f);
        TxtC(Ell(g_msg,W-32.f,msgSize).c_str(),W*.5f,H*.14f,msgSize,C(255,255,255,(int)Cl(g_msgT*255.f,0.f,255.f)));
    }
    if (pl.bustT > 0.1f) { DrawRectangle(W / 2 - 150, (int)(H * 0.7f), 300, 14, C(20, 20, 24, 220)); DrawRectangle(W / 2 - 148, (int)(H * 0.7f) + 2, (int)(296 * Cl(pl.bustT / 3.f, 0, 1)), 10, C(80, 120, 255)); TxtC("ВАС ЗАДЕРЖИВАЮТ!", W * 0.5f, H * 0.7f - 34, 26, C(120, 160, 255)); }
    if (g_settings.fpsCounter) {
        char perf[60]; snprintf(perf,sizeof(perf),"FPS %d  /  %s", GetFPS(),QUALITY_NAMES[g_quality]);
        Txt(perf,24,18,18,NavColor());
    }
    if(!g_phone&&!g_help&&!g_duty&&!g_delivery)Txt("J — доставка · M — GPS · L — мэрия",24,H*.055f+20,17,C(238,242,250,195));
    if(g_mayor&&!g_phone){
        char b2[130];snprintf(b2,sizeof(b2),"МЭР  •  бюджет %.0f ₽  •  рейтинг %.0f%%",g_cityGov.treasury,g_cityGov.approval);
        TxtC(b2,W*.5f,H-27,19,C(104,224,190));
    }
    if (g_help) {
        const char* L[] = {"WASD — ходьба / руль", "Мышь — камера", "Shift — бег / ускорение", "Пробел — прыжок / ручник", "ЛКМ — огонь / удар", "Колесо мыши, 1-0 — оружие", "F — сесть / выйти", "P — телефон (звонки, SMS, камера)", "B — взятка полицейскому рядом", "M — GPS, J — доставка", "Y — погода, G — графика", "L — мэрия, U — заправка", "F4/F5/F6 — радио (вкл., назад, далее)", "F7/F8 — звук, F9 — громкость радио", "Esc — меню, F11 — экран"};
        for (int i = 0; i < (int)(sizeof(L)/sizeof(L[0])); i++) Txt(L[i], 24, 20.f + i * 26.f, 20, C(255, 255, 255, 210));
    }
    DrawJobHud();
    // названия мест
    if (g_bigMap) DrawBigMap();
}

// ============================================================================
//  ТЕЛЕФОН: звонки, SMS, интернет (внутриигровой), камера / видео / селфи, галерея, контакты
// ============================================================================
enum { PH_HOME = 0, PH_CALL = 1, PH_SMS = 2, PH_NET = 3, PH_CONT = 4, PH_CAM = 5, PH_GAL = 6, PH_EVT = 7 };
struct Photo { Texture2D tex; std::string file; };
struct Video { std::vector<Image> frames; Texture2D tex; std::string file; };
static std::vector<Photo> g_photos;
static std::vector<Video> g_videos;
static Video g_recVid;
static bool g_rec = false, g_wantPhoto = false;
static float g_recAcc = 0, g_flash = 0, g_vidT = 0;
static int g_photoN = 0, g_videoN = 0;
static std::string g_dial, g_input, g_smsTo, g_url, g_query;
static int g_smsMode = 0, g_thSel = -1, g_netPage = 0, g_galSel = -1;
static int g_callState = 0, g_callAct = 0, g_callPed = -1; static float g_callT = 0;
static std::string g_callName, g_callLine;
static const float VID_FPS = 8.f; static const int VID_MAX = 120;

static void AppendUtf8(std::string& s, int cp) {
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 0x3F)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
}
static void PopUtf8(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && (((unsigned char)s[i]) & 0xC0) == 0x80) i--;
    s.erase(i);
}
static void TypeInto(std::string& s, size_t maxBytes, bool digits) {
    int ch = GetCharPressed();
    while (ch > 0) {
        bool ok = ch >= 32 && s.size() + 4 < maxBytes;
        if (digits) ok = ok && ((ch >= '0' && ch <= '9') || ch == '+' || ch == ' ' || ch == '-' || ch == '*' || ch == '#');
        if (ok) AppendUtf8(s, ch);
        ch = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) PopUtf8(s);
}
static std::string LowerRu(const std::string& s) {
    std::string o = s;
    for (size_t i = 0; i < o.size(); i++) {
        unsigned char c = (unsigned char)o[i];
        if (c >= 'A' && c <= 'Z') o[i] = (char)(c + 32);
        else if (c == 0xD0 && i + 1 < o.size()) {
            unsigned char d = (unsigned char)o[i + 1];
            if (d >= 0x90 && d <= 0x9F) o[i + 1] = (char)(d + 0x20);
            else if (d >= 0xA0 && d <= 0xAF) { o[i] = (char)0xD1; o[i + 1] = (char)(d - 0x20); }
            i++;
        } else if (c >= 0xC0) i++;
    }
    return o;
}
static bool Has(const std::string& low, const char* k) { return low.find(k) != std::string::npos; }
static std::string Ell(const std::string& s, float maxW, float fs) {
    if (TxtW(s.c_str(), fs) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && TxtW((t + "...").c_str(), fs) > maxW) PopUtf8(t);
    return t + "...";
}
static float DrawWrapped(const std::string& s, float x, float y, float maxW, float fs, Color c) {
    std::string line, word; float yy = y;
    auto flush = [&]() { if (!line.empty()) { Txt(line.c_str(), x, yy, fs, c, false); yy += fs + 4; line.clear(); } };
    for (size_t i = 0; i <= s.size(); i++) {
        if (i == s.size() || s[i] == ' ') {
            std::string t = line.empty() ? word : line + " " + word;
            if (TxtW(t.c_str(), fs) > maxW && !line.empty()) { flush(); line = word; } else line = t;
            word.clear();
        } else word += s[i];
    }
    flush();
    return yy - y;
}
static bool Btn(float x, float y, float w, float h, const char* label, float fs, Color bg, Color fg = Color{255, 255, 255, 255}) {
    Vector2 m = GetMousePosition(); bool hov = m.x >= x && m.x <= x + w && m.y >= y && m.y <= y + h;
    DrawRectangleRounded(Rectangle{x, y, w, h}, 0.25f, 6, hov ? Mix(bg, C(255, 255, 255), 0.22f) : bg);
    Txt(label, x + (w - TxtW(label, fs)) * 0.5f, y + (h - fs) * 0.5f - 2.f, fs, fg, false);
    return hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// ---- лог телефона -------------------------------------------------------------------
static void SendSms(int th, const std::string& text) {
    if (text.empty() || th < 0 || th >= (int)g_threads.size()) return;
    g_threads[th].msgs.push_back(Sms{true, text});
    std::string low = LowerRu(text), num = g_threads[th].num, rep;
    if (num == "+7 900 000-00-02") {
        if (Has(low, "деньг") || Has(low, "откуп") || Has(low, "помо") || Has(low, "розыск") || Has(low, "снять")) rep = "Открой Контакты: там цена и кнопки. Чем больше звёзд — тем дороже. БПЛА — не мой уровень.";
        else rep = "Не пиши лишнего.";
        g_replies.push_back(Reply{th, rep, Rr(1.5f, 3.f)});
        return;
    }
    int pi = -1; for (size_t i = 0; i < peds.size(); i++) if (num == peds[i].num) pi = (int)i;
    if (pi < 0) { if (num.find("·") == std::string::npos && num.size() > 3) g_replies.push_back(Reply{th, "Сообщение не доставлено: номер не найден.", 1.f}); return; }
    if (Has(low, "убью") || Has(low, "убить") || Has(low, "угро") || Has(low, "взорв")) { rep = "Я сообщу в полицию!"; AddHeat(1); Msg("Полиция получила заявление об угрозах по SMS", 3.f); }
    else if (Has(low, "привет") || Has(low, "здравств")) rep = "Привет! А кто это?";
    else if (Has(low, "где")) rep = "Я в городе. А ты кто?";
    else if (Has(low, "помо")) rep = "Чем помочь? Если что-то серьёзное — звони 112.";
    else if (Has(low, "деньг") || Has(low, "дай")) rep = "Денег нет. Не пиши мне больше.";
    else if (Has(low, "встреч") || Has(low, "давай")) rep = "Не могу, занят.";
    else { static const char* R[] = {"Ок.", "Не понял.", "Перезвоню позже.", "Ты кто?", "Номер не ошибся?", "Ладно."}; rep = R[Ri(6)]; }
    g_replies.push_back(Reply{th, rep, Rr(1.5f, 4.f)});
}
static void StartCall(const std::string& num) {
    g_callState = 1; g_callT = 2.2f; g_callLine.clear(); g_callPed = -1;
    if (num == "101") { g_callName = "Пожарная охрана (101)"; g_callAct = 1; }
    else if (num == "102") { g_callName = "Полиция (102)"; g_callAct = 2; }
    else if (num == "103") { g_callName = "Скорая помощь (103)"; g_callAct = 3; }
    else if (num == "112") { g_callName = "МЧС: служба спасения (112)"; g_callAct = 4; }
    else if (num == "104") { g_callName = "Эвакуатор (104)"; g_callAct = 6; }
    else {
        g_callAct = 0; g_callName = num.empty() ? "Пустой номер" : num;
        for (size_t i = 0; i < peds.size(); i++) if (num == peds[i].num) { g_callAct = 5; g_callPed = (int)i; g_callName = std::string(NAMES[peds[i].nameIdx]) + "  " + num; }
    }
}
static void UpdatePhoneLogic(float dt) {
    for (size_t i = 0; i < g_replies.size();) {
        g_replies[i].t -= dt;
        if (g_replies[i].t <= 0 && g_replies[i].th < (int)g_threads.size()) {
            Thread& t = g_threads[g_replies[i].th];
            t.msgs.push_back(Sms{false, g_replies[i].text}); t.unread = true;
            g_notif = t.name + ": " + g_replies[i].text; g_notifT = 5.f;
            g_replies.erase(g_replies.begin() + i);
        } else i++;
    }
    if (g_callState == 1) {
        g_callT -= dt;
        if (g_callT <= 0) {
            g_callState = 2; Vector2 pp = PlayerPos(); bool ok = true;
            switch (g_callAct) {
            case 1: {
                const Fire* nf = nullptr; for (const Fire& f : g_fires) if (!nf || Dist(f.p, pp) < Dist(nf->p, pp)) nf = &f;
                ok = nf ? Dispatch(7, nf->p, 2, -1) : Dispatch(7, pp, 0, -1);
                g_callLine = ok ? (nf ? "Пожарная охрана: выезжаем к очагу возгорания." : "Пожарная охрана: пожара не видим, но расчёт выслали.") : "Все расчёты заняты, повторите позже."; break; }
            case 2: g_callLine = "Полиция: опишите нарушителя. Нажмите «Указать человека» и наведите прицел."; break;
            case 3: ok = Dispatch(6, pp, 0, -1); g_callLine = ok ? "Скорая: бригада выехала к вам, ожидайте." : "Все бригады заняты, повторите позже."; break;
            case 4: ok = Dispatch(8, pp, 0, -1); g_callLine = ok ? "МЧС: спасатели выехали, оставайтесь на месте." : "Все экипажи заняты, повторите позже."; break;
            case 6: {
                if (g_ownCar < 0 || g_ownCar >= (int)cars.size() || pl.car == g_ownCar) g_callLine = "Эвакуатор: у вас нет припаркованного автомобиля. Выйдите из машины и позвоните снова.";
                else if (pl.money < 1500) g_callLine = "Эвакуатор: услуга стоит 1500 ₽ — не хватает денег.";
                else if (DispatchTow(g_ownCar)) { pl.money -= 1500; cars.back().callTow = true; g_callLine = "Эвакуатор: выезжаем за вашим автомобилем. Он будет отремонтирован и ждёт на штрафстоянке (бесплатная выдача)."; }
                else g_callLine = "Эвакуатор: все машины заняты, повторите позже.";
                break; }
            case 5: { static const char* R[] = {"Алло? Кто это?", "Слушаю...", "Перезвоните позже, я занят.", "Вы ошиблись номером?"}; g_callLine = R[Ri(4)]; break; }
            default: g_callLine = "Абонент временно недоступен."; break;
            }
        }
    }
}

// ---- камера телефона -----------------------------------------------------------------
static bool CaptureExists(const char* path) {
    std::error_code ec;
    bool exists=std::filesystem::exists(path,ec);
    return exists || bool(ec);
}
static void StopRec() {
    if (!g_rec) return;
    g_rec = false;
    if (g_recVid.frames.empty()) return;
    Video v; v.frames = std::move(g_recVid.frames); g_recVid.frames.clear();
    v.file = city::nextCaptureName(g_videoN,"video","avi",CaptureExists);
    if(v.file.empty()) { for(Image& im:v.frames) UnloadImage(im); Msg("Не удалось выбрать имя видео",3.f); return; }
    const char* fn=v.file.c_str();
    bool saved=false;
    // несжатый AVI (RGB24), открывается в VLC
    {
        const int w = v.frames[0].width, h = v.frames[0].height, n = (int)v.frames.size(); const unsigned fsz = (unsigned)(w * 3 * h);
        std::vector<unsigned char> o; o.reserve((size_t)fsz * n + 4096);
        auto u32 = [&](unsigned x) { for (int i = 0; i < 4; i++) o.push_back((unsigned char)((x >> (8 * i)) & 255)); };
        auto u16 = [&](unsigned x) { o.push_back((unsigned char)(x & 255)); o.push_back((unsigned char)((x >> 8) & 255)); };
        auto fcc = [&](const char* s) { for (int i = 0; i < 4; i++) o.push_back((unsigned char)s[i]); };
        auto patch = [&](size_t at, unsigned x) { for (int i = 0; i < 4; i++) o[at + i] = (unsigned char)((x >> (8 * i)) & 255); };
        fcc("RIFF"); size_t riffSz = o.size(); u32(0); fcc("AVI ");
        fcc("LIST"); size_t hdrlSz = o.size(); u32(0); fcc("hdrl");
        fcc("avih"); u32(56); u32((unsigned)(1000000.f / VID_FPS)); u32(fsz * (unsigned)VID_FPS); u32(0); u32(0x10); u32((unsigned)n); u32(0); u32(1); u32(fsz); u32((unsigned)w); u32((unsigned)h); u32(0); u32(0); u32(0); u32(0);
        fcc("LIST"); size_t strlSz = o.size(); u32(0); fcc("strl");
        fcc("strh"); u32(56); fcc("vids"); fcc("DIB "); u32(0); u16(0); u16(0); u32(0); u32(1); u32((unsigned)VID_FPS); u32(0); u32((unsigned)n); u32(fsz); u32(0xFFFFFFFFu); u32(0); u16(0); u16(0); u16((unsigned)w); u16((unsigned)h);
        fcc("strf"); u32(40); u32(40); u32((unsigned)w); u32((unsigned)h); u16(1); u16(24); u32(0); u32(fsz); u32(0); u32(0); u32(0); u32(0);
        patch(strlSz, (unsigned)(o.size() - strlSz - 4)); patch(hdrlSz, (unsigned)(o.size() - hdrlSz - 4));
        fcc("LIST"); size_t moviSz = o.size(); u32(0); fcc("movi"); size_t moviStart = o.size() - 4;
        std::vector<unsigned> offs;
        for (int f = 0; f < n; f++) {
            offs.push_back((unsigned)(o.size() - moviStart));
            fcc("00db"); u32(fsz);
            const unsigned char* px = (const unsigned char*)v.frames[f].data;
            for (int y = h - 1; y >= 0; y--) for (int x = 0; x < w; x++) { const unsigned char* p = px + ((size_t)y * w + x) * 4; o.push_back(p[2]); o.push_back(p[1]); o.push_back(p[0]); }
        }
        patch(moviSz, (unsigned)(o.size() - moviSz - 4));
        fcc("idx1"); u32((unsigned)n * 16);
        for (int f = 0; f < n; f++) { fcc("00db"); u32(0x10); u32(offs[f]); u32(fsz); }
        patch(riffSz, (unsigned)(o.size() - 8));
        FILE* fp = fopen(fn, "wb");
        if (fp) { bool wrote=fwrite(o.data(),1,o.size(),fp)==o.size(); saved=fclose(fp)==0 && wrote; }
    }
    if(!saved) {
        for(Image& im:v.frames) UnloadImage(im);
        Msg("Не удалось сохранить видео. Проверьте свободное место",3.5f); return;
    }
    v.tex=LoadTextureFromImage(v.frames[0]);
    g_videos.push_back(std::move(v));
    while (g_videos.size() > 3) { for (Image& im : g_videos[0].frames) UnloadImage(im); UnloadTexture(g_videos[0].tex); g_videos.erase(g_videos.begin()); }
    char b[120]; snprintf(b, sizeof(b), "Видео сохранено: %s (и в галерее)", g_videos.back().file.c_str()); Msg(b, 3.5f);
}
static void CaptureFrames() {     // вызывается после EndMode3D — до HUD, чтобы кадр был чистым
    if (g_wantPhoto) {
        g_wantPhoto = false;
        Image img = LoadImageFromScreen();
        auto file=city::nextCaptureName(g_photoN,"photo","png",CaptureExists);
        if(img.data && !file.empty() && ExportImage(img,file.c_str())) {
            ImageResize(&img, 320, 180);
            Photo ph; ph.tex=LoadTextureFromImage(img); ph.file=file;
            g_photos.push_back(ph);
            while(g_photos.size()>18) { UnloadTexture(g_photos[0].tex); g_photos.erase(g_photos.begin()); }
            g_flash=1.f; char b[120]; snprintf(b,sizeof(b),"Фото сохранено: %s",file.c_str()); Msg(b,2.5f);
        } else Msg("Не удалось сохранить фото. Проверьте свободное место",3.f);
        if(img.data) UnloadImage(img);
    }
    if (g_rec && g_recAcc >= 1.f / VID_FPS) {
        g_recAcc -= 1.f / VID_FPS;
        Image img = LoadImageFromScreen(); if (img.data) {
            ImageResize(&img, 480, 270); g_recVid.frames.push_back(img);
        }
    }
}
static void UpdateCameraApp(float dt) {
    g_flash = std::max(0.f, g_flash - dt * 2.5f);
    if (IsKeyPressed(KEY_V)) g_selfie = !g_selfie;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) g_wantPhoto = true;
    if (IsKeyPressed(KEY_R)) { if (!g_rec) { g_rec = true; g_recAcc = 0; for (Image& im : g_recVid.frames) UnloadImage(im); g_recVid.frames.clear(); } else StopRec(); }
    if (g_rec) { g_recAcc += dt; if ((int)g_recVid.frames.size() >= VID_MAX) StopRec(); }
}
static void DrawCameraHud() {
    int W = GetScreenWidth(), H = GetScreenHeight();
    Color wc = C(255, 255, 255, 200); float m = 40, L = 50;
    DrawRectangle((int)m, (int)m, (int)L, 3, wc); DrawRectangle((int)m, (int)m, 3, (int)L, wc);
    DrawRectangle(W - (int)m - (int)L, (int)m, (int)L, 3, wc); DrawRectangle(W - (int)m - 3, (int)m, 3, (int)L, wc);
    DrawRectangle((int)m, H - (int)m - 3, (int)L, 3, wc); DrawRectangle((int)m, H - (int)m - (int)L, 3, (int)L, wc);
    DrawRectangle(W - (int)m - (int)L, H - (int)m - 3, (int)L, 3, wc); DrawRectangle(W - (int)m - 3, H - (int)m - (int)L, 3, (int)L, wc);
    DrawCircle(W / 2, H / 2, 4, wc);
    if (g_rec) { int sec = (int)(g_recVid.frames.size() / VID_FPS); char b[48]; snprintf(b, sizeof(b), "REC %02d:%02d", sec / 60, sec % 60); if (((int)(g_time * 2)) & 1) DrawCircle(70, 82, 9, C(230, 30, 30)); Txt(b, 90, 68, 28, C(255, 90, 90)); }
    Txt(g_selfie ? "СЕЛФИ" : "КАМЕРА", W - 200.f, 62, 28, WHITE);
    DrawCircle(W / 2, H - 78, 30, C(255, 255, 255, 230)); DrawCircle(W / 2, H - 78, 24, C(235, 235, 240));
    TxtC("ЛКМ — фото   ·   R — видео   ·   V — селфи   ·   P / Esc — закрыть", W * 0.5f, H - 40.f, 20, wc);
    if (g_flash > 0) DrawRectangle(0, 0, W, H, C(255, 255, 255, (int)(g_flash * 200)));
}

// ---- страницы телефона ---------------------------------------------------------------
static void ClosePhone() {
    g_phone = false; g_selfie = false; if (g_rec) StopRec();
    DisableCursor(); g_skipMouse = 3;
}
static void OpenApp(int id) {
    g_app = id; g_input.clear(); g_smsMode = 0; g_netPage = 0; g_galSel = -1;
    if (id == PH_CAM) { DisableCursor(); g_skipMouse = 3; }
}
static void TogglePhone() {
    if (g_phone) { ClosePhone(); return; }
    g_phone = true; g_app = PH_HOME; EnableCursor();
}
static void PhoneBack() {
    if (g_app == PH_CAM) { if (g_rec) StopRec(); g_app = PH_HOME; g_selfie = false; EnableCursor(); return; }
    if (g_app == PH_SMS && g_smsMode != 0) { g_smsMode = 0; g_input.clear(); return; }
    if (g_app == PH_NET && g_netPage != 0) { g_netPage = 0; return; }
    if (g_app == PH_GAL && g_galSel >= 0) { g_galSel = -1; return; }
    if (g_app == PH_CALL && g_callState > 0) { g_callState = 0; return; }
    if (g_app != PH_HOME) { g_app = PH_HOME; return; }
    ClosePhone();
}
static bool PhoneTyping() { return g_phone && ((g_app == PH_SMS && g_smsMode != 0) || g_app == PH_NET || (g_app == PH_CALL && g_callState == 0)); }

static void NetGo(const std::string& url) {
    std::string low = LowerRu(url);
    if (low.empty()) g_netPage = 0;
    else if (Has(low, "нов")) g_netPage = 1;
    else if (Has(low, "маг") || Has(low, "куп") || Has(low, "оруж") || Has(low, "shop")) g_netPage = 2;
    else if (Has(low, "штраф") || Has(low, "гос")) g_netPage = 3;
    else if (Has(low, "карт") || Has(low, "map")) g_netPage = 4;
    else if (Has(low, "страх") || Has(low, "осаго") || Has(low, "каско")) g_netPage = 6;
    else if (Has(low,"мэр")||Has(low,"администрац")) g_netPage=8;
    else if (Has(low,"азс")||Has(low,"бензин")||Has(low,"топлив")||Has(low,"заправ"))g_netPage=9;
    else if (Has(low, "работ") || Has(low, "ваканс") || Has(low, "hh")) g_netPage = 7;
    else { g_query = url; g_netPage = 5; }
}

static void DrawPhone() {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float pw = 380, ph = 700, px = (float)W - pw - 40.f, py = std::max(10.f, ((float)H - ph) * 0.5f);
    DrawRectangle(0, 0, W, H, C(0, 0, 0, 120));
    DrawRectangleRounded(Rectangle{px - 10, py - 10, pw + 20, ph + 20}, 0.12f, 10, C(14, 14, 18));
    bool home = g_app == PH_HOME;
    DrawRectangleRounded(Rectangle{px, py, pw, ph}, 0.1f, 10, home ? C(34, 52, 96) : C(238, 240, 245));
    char clk[16]; ClockStr(clk, sizeof(clk));
    Color tc = home ? C(255, 255, 255) : C(30, 30, 40);
    Txt(clk, px + 22, py + 10, 20, tc, false); TxtR("4G  87%", px + pw - 22, py + 10, 18, tc, false);
    const char* titles[8] = {"", "Телефон", "Сообщения", "Интернет", "Контакты", "Камера", "Галерея", "События"};
    if (!home) {
        DrawRectangle((int)px + 14, (int)py + 88, (int)pw - 28, 2, C(200, 204, 214));
        if (Btn(px + 14, py + 44, 96, 34, "Назад", 20, C(70, 80, 110))) PhoneBack();
        {
            std::string ttl = titles[g_app];
            if (g_app == PH_SMS && g_smsMode == 1 && g_thSel >= 0 && g_thSel < (int)g_threads.size()) ttl = Ell(g_threads[g_thSel].name, pw - 150, 22);
            TxtR(ttl.c_str(), px + pw - 20, py + 48, 24, C(30, 30, 40), false);
        }
    }
    const float cy = py + 100;     // начало области содержимого
    switch (g_app) {
    case PH_HOME: {
        TxtC(clk, px + pw * 0.5f, py + 50, 72, WHITE);
        TxtC("Липецк", px + pw * 0.5f, py + 130, 24, C(200, 215, 240));
        struct App { const char* n; Color c; int id; };
        App apps[7] = {{"Телефон", C(60, 170, 90), PH_CALL}, {"Сообщения", C(60, 120, 220), PH_SMS}, {"Интернет", C(235, 140, 40), PH_NET},
                       {"Камера", C(110, 110, 120), PH_CAM}, {"Галерея", C(150, 80, 190), PH_GAL}, {"Контакты", C(210, 70, 70), PH_CONT}, {"События", C(40, 150, 150), PH_EVT}};
        int unread = 0; for (const Thread& t : g_threads) if (t.unread) unread++;
        for (int i = 0; i < 7; i++) {
            float x = px + 36 + (i % 3) * 112, y = py + 170 + (i / 3) * 118;
            if (Btn(x, y, 84, 84, "", 20, apps[i].c)) OpenApp(apps[i].id);
            std::string ini = std::string(apps[i].n).substr(0, 2);
            TxtC(ini.c_str(), x + 42, y + 22, 36, WHITE);
            TxtC(apps[i].n, x + 42, y + 88, 16, WHITE);
            if (apps[i].id == PH_SMS && unread > 0) { DrawCircle((int)x + 80, (int)y + 6, 13, C(230, 40, 40)); char b[16]; snprintf(b, sizeof(b), "%d", unread); TxtC(b, x + 80, y - 4, 18, WHITE); }
        }
        std::string st; for (int i = 0; i < 6; i++) st += (i < pl.wanted) ? "★" : "☆";
        TxtC(st.c_str(), px + pw * 0.5f, py + 545, 30, pl.wanted > 0 ? C(255, 215, 60) : C(150, 160, 190), false);
        char b[64]; snprintf(b, sizeof(b), "Баланс: %d ₽", pl.money); TxtC(b, px + pw * 0.5f, py + 590, 24, C(160, 235, 170));
        TxtC("Закрыть: P или Esc", px + pw * 0.5f, py + ph - 40, 18, C(200, 210, 235));
    } break;
    case PH_CALL: {
        if (g_callState > 0) {
            TxtC(g_callName.c_str(), px + pw * 0.5f, cy + 20, 22, C(30, 30, 40), false);
            TxtC(g_callState == 1 ? "Вызов..." : "Соединено", px + pw * 0.5f, cy + 64, 22, C(90, 100, 120), false);
            if (g_callState == 2) DrawWrapped(g_callLine, px + 30, cy + 120, pw - 60, 22, C(30, 30, 40));
            if (g_callState == 2 && g_callAct == 2 && Btn(px + 30, cy + 260, pw - 60, 52, "Указать человека", 24, C(60, 110, 200))) { g_pick = 2; g_callState = 0; ClosePhone(); Msg("Наведите прицел на человека и нажмите ЛКМ (Esc — отмена)", 5.f); }
            if (Btn(px + 30, cy + 400, pw - 60, 56, "Завершить", 26, C(210, 50, 50))) g_callState = 0;
        } else {
            TypeInto(g_dial, 17, true);
            DrawRectangleRounded(Rectangle{px + 20, cy, pw - 40, 54}, 0.2f, 6, C(255, 255, 255));
            Txt(g_dial.c_str(), px + 32, cy + 10, 32, C(20, 20, 30), false);
            const char* keys = "123456789*0#";
            for (int i = 0; i < 12; i++) {
                char l[2] = {keys[i], 0};
                if (Btn(px + 30 + (i % 3) * 110, cy + 66 + (i / 3) * 60, 100, 52, l, 30, C(70, 78, 100))) g_dial += keys[i];
            }
            if (Btn(px + 30, cy + 314, 100, 46, "Стереть", 20, C(120, 120, 130))) PopUtf8(g_dial);
            if (Btn(px + 140, cy + 314, 210, 46, "Позвонить", 26, C(50, 170, 80))) StartCall(g_dial);
            Txt("Экстренные службы", px + 24, cy + 376, 20, C(90, 100, 120), false);
            const char* qn[5] = {"101 Пожарная", "102 Полиция", "103 Скорая", "112 МЧС", "104 Эвакуатор"}; const char* qd[5] = {"101", "102", "103", "112", "104"};
            for (int i = 0; i < 5; i++) if (Btn(px + 22 + (i % 2) * 168, cy + 398 + (i / 2) * 46, 160, 40, qn[i], 18, C(200, 60, 60))) { g_dial = qd[i]; StartCall(qd[i]); }
        }
    } break;
    case PH_SMS: {
        if (g_smsMode == 0) {
            int shown = 0;
            for (int i = (int)g_threads.size() - 1; i >= 0 && shown < 7; i--, shown++) {
                Thread& t = g_threads[i]; float y = cy + shown * 62;
                if (Btn(px + 14, y, pw - 28, 56, "", 20, t.unread ? C(215, 228, 255) : C(250, 250, 253))) { g_thSel = i; g_smsMode = 1; t.unread = false; g_input.clear(); }
                Txt(Ell(t.name, pw - 80, 22).c_str(), px + 26, y + 5, 22, C(20, 20, 30), false);
                std::string last = t.msgs.empty() ? "" : t.msgs.back().text;
                Txt(Ell(last, pw - 70, 18).c_str(), px + 26, y + 31, 18, C(100, 106, 124), false);
                if (t.unread) DrawCircle((int)(px + pw - 34), (int)y + 28, 8, C(40, 110, 230));
            }
            if (Btn(px + 20, py + ph - 112, pw - 40, 46, "Новое сообщение", 24, C(60, 120, 220))) { g_smsMode = 2; g_smsTo.clear(); }
        } else if (g_smsMode == 2) {
            TypeInto(g_smsTo, 20, true);
            Txt("Кому (номер) или выберите рядом:", px + 20, cy - 4, 18, C(90, 100, 120), false);
            DrawRectangleRounded(Rectangle{px + 20, cy + 22, pw - 40, 42}, 0.2f, 6, C(255, 255, 255));
            Txt(g_smsTo.c_str(), px + 30, cy + 28, 26, C(20, 20, 30), false);
            int idx[6]; float dd[6]; int n = 0; Vector2 pp = PlayerPos();
            for (size_t i = 0; i < peds.size(); i++) {
                if (peds[i].state == P_DEAD) continue;
                float d = Dist(peds[i].p, pp); if (d > 80.f) continue;
                int k = n < 6 ? n++ : -1;
                if (k < 0) { int w = 0; for (int j = 1; j < 6; j++) if (dd[j] > dd[w]) w = j; if (d < dd[w]) k = w; else continue; }
                idx[k] = (int)i; dd[k] = d;
            }
            for (int i = 0; i < n; i++) {
                const Ped& p = peds[idx[i]]; char b[96]; snprintf(b, sizeof(b), "%s  %s", NAMES[p.nameIdx], p.num);
                if (Btn(px + 20, cy + 76 + i * 50, pw - 40, 44, Ell(b, pw - 60, 18).c_str(), 18, C(225, 230, 242), C(20, 20, 30))) g_smsTo = p.num;
            }
            if (Btn(px + 20, py + ph - 112, pw - 40, 46, "Написать", 24, C(60, 120, 220)) && !g_smsTo.empty()) {
                std::string nm; for (const Ped& p : peds) if (g_smsTo == p.num) nm = NAMES[p.nameIdx];
                g_thSel = FindThread(g_smsTo, nm); g_smsMode = 1; g_input.clear();
            }
        } else if (g_thSel >= 0 && g_thSel < (int)g_threads.size()) {
            Thread& t = g_threads[g_thSel];
            TypeInto(g_input, 150, false);
            float yb = py + ph - 190;       // нижняя граница области сообщений
            int from = std::max(0, (int)t.msgs.size() - 6);
            std::vector<float> hs; float total = 0;
            for (int i = from; i < (int)t.msgs.size(); i++) { int lines = 1 + (int)(TxtW(t.msgs[i].text.c_str(), 19) / (pw - 120)); float h = lines * 23.f + 16.f; hs.push_back(h); total += h + 8; }
            float y = yb - total; if (y < cy) y = cy;
            for (int i = from; i < (int)t.msgs.size(); i++) {
                const Sms& m = t.msgs[i]; float h = hs[i - from], bw = pw - 80, x = m.out ? px + 54 : px + 14;
                DrawRectangleRounded(Rectangle{x, y, bw + 12, h}, 0.2f, 6, m.out ? C(70, 130, 230) : C(222, 226, 236));
                DrawWrapped(m.text, x + 10, y + 7, bw - 6, 19, m.out ? C(255, 255, 255) : C(20, 20, 30));
                y += h + 8;
            }
            DrawRectangleRounded(Rectangle{px + 14, py + ph - 180, pw - 120, 40}, 0.25f, 6, C(255, 255, 255));
            Txt(Ell(g_input, pw - 150, 20).c_str(), px + 24, py + ph - 172, 20, C(20, 20, 30), false);
            if (Btn(px + pw - 96, py + ph - 180, 82, 40, "Отпр.", 20, C(60, 120, 220)) || IsKeyPressed(KEY_ENTER)) { SendSms(g_thSel, g_input); g_input.clear(); }
            const char* tp[3] = {"Привет!", "Где ты?", "Помоги!"};
            for (int i = 0; i < 3; i++) if (Btn(px + 14 + i * 120, py + ph - 130, 112, 34, tp[i], 18, C(120, 130, 160))) g_input = tp[i];
        }
    } break;
    case PH_NET: {
        TypeInto(g_url, 60, false);
        DrawRectangleRounded(Rectangle{px + 14, cy - 4, pw - 100, 36}, 0.3f, 6, C(255, 255, 255));
        Txt(Ell(g_url.empty() ? "Поиск или адрес (Enter)" : g_url, pw - 130, 18).c_str(), px + 24, cy + 3, 18, g_url.empty() ? C(150, 150, 160) : C(20, 20, 30), false);
        if (Btn(px + pw - 82, cy - 4, 68, 36, "Идти", 18, C(60, 120, 220)) || IsKeyPressed(KEY_ENTER)) NetGo(g_url);
        float y = cy + 50;
        Txt("Интернет внутри игры (без сети)", px + 16, py + ph - 86, 14, C(130, 136, 150), false);
        if (g_netPage == 0) {
            TxtC("Липецк.Поиск", px + pw * 0.5f, y + 10, 34, C(220, 60, 40), false);
            const char* nm[8] = {"Новости", "Магазин", "Госуслуги", "Карта", "Страховка", "Работа", "Мэрия", "АЗС"}; const char* go[8] = {"новости", "магазин", "штраф", "карта", "страховка", "работа","мэрия","азс"};
            for (int i = 0; i < 8; i++) if (Btn(px + 24 + (i % 2) * 166, y + 64 + (i / 2) * 62, 156, 52, nm[i], 22, C(70, 90, 150))) { g_url = go[i]; NetGo(g_url); }
            DrawWrapped("Подсказка: «магазин», «штраф», «страховка», «работа» или любой запрос.", px + 24, y + 320, pw - 48, 18, C(90, 100, 120));
        } else if (g_netPage == 1) {
            Txt("Липецк. Новости", px + 16, y, 26, C(30, 30, 40), false); y += 44;
            char b[200]; int alive = 0; for (const SecCam& c : g_cams) if (c.alive) alive++;
            std::vector<std::string> L;
            L.push_back(pl.kills > 0 ? "Полиция ищет опасного преступника — по данным следствия, пострадали люди: " + std::to_string(pl.kills) + "." : "В городе спокойно. Происшествий не зафиксировано.");
            if (pl.wanted >= 6) L.push_back("Объявлена угроза атаки БПЛА по Липецкой области. Просьба оставаться в укрытиях.");
            else if (pl.wanted >= 3) L.push_back("Для Липецкой области объявлен жёлтый уровень: воздушная опасность.");
            snprintf(b, sizeof(b), "Работает камер «Безопасный город»: %d из %d.", alive, (int)g_cams.size()); L.push_back(b);
            for (const Evt& e : g_evts) if (e.active) L.push_back(std::string("В районе «") + NearestPoi(e.c) + "»: " + EVT_NAMES[e.type] + ". Улицы перекрыты, территория оцеплена.");
            snprintf(b,sizeof(b),"АЗС города: %s. Средняя цена %d ₽/л.",SUPPLY_NAMES[(int)g_cityGov.supply],g_cityGov.unitPrice()); L.push_back(b);
            snprintf(b,sizeof(b),"Городской бюджет %.0f ₽. Рейтинг управления %.0f%%.",g_cityGov.treasury,g_cityGov.approval);L.push_back(b);
            snprintf(b,sizeof(b),"ЖКХ: доступность %.0f%%, активных сбоев %d, индекс обращений %.0f/100.",g_cityServices.averageAvailability(),g_cityServices.outages(),g_cityServices.complaints);L.push_back(b);
            if(g_cityServices.protestActive)L.push_back("Жители выражают недовольство. Администрация рассматривает обращения.");

            L.push_back(std::string("Погода в игре: ")+WEATHER_NAMES[g_weather]+".");
            for (const std::string& s : L) { y += DrawWrapped("• " + s, px + 16, y, pw - 32, 19, C(30, 30, 40)) + 10; }
        } else if (g_netPage == 2) {
            Txt("Магазин «Стрелок»", px + 16, y, 24, C(30, 30, 40), false); y += 40;
            struct Item { const char* n; int price; int id; };
            Item it[4] = {{"Весь боезапас", 2500, 0}, {"Бронежилет +100", 1500, 1}, {"Аптечка", 600, 2}, {"Ремонт авто", 1000, 3}};
            for (int i = 0; i < 4; i++) {
                char b[96]; snprintf(b, sizeof(b), "%d ₽", it[i].price);
                Txt(it[i].n, px + 16, y, 20, C(30, 30, 40), false); Txt(b, px + 16, y + 22, 16, C(40, 120, 60), false);
                if (Btn(px + pw - 106, y, 92, 38, "Купить", 18, C(50, 160, 80))) {
                    if (pl.money < it[i].price) Msg("Не хватает денег", 2.f);
                    else {
                        bool ok = true;
                        if (it[i].id == 0) for (int k = 0; k < 12; k++) g_ammo[k] = AMMO_FULL[k];
                        else if (it[i].id == 1) pl.armor = 100;
                        else if (it[i].id == 2) pl.hp = 100;
                        else if (pl.car >= 0) cars[pl.car].hp = 100; else { Msg("Нужно быть в машине", 2.f); ok = false; }
                        if (ok) { pl.money -= it[i].price; Msg("Покупка оплачена", 2.f); }
                    }
                }
                y += 50;
            }
            char b[64]; snprintf(b, sizeof(b), "Баланс: %d ₽", pl.money); Txt(b, px + 16, y + 20, 22, C(40, 120, 60), false);
        } else if (g_netPage == 3) {
            Txt("Госуслуги: штрафы", px + 16, y, 26, C(30, 30, 40), false); y += 46;
            char b[96]; snprintf(b, sizeof(b), "Статус розыска: %d из 6", pl.wanted); Txt(b, px + 16, y, 22, C(30, 30, 40), false); y += 40;
            if (pl.wanted >= 1 && pl.wanted <= 4) {
                if (Btn(px + 16, y, pw - 32, 50, "Штраф −1 звезда: 4000 ₽", 20, C(60, 120, 220))) {
                    if (pl.money < 4000) Msg("Не хватает денег", 2.f); else { pl.money -= 4000; pl.wanted--; pl.heat = 20.f; Msg("Штраф оплачен", 2.f); }
                }
            } else DrawWrapped(pl.wanted == 0 ? "Задолженностей нет." : "Дело переведено в уголовное — штрафом не закрыть.", px + 16, y, pw - 32, 20, C(90, 100, 120));
        } else if (g_netPage == 4) {
            if (g_mapTex.id) {
                float s = std::min((pw - 28) / g_mapTex.width, 380.f / g_mapTex.height), w = g_mapTex.width * s, h = g_mapTex.height * s;
                DrawTexturePro(g_mapTex, Rectangle{0, 0, (float)g_mapTex.width, (float)g_mapTex.height}, Rectangle{px + 14, y, w, h}, Vector2{0, 0}, 0, WHITE);
                Vector2 m = W2M(PlayerPos()); DrawCircle((int)(px + 14 + m.x * s), (int)(y + m.y * s), 6, C(255, 60, 60));
            }
        } else if (g_netPage == 6) {
            Txt("ЛипецкСтрах онлайн", px + 16, y, 24, C(30, 30, 40), false); y += 40;
            char b[120];
            if (g_osago > 0.f) snprintf(b, sizeof(b), "ОСАГО: действует ещё %d:%02d", (int)g_osago / 60, (int)g_osago % 60); else snprintf(b, sizeof(b), "ОСАГО: полиса нет");
            Txt(b, px + 16, y, 20, g_osago > 0.f ? C(40, 130, 60) : C(200, 60, 50), false); y += 28;
            Txt(g_kasko ? "КАСКО: оформлено" : "КАСКО: нет", px + 16, y, 20, g_kasko ? C(40, 130, 60) : C(120, 124, 140), false); y += 40;
            if (Btn(px + 14, y, pw - 28, 44, "ОСАГО — 3000 ₽ на 20 минут", 18, C(60, 120, 220))) BuyOsago();
            if (Btn(px + 14, y + 54, pw - 28, 44, "КАСКО — 9000 ₽", 18, C(60, 120, 220))) BuyKasko();
            DrawWrapped("ОСАГО проверяют ДПС и ППС (штраф 2000 ₽ без полиса) и оно покрывает штраф за ДТП. КАСКО выплатит 15000 ₽, если ваш автомобиль будет уничтожен. Эвакуация со штрафстоянки не страхуется.", px + 16, y + 112, pw - 32, 16, C(90, 100, 120));
        } else if (g_netPage == 7) {
            Txt("Работа в Липецке", px + 16, y, 24, C(30, 30, 40), false); y += 38;
            if (g_job) {
                char b[120]; snprintf(b, sizeof(b), "Вы работаете: %s%s", JOB_NAMES[g_job], g_duty ? " (на смене)" : ""); Txt(Ell(b, pw - 30, 17).c_str(), px + 16, y, 17, C(40, 130, 60), false); y += 26;
                if (!g_duty) { if (Btn(px + 14, y, pw - 28, 38, "Начать смену", 19, C(50, 160, 80))) { StartShift(); ClosePhone(); } }
                else { if (Btn(px + 14, y, pw - 28, 38, "Закончить смену", 19, C(200, 120, 40))) EndShift(); }
                y += 44; if (Btn(px + 14, y, pw - 28, 32, "Уволиться", 17, C(130, 134, 150))) QuitJob();
                y += 40;
            }
            const char* ds[5] = {"", "Пострадавшие, 900 ₽ за вызов", "Тушение пожаров, 1100 ₽", "ДТП и нарушители, 800–1200 ₽", "Воры и проверки, 900–1000 ₽"};
            for (int j = 1; j <= 4; j++) {
                Txt(JOB_SHORT[j], px + 16, y, 19, C(30, 30, 40), false); Txt(Ell(ds[j], pw - 150, 14).c_str(), px + 16, y + 25, 14, C(100, 106, 124), false);
                if (g_job != j && Btn(px + pw - 120, y + 2, 106, 36, "Устроиться", 15, C(60, 120, 220))) HireJob(j);
                y += 56;
            }
        } else if(g_netPage==8){
            Txt("Администрация города",px+16,y,23,C(30,40,55),false);y+=40;
            char b[130];snprintf(b,sizeof(b),"Бюджет %.0f ₽ • рейтинг %.0f%%",g_cityGov.treasury,g_cityGov.approval);
            Txt(b,px+16,y,17,C(30,80,70),false);y+=35;
            if(Btn(px+14,y,pw-28,52,"Открыть панель мэра",20,C(27,139,135))){ClosePhone();ToggleMayorPanel(true);}
            DrawWrapped("Здесь доступны работа мэра и управление игровой экономикой, транспортом, благоустройством и запасом топлива.",px+16,y+70,pw-32,18,C(75,90,110));
        } else if(g_netPage==9){
            Txt("Заправки города",px+16,y,25,C(30,40,55),false);y+=35;
            char b[110];snprintf(b,sizeof(b),"%s • %d ₽/л",SUPPLY_NAMES[(int)g_cityGov.supply],g_cityGov.unitPrice());
            Txt(b,px+16,y,17,C(40,110,85),false);y+=38;
            for(int i=0;i<city::Municipal::stationCount;i++)if(g_stations[i].valid){
                snprintf(b,sizeof(b),"%s",STATION_NAMES[i]);Txt(b,px+16,y,18,C(30,40,55),false);
                snprintf(b,sizeof(b),"%.0f л  •  %.0f м",g_cityGov.fuel[i],Dist(PlayerPos(),g_stations[i].p));Txt(b,px+16,y+26,16,C(40,95,85),false);
                if(Btn(px+pw-116,y,103,43,"GPS",18,C(29,130,133))){if(SetFuelWaypoint(i))ClosePhone();else Msg("Сначала завершите текущий заказ",2.5f);}
                y+=72;
            }
            DrawWrapped("Остановите автомобиль у колонки и нажмите U.",px+16,y+12,pw-32,18,C(75,90,110));
        } else {
            Txt(Ell("Результаты: " + g_query, pw - 30, 22).c_str(), px + 16, y, 22, C(30, 30, 40), false); y += 46;
            if (Btn(px + 16, y, pw - 32, 52, "lipetsk.ru — Официальный сайт города", 18, C(235, 238, 246), C(30, 30, 40))) { g_netPage = 1; }
            if (Btn(px + 16, y + 62, pw - 32, 52, "Магазин «Стрелок» — боеприпасы, броня", 18, C(235, 238, 246), C(30, 30, 40))) { g_netPage = 2; }
            if (Btn(px + 16, y + 124, pw - 32, 52, "Госуслуги — оплатить штраф онлайн", 18, C(235, 238, 246), C(30, 30, 40))) { g_netPage = 3; }
        }
    } break;
    case PH_CONT: {
        float y = cy;
        Txt("Капитан Петров (ДПС)", px + 16, y, 24, C(30, 30, 40), false); Txt("+7 900 000-00-02", px + 16, y + 28, 16, C(110, 116, 130), false); y += 56;
        char b[120]; snprintf(b, sizeof(b), "Откупиться: %d ₽", BribePrice());
        if (Btn(px + 14, y, pw - 28, 44, b, 20, pl.wanted > 0 && pl.wanted < 6 ? C(200, 120, 40) : C(150, 150, 160))) { if (BribePolice(false)) { PushSms("Капитан Петров (ДПС)", "Вопрос решён. Больше не попадайся."); } }
        if (Btn(px + 14, y + 52, pw - 28, 44, "Погоня за человеком — 2000 ₽", 17, C(200, 70, 70))) { if (pl.money < 2000) Msg("Не хватает денег: нужно 2000 ₽", 2.5f); else { g_pick = 1; ClosePhone(); Msg("Наведите прицел на человека и нажмите ЛКМ (Esc — отмена)", 5.f); } }
        if (Btn(px + 14, y + 104, pw - 28, 40, "Написать Петрову", 20, C(70, 90, 150))) { g_app = PH_SMS; g_thSel = FindThread("+7 900 000-00-02", ""); g_smsMode = 1; g_threads[g_thSel].unread = false; g_input.clear(); }
        y += 168;
        Txt("Полиция 102", px + 16, y, 24, C(30, 30, 40), false); y += 34;
        if (Btn(px + 14, y, pw - 28, 44, "Указать нарушителя (бесплатно)", 16, C(60, 110, 200))) { g_pick = 2; ClosePhone(); Msg("Наведите прицел на человека и нажмите ЛКМ (Esc — отмена)", 5.f); }
        y += 66;
        Txt("Службы спасения", px + 16, y, 24, C(30, 30, 40), false); y += 34;
        const char* nn[3] = {"101", "103", "112"}; const char* ll[3] = {"Пожарная", "Скорая", "МЧС"};
        for (int i = 0; i < 3; i++) { char l[40]; snprintf(l, sizeof(l), "%s %s", nn[i], ll[i]); if (Btn(px + 14 + (i % 2) * 180, y + (i / 2) * 54, 172, 46, l, 17, C(200, 60, 60))) { g_app = PH_CALL; g_dial = nn[i]; StartCall(nn[i]); } }
    } break;
    case PH_EVT: {
        float y = cy;
        for (Evt& e : g_evts) if (e.user) {
            char b[120]; snprintf(b, sizeof(b), "Идёт: %s — ещё %d с", EVT_NAMES[e.type], (int)(e.active ? e.dur - e.t : e.pre + e.dur));
            Txt(Ell(b, pw - 40, 18).c_str(), px + 16, y, 18, C(40, 120, 60), false);
            if (Btn(px + 14, y + 26, pw - 28, 36, "Завершить мероприятие", 18, C(200, 70, 70))) { e.pre = std::min(e.pre, 0.f); e.dur = 0.01f; e.t = 0.f; }
            y += 76;
        }
        Txt("Организовать мероприятие", px + 16, y, 22, C(30, 30, 40), false); y += 40;
        for (int k = 0; k < 3; k++) {
            char b[64]; snprintf(b, sizeof(b), "%d ₽", EVT_COST[k]);
            Txt(Ell(EVT_NAMES[k], 172.f, 19).c_str(), px + 16, y, 19, C(30, 30, 40), false); Txt(b, px + 16, y + 24, 16, C(40, 120, 60), false);
            if (Btn(px + pw - 196, y, 84, 42, "Здесь", 18, C(50, 160, 80))) {
                if (pl.money < EVT_COST[k]) Msg("Не хватает денег", 2.f);
                else if (CreateEvent(k, PlayerPos(), true)) { pl.money -= EVT_COST[k]; ClosePhone(); }
            }
            if (Btn(px + pw - 104, y, 90, 42, "Указать", 18, C(60, 120, 220))) { g_pick = 3; g_evtPickType = k; ClosePhone(); Msg("Наведите прицел на место проведения и нажмите ЛКМ (Esc — отмена)", 5.f); }
            y += 58;
        }
        DrawWrapped("ДПС и ППС перекроют улицы и оцепят территорию, соберётся толпа. Выстрелы и взрывы срывают мероприятие. О городских мероприятиях приходят SMS от администрации.", px + 16, y + 10, pw - 32, 17, C(90, 100, 120));
    } break;
    case PH_GAL: {
        int np = (int)g_photos.size(), nv = (int)g_videos.size();
        if (g_galSel < 0) {
            if (np + nv == 0) DrawWrapped("Пока пусто. Снимайте фото и видео в приложении «Камера». Фото сохраняются в PNG, видео — в AVI рядом с игрой.", px + 20, cy + 10, pw - 40, 20, C(90, 100, 120));
            for (int i = 0; i < np + nv && i < 21; i++) {
                float x = px + 14 + (i % 3) * 120, y = cy + (i / 3) * 72;
                Texture2D t = i < np ? g_photos[i].tex : g_videos[i - np].tex;
                Vector2 m = GetMousePosition(); bool hov = m.x >= x && m.x <= x + 112 && m.y >= y && m.y <= y + 64;
                DrawTexturePro(t, Rectangle{0, 0, (float)t.width, (float)t.height}, Rectangle{x, y, 112, 64}, Vector2{0, 0}, 0, WHITE);
                if (i >= np) Txt("VIDEO", x + 6, y + 40, 16, WHITE);
                if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { g_galSel = i; g_vidT = 0; }
            }
        } else if (g_galSel < np + nv) {
            if (g_galSel < np) {
                Texture2D t = g_photos[g_galSel].tex;
                DrawTexturePro(t, Rectangle{0, 0, (float)t.width, (float)t.height}, Rectangle{px + 10, cy + 20, pw - 20, (pw - 20) * 9.f / 16.f}, Vector2{0, 0}, 0, WHITE);
                Txt(g_photos[g_galSel].file.c_str(), px + 14, cy + 240, 16, C(90, 100, 120), false);
            } else {
                Video& v = g_videos[g_galSel - np]; g_vidT += GetFrameTime();
                int fi = (int)(g_vidT * VID_FPS) % (int)v.frames.size();
                UpdateTexture(v.tex, v.frames[fi].data);
                DrawTexturePro(v.tex, Rectangle{0, 0, (float)v.tex.width, (float)v.tex.height}, Rectangle{px + 10, cy + 20, pw - 20, (pw - 20) * 9.f / 16.f}, Vector2{0, 0}, 0, WHITE);
                Txt(v.file.c_str(), px + 14, cy + 240, 16, C(90, 100, 120), false);
            }
        }
    } break;
    default: break;
    }
    if (!home && Btn(px + pw * 0.5f - 44, py + ph - 52, 88, 34, "Домой", 18, C(60, 66, 90))) { g_app = PH_HOME; g_smsMode = 0; g_netPage = 0; g_galSel = -1; }
}

// ----------------------------------------------------------------------------
//  Меню / загрузка
// ----------------------------------------------------------------------------
static void DrawFit(Texture2D blur, Texture2D tex, float dim) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    if (blur.id) DrawTexturePro(blur, Rectangle{0, 0, (float)blur.width, (float)blur.height}, Rectangle{0, 0, (float)W, (float)H}, Vector2{0, 0}, 0, C(140, 140, 140));
    else DrawRectangle(0, 0, W, H, C(10, 10, 14));
    if (tex.id) {
        float s = std::min((float)W / tex.width, (float)H / tex.height), w = tex.width * s, h = tex.height * s;
        DrawTexturePro(tex, Rectangle{0, 0, (float)tex.width, (float)tex.height}, Rectangle{(W - w) * 0.5f, (H - h) * 0.5f, w, h}, Vector2{0, 0}, 0, WHITE);
    }
    if (dim > 0) DrawRectangle(0, 0, W, H, C(0, 0, 0, (int)(dim * 255)));
}

enum { A_PLAY, A_NEW, A_CTRL, A_SETTINGS, A_QUIT };
struct MenuItem { const char* t; int id; };
static int g_menuSel = 0;

static int g_windowW = 960, g_windowH = 540;
static void ToggleFS() {
    if (IsWindowFullscreen()) { ToggleFullscreen(); SetWindowSize(g_windowW, g_windowH); }
    else { g_windowW = GetScreenWidth(); g_windowH = GetScreenHeight(); int m = GetCurrentMonitor(); SetWindowSize(GetMonitorWidth(m), GetMonitorHeight(m)); ToggleFullscreen(); }
    g_settings.fullscreen = IsWindowFullscreen(); SaveSettings();
}

static int UpdateMenu() {
    std::vector<MenuItem> items;
    if (g_inGame) { items.push_back({"ПРОДОЛЖИТЬ", A_PLAY}); items.push_back({"НОВАЯ ИГРА", A_NEW}); }
    else items.push_back({"ИГРАТЬ", A_NEW});
    items.push_back({"НАСТРОЙКИ", A_SETTINGS}); items.push_back({"УПРАВЛЕНИЕ", A_CTRL}); items.push_back({"ВЫХОД", A_QUIT});
    int W = GetScreenWidth(), H = GetScreenHeight(), n = (int)items.size();
    DrawFit(g_menuBlur, g_menuTex, 0.f);
    g_menuSel = std::clamp(g_menuSel, 0, n-1);
    float pw = std::min(380.f, W*.52f), side = (W - H) * 0.5f, px;
    if (side >= pw + 40.f) px = (W + H) * 0.5f + (side - pw) * 0.5f;
    else { px = W - pw - 24.f; DrawRectangle((int)px - 20, 0, (int)pw + 44, H, C(0, 0, 0, 150)); }
    float bh = std::min(64.f,(H-90.f)/n-10.f), gap = 10.f, y0 = H * 0.5f - (n * (bh + gap)) * 0.5f;
    Vector2 mp = GetMousePosition(); int act = -1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) g_menuSel = (g_menuSel + 1) % n;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) g_menuSel = (g_menuSel + n - 1) % n;
    for (int i = 0; i < n; i++) {
        Rectangle r{px, y0 + i * (bh + gap), pw, bh};
        bool hov = mp.x >= r.x && mp.x <= r.x + r.width && mp.y >= r.y && mp.y <= r.y + r.height;
        if (hov && (fabsf(GetMouseDelta().x) + fabsf(GetMouseDelta().y)) > 0.1f) g_menuSel = i;
        bool sel = g_menuSel == i;
        DrawRectangleRec(r, sel ? C(255, 200, 30, 240) : C(20, 20, 26, 215));
        DrawRectangleLinesEx(r, 3, sel ? C(255, 255, 255) : C(255, 200, 30));
        TxtC(items[i].t, r.x + r.width * 0.5f, r.y + (bh-30.f)*.5f, std::min(32.f,bh*.65f), sel ? C(20, 20, 24) : C(255, 255, 255));
        if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) act = items[i].id;
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) act = items[g_menuSel].id;
    TxtC("F11 — полный экран  ·  стрелки / мышь — выбор", px + pw * 0.5f, H - 46.f, 18, C(230, 230, 230, 200));
    return act;
}

static const char* RepairName(city::RepairState s) {
    switch(s) {
        case city::RepairState::Active:return "В ремонте";
        case city::RepairState::Paused:return "Приостановлен";
        case city::RepairState::Ready:return "Готов к открытию";
        case city::RepairState::Complete:return "Открыт после ремонта";
        default:return "Доступен";
    }
}
static Color RepairColor(city::RepairState s) {
    if(s==city::RepairState::Complete)return C(75,205,158);
    if(s==city::RepairState::Paused)return C(201,153,86);
    if(s==city::RepairState::Ready)return C(87,165,240);
    if(s==city::RepairState::Active)return C(248,135,57);
    return C(145,164,179);
}
static void DrawRoadworksPanel() {
    int W=GetScreenWidth(),H=GetScreenHeight();
    float z=Cl(std::min(W/1280.f,H/720.f),.60f,1.25f), m=20*z;
    const Color light=C(227,240,247), secondary=C(143,171,189), card=C(29,48,66,249);
    DrawRectangle(0,0,W,H,C(7,15,27,249));
    DrawRectangleRounded({m,m,W-2*m,H-2*m},.045f,8,C(16,29,44));
    Txt("ДОРОЖНЫЕ РАБОТЫ / ДПС",m+18*z,m+17*z,30*z,light,false);
    Txt("Выберите участок на карте. ДПС автоматически направляет движение в объезд.",m+20*z,m+54*z,16*z,secondary,false);
    if(Btn(W-m-160*z,m+18*z,142*z,35*z,"Назад",17*z,C(45,76,98))) {g_roadworksPanel=false;return;}
    // Fit map into the left card; the nearest edge is selected only on a real click.
    float mapW=std::min((W-2*m)*.56f,(H-2*m-110*z)*MAPW/MAPH), mapH=mapW*MAPH/MAPW;
    Rectangle map{m+18*z,m+90*z,mapW,mapH};
    auto Project=[&](Vector2 p){Vector2 q=W2M(p);return Vector2{map.x+q.x/MAPW*map.width,map.y+q.y/MAPH*map.height};};
    if(g_mapTex.id)DrawTexturePro(g_mapTex,{0,0,(float)g_mapTex.width,(float)g_mapTex.height},map,{0,0},0,WHITE);
    else DrawRectangleRec(map,C(31,43,56));
    Vector2 mouse=GetMousePosition();
    if(CheckCollisionPointRec(mouse,map)&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        float best=15*z;int pick=-1;
        for(int i=0;i<(int)edges.size();++i) {
            const Edge& e=edges[i];
            float d=DistSeg(mouse,Project(nodes[e.a].p),Project(nodes[e.b].p),nullptr);
            if(d<best){best=d;pick=i;}
        }
        if(pick>=0)g_roadworkSelected=pick;
    }
    for(int i=0;i<(int)edges.size();++i) {
        const Edge& e=edges[i];auto state=g_roadworks.sites[i].state;
        Vector2 a=Project(nodes[e.a].p),b=Project(nodes[e.b].p);
        if(i==g_roadworkSelected)DrawLineEx(a,b,8*z,C(244,239,213));
        if(state==city::RepairState::Available)DrawLineEx(a,b,2*z,C(61,84,108));
        else DrawLineEx(a,b,5*z,RepairColor(state));
        if(RoadRepairBlocked(i)) {
            Vector2 q=(a+b)*.5f;DrawCircleV(q,9*z,C(34,80,170));
            TxtC("ДПС",q.x,q.y-6*z,11*z,WHITE,false);
        }
    }
    // Highlight the actual alternative road graph route in the same map.
    if(g_roadworks.valid(g_roadworkSelected)) {
        const int chosen=g_roadworkSelected;
        const auto& road=edges[chosen];
        if(RoadRepairBlocked(chosen)||RoadworkEligible(chosen)) {
            auto detour=city::shortestRoute(RepairGraph(chosen,true),road.a,road.b);
            for(size_t n=1;n<detour.nodes.size();++n) {
                Vector2 a=Project(nodes[detour.nodes[n-1]].p), b=Project(nodes[detour.nodes[n]].p);
                DrawLineEx(a,b,6*z,C(9,53,62));DrawLineEx(a,b,3*z,NavColor());
            }
        }
    }
    DrawRectangleLinesEx(map,2,C(83,109,128));
    if(map.y+map.height+18*z<H-m)Txt("Бирюзовый маршрут — объезд · Оранжевый участок — ремонт",map.x,map.y+map.height+4*z,14*z,C(123,213,193),false);
    float x=map.x+map.width+16*z,y=map.y,width=W-m-18*z-x,bottom=H-m-17*z;
    DrawRectangleRounded({x,y,width,bottom-y},.08f,6,card);
    x+=13*z;y+=8*z;width-=26*z;
    char b[160];snprintf(b,sizeof(b),"Бюджет: %.0f ₽  |  %d/%d участков",g_cityGov.treasury,g_roadworks.closedCount(),city::Roadworks::limit);
    Txt(Ell(b,width,17*z).c_str(),x,y,17*z,C(121,230,174),false);y+=29*z;
    bool authorized=g_mayor&&pl.wanted==0;
    int i=g_roadworkSelected;
    if(g_roadworks.valid(i)) {
        const Edge& e=edges[i];const auto& job=g_roadworks.sites[i];
        snprintf(b,sizeof(b),"Участок №%02d  ·  %.0f м",i+1,e.len);
        Txt(b,x,y,23*z,light,false);y+=29*z;
        Txt(Ell(NearestPoi((nodes[e.a].p+nodes[e.b].p)*.5f),width,17*z).c_str(),x,y,17*z,secondary,false);y+=25*z;
        Txt(RepairName(job.state),x,y,20*z,RepairColor(job.state),false);y+=29*z;
        snprintf(b,sizeof(b),"Готовность: %.0f%%",job.progress*100.f);Txt(b,x,y,16*z,light,false); y+=23*z;
        DrawRectangleRounded({x,y,width,8*z},.9f,4,C(51,64,78));if(job.progress>0)DrawRectangleRounded({x,y,width*job.progress,8*z},.9f,4,RepairColor(job.state));y+=18*z;
        bool open=job.state==city::RepairState::Available;
        if(open) {
            bool eligible=RoadworkEligible(i);
            snprintf(b,sizeof(b),"Стоимость: %.0f ₽",city::Roadworks::price(e.len));Txt(b,x,y,17*z,light,false);y+=26*z;
            if(eligible) {
                auto detour=city::shortestRoute(RepairGraph(i,true),e.a,e.b);
                snprintf(b,sizeof(b),"Объезд: %.0f м через %zu узлов",detour.length,detour.nodes.size());
                Txt(Ell(b,width,16*z).c_str(),x,y,16*z,secondary,false);
            } else Txt(Ell("Нельзя перекрыть: нет объезда или важных доступов",width,15*z).c_str(),x,y,15*z,C(255,176,94),false);
            y+=24*z;
            if(Btn(x,y,width,37*z,"Начать ремонт",18*z,authorized&&eligible?C(30,145,116):C(72,81,91))) {
                if(!ApplyRoadwork(i,0))Msg("Ремонт недоступен: проверьте бюджет, объезд и число участков",4.f);
            }
            y+=42*z;
        } else if(job.state!=city::RepairState::Complete) {
            Txt("ДПС: объезд действует",x,y,18*z,C(115,170,250),false);y+=28*z;
            int action=job.state==city::RepairState::Active?1:job.state==city::RepairState::Paused?2:3;
            const char* label=action==1?"Приостановить":action==2?"Возобновить":"Принять работы и открыть";
            if(Btn(x,y,width,37*z,label,17*z,authorized?C(30,145,116):C(72,81,91)))ApplyRoadwork(i,action);
            y+=42*z;
            if(Btn(x,y,width,34*z,"Отменить без возврата средств",16*z,authorized?C(154,75,47):C(72,81,91)))ApplyRoadwork(i,4);
            y+=39*z;
        }
    } else {Txt("Выберите дорогу на карте",x,y,19*z,light,false);y+=30*z;}
    if(y+24*z<bottom) {
        Txt(authorized?"При паузе объезд остаётся активным.":"Управление доступно только мэру.",x,y,15*z,secondary,false);y+=24*z;
        if(y+21*z<bottom)Txt("Служебный проезд сохранён.",x,y,15*z,secondary,false);
    }
    if(g_msgT>0&&g_msg[0])TxtC(Ell(g_msg,W-60*z,16*z).c_str(),W*.5f,H-m-12*z,16*z,C(255,196,115),false);
}
#include "city_services_ui.inl"

static void DrawMayorPanel() {
    if(g_servicesPanel){DrawCityServicesPanel();return;}
    if(g_roadworksPanel){DrawRoadworksPanel();return;}
    const int W=GetScreenWidth(),H=GetScreenHeight();
    const float z=Cl(std::min(W/1280.f,H/720.f),.60f,1.25f);
    const float margin=20.f*z, px=margin, py=margin, pw=W-2*margin, ph=H-2*margin;
    const Color light=C(227,240,247), secondary=C(143,171,189), card=C(29,48,66,249), gold=C(255,201,101);
    DrawRectangle(0,0,W,H,C(7,15,27,249));
    DrawRectangleRounded({px,py,pw,ph},.045f,8,C(16,29,44));
    Txt("ЛИПЕЦК / АДМИНИСТРАЦИЯ",px+18*z,py+13*z,30*z,light,false);
    Txt("Мэрия  •  городская экономическая симуляция",px+20*z,py+51*z,15*z,secondary,false);
    const float roleW=212*z;
    if(Btn(px+pw-roleW-18*z,py+17*z,roleW,40*z,g_mayor?"Покинуть должность":"Стать мэром",18*z,g_mayor?C(75,92,109):C(33,147,127)))MayorToggleJob();
    if(Btn(px+pw-184*z-18*z,py+57*z,184*z,21*z,"Дорожные работы",15*z,C(45,101,110))) {g_roadworksPanel=true;g_roadworkSelected=-1;return;}
    if(Btn(px+pw-184*z-18*z-166*z-8*z,py+57*z,166*z,21*z,"ЖКХ и службы",15*z,C(45,101,110))) {g_servicesPanel=true;g_servicesNotice.clear();return;}
    float metricY=py+85*z, metricW=(pw-62*z)/3.f, metricH=72*z;
    auto metric=[&](int i,const char* label,const char* val,Color color){
        float x=px+18*z+i*(metricW+13*z);
        DrawRectangleRounded({x,metricY,metricW,metricH},.16f,5,card);
        Txt(label,x+12*z,metricY+8*z,16*z,secondary,false);
        Txt(Ell(val,metricW-24*z,28*z).c_str(),x+12*z,metricY+29*z,28*z,color,false);
    };
    char b[130];snprintf(b,sizeof(b),"%.0f ₽",g_cityGov.treasury);metric(0,"БЮДЖЕТ ГОРОДА",b,C(122,232,168));
    snprintf(b,sizeof(b),"%.0f%%",g_cityGov.approval);metric(1,"ОДОБРЕНИЕ ЖИТЕЛЕЙ",b,g_cityGov.approval<50?gold:NavColor());
    snprintf(b,sizeof(b),"%.0f л  |  %d ₽/л",g_cityGov.fuelTotal(),g_cityGov.unitPrice());metric(2,"ЗАПАС ТОПЛИВА",b,g_cityGov.supply==city::Supply::Shortage?C(255,126,104):light);
    const bool authorized=g_mayor&&pl.wanted==0;
    float contentY=metricY+metricH+14*z, contentBottom=py+ph-52*z;
    float leftW=pw*.52f-22*z, lx=px+18*z, rx=lx+leftW+14*z, rightW=px+pw-18*z-rx;
    DrawRectangleRounded({lx,contentY,leftW,contentBottom-contentY},.06f,6,card);
    DrawRectangleRounded({rx,contentY,rightW,contentBottom-contentY},.06f,6,card);
    Txt("РЕШЕНИЯ МЭРА",lx+15*z,contentY+10*z,20*z,light,false);
    Txt("АЗС И ГОРОДСКИЕ ПРОЕКТЫ",rx+14*z,contentY+10*z,20*z,light,false);
    float rowY=contentY+45*z, rowH=(contentBottom-rowY-10*z)/6.f;
    auto control=[&](const char* name,const char* subtitle,const char* value,int field,Color selected){
        float btnW=leftW*.43f;
        Txt(Ell(name,leftW-btnW-30*z,18*z).c_str(),lx+15*z,rowY+3*z,18*z,light,false);
        if(rowH>36*z)Txt(Ell(subtitle,leftW-btnW-30*z,12*z).c_str(),lx+15*z,rowY+22*z,12*z,secondary,false);
        if(Btn(lx+leftW-btnW-13*z,rowY+3*z,btnW,rowH-8*z,Ell(value,btnW-8*z,15*z).c_str(),15*z,authorized?selected:C(72,81,91))){
            if(authorized){
                switch(field){
                    case 0:g_cityGov.taxes=(g_cityGov.taxes+1)%3;break;
                    case 1:g_cityGov.services=(g_cityGov.services+1)%3;break;
                    case 2:g_cityGov.transit=(g_cityGov.transit+1)%3;break;
                    case 3:g_cityGov.upkeep=(g_cityGov.upkeep+1)%3;break;
                    case 4:g_cityGov.priceLevel=(g_cityGov.priceLevel+1)%3;break;
                    case 5:g_cityGov.setSupply((city::Supply)(((int)g_cityGov.supply+1)%3));break;
                    default:break;
                }
            }else Msg("Для изменения политики вступите в должность мэра",3.f);
        }
        rowY+=rowH;
    };
    const char* taxes[]={"Сниженные","Обычные","Высокие"};
    const char* prices[]={"Льготная","Рыночная","Повышенная"};
    Color controlColor=C(39,93,105);
    control("Местные налоги","Доход бюджета и рейтинг",taxes[g_cityGov.taxes],0,controlColor);
    control("Городские службы","Высокий бюджет: дополнительный экипаж",LEVELS[g_cityGov.services],1,controlColor);
    control("Общественный транспорт","Число маршруток на дорогах",LEVELS[g_cityGov.transit],2,controlColor);
    control("Благоустройство","Расход бюджета и одобрение",LEVELS[g_cityGov.upkeep],3,controlColor);
    control("Цена бензина","Стоимость для автомобилистов",prices[g_cityGov.priceLevel],4,controlColor);
    control("Поставки топлива","Обычные / ограничение / дефицит",SUPPLY_NAMES[(int)g_cityGov.supply],5,g_cityGov.supply==city::Supply::Shortage?C(174,77,52):controlColor);
    float srY=contentY+46*z, stationH=std::min(55*z,(contentBottom-srY-115*z)/3.f);
    for(int i=0;i<city::Municipal::stationCount;++i){
        Txt(Ell(STATION_NAMES[i],rightW-94*z,16*z).c_str(),rx+15*z,srY,16*z,light,false);
        snprintf(b,sizeof(b),"%.0f л",g_cityGov.fuel[i]);TxtR(b,rx+rightW-15*z,srY,16*z,FuelColor(i),false);
        float barW=rightW-30*z;
        DrawRectangleRounded({rx+15*z,srY+22*z,barW,8*z},1.f,4,C(65,84,102));
        float percent=Cl(g_cityGov.fuel[i]/city::Municipal::stationCapacity,0,1);
        if(percent>.001f)DrawRectangleRounded({rx+15*z,srY+22*z,barW*percent,8*z},1.f,4,FuelColor(i));
        srY+=stationH;
    }
    snprintf(b,sizeof(b),"Лимит %.0f л/заправка  •  период %d",g_cityGov.fillLimit(),g_cityGov.period);
    Txt(Ell(b,rightW-30*z,14*z).c_str(),rx+15*z,srY,14*z,g_cityGov.supply==city::Supply::Shortage?gold:secondary,false);
    srY+=23*z;
    float actionH=std::min(32*z,(contentBottom-srY-10*z)/3.f), actionW=rightW-28*z;
    auto actionBtn=[&](const char* label,int action){
        if(Btn(rx+14*z,srY,actionW,actionH-4*z,Ell(label,actionW-8*z,15*z).c_str(),15*z,authorized?C(48,103,112):C(72,81,91))){
            if(!authorized)Msg("Сначала вступите в должность мэра",3.f);
            else if(action==0){
                if(g_cityGov.restock())Msg("Закуплено топливо для города",3.f);
                else Msg("Недостаточно средств бюджета",3.f);
            }else if(action==1){
                if(g_cityGov.investUpkeep())Msg("Город обновил благоустройство",3.f);
                else Msg("Недостаточно средств бюджета",3.f);
            }else if(action==2){
                if(g_cityGov.treasury<5000)Msg("Недостаточно средств бюджета",3.f);
                else if(CreateEvent(0,MON,true)){g_cityGov.treasury-=5000;g_cityGov.approval=std::min(100.f,g_cityGov.approval+4.f);Msg("Администрация объявила городской праздник",3.f);}
            }
        }
        srY+=actionH;
    };
    actionBtn("Пополнить запасы АЗС · 6500 ₽",0);
    actionBtn("Благоустройство · 4000 ₽",1);
    actionBtn("Городской праздник · 5000 ₽",2);
    if(!authorized)Txt("Доступна роль мэра, когда нет розыска и активной смены.",px+18*z,contentBottom+13*z,15*z,gold,false);
    else if(g_cityGov.supply==city::Supply::Shortage)Txt("ДЕФИЦИТ  •  поставки ограничены, запас падает, жители недовольны",px+18*z,contentBottom+13*z,15*z,gold,false);
    else Txt("Политика применяется в реальном времени. L / Esc — вернуться в игру",px+18*z,contentBottom+13*z,15*z,secondary,false);
    if(Btn(px+pw-160*z-17*z,contentBottom+8*z,160*z,33*z,"Закрыть",16*z,C(45,76,98)))ToggleMayorPanel(false);
}
static void DrawSettings() {
    int W=GetScreenWidth(), H=GetScreenHeight();
    DrawFit(g_menuBlur,g_menuTex,.75f);
    float pw=std::min(690.f,W-36.f), px=(W-pw)*.5f, py=20.f;
    float rh=std::min(50.f,(H-145.f)/7.f), y=py+70.f;
    DrawRectangleRounded({px,py,pw,H-40.f},.08f,8,C(11,20,36,240));
    TxtC("НАСТРОЙКИ ИГРЫ",W*.5f,py+18,31,NavColor(),false);
    auto row=[&](const char* name,const char* value,auto change) {
        Txt(name,px+22,y+rh*.23f,std::min(21.f,rh*.58f),WHITE,false);
        if(Btn(px+pw*.5f, y+4, pw*.46f, rh-8, value, std::min(20.f,rh*.51f), C(39,70,89))) change();
        y+=rh;
    };
    row("Графика",QUALITY_NAMES[g_quality],[]{CycleQuality();});
    char fps[32]; snprintf(fps,sizeof(fps),"%d кадров/с",g_settings.fps);
    row("Ограничение FPS",fps,[]{g_settings.fps=g_settings.fps==30?60:g_settings.fps==60?120:30;SetTargetFPS(g_settings.fps);SaveSettings();});
    row("Режим экрана",IsWindowFullscreen()?"Полный экран":"Окно",[]{ToggleFS();});
    auto dims=city::windowDimensions(g_settings.windowPreset);
    char res[24];snprintf(res,sizeof(res),"%d x %d",dims.first,dims.second);
    row("Размер окна",res,[]{
        g_settings.windowPreset=(g_settings.windowPreset+1)%3;
        auto d=city::windowDimensions(g_settings.windowPreset);
        g_windowW=d.first;g_windowH=d.second;
        if(!IsWindowFullscreen())SetWindowSize(g_windowW,g_windowH);
        SaveSettings();
    });
    row("Счётчик FPS",g_settings.fpsCounter?"Включён":"Выключен",[]{g_settings.fpsCounter=!g_settings.fpsCounter;SaveSettings();});
    char mouse[24]; snprintf(mouse,sizeof(mouse),"%d%%",g_settings.mouseSensitivity);
    row("Чувствительность мыши",mouse,[]{g_settings.mouseSensitivity=g_settings.mouseSensitivity>=200?50:g_settings.mouseSensitivity+25;SaveSettings();});
    TxtC("Для слабого ПК: низкая графика, 30 FPS. Настройки сохраняются.",W*.5f,y+5,16,C(167,193,211),false);
    if (Btn(W*.5f-100,H-70,200,38,"Назад",20,C(38,99,111))||IsKeyPressed(KEY_ESCAPE)) g_scene=SC_MENU;
}
static void DrawControls() {
    int W = GetScreenWidth(), H = GetScreenHeight();
    DrawFit(g_menuBlur, g_menuTex, 0.55f);
    TxtC("УПРАВЛЕНИЕ", W * 0.5f, H * 0.12f, 52, C(255, 200, 30));
    const char* L[] = {"W A S D  —  ходьба  /  газ, тормоз, руль", "Мышь  —  камера,   Shift  —  бег / ускорение авто,   Пробел  —  прыжок / ручник", "ЛКМ  —  огонь / удар,   колесо мыши или 1-0  —  выбор оружия (12 видов)", "F — сесть/выйти,  M — GPS (ЛКМ метка, ПКМ убрать),  H — подсказки",
                       "P  —  телефон: звонки 101 / 102 / 103 / 112, SMS жителям, интернет, камера, видео, селфи, галерея", "B  —  дать взятку полицейскому рядом;   Контакты  —  «Капитан Петров» (откупиться / заказать преследование)",
                       "G  —  качество графики,   T  —  перемотать час,   E  —  проверка документов (на смене ДПС/ППС)", "Камеры «Безопасный город» и свидетели сообщают о ваших преступлениях в полицию.", "3 звезды — SMS «Жёлтый уровень», 6 звёзд — «Красный уровень»: в небе появляются БПЛА.",
                       "Скорая, пожарная и МЧС выезжают на происшествия, их можно вызвать с телефона.", "J — доставка, Y — погода, L — мэрия, U — АЗС", "F4/F5/F6 — радио, F9 — громкость радио", "F7/F8 — громкость, Esc — меню, F11 — окно / полный экран"};
    for (int i = 0; i < (int)(sizeof(L)/sizeof(L[0])); i++) TxtC(Ell(L[i],W-40.f,20).c_str(), W*.5f,H*.20f + i*std::min(38.f,H*.048f),20,WHITE);
    TxtC("Enter / Esc — назад", W * 0.5f, H - 70.f, 22, C(255, 200, 30));
}

static void DrawLoading(float prog, const char* label) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    DrawFit(g_loadBlur, g_loadTex, 0.f);
    float bw = std::min((float)W * 0.5f, 700.f), bx = (W - bw) * 0.5f, by = H - 90.f;
    DrawRectangle((int)bx - 4, (int)by - 4, (int)bw + 8, 34, C(0, 0, 0, 220));
    DrawRectangle((int)bx, (int)by, (int)(bw * Cl(prog, 0, 1)), 26, C(255, 200, 30));
    char b[96]; snprintf(b, sizeof(b), "%s  %d%%", label, (int)(prog * 100.f));
    TxtC(b, W * 0.5f, by - 40.f, 26, WHITE);
}

// ----------------------------------------------------------------------------
//  Ресурсы
// ----------------------------------------------------------------------------
static Texture2D MakeBlur(Image src) {
    Image c = ImageCopy(src); ImageResize(&c, 32, 32);
    Texture2D t = LoadTextureFromImage(c); UnloadImage(c); SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}
// All materials below are generated from deterministic noise at startup. No
// third-party image files or complex geometry need loading or streaming.
static Texture2D FinishTexture(Image image,bool repeat=true) {
    Texture2D texture=LoadTextureFromImage(image);
    UnloadImage(image);
    if(texture.id) {
        GenTextureMipmaps(&texture); SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(texture,repeat?TEXTURE_WRAP_REPEAT:TEXTURE_WRAP_CLAMP);
    }
    return texture;
}
static float MaterialNoise(int x,int y,int period,int seed) {
    // Smooth periodic noise, used at a few octaves to keep grass tiling unobtrusive.
    int n=256/period; float ux=x/(float)period, uy=y/(float)period;
    int ix=(int)ux,iy=(int)uy; float fx=ux-ix,fy=uy-iy;
    fx=fx*fx*(3-2*fx); fy=fy*fy*(3-2*fy);
    auto H=[&](int a,int b){return hash01(seed+(a%n)*173+(b%n)*317);};
    return Lp(Lp(H(ix,iy),H(ix+1,iy),fx),Lp(H(ix,iy+1),H(ix+1,iy+1),fx),fy);
}
static Image MakeGroundTexture(int kind) {
    Image im=GenImageColor(256,256,WHITE);
    for(int y=0;y<256;y++) for(int x=0;x<256;x++) {
        float grain=hash01(1977+x*181+y*797);
        float coarse=MaterialNoise(x,y,16,811), broad=MaterialNoise(x,y,64,717);
        int c1;
        if(kind==0) {
            // Asphalt: fine grey road aggregate and gentle patchiness.
            c1=(int)Cl(151+grain*67+coarse*25+broad*18,0.f,252.f);
            if(grain<.14f) c1-=30;
            if(grain>.965f) c1=std::min(c1+36,252);
            ImageDrawPixel(&im,x,y,C(c1,c1,c1+3));
        } else if(kind==1) {
            // Paving: four slabs, mortar seams and softly bevelled edges.
            int tx=x%128,ty=y%128;
            float slab=hash01((x/128)*331+(y/128)*739+758);
            c1=(int)(192+slab*26+grain*22-coarse*26+broad*10);
            if(tx<3||ty<3) c1=137;
            else if(tx<6||ty<6) c1-=29;
            else if(tx>123||ty>123) c1+=9;
            c1=(int)Cl((float)c1,6.f,255.f);
            ImageDrawPixel(&im,x,y,C(c1,c1-2,c1-5));
        } else {
            // Grass: color-neutral speckling and mottled, layered density.
            c1=(int)Cl(148+grain*38+coarse*35+broad*32,0.f,255.f);
            ImageDrawPixel(&im,x,y,C(c1-3,c1,c1-14));
        }
    }
    return im;
}
static Image MakeFacade(int kind) {
    Image im=GenImageColor(256,256,WHITE);
    // Material grain, subtle aging and large concrete/brick panel seams.
    for(int y=0;y<256;y++) for(int x=0;x<256;x++) {
        float q=hash01(4591+x*397+y*733), n=MaterialNoise(x,y,32,5721);
        float stain=MaterialNoise(x,y,64,9381);
        float fine=MaterialNoise(x,y,8,1051);
        int c=(int)(199+q*15+n*27+stain*15);
        // Vertical damp/weathering streaks, fine pitting, slightly darkened foot of each floor.
        float run=MaterialNoise(x,(y/5)*5,16,317);
        if(run<.24f)c-=(int)((.24f-run)*75.f);
        if(y%128>104)c-=(int)((y%128-104)*.7f);
        if(q<.02f)c-=22;
        if(kind==1) {
            int row=y/8, mortarX=(x+(row%2)*8)%16;
            if(y%8==0||mortarX==0) c=(int)(132+fine*45);
            else {
                float brick=hash01(571+(x+(row%2)*8)/16*391+row*733);
                c=(int)(138+brick*58+q*19+n*22);
                if(y%8==1)c+=18;
                if(y%8==7||mortarX==15)c-=17;
            }
        } else if(kind==2) {
            if(x%128<4||y%128<4) c=145;
            else c=(int)(215+q*17+n*13);
        } else {
            if(x%128<3||y%128<3) c-=38;
            else if(x%128<6||y%128<6) c+=8;
        }
        c=(int)Cl((float)c,5.f,255.f);
        ImageDrawPixel(&im,x,y,C(c,c,kind==1?std::max(0,c-5):c));
    }
    for(int fy=0;fy<2;fy++) for(int fx=0;fx<2;fx++) {
        int x=fx*128+(kind==2?10:29), y=fy*128+(kind==2?8:24);
        int w=kind==2?108:70, h=kind==2?103:82;
        // Deep recess, cream mullions and window sash.
        ImageDrawRectangle(&im,x-6,y-7,w+12,h+15,C(151,148,141));
        ImageDrawRectangle(&im,x-4,y-4,w+8,h+8,C(209,201,184));
        ImageDrawRectangle(&im,x,y,w,h,C(43,54,67));
        for(int yy=2;yy<h-2;yy++) for(int xx=2;xx<w-2;xx++) {
            float u=xx/(float)w,v=yy/(float)h;
            float light=Cl(.55f+.45f*(1.f-v)+.09f*sinf(u*8.f+v*3.f),0.f,1.f);
            float grime=hash01(x*71+y*53+xx*310+yy*631)*4.f;
            int r=(int)(23+35*light+grime),g=(int)(29+43*light+grime),b=(int)(35+50*light+grime);
            // Window material remains blue-rich for the existing night/glass shader.
            ImageDrawPixel(&im,x+xx,y+yy,C(r,g,b));
        }
        // Reflected sky strip and subtle pane divisions.
        ImageDrawRectangle(&im,x+3,y+3,w-6,9,C(81,100,118));
        ImageDrawRectangle(&im,x+w/2-2,y+2,4,h-4,C(174,170,155));
        ImageDrawRectangle(&im,x+2,y+h/3,w-4,3,C(174,170,155));
        if((fx+fy)%2 && kind!=2) {
            ImageDrawRectangle(&im,x+3,y+h-25,w/2-7,22,C(162,169,170));
            for(int i=0;i<4;i++)ImageDrawRectangle(&im,x+4+i*(w/2-8)/4,y+h-24,2,20,C(137,146,153));
        }
        ImageDrawRectangle(&im,x-7,y+h+4,w+14,4,C(198,190,173));
        ImageDrawRectangle(&im,x-7,y+h+8,w+14,3,C(159,157,150));
    }
    return im;
}
static Image MakeContactTexture() {
    Image im=GenImageColor(64,64,BLANK);
    for(int y=0;y<64;y++) for(int x=0;x<64;x++) {
        float dx=(x-31.5f)/31.5f,dy=(y-31.5f)/31.5f,r=dx*dx+dy*dy;
        float a=Cl(1-r,0.f,1.f); a=a*a;
        ImageDrawPixel(&im,x,y,C(0,0,0,(int)(255*a)));
    }
    return im;
}
static Image MakeCloudTexture() {
    Image im=GenImageColor(256,128,BLANK);
    for(int y=0;y<128;y++) for(int x=0;x<256;x++) {
        float u=(x-127.5f)/127.5f,v=(y-63.5f)/63.5f;
        float density=0;
        for(int i=0;i<7;i++) {
            float cx=-.64f+i*.21f,cy=(hash01(4391+i*33)-.5f)*.41f;
            float scale=.44f+hash01(2117+i*19)*.18f;
            float d=powf((u-cx)/scale,2.f)+powf((v-cy)/(scale*.86f),2.f);
            density=std::max(density,Cl(1.f-d,0.f,1.f));
        }
        float detail=MaterialNoise(x,y,16,4491)*.5f+MaterialNoise(x,y,8,5947)*.5f;
        float a=Cl(density*(1.15f+detail*.5f)-.15f,0.f,1.f);
        int tone=(int)(209+38*(1-y/128.f)+detail*8);
        ImageDrawPixel(&im,x,y,C(tone,tone,(int)Cl((float)tone+5,0.f,255.f),(int)(255*a*a)));
    }
    return im;
}
static void LoadFancyAssets() {
    if(g_facadeBrick.id)return;
    g_facadeBrick=FinishTexture(MakeFacade(1));
    g_facadeOffice=FinishTexture(MakeFacade(2));
    g_texAsphalt=FinishTexture(MakeGroundTexture(0));
    g_texPaving=FinishTexture(MakeGroundTexture(1));
    g_texGrass=FinishTexture(MakeGroundTexture(2));
    g_texContact=FinishTexture(MakeContactTexture(),false);
    g_texCloud=FinishTexture(MakeCloudTexture(),false);
}
static void LoadAssets() {
    Image im = LoadImage("assets/menu.png");
    if (im.data) { g_menuTex = LoadTextureFromImage(im); SetTextureFilter(g_menuTex, TEXTURE_FILTER_BILINEAR); g_menuBlur = MakeBlur(im); }
    UnloadImage(im);
    im = LoadImage("assets/loading.png");
    if (im.data) { g_loadTex = LoadTextureFromImage(im); SetTextureFilter(g_loadTex, TEXTURE_FILTER_BILINEAR); g_loadBlur = MakeBlur(im); }
    UnloadImage(im);
    g_mapTex = LoadTexture("assets/map.png");
    if (g_mapTex.id) SetTextureFilter(g_mapTex, TEXTURE_FILTER_BILINEAR);
    std::vector<int> cp;
    for (int i = 32; i < 127; i++) cp.push_back(i);
    for (int i = 0x410; i <= 0x44F; i++) cp.push_back(i);
    for (int v : {0x401, 0x451, 0xAB, 0xBB, 0xB0, 0xB7, 0x2014, 0x2022, 0x2026, 0x2116, 0x20BD, 0x2605, 0x2606, 0x2212}) cp.push_back(v);
    g_font = LoadFontEx("assets/font.ttf", 44, cp.data(), (int)cp.size());
    SetTextureFilter(g_font.texture, TEXTURE_FILTER_BILINEAR);
    g_facade=FinishTexture(MakeFacade(0));
    if(g_quality>0) {
        if(InitLighting()) {
            LoadFancyAssets();
            if(g_quality==2&&!InitShadows())g_quality=1;
        } else g_quality=0;
    }
    Image ic = LoadImage("assets/icon.png");
    if (ic.data) { ImageFormat(&ic, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8); SetWindowIcon(ic); }
    UnloadImage(ic);
}

// ----------------------------------------------------------------------------
//  main
// ----------------------------------------------------------------------------
// A compact in-car radio display, separate from the vehicle speedometer.
static void DrawRadioHud() {
    const float W=(float)GetScreenWidth(), H=(float)GetScreenHeight();
    const float bw=std::min(400.f,W*.46f), bh=76.f, x=(W-bw)*.5f, y=H-148.f;
    DrawRectangleRounded({x,y,bw,bh},.18f,8,C(15,24,39,230));
    const Color accent=C(110,220,172);
    const char* status="Радио выключено";
    std::string track;
    if(g_radio.enabled()) {
        if(!g_radio.count()) status="Добавьте MP3 в папку radio";
        else if(!g_radio.ready()) status="Аудиоустройство недоступно";
        else if(g_radio.failed()) status="Не удалось открыть MP3";
        else if(g_radio.loaded()) { status=""; track=g_radio.title(); }
        else status="Загрузка MP3...";
    }
    char info[110];
    if(g_radio.loaded() && g_radio.enabled())
        snprintf(info,sizeof(info),"РАДИО  %zu / %zu   •   %d%%",g_radio.number(),g_radio.count(),g_radio.volume());
    else snprintf(info,sizeof(info),"РАДИО   •   %d%%",g_radio.volume());
    Txt(info,x+12,y+7,15,accent,false);
    Txt(Ell(track.empty()?status:track,bw-24,18).c_str(),x+12,y+25,18,WHITE,false);
    DrawRectangleRounded({x+12,y+47,bw-24,3},1.f,4,C(55,69,87));
    if(g_radio.enabled() && g_radio.loaded() && g_radio.duration()>0)
        DrawRectangleRounded({x+12,y+47,(bw-24)*Cl(g_radio.position()/g_radio.duration(),0.f,1.f),3},1.f,4,accent);
    TxtC("F4  ВКЛ   F5  <   F6  >   F9  %",W*.5f,y+54,14,C(185,201,218),false);
}

// Sound uses game state only. It never advances gameplay or changes physics.
static void UpdateAudioFrame() {
    static int oldScene=-1;
    static bool oldPhone=false, oldMap=false;
    static int oldCar=-1;
    static int lastVolume=75;
    static float toastSeconds=0.f;
    toastSeconds=std::max(0.f,toastSeconds-GetFrameTime());
    if(g_settings.audioVolume>0) lastVolume=g_settings.audioVolume;
    if(IsKeyPressed(KEY_F8)||IsKeyPressed(KEY_F7)) {
        const int before=g_settings.audioVolume;
        if(IsKeyPressed(KEY_F8)) g_settings.audioVolume=before==0?lastVolume:0;
        else g_settings.audioVolume=before>=100?0:(before/25+1)*25;
        g_audio.setVolume(g_settings.audioVolume);
        SaveSettings();
        toastSeconds=2.4f;
    }
    city::audio::SoundState state;
    bool uiOpen=g_scene!=SC_PLAY || g_bigMap || g_phone || g_doc.open || g_mayorPanel;
    state.active=g_scene==SC_PLAY;
    state.rain=g_rainMix;
    state.inCar=pl.car>=0 && pl.car<(int)cars.size() && !cars[pl.car].dead;
    if(state.inCar) {
        state.speed=cars[pl.car].speed;state.engineRunning=cars[pl.car].fuel>0.f;
        state.throttle=!uiOpen && cars[pl.car].fuel>0.f && (IsKeyDown(KEY_W)||IsKeyDown(KEY_UP)||IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN)) ? 1.f:0.f;
    }
    state.movingOnGround=!uiOpen && !state.inCar && pl.y<.03f &&
        (IsKeyDown(KEY_W)||IsKeyDown(KEY_A)||IsKeyDown(KEY_S)||IsKeyDown(KEY_D));
    state.running=IsKeyDown(KEY_LEFT_SHIFT);
    if(state.active) {
        const Vector2 p=state.inCar?cars[pl.car].p:pl.p;
        for(size_t i=0;i<cars.size();++i) {
            const Car& c=cars[i];
            if((int)i==pl.car||c.dead||fabsf(c.speed)<.5f) continue;
            const float distance=Dist(p,c.p);
            state.nearbyTraffic+=Cl(1.f-distance/65.f,0.f,1.f)*.21f;
        }
        state.nearbyTraffic=Cl(state.nearbyTraffic,0.f,1.f);
    }
    if(oldScene>=0 && (oldScene!=(int)g_scene || oldPhone!=g_phone || oldMap!=g_bigMap || oldCar!=pl.car ||
       (uiOpen && (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)||IsKeyPressed(KEY_ENTER))))) g_audio.click();
    oldScene=(int)g_scene; oldPhone=g_phone; oldMap=g_bigMap; oldCar=pl.car;
    g_audio.update(state);
    // Function keys never consume driving, camera or phone text controls.
    // The local radio pauses on foot, in menus, or while using another UI.
    if(state.active && state.inCar && !uiOpen) {
        bool changed=false;
        if(IsKeyPressed(KEY_F4)) { g_radio.toggle(); changed=true; }
        else if(IsKeyPressed(KEY_F5)) { g_radio.step(-1); changed=true; }
        else if(IsKeyPressed(KEY_F6)) { g_radio.step(1); changed=true; }
        else if(IsKeyPressed(KEY_F9)) {
            g_radio.setVolume(g_radio.volume()>=100?0:(g_radio.volume()/20+1)*20);
            changed=true;
        }
        if(changed) {
            g_settings.radioVolume=g_radio.volume(); g_settings.radioEnabled=g_radio.enabled();
            SaveSettings();
        }
    }
    g_radio.update(state.active && state.inCar,!uiOpen,g_settings.audioVolume,GetFrameTime());
    if(state.active && state.inCar && !uiOpen && !g_help) DrawRadioHud();
    if(toastSeconds>0.f) {
        char label[96];
        if(g_audio.ready()) snprintf(label,sizeof(label),"Звук: %d%%  ·  F7 / F8",g_settings.audioVolume);
        else snprintf(label,sizeof(label),"Аудиоустройство недоступно");
        const int W=GetScreenWidth();
        float bw=std::min(350.f,W-30.f);
        DrawRectangleRounded({W-bw-15.f,12.f,bw,40.f},.20f,6,C(15,26,38,235));
        TxtC(label,W-bw*.5f-15.f,23.f,18,WHITE,false);
    }
}

static FILE* g_gpuLog=nullptr;
static void GpuTrace(int level,const char* format,va_list args) {
    if(!g_gpuLog)return;
    std::fprintf(g_gpuLog,"[%d] ",level);std::vfprintf(g_gpuLog,format,args);
    std::fputc('\n',g_gpuLog);std::fflush(g_gpuLog);
}
int main(int argc, char** argv) {
    bool smoke=false,screenshots=false,gpuTest=false,lowSpec=false;
    for(int i=1;i<argc;i++) {
        if(strcmp(argv[i],"--smoke-test")==0)smoke=true;
        else if(strcmp(argv[i],"--screenshots")==0)screenshots=true;
        else if(strcmp(argv[i],"--gpu-test")==0)gpuTest=true;
        else if(strcmp(argv[i],"--low-spec")==0)lowSpec=true;
    }
    if(gpuTest){smoke=true;lowSpec=true;}
    screenshots=smoke&&screenshots;
    if (argc>1 && strcmp(argv[1],"--self-test")==0) {
        BuildRoads(); BuildFuelStations(); BuildNavGraph();
        for(const auto& st:g_stations)if(!st.valid)return 8;
        if (nodes.size()<10 || edges.empty() || g_navGraph.size()!=nodes.size()) return 1;
        g_roadworks.reset(edges.size());
        int repair=-1;for(int i=0;i<(int)edges.size();++i)if(RoadworkEligible(i)){repair=i;break;}
        if(repair<0)return 21;
        const Edge& e=edges[repair];
        g_mayor=true;
        float old=g_cityGov.treasury;
        if(!ApplyRoadwork(repair,0)||g_cityGov.treasury>=old||!EdgeBlocked(repair))return 22;
        auto detour=city::shortestRoute(g_navGraph,e.a,e.b);
        if(detour.nodes.size()<3||!ApplyRoadwork(repair,1))return 23;
        float progress=g_roadworks.sites[repair].progress;g_roadworks.tick(repair,e.len,900.f);
        if(g_roadworks.sites[repair].progress!=progress||!ApplyRoadwork(repair,2))return 24;
        g_roadworks.tick(repair,e.len,900.f);
        if(!ApplyRoadwork(repair,3)||EdgeBlocked(repair))return 25;
        auto route=city::shortestRoute(g_navGraph,NearestNode(M2W(250,207)),NearestNode(M2W(470,368)));
        return route.nodes.empty() || route.length<=0 ? 2 : 0;
    }
    ChangeDirectory(GetApplicationDirectory());
    { std::ifstream in("lipetsk-settings.ini"); if(in) g_settings=city::readSettings(in); }
    if(lowSpec)city::lowSpec(g_settings);
#ifdef GTA_LEGACY_GL
    g_settings.quality=0;
#endif
    g_quality=g_settings.quality;
    if(gpuTest) {
        g_gpuLog=std::fopen("gta-gpu-diagnostics.txt","w");
        if(!g_gpuLog)return 31;
        SetTraceLogCallback(GpuTrace);
        SetTraceLogLevel(LOG_INFO);
        std::fprintf(g_gpuLog,"GTA Lipetsk GPU diagnostic; no settings or saves changed.\n");
    }
    auto dims=city::windowDimensions(g_settings.windowPreset);
    g_windowW=dims.first;g_windowH=dims.second;
    unsigned flags=FLAG_WINDOW_RESIZABLE;
    if (g_quality==2) flags|=FLAG_MSAA_4X_HINT;
    if (smoke) flags|=FLAG_WINDOW_HIDDEN;
    SetConfigFlags(flags);
    InitWindow(smoke&&!lowSpec?1280:g_windowW,smoke&&!lowSpec?720:g_windowH,"GTA Lipetsk");
    if (!IsWindowReady()) return 3;
    if(gpuTest) {
        std::fprintf(g_gpuLog,"Actual preset: quality=%d, viewport=%dx%d, requested fps=%d; rlGetVersion=%d\n",
                     g_quality,GetScreenWidth(),GetScreenHeight(),g_settings.fps,rlGetVersion());
        std::fflush(g_gpuLog);
    }
    SetWindowMinSize(640, 480);
    SetExitKey(KEY_NULL);
    SetTargetFPS(smoke&&(!lowSpec||gpuTest)?0:g_settings.fps);
    if (g_settings.fullscreen && !smoke) { int m = GetCurrentMonitor(); SetWindowSize(GetMonitorWidth(m), GetMonitorHeight(m)); ToggleFullscreen(); }
    rlSetClipPlanes(0.4, 2500.0);
    LoadAssets();
    if (!smoke) g_audio.init(g_settings.audioVolume);
    g_radio.init(city::radio::applicationDirectory(GetApplicationDirectory())/"radio",g_audio.ready(),g_settings.radioVolume,g_settings.radioEnabled);
    g_cam.fovy = 65.f; g_cam.projection = CAMERA_PERSPECTIVE; g_cam.up = Vector3{0, 1, 0};

    int stage = 0; float shown = 0.f, loadT = 0.f;
    static const char* stageNames[] = {"Читаем карту города", "Прокладываем дороги", "Строим кварталы", "Сажаем деревья", "Выпускаем машины на дороги", "Расселяем жителей", "Почти готово"};
    const int NSTAGES = 7;

    if (smoke) {
        if (!g_mapTex.id || !g_font.texture.id) { CloseWindow(); return 4; }
        BuildRoads(); BuildFuelStations(); BuildBuildings(); BuildTrees(); pl.p=SPAWN; BuildCams(); NewGame();
        g_scene=SC_PLAY; g_wsel=0; g_skipMouse=3; UpdateCamera(0);
        if(screenshots&&!lowSpec&&InitLighting()) {
            LoadFancyAssets();g_quality=InitShadows()?2:1;
        }
        if(gpuTest) {
            // Fixed street view, render path identical to game; CPU/GPU render
            // throughput sample (uncapped, no simulated movement, not an FPS guarantee).
            constexpr int warmup=12, sample=90;
            double begin=0;
            for(int frame=0;frame<warmup+sample;frame++) {
                if(frame==warmup)begin=GetTime();
                BeginDrawing();ClearBackground(BLACK);GfxFrame();DrawSky();
                rlDisableBackfaceCulling();BeginMode3D(g_cam);DrawWorld(false);EndMode3D();rlEnableBackfaceCulling();DrawHUD();
                if(frame==warmup&&screenshots){rlDrawRenderBatchActive();TakeScreenshot("gta-low-profile.png");}
                EndDrawing();
            }
            double elapsed=GetTime()-begin;
            if(elapsed>0)std::fprintf(g_gpuLog,"Static street render throughput: %.1f FPS; mean frame %.2f ms (%d sampled frames)\n",sample/elapsed,elapsed*1000/sample,sample);
            std::fprintf(g_gpuLog,"GPU diagnostic completed successfully.\n");std::fflush(g_gpuLog);
            CloseWindow();SetTraceLogCallback(nullptr);std::fclose(g_gpuLog);g_gpuLog=nullptr;return 0;
        }
        if (!SetWaypoint(NearestDestination(M2W(400,328)))) { CloseWindow(); return 5; }
        StartCourier(); if(!g_delivery){CloseWindow(); return 6;}
        // Render real frames through the same game renderer. Only the test can request screenshots.
        for(int frame=0; frame<8; ++frame) {
            if (frame==3) { g_weather=2; g_rainMix=.75f; g_weatherMix=.85f; }
            BeginDrawing(); ClearBackground(BLACK); GfxFrame(); DrawSky();
            rlDisableBackfaceCulling(); BeginMode3D(g_cam); if(g_shaderOn) BeginShaderMode(g_shader);
            DrawWorld(false); if(g_shaderOn) EndShaderMode(); EndMode3D(); rlEnableBackfaceCulling(); DrawWeather();
            DrawHUD(); if(frame==7) DrawBigMap();
            if(screenshots && (frame==2||frame==6||frame==7)) {
                rlDrawRenderBatchActive();
                TakeScreenshot(frame==2?"gta-city.png":frame==6?"gta-rain.png":"gta-gps.png");
            }
            EndDrawing();
        }
        const int expected=pl.money+g_deliveryReward;
        pl.p=nodes[g_navTarget].p; UpdateNavigation(0.5f);
        if (g_delivery || pl.money!=expected || g_deliveries!=1) { CloseWindow(); return 7; }
        // Repeatable governance and fuel scenarios, only in the CI smoke mode.
        MayorToggleJob();
        if(!g_mayor){CloseWindow();return 9;}
        g_cityGov.setSupply(city::Supply::Shortage);
        if(g_cityGov.fuelTotal()>54.01f){CloseWindow();return 10;}
        if(screenshots){
            BeginDrawing();ClearBackground(BLACK);DrawMayorPanel();rlDrawRenderBatchActive();TakeScreenshot("gta-mayor.png");EndDrawing();
        }
        int road=-1;for(int i=0;i<(int)edges.size();++i)if(RoadworkEligible(i)){road=i;break;}
        if(road<0||!ApplyRoadwork(road,0)){CloseWindow();return 26;}
        if(!ApplyRoadwork(road,1)||!RoadRepairBlocked(road)||!ApplyRoadwork(road,2)){CloseWindow();return 27;}
        g_roadworkSelected=road;
        if(screenshots){
            g_roadworksPanel=true;
            BeginDrawing();ClearBackground(BLACK);DrawMayorPanel();rlDrawRenderBatchActive();TakeScreenshot("gta-roadworks.png");EndDrawing();
            const auto& e=edges[road];pl.p=nodes[e.a].p+e.d*7.f+RightOf(e.d)*(e.hw+2.f);pl.yaw=atan2f(e.d.x,e.d.y);
            g_camYaw=pl.yaw;g_camPitch=.23f;g_skipMouse=3;UpdateCamera(0);
            g_weather=0;g_rainMix=0;g_weatherMix=0;
            BeginDrawing();ClearBackground(BLACK);GfxFrame();DrawSky();rlDisableBackfaceCulling();BeginMode3D(g_cam);
            if(g_shaderOn)BeginShaderMode(g_shader);
            DrawWorld(false);
            if(g_shaderOn)EndShaderMode();
            EndMode3D();rlEnableBackfaceCulling();DrawHUD();rlDrawRenderBatchActive();TakeScreenshot("gta-roadworks-street.png");EndDrawing();
            g_roadworksPanel=false;
        }
        g_roadworks.tick(road,edges[road].len,900.f);
        if(!ApplyRoadwork(road,3)||RoadRepairBlocked(road)){CloseWindow();return 28;}
        // Repeatable municipal-services scenarios in the existing game engine.
        const auto serviceGov=g_cityGov;
        const auto serviceState=g_cityServices;
        const auto serviceCars=cars;
        const auto servicePeds=peds;
        const auto serviceBuildings=blds;
        const auto serviceOfficers=g_off;
        const auto serviceEdges=g_edgeCnt;
        const auto serviceEvents=g_evts;
        if(!g_cityServices.incident(0)||!g_cityServices.incident(2)){CloseWindow();return 31;}
        g_cityServices.setTeamFunding(1,2);
        g_cityServices.setTeamFunding(2,2);
        for(int type=6;type<=8;++type) {
            if(!Dispatch(type,MON,0,-1)||g_cityServices.teams[type-6].calls!=1){CloseWindow();return 32;}
        }
        g_cityServices.pressure=72.f;g_cityServices.openProtest();
        if(!g_cityServices.protestActive||g_cityServices.outages()!=2){CloseWindow();return 33;}
        SyncMunicipalRally(true);
        if(g_municipalRally<0||g_evts.empty()||g_evts.back().type!=1){CloseWindow();return 35;}
        ActivateEvent(g_evts.back());
        if(!g_evts.back().active){CloseWindow();return 36;}
        if(screenshots){
            g_servicesPanel=true;
            BeginDrawing();ClearBackground(BLACK);DrawMayorPanel();rlDrawRenderBatchActive();TakeScreenshot("gta-services.png");EndDrawing();
        }
        const float approvalBefore=g_cityGov.approval;
        if(!g_cityServices.choose(city::CivicDecision::EndEvent,g_cityGov)||g_cityServices.protestActive||g_cityGov.approval>=approvalBefore||g_cityServices.civicClaims<=0){CloseWindow();return 34;}
        ConcludeMunicipalRally();UpdateEvents(3.5f);SyncMunicipalRally(true);
        if(g_municipalRally>=0||!g_evts.empty()){CloseWindow();return 37;}
        g_servicesNotice="Акция завершена административно; жалобы и недовольство выросли.";
        if(screenshots){BeginDrawing();ClearBackground(BLACK);DrawMayorPanel();rlDrawRenderBatchActive();TakeScreenshot("gta-civic-outcome.png");EndDrawing();}
        g_servicesPanel=false;g_servicesNotice.clear();g_cityGov=serviceGov;g_cityServices=serviceState;cars=serviceCars;peds=servicePeds;blds=serviceBuildings;g_off=serviceOfficers;g_edgeCnt=serviceEdges;g_evts=serviceEvents;g_municipalRally=-1;g_municipalRallyGeneration=0;
        pl.car=0;Car& testCar=cars[0];testCar.mode=M_PLAYER;testCar.type=2;
        testCar.p=g_stations[0].p+RightOf(Fwd(g_stations[0].yaw))*12.f;Vector2 toward=Norm(g_stations[0].p-testCar.p);testCar.yaw=atan2f(toward.x,toward.y);testCar.speed=0;
        testCar.fuel=8.f;testCar.lastRefuel=-1000.f;pl.money=5000;g_camYaw=testCar.yaw;g_camPitch=.50f;g_skipMouse=3;
        float oldStock=g_cityGov.fuel[0];
        if(!RefuelPlayer(false)||testCar.fuel!=13.f||g_cityGov.fuel[0]>=oldStock||pl.money>=5000){CloseWindow();return 11;}
        UpdateCamera(0);
        g_weather=0;g_rainMix=0;g_weatherMix=0;g_msgT=0;
        if(screenshots){
            for(int i=0;i<2;++i){
                BeginDrawing();ClearBackground(BLACK);GfxFrame();DrawSky();rlDisableBackfaceCulling();BeginMode3D(g_cam);
                if(g_shaderOn)BeginShaderMode(g_shader);
                DrawWorld(false);
                if(g_shaderOn)EndShaderMode();
                EndMode3D();rlEnableBackfaceCulling();
                DrawLabels();FuelLabels();DrawHUD();
                if(i==1){
                    rlDrawRenderBatchActive();TakeScreenshot("gta-station.png");
                    DrawRadioHud();rlDrawRenderBatchActive();TakeScreenshot("gta-radio.png");
                }
                EndDrawing();
            }
            // Real game renderer, an additional street-level capture (no UI or
            // pre-rendered backdrop). Choose a dense existing block, not a new map.
            pl.car=-1; testCar.mode=M_PARK; g_clockOff=55.f;
            float best=-1.f; Vector2 bestP=SPAWN, bestD=Fwd(.6f);
            for(const Edge& edge:edges) {
                if(edge.cls>2||edge.len<65.f)continue;
                for(float u:{.24f,.46f,.68f}) for(int side:{-1,1}) {
                    Vector2 rd=nodes[edge.a].p+edge.d*(edge.len*u);
                    Vector2 q=rd+RightOf(edge.d)*((edge.hw+2.25f)*side);
                    Vector2 look=Norm(edge.d*.85f-RightOf(edge.d)*(.53f*side));
                    if(PointInAnyBuilding(q,2.f)||PointInAnyBuilding(q-look*4.f,1.f)||StationReserve(q,8.f))continue;
                    float score=0.f;
                    for(const Building& b:blds) {
                        if(b.kind>=98)continue;
                        Vector2 d=b.c-q; float l=Len(d);
                        if(l<92.f && Dot(d,look)>l*.48f)score+=(92.f-l)*(.8f+(b.kind==2?.4f:0.f));
                    }
                    if(score>best) {best=score;bestP=q;bestD=look;}
                }
            }
            pl.p=bestP;pl.y=0.f;pl.yaw=atan2f(bestD.x,bestD.y);g_camYaw=pl.yaw;
            g_camPitch=.115f;g_skipMouse=3;UpdateCamera(0);
            for(int i=0;i<2;++i) {
                BeginDrawing();ClearBackground(BLACK);GfxFrame();DrawSky();rlDisableBackfaceCulling();BeginMode3D(g_cam);
                if(g_shaderOn)BeginShaderMode(g_shader);
                DrawWorld(false);
                if(g_shaderOn)EndShaderMode();
                EndMode3D();rlEnableBackfaceCulling();
                if(i==1){rlDrawRenderBatchActive();TakeScreenshot("gta-cinematic.png");}
                EndDrawing();
            }
        }
        CloseWindow(); return 0;
    }
    while (!WindowShouldClose() && !g_quit) {
        float dt = Cl(GetFrameTime(), 0.f, 0.05f);
        if (IsKeyPressed(KEY_F11)) ToggleFS();
        BeginDrawing();
        ClearBackground(C(10, 10, 14));
        switch (g_scene) {
        case SC_LOADING: {
            loadT += dt;
            if (stage == 1) {BuildRoads(); BuildFuelStations();}
            else if (stage == 2) BuildBuildings();
            else if (stage == 3) BuildTrees();
            else if (stage == 4) { pl.p = SPAWN; BuildCams(); BuildTraffic(); }
            else if (stage == 5) { BuildPeds(); BuildPickups(); }
            else if (stage == 6) { NewGame(); g_inGame = false; }
            if (stage < NSTAGES) stage++;
            float target = (float)stage / (float)NSTAGES;
            shown += (target - shown) * Cl(5.f * dt + 0.02f, 0.f, 1.f);
            if (stage >= NSTAGES && loadT > 2.4f) shown = std::max(shown, 1.f);
            DrawLoading(shown, stageNames[std::min(stage, NSTAGES - 1)]);
            if (stage >= NSTAGES && shown > 0.995f && loadT > 2.4f) { g_scene = SC_MENU; EnableCursor(); }
        } break;
        case SC_MENU: {
            int a = UpdateMenu();
            if (IsKeyPressed(KEY_ESCAPE) && g_inGame) a = A_PLAY;
            if (a == A_PLAY || a == A_NEW) {
                if (a == A_NEW) NewGame();
                g_inGame = true; g_scene = SC_PLAY; DisableCursor(); g_skipMouse = 3; UpdateCamera(dt);
            } else if (a == A_CTRL) g_scene = SC_CONTROLS;
            else if (a == A_SETTINGS) g_scene = SC_SETTINGS;
            else if (a == A_QUIT) g_quit = true;
        } break;
        case SC_SETTINGS:
            DrawSettings();
            break;
        case SC_CONTROLS:
            DrawControls();
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) g_scene = SC_MENU;
            break;
        case SC_PLAY:
        case SC_WASTED:
        case SC_BUSTED: {
            if (g_scene == SC_PLAY) {
                bool handledMayor=g_mayorPanel;
                if(g_mayorPanel){
                    if(IsKeyPressed(KEY_L)||IsKeyPressed(KEY_ESCAPE))ToggleMayorPanel(false);
                    else UpdateMunicipal(dt,false);
                } else if(!g_phone&&!g_bigMap&&!g_doc.open&&!g_pick&&IsKeyPressed(KEY_L)){
                    ToggleMayorPanel(true);handledMayor=true;
                }
                bool handledMap = g_bigMap || handledMayor;
                if (!handledMayor && g_bigMap) {
                    if (IsKeyPressed(KEY_M) || IsKeyPressed(KEY_ESCAPE)) ToggleMap(false);
                } else if (!handledMayor && !g_phone && !g_pick && !g_doc.open && IsKeyPressed(KEY_M)) {
                    ToggleMap(true); handledMap = true;
                }
                if (!handledMap && IsKeyPressed(KEY_P) && !PhoneTyping()) TogglePhone();
                if (!handledMap && IsKeyPressed(KEY_ESCAPE)) {
                    if (g_pick) { g_pick = 0; Msg("Отменено", 1.5f); }
                    else if (g_phone) PhoneBack();
                    else { g_scene = SC_MENU; EnableCursor(); }
                }
                if (g_scene == SC_PLAY && !handledMap && !g_bigMap) {
                    if (g_phone && g_app != PH_CAM) { g_msgT = std::max(0.f, g_msgT - dt); g_notifT = std::max(0.f, g_notifT - dt); UpdatePhoneLogic(dt); }   // мир на паузе, пока открыт телефон
                    else UpdatePlay(dt);
                }
            } else {
                if (g_phone) ClosePhone();
                g_sceneT += dt; UpdateCamera(dt);
                if (g_sceneT > 3.5f) { RespawnPlayer(g_scene == SC_WASTED); g_scene = SC_PLAY; Msg(g_scene == SC_PLAY ? "Вы снова на ногах" : "", 3.f); }
            }
            // сцена
            GfxFrame();                   // время суток, uniforms, карта теней
            DrawSky();
            rlDisableBackfaceCulling();   // грани рисуются с обеих сторон (кубы без нормалей)
            BeginMode3D(g_cam);
            if (g_shaderOn) BeginShaderMode(g_shader);
            DrawWorld(false);
            if (g_shaderOn) EndShaderMode();
            DrawFx();
            EndMode3D();                  // батч отправляется на GPU здесь
            rlEnableBackfaceCulling();
            DrawWeather();
            CaptureFrames();              // фото/видео с телефона — до HUD
            if (g_phone && g_app == PH_CAM) { DrawCameraHud(); if (g_msgT > 0 && g_msg[0]) TxtC(g_msg, GetScreenWidth() * 0.5f, GetScreenHeight() * 0.12f, 28, WHITE); }
            else { DrawLabels(); FuelLabels(); DrawHUD(); if (g_phone) DrawPhone(); if(g_mayorPanel)DrawMayorPanel(); }
            if (g_scene == SC_WASTED) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), C(0, 0, 0, (int)Cl(g_sceneT * 120.f, 0.f, 150.f))); TxtC("ВЫ ПОГИБЛИ", GetScreenWidth() * 0.5f, GetScreenHeight() * 0.42f, 90, C(210, 40, 40)); }
            if (g_scene == SC_BUSTED) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), C(0, 0, 0, (int)Cl(g_sceneT * 120.f, 0.f, 150.f))); TxtC("ЗАДЕРЖАН", GetScreenWidth() * 0.5f, GetScreenHeight() * 0.42f, 90, C(90, 130, 255)); }
        } break;
        }
        UpdateAudioFrame();
        EndDrawing();
    }
    if (g_rec) StopRec();
    g_radio.shutdown(); // unload music before closing its shared audio device
    g_audio.shutdown();
    CloseWindow();
    return 0;
}
