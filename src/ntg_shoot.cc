// nettoge.com development / screenshot build ("shoot build").
// MODIFIED FILE NOTICE: this file is an addition to fallout2-ce (Sustainable
// Use License 1.0, see LICENSE.md). It is not part of the original sources.

#include "ntg_shoot.h"

#ifdef NTG_SHOOT

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "color.h"
#include "combat.h"
#include "critter.h"
#include "display_monitor.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "geometry.h"
#include "input.h"
#include "interface.h"
#include "inventory.h"
#include "item.h"
#include "kb.h"
#include "light.h"
#include "map.h"
#include "mouse.h"
#include "movie_lib.h"
#include "obj_types.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "proto.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "text_object.h"
#include "tile.h"
#include "window_manager.h"
#include "worldmap.h"

namespace fallout {

int ntgArmEncounter(int table, int entry);

// Defined in input.cc (shoot build only).
void shoot_dump_screen(ScreenshotHandler* func);

// Defined in loadsave.cc and game_dialog.cc (shoot build only).
extern int shoot_ls_slot;
extern char shoot_ls_desc[30];
const char* shoot_dialog_reply();
int shoot_dialog_option_count();
const char* shoot_dialog_option(int index);

static std::vector<std::string> g_queue;
static size_t g_pos = 0;
static std::string g_id;
static std::string g_out;
static unsigned int g_wait_until = 0;
static unsigned int g_next_poll = 0;
static int g_buttons = 0;
static bool g_busy = false;
static std::string g_shot_path;
static bool g_in_tick = false;

// Pending "press then release" of a click.
static int g_release_at = 0;

// After an action of the player (walk, use, talk): wait until the player
// stands still, at most until g_idle_until.
static bool g_wait_idle = false;
static unsigned int g_idle_until = 0;

// Lines of the message window since the last "msg".
static std::vector<std::string> g_msgs;

// "hud off" / "cursor off": no hex cursor and no mouse arrow in the shots.
// The game turns them on again by itself, so "shot" turns them off each time.
static bool g_clean = false;

void shoot_on_print(const char* str)
{
    if (g_msgs.size() >= 300) {
        g_msgs.erase(g_msgs.begin());
    }
    g_msgs.push_back(str != NULL ? str : "");
}

static const char* dir()
{
    const char* d = getenv("FO_SHOOT_DIR");
    return d != NULL ? d : "shoot";
}

static std::string path_of(const char* name)
{
    return std::string(dir()) + "/" + name;
}

static void out(const char* fmt, ...)
{
    char buf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    g_out += buf;
    g_out += "\n";
}

static bool load_commands()
{
    std::string p = path_of("cmd.txt");
    FILE* f = fopen(p.c_str(), "rb");
    if (f == NULL) {
        return false;
    }

    std::string all;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        all.append(buf, n);
    }
    fclose(f);
    remove(p.c_str());

    g_queue.clear();
    g_pos = 0;
    g_id = "0";
    g_out.clear();

    size_t start = 0;
    while (start <= all.size()) {
        size_t end = all.find('\n', start);
        if (end == std::string::npos) {
            end = all.size();
        }
        std::string line = all.substr(start, end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.compare(0, 3, "id ") == 0) {
            g_id = line.substr(3);
        } else if (!line.empty() && line[0] != '#') {
            g_queue.push_back(line);
        }
        start = end + 1;
    }
    return true;
}

static void finish()
{
    std::string tmp = path_of("done.tmp");
    FILE* f = fopen(tmp.c_str(), "wb");
    if (f != NULL) {
        fprintf(f, "id %s\n%s", g_id.c_str(), g_out.c_str());
        fclose(f);
        std::string dst = path_of("done.txt");
        remove(dst.c_str());
        rename(tmp.c_str(), dst.c_str());
    }
    g_busy = false;
}

static int write_bmp(int width, int height, unsigned char* data, unsigned char* palette)
{
    FILE* f = fopen(g_shot_path.c_str(), "wb");
    if (f == NULL) {
        return -1;
    }

    int row = (width + 3) & ~3;
    unsigned int offset = 14 + 40 + 1024;
    unsigned int size = offset + row * height;

    unsigned char head[54];
    memset(head, 0, sizeof(head));
    head[0] = 'B';
    head[1] = 'M';
    memcpy(head + 2, &size, 4);
    memcpy(head + 10, &offset, 4);
    unsigned int v = 40;
    memcpy(head + 14, &v, 4);
    memcpy(head + 18, &width, 4);
    memcpy(head + 22, &height, 4);
    unsigned short s = 1;
    memcpy(head + 26, &s, 2);
    s = 8;
    memcpy(head + 28, &s, 2);
    fwrite(head, 1, sizeof(head), f);

    // The system palette is 6 bits per channel.
    for (int i = 0; i < 256; i++) {
        unsigned char bgra[4];
        bgra[2] = palette[i * 3] << 2;
        bgra[1] = palette[i * 3 + 1] << 2;
        bgra[0] = palette[i * 3 + 2] << 2;
        bgra[3] = 0;
        fwrite(bgra, 1, 4, f);
    }

    unsigned char pad[4] = { 0, 0, 0, 0 };
    for (int y = height - 1; y >= 0; y--) {
        fwrite(data + y * width, 1, width, f);
        fwrite(pad, 1, row - width, f);
    }

    fclose(f);
    return 0;
}

static void shot_surface()
{
    SDL_Surface* sf = gSdlSurface;
    if (sf == NULL || sf->format->palette == NULL) {
        return;
    }
    int w = sf->w;
    int h = sf->h;
    std::vector<unsigned char> px(w * h);
    for (int y = 0; y < h; y++) {
        memcpy(&px[y * w], (unsigned char*)sf->pixels + sf->pitch * y, w);
    }
    unsigned char pal[768];
    SDL_Color* c = sf->format->palette->colors;
    for (int i = 0; i < 256; i++) {
        pal[i * 3] = c[i].r >> 2;
        pal[i * 3 + 1] = c[i].g >> 2;
        pal[i * 3 + 2] = c[i].b >> 2;
    }
    write_bmp(w, h, px.data(), pal);
}

enum {
    MASK_ITEM = 1 << OBJ_TYPE_ITEM,
    MASK_CRITTER = 1 << OBJ_TYPE_CRITTER,
    MASK_SCENERY = 1 << OBJ_TYPE_SCENERY,
    MASK_WALL = 1 << OBJ_TYPE_WALL,
    MASK_MISC = 1 << OBJ_TYPE_MISC,
    MASK_THINGS = MASK_ITEM | MASK_CRITTER | MASK_SCENERY | MASK_MISC,
};

static const int CENTER_FLAGS = TILE_SET_CENTER_REFRESH_WINDOW | TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS;

static bool is_number(const char* s)
{
    if (*s == '-') {
        s++;
    }
    if (*s == '\0') {
        return false;
    }
    for (; *s != '\0'; s++) {
        if (!isdigit((unsigned char)*s)) {
            return false;
        }
    }
    return true;
}

// Case-insensitive (ASCII) "needle is in haystack".
static bool contains_nocase(const char* hay, const char* needle)
{
    size_t n = strlen(needle);
    for (; *hay != '\0'; hay++) {
        if (SDL_strncasecmp(hay, needle, n) == 0) {
            return true;
        }
    }
    return false;
}

static int type_of(Object* obj)
{
    return static_cast<int>(FrmId(obj).objectType());
}

static const char* type_name(int type)
{
    switch (type) {
    case OBJ_TYPE_ITEM:
        return "item";
    case OBJ_TYPE_CRITTER:
        return "critter";
    case OBJ_TYPE_SCENERY:
        return "scenery";
    case OBJ_TYPE_WALL:
        return "wall";
    case OBJ_TYPE_TILE:
        return "tile";
    case OBJ_TYPE_MISC:
        return "misc";
    }
    return "?";
}

// An object on this elevation.
//   "123"        an object on tile 123 (a critter first)
//   "pid:0x..."  by prototype id
//   name         the same name (the nearest), else a part of the name
// find_obj skips dead critters while this is set (slay, fight)
static bool g_find_alive = false;

static Object* find_obj(const char* arg, int mask)
{
    if (*arg == '\0' || gDude == NULL) {
        return NULL;
    }
    int pid = -1;
    int tile = -1;
    if (strncmp(arg, "pid:", 4) == 0) {
        pid = (int)strtol(arg + 4, NULL, 0);
    } else if (is_number(arg)) {
        tile = atoi(arg);
    }

    Object* best = NULL;
    int bestRank = 9;
    int bestDist = 0;
    for (Object* obj = objectFindFirstAtElevation(gElevation); obj != NULL; obj = objectFindNextAtElevation()) {
        int type = type_of(obj);
        if (type < 0 || ((1 << type) & mask) == 0 || obj == gDude) {
            continue;
        }
        if (g_find_alive && type == OBJ_TYPE_CRITTER && critterIsDead(obj)) {
            continue;
        }
        int rank;
        if (pid != -1) {
            if (obj->pid != pid) {
                continue;
            }
            rank = 0;
        } else if (tile != -1) {
            if (obj->tile != tile) {
                continue;
            }
            rank = type == OBJ_TYPE_CRITTER ? 0 : 1;
        } else {
            char* n = objectGetName(obj);
            if (n == NULL) {
                continue;
            }
            if (SDL_strcasecmp(n, arg) == 0) {
                rank = 0;
            } else if (contains_nocase(n, arg)) {
                rank = 1;
            } else {
                continue;
            }
        }
        int d = objectGetDistanceBetween(gDude, obj);
        if (best == NULL || rank < bestRank || (rank == bestRank && d < bestDist)) {
            best = obj;
            bestRank = rank;
            bestDist = d;
        }
    }
    return best;
}

static const char* name_of(Object* obj)
{
    char* nm = objectGetName(obj);
    return nm != NULL ? nm : "?";
}

// The script's file name without ".int", or an empty string.
static std::string script_name_at(int index)
{
    char name[16];
    if (scriptsGetFileName(index & 0xFFFFFF, name, sizeof(name)) == -1) {
        return "";
    }
    char* dot = strchr(name, '.');
    if (dot != NULL) {
        *dot = '\0';
    }
    return name;
}

static std::string script_of(Object* obj)
{
    Script* script;
    if (obj->sid == -1 || scriptGetScript(obj->sid, &script) == -1) {
        return "";
    }
    return "\tscript " + script_name_at(script->index);
}

static void describe(Object* obj)
{
    int x;
    int y;
    tileToScreenXY(obj->tile, &x, &y);
    int type = type_of(obj);
    std::string more = script_of(obj);
    if (type == OBJ_TYPE_CRITTER && critterIsDead(obj)) {
        more += "\tdead";
    }
    if ((type == OBJ_TYPE_ITEM || type == OBJ_TYPE_SCENERY) && objectIsLocked(obj)) {
        more += "\tlocked";
    }
    if (obj == gDude) {
        more += "\t(player)";
    } else if (type == OBJ_TYPE_ITEM || type == OBJ_TYPE_CRITTER) {
        Inventory* inventory = &(obj->data.inventory);
        for (int i = 0; i < inventory->length; i++) {
            InventoryItem* it = &(inventory->items[i]);
            more += i == 0 ? "\thas " : ", ";
            more += name_of(it->item);
            if (it->quantity > 1) {
                more += " x" + std::to_string(it->quantity);
            }
        }
    }
    out("%s\tpid 0x%08X\t%s\ttile %d\tscreen %d %d\tdist %d%s",
        name_of(obj),
        obj->pid,
        type_name(type),
        obj->tile,
        x + 16,
        y + 8,
        objectGetDistanceBetween(gDude, obj),
        more.c_str());
}

// A free tile next to the object, the nearest first.
static int free_tile_near(Object* target)
{
    for (int dist = 1; dist <= 4; dist++) {
        int bestTile = -1;
        int bestDist = 0;
        for (int rot = 0; rot < 6; rot++) {
            int t = tileGetTileInDirection(target->tile, static_cast<Rotation>(rot), dist);
            if (t < 0 || _obj_blocking_at(gDude, t, gElevation) != NULL) {
                continue;
            }
            int d = tileDistanceBetween(gDude->tile, t);
            if (bestTile == -1 || d < bestDist) {
                bestTile = t;
                bestDist = d;
            }
        }
        if (bestTile != -1) {
            return bestTile;
        }
    }
    return -1;
}

static void place_dude(int tile)
{
    Rect rect;
    reg_anim_clear(gDude);
    objectSetLocation(gDude, tile, gElevation, &rect);
    // The companions come along.
    _partyMemberSyncPosition();
    tileSetCenter(tile, CENTER_FLAGS);
}

static void turn_to(Object* obj, int rotation)
{
    Rect rect;
    objectSetRotation(obj, static_cast<Rotation>(rotation), &rect);
    tileWindowRefreshRect(&rect, gElevation);
}

static void face_to(Object* target)
{
    turn_to(gDude, static_cast<int>(tileGetRotationTo(gDude->tile, target->tile)));
}

static Object* new_item(int pid, int quantity)
{
    Object* item = NULL;
    if (objectCreateWithProtoId(&item, ProtoId(pid)) == -1 || item == NULL) {
        return NULL;
    }
    if (itemAdd(gDude, item, quantity) != 0) {
        return NULL;
    }
    Rect rect;
    _obj_disconnect(item, &rect);
    return item;
}

static void update_items()
{
    interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
}

static Object* carried(int pid)
{
    Inventory* inv = &(gDude->data.inventory);
    for (int i = 0; i < inv->length; i++) {
        if (inv->items[i].item->pid == pid) {
            return inv->items[i].item;
        }
    }
    return NULL;
}

static void print_stats()
{
    out("name %s\tlevel %d\txp %d\tkarma %d\treputation %d\thp %d/%d\tac %d\tap %d",
        critterGetName(gDude),
        pcGetStat(PC_STAT_LEVEL),
        pcGetStat(PC_STAT_EXPERIENCE),
        pcGetStat(PC_STAT_KARMA),
        pcGetStat(PC_STAT_REPUTATION),
        critterGetHitPoints(gDude),
        critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS),
        critterGetStat(gDude, STAT_ARMOR_CLASS),
        critterGetStat(gDude, STAT_MAXIMUM_ACTION_POINTS));
    std::string s = "special";
    for (int i = 0; i < 7; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), " %d", critterGetStat(gDude, static_cast<Stat>(i)));
        s += buf;
    }
    out("%s", s.c_str());
    s = "skills";
    for (int i = 0; i < SKILL_COUNT; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "\t%d %d", i, skillGetValue(gDude, static_cast<Skill>(i)));
        s += buf;
    }
    out("%s", s.c_str());
    s = "perks";
    for (int i = 0; i < PERK_COUNT; i++) {
        int lv = perkGetRank(gDude, static_cast<Perk>(i));
        if (lv > 0) {
            char buf[160];
            snprintf(buf, sizeof(buf), "\t%d %s x%d", i, perkGetName(static_cast<Perk>(i)), lv);
            s += buf;
        }
    }
    out("%s", s.c_str());
}

static void print_inventory(Object* owner)
{
    Inventory* inv = &(owner->data.inventory);
    for (int i = 0; i < inv->length; i++) {
        Object* item = inv->items[i].item;
        const char* where = "";
        if ((item->flags & OBJECT_WORN) != 0) {
            where = "\tworn";
        } else if ((item->flags & OBJECT_IN_RIGHT_HAND) != 0) {
            where = "\tright hand";
        } else if ((item->flags & OBJECT_IN_LEFT_HAND) != 0) {
            where = "\tleft hand";
        }
        out("%s\tpid 0x%08X\tx%d%s", name_of(item), item->pid, inv->items[i].quantity, where);
    }
    out("inventory %d", inv->length);
}

// The whole map of this elevation as one picture: the map window is moved
// over the map and each view is pasted where it belongs.
static void dump_map(const char* path, bool noDude, bool lit)
{
    Rect wr;
    if (windowGetRect(gIsoWindow, &wr) != 0) {
        out("dumpmap: no map window");
        return;
    }
    int w = wr.right - wr.left + 1;
    int h = wr.bottom - wr.top + 1;
    unsigned char* buf = windowGetBuffer(gIsoWindow);
    int oldCenter = gCenterTile;
    int oldLight = lightGetAmbientIntensity();

    struct View {
        int tile;
        int x;
        int y;
    };
    std::vector<View> cand;
    int minX = INT_MAX;
    int minY = INT_MAX;
    int maxX = INT_MIN;
    int maxY = INT_MIN;
    for (int ty = 0; ty < 200; ty += 2) {
        for (int tx = 0; tx < 200; tx += 2) {
            int t = ty * 200 + tx;
            if (tileSetCenter(t, TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS) != 0) {
                continue;
            }
            int rx;
            int ry;
            tileToScreenXY(0, &rx, &ry);
            View v = { t, -rx, -ry };
            cand.push_back(v);
            minX = std::min(minX, v.x);
            minY = std::min(minY, v.y);
            maxX = std::max(maxX, v.x + w);
            maxY = std::max(maxY, v.y + h);
        }
    }
    if (cand.empty()) {
        out("dumpmap: no view");
        tileSetCenter(oldCenter, CENTER_FLAGS);
        return;
    }

    // Keep a view only when it shows enough that no kept view shows.
    const int cell = 16;
    int gw = (maxX - minX) / cell + 1;
    int gh = (maxY - minY) / cell + 1;
    std::vector<unsigned char> covered((size_t)gw * gh, 0);
    std::vector<View> views;
    int cw = w / cell;
    int ch = h / cell;
    for (const View& v : cand) {
        int cx = (v.x - minX + cell - 1) / cell;
        int cy = (v.y - minY + cell - 1) / cell;
        int fresh = 0;
        for (int y = cy; y < cy + ch - 1 && y < gh; y++) {
            for (int x = cx; x < cx + cw - 1 && x < gw; x++) {
                if (!covered[(size_t)y * gw + x]) {
                    fresh++;
                }
            }
        }
        if (fresh * 10 < (cw - 1) * (ch - 1)) {
            continue;
        }
        views.push_back(v);
        for (int y = cy; y < cy + ch - 1 && y < gh; y++) {
            for (int x = cx; x < cx + cw - 1 && x < gw; x++) {
                covered[(size_t)y * gw + x] = 1;
            }
        }
    }

    int W = maxX - minX;
    int H = maxY - minY;
    std::vector<unsigned char> canvas((size_t)W * H, 0);

    Rect r;
    if (noDude) {
        objectHide(gDude, &r);
    }
    gameMouseObjectsHide();
    if (lit) {
        lightSetAmbientIntensity(LIGHT_INTENSITY_MAX, false);
    }

    for (const View& v : views) {
        tileSetCenter(v.tile, CENTER_FLAGS);
        int ox = v.x - minX;
        int oy = v.y - minY;
        for (int y = 0; y < h; y++) {
            // Views near the map edge have black bands: never paste black over a drawn pixel.
            unsigned char* to = &canvas[(size_t)(oy + y) * W + ox];
            const unsigned char* from = buf + (size_t)y * w;
            for (int x = 0; x < w; x++) {
                if (from[x] != 0) {
                    to[x] = from[x];
                }
            }
        }
    }

    if (lit) {
        lightSetAmbientIntensity(oldLight, false);
    }
    if (noDude) {
        objectShow(gDude, &r);
    }
    gameMouseObjectsShow();
    tileSetCenter(oldCenter, CENTER_FLAGS);

    // Where tile 0 is in the picture, so that the tool can find a tile:
    // tile t is at (origin + tilexy(t)).
    g_shot_path = path;
    write_bmp(W, H, canvas.data(), _getSystemPalette());
    out("dumpmap %s size %d %d views %d origin %d %d", path, W, H, (int)views.size(), -minX, -minY);
}

// Screen position of a tile relative to tile 0 (for the map picture).
static void print_tile_xy(int tile)
{
    int x0;
    int y0;
    int x;
    int y;
    tileToScreenXY(0, &x0, &y0);
    tileToScreenXY(tile, &x, &y);
    out("tilexy %d %d %d", tile, x - x0 + 16, y - y0 + 8);
}

// The player walks somewhere or uses something: go on when he stands still.
static void wait_idle(unsigned int now)
{
    g_wait_idle = true;
    g_idle_until = now + 10000;
    g_wait_until = now + 300;
}

static void run(const std::string& line)
{
    char cmd[32];
    cmd[0] = '\0';
    sscanf(line.c_str(), "%31s", cmd);
    const char* arg = line.c_str() + strlen(cmd);
    while (*arg == ' ') {
        arg++;
    }

    int a = 0;
    int b = 0;
    int c = 0;
    int n = sscanf(arg, "%d %d %d", &a, &b, &c);
    unsigned int now = SDL_GetTicks();

    if (strcmp(cmd, "key") == 0) {
        enqueueInputEvent(a);
        g_wait_until = now + 60;
    } else if (strcmp(cmd, "text") == 0) {
        for (const char* p = arg; *p != '\0'; p++) {
            enqueueInputEvent((unsigned char)*p);
        }
        g_wait_until = now + 60;
    } else if (strcmp(cmd, "move") == 0) {
        _mouse_set_position(a, b);
        g_wait_until = now + 60;
    } else if (strcmp(cmd, "click") == 0 || strcmp(cmd, "rclick") == 0) {
        if (n >= 2) {
            _mouse_set_position(a, b);
        }
        g_buttons = static_cast<int>(cmd[0] == 'r' ? MouseButtonEvent::RightButtonDown : MouseButtonEvent::LeftButtonDown);
        g_release_at = now + 120;
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "down") == 0) {
        g_buttons = static_cast<int>(MouseButtonEvent::LeftButtonDown);
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "up") == 0) {
        g_buttons = 0;
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "wait") == 0) {
        g_wait_until = now + a;
    } else if (strcmp(cmd, "shot") == 0) {
        if (g_clean) {
            gameMouseObjectsHide();
            mouseHideCursor();
        }
        g_shot_path = arg;
        shoot_dump_screen(write_bmp);
        out("shot %s", arg);
    } else if (strcmp(cmd, "shotsurf") == 0) {
        // What is on the screen surface, including movies (dump_screen
        // only copies the windows).
        g_shot_path = arg;
        shot_surface();
        out("shot %s", arg);
    } else if (strcmp(cmd, "enc") == 0) { // enc <table> <entry> [map name]: start that world map encounter
        int table = -1;
        int entry = -1;
        char name[64];
        name[0] = '\0';
        sscanf(arg, "%d %d %63s", &table, &entry, name);
        int index = ntgArmEncounter(table, entry);
        if (index != -1 && name[0] != '\0') index = wmMapMatchNameToIdx(name);
        if (index == -1) {
            out("no such encounter %d %d", table, entry);
        } else {
            MapTransition t;
            t.map = static_cast<Map>(index);
            t.elevation = static_cast<MapElevation>(0);
            t.tile = -1;
            t.rotation = static_cast<Rotation>(0);
            mapSetTransition(&t);
            out("enc %d %d map %d", table, entry, index);
            g_wait_until = now + 1500;
        }
    } else if (strcmp(cmd, "mvstat") == 0) {
        int frames = 0;
        int drops = 0;
        MVE_rmFrameCounts(&frames, &drops);
        out("movie frames %d dropped %d", frames, drops);
    } else if (strcmp(cmd, "state") == 0) {
        int mx;
        int my;
        mouseGetPosition(&mx, &my);
        int t = gameTimeGetTime();
        out("map %s index %d elevation %d tile %d mouse %d %d game_state %d dialog %d combat %d time %d:%02d day %d light %d",
            gMapHeader.name, mapGetCurrentMap(), gElevation, gDude != NULL ? gDude->tile : -1, mx, my, gameGetState(),
            _gdialogActive() ? 1 : 0, isInCombat() ? 1 : 0,
            (t / GAME_TIME_TICKS_PER_HOUR) % 24, (t / 600) % 60, t / GAME_TIME_TICKS_PER_DAY,
            lightGetAmbientIntensity() * 100 / LIGHT_INTENSITY_MAX);
    } else if (strcmp(cmd, "critters") == 0) {
        for (Object* obj = objectFindFirstAtElevation(gElevation); obj != NULL; obj = objectFindNextAtElevation()) {
            if (FrmId(obj).objectType() != OBJ_TYPE_CRITTER) {
                continue;
            }
            int x;
            int y;
            tileToScreenXY(obj->tile, &x, &y);
            char* nm = objectGetName(obj);
            out("%s\ttile %d\tscreen %d %d\tdist %d%s", nm != NULL ? nm : "?", obj->tile, x + 16, y + 8,
                objectGetDistanceBetween(gDude, obj), obj == gDude ? "\t(player)" : "");
        }
    } else if (strcmp(cmd, "map") == 0) {
        char name[64];
        int elev = 0;
        int tile = -1;
        name[0] = '\0';
        sscanf(arg, "%63s %d %d", name, &elev, &tile);
        int index = wmMapMatchNameToIdx(name);
        // "map WORLD" opens the world map (-2 in MapTransition).
        bool special = false;
        if (strcmp(name, "world") == 0) { // the lookup above lowercases the name
            index = -2;
            special = true;
        }
        if (index == -1 && !special) {
            out("map not found: %s", name);
        } else {
            MapTransition t;
            t.map = static_cast<Map>(index);
            t.elevation = static_cast<MapElevation>(elev);
            t.tile = tile;
            t.rotation = static_cast<Rotation>(0);
            mapSetTransition(&t);
            out("map %s index %d", name, index);
            g_wait_until = now + 1500;
        }
    } else if (strcmp(cmd, "idle") == 0) {
        // Wait until the player stands still (at most a ms, default 10 s).
        g_wait_idle = true;
        g_idle_until = now + (n >= 1 ? a : 10000);
    } else if (strcmp(cmd, "objects") == 0) {
        // objects [type] [part of the name]   type: item critter scenery misc wall all
        char kind[16];
        kind[0] = '\0';
        sscanf(arg, "%15s", kind);
        int mask = MASK_THINGS;
        const char* filter = arg;
        if (strcmp(kind, "item") == 0 || strcmp(kind, "critter") == 0 || strcmp(kind, "scenery") == 0
            || strcmp(kind, "misc") == 0 || strcmp(kind, "wall") == 0 || strcmp(kind, "all") == 0) {
            mask = strcmp(kind, "item") == 0 ? MASK_ITEM
                : strcmp(kind, "critter") == 0 ? MASK_CRITTER
                : strcmp(kind, "scenery") == 0 ? MASK_SCENERY
                : strcmp(kind, "misc") == 0 ? MASK_MISC
                : strcmp(kind, "wall") == 0 ? MASK_WALL
                                            : MASK_THINGS | MASK_WALL;
            filter = arg + strlen(kind);
            while (*filter == ' ') {
                filter++;
            }
        }
        int count = 0;
        for (Object* obj = objectFindFirstAtElevation(gElevation); obj != NULL; obj = objectFindNextAtElevation()) {
            int type = type_of(obj);
            if (type < 0 || ((1 << type) & mask) == 0) {
                continue;
            }
            if (*filter != '\0') {
                char pidText[16];
                snprintf(pidText, sizeof(pidText), "0x%08X", obj->pid);
                if (!contains_nocase(name_of(obj), filter) && !contains_nocase(pidText, filter)) {
                    continue;
                }
            }
            if (count < 4000) {
                describe(obj);
            }
            count++;
        }
        out("objects %d", count);
    } else if (strcmp(cmd, "spatials") == 0) {
        // the scripts that wait for someone to step on a place
        for (Script* script = scriptGetFirstSpatialScript(gElevation); script != NULL; script = scriptGetNextSpatialScript()) {
            out("spatial %s\ttile %d\tradius %d", script_name_at(script->index).c_str(), builtTileGetTile(script->sp.built_tile), script->sp.radius);
        }
    } else if (strcmp(cmd, "elev") == 0) {
        mapSetElevation(static_cast<MapElevation>(a));
        out("elevation %d", static_cast<int>(gElevation));
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "tp") == 0) {
        place_dude(a);
        g_wait_until = now + 200;
    } else if (strcmp(cmd, "goto") == 0) {
        // Next to the object (a critter, a door, a box ...), facing it.
        if (is_number(arg)) {
            place_dude(atoi(arg));
            out("goto tile %d", gDude->tile);
        } else {
            Object* target = find_obj(arg, MASK_THINGS);
            int t = target != NULL ? free_tile_near(target) : -1;
            if (target == NULL) {
                out("not found: %s", arg);
            } else if (t == -1) {
                out("no free tile near %s", arg);
            } else {
                place_dude(t);
                face_to(target);
                out("goto %s tile %d (target tile %d)", name_of(target), t, target->tile);
            }
        }
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "center") == 0) {
        int t = -1;
        if (is_number(arg)) {
            t = atoi(arg);
        } else if (strcmp(arg, "me") == 0 || *arg == '\0') {
            t = gDude->tile;
        } else {
            Object* target = find_obj(arg, MASK_THINGS);
            if (target != NULL) {
                t = target->tile;
            }
        }
        if (t == -1 || tileSetCenter(t, CENTER_FLAGS) != 0) {
            out("center failed: %s", arg);
        } else {
            out("center %d", t);
        }
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "face") == 0) {
        if (is_number(arg)) {
            turn_to(gDude, a % 6);
        } else {
            Object* target = find_obj(arg, MASK_THINGS);
            if (target == NULL) {
                out("not found: %s", arg);
            } else {
                face_to(target);
            }
        }
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "turn") == 0) {
        // turn <target> <0-5>: another object's direction (2 and 3 face the camera)
        const char* sp = strrchr(arg, ' ');
        if (sp == NULL || !is_number(sp + 1)) {
            out("turn <target> <0-5>");
        } else {
            std::string name(arg, sp - arg);
            Object* target = find_obj(name.c_str(), MASK_THINGS);
            if (target == NULL) {
                out("not found: %s", name.c_str());
            } else {
                turn_to(target, atoi(sp + 1) % 6);
                out("turn %s", arg);
            }
        }
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "hud") == 0 || strcmp(cmd, "cursor") == 0) {
        // hud: the interface bar too. cursor: only the hex cursor and the arrow
        // (for dialog and other windows).
        g_clean = strcmp(arg, "off") == 0;
        if (g_clean) {
            if (cmd[0] == 'h') {
                interfaceBarHide();
            }
            gameMouseObjectsHide();
            mouseHideCursor();
        } else {
            if (cmd[0] == 'h') {
                interfaceBarShow();
            }
            gameMouseObjectsShow();
            mouseShowCursor();
        }
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "roof") == 0) {
        bool want = strcmp(arg, "off") != 0;
        if ((tileRoofIsVisible() != 0) != want) {
            tile_toggle_roof(true);
        }
        out("roof %d", tileRoofIsVisible());
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "print") == 0) {
        // A line in the message window (to check the line breaking).
        displayMonitorAddMessage(arg);
    } else if (strcmp(cmd, "msg") == 0) {
        for (const std::string& m : g_msgs) {
            out("msg %s", m.c_str());
        }
        g_msgs.clear();
    } else if (strcmp(cmd, "talk") == 0) {
        Object* target = find_obj(arg, MASK_CRITTER);
        if (target == NULL) {
            out("critter not found: %s", arg);
        } else {
            actionTalk(gDude, target);
            out("talk %s tile %d", name_of(target), target->tile);
            wait_idle(now);
        }
    } else if (strcmp(cmd, "dlg") == 0) {
        if (!_gdialogActive()) {
            out("dlg none");
        } else {
            out("reply %s", shoot_dialog_reply());
            int count = shoot_dialog_option_count();
            for (int i = 0; i < count; i++) {
                const char* t = shoot_dialog_option(i);
                if ((unsigned char)t[0] == 0x95) {
                    t++;
                    while (*t == ' ') {
                        t++;
                    }
                }
                out("%d %s", i + 1, t);
            }
        }
    } else if (strcmp(cmd, "opt") == 0) {
        // The n-th option of the dialog (the number key).
        enqueueInputEvent('0' + a);
        g_wait_until = now + 700;
    } else if (strcmp(cmd, "useon") == 0) {
        // useon <pid> <target>: use a carried item on a thing.
        char* rest = NULL;
        int pid = (int)strtol(arg, &rest, 0);
        while (rest != NULL && *rest == ' ') {
            rest++;
        }
        Object* item = carried(pid);
        Object* target = rest == NULL ? NULL : (strcmp(rest, "me") == 0 ? gDude : find_obj(rest, MASK_THINGS));
        if (item == NULL || target == NULL) {
            out("useon failed: %s", arg);
        } else {
            int rc = _action_use_an_item_on_object(gDude, target, item);
            out("useon %s on %s rc %d", name_of(item), name_of(target), rc);
            wait_idle(now);
        }
    } else if (strcmp(cmd, "use") == 0 || strcmp(cmd, "loot") == 0 || strcmp(cmd, "pickup") == 0
        || strcmp(cmd, "look") == 0) {
        Object* target = find_obj(arg, cmd[0] == 'p' ? MASK_ITEM : MASK_THINGS);
        if (target == NULL) {
            out("not found: %s", arg);
        } else {
            int rc;
            if (strcmp(cmd, "use") == 0) {
                rc = _action_use_an_object(gDude, target);
            } else if (strcmp(cmd, "loot") == 0) {
                rc = actionLootCritter(gDude, target);
            } else if (strcmp(cmd, "pickup") == 0) {
                rc = actionPickUp(gDude, target);
            } else {
                rc = objectExamine(gDude, target);
            }
            out("%s %s rc %d", cmd, name_of(target), rc);
            wait_idle(now);
        }
    } else if (strcmp(cmd, "walk") == 0) {
        // walk <tile>: on foot (tp does not step on traps and other spatial scripts)
        if (reg_anim_begin(ANIMATION_REQUEST_RESERVED) == 0) {
            animationRegisterMoveToTile(gDude, a, gDude->elevation, -1, 0);
            reg_anim_end();
        }
        out("walk %d", a);
        wait_idle(now);
    } else if (strcmp(cmd, "tag") == 0) {
        // tag <skill> <skill> <skill>: the tagged skills (some options look at them)
        int s[3] = { 0, 0, 0 };
        sscanf(arg, "%d %d %d", &s[0], &s[1], &s[2]);
        Skill tags[3] = { static_cast<Skill>(s[0]), static_cast<Skill>(s[1]), static_cast<Skill>(s[2]) };
        skillsSetTagged(tags, 3);
        out("tag %d %d %d", s[0], s[1], s[2]);
    } else if (strcmp(cmd, "attack") == 0) {
        // attack <critter>: the player's attack with the active hand, in the player's turn
        g_find_alive = true;
        Object* target = find_obj(arg, MASK_CRITTER);
        g_find_alive = false;
        if (target == NULL || !isInCombat()) {
            out("attack: %s", target == NULL ? "critter not found" : "not in combat");
        } else {
            int before = target->data.critter.hp;
            _combat_attack_this(target);
            out("attack %s (hp %d)", name_of(target), before);
            wait_idle(now);
        }
    } else if (strcmp(cmd, "skilluse") == 0) {
        // skilluse <skill number> [target]
        const char* rest = strchr(arg, ' ');
        while (rest != NULL && *rest == ' ') {
            rest++;
        }
        Object* target = rest == NULL || *rest == '\0' ? gDude : find_obj(rest, MASK_THINGS);
        if (target == NULL) {
            out("not found: %s", rest);
        } else {
            int rc = actionUseSkill(gDude, target, static_cast<Skill>(a));
            out("skilluse %d %s rc %d", a, name_of(target), rc);
            wait_idle(now);
        }
    } else if (strcmp(cmd, "fight") == 0) {
        // The critter attacks the player.
        g_find_alive = true;
        Object* target = find_obj(arg, MASK_CRITTER);
        g_find_alive = false;
        if (target == NULL) {
            out("critter not found: %s", arg);
        } else {
            CombatStartData attack;
            memset(&attack, 0, sizeof(attack));
            attack.attacker = target;
            attack.defender = gDude;
            attack.minDamage = 0;
            attack.maxDamage = INT_MAX;
            scriptsRequestCombat(&attack);
            out("fight %s", name_of(target));
            g_wait_until = now + 500;
        }
    } else if (strcmp(cmd, "kill") == 0) {
        Object* target = find_obj(arg, MASK_CRITTER);
        if (target == NULL) {
            out("critter not found: %s", arg);
        } else {
            critterKill(target, ANIM_INVALID, true);
            out("kill %s", name_of(target));
            g_wait_until = now + 500;
        }
    } else if (strcmp(cmd, "slay") == 0) {
        // slay <critter>: dies as if the player's shot killed it (the steps of the damage function
        // in combat.cc): destroy_p_proc runs (quest counters), and the player gets the kill experience.
        g_find_alive = true;
        Object* target = find_obj(arg, MASK_CRITTER);
        g_find_alive = false;
        if (target == NULL) {
            out("critter not found: %s", arg);
        } else {
            target->data.critter.combat.whoHitMe = gDude;
            target->data.critter.combat.results |= DAM_DEAD;
            scriptSetObjects(target->sid, gDude, NULL);
            scriptExecProc(target->sid, SCRIPT_PROC_DESTROY);
            itemDestroyAllHidden(target);
            bool scriptOverrides = false;
            Script* scr;
            if (scriptGetScript(target->sid, &scr) != -1) {
                scriptOverrides = scr->scriptOverrides;
            }
            int exps = scriptOverrides ? 0 : critterGetExp(target);
            if (!scriptOverrides) {
                killsIncByType(critterGetKillType(target));
            }
            if (target->sid != -1) {
                scriptRemove(target->sid);
                target->sid = -1;
            }
            partyMemberRemove(target);
            critterKill(target, ANIM_INVALID, true);
            if (exps > 0) {
                _combat_give_exps(exps);
            }
            out("slay %s exp %d", name_of(target), exps);
            g_wait_until = now + 500;
        }
    } else if (strcmp(cmd, "drop") == 0) {
        // drop <pid>: the player drops the item at his feet.
        Object* item = carried((int)strtol(arg, NULL, 0));
        if (item == NULL) {
            out("not carried: %s", arg);
        } else {
            int rc = objectDrop(gDude, item);
            update_items();
            out("drop %s rc %d tile %d", name_of(item), rc, item->tile);
        }
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "take") == 0) {
        // take <pid> <count>: remove that many from the player's inventory.
        Object* item = carried(a);
        int count = n >= 2 ? b : 1;
        if (item == NULL) {
            out("not carried: %s", arg);
        } else {
            int left = count;
            while (left > 0 && (item = carried(a)) != NULL) {
                if (itemRemove(gDude, item, 1) == -1) {
                    break;
                }
                objectDestroy(item, NULL);
                left--;
            }
            out("take %d x%d", a, count - left);
        }
    } else if (strcmp(cmd, "arm") == 0) {
        // arm <pid> <seconds>: set the timer of carried explosives, as _obj_use_explosive in
        // proto_instance.cc does after the timer window (with the Traps roll that can shorten the delay).
        int seconds = n >= 2 ? b : 10;
        Object* item = carried(a);
        if (item == NULL || !explosiveIsExplosive(item)) {
            out("arm <dynamite or plastic pid> <seconds>");
        } else {
            // the whole stack is armed (carry one)
            ProtoId pid = item;
            explosiveActivate(pid);
            item->pid = pid.pid();
            int delay = 10 * seconds;
            Roll roll = skillRoll(gDude, SKILL_TRAPS, 0, NULL);
            EventType eventType = EVENT_TYPE_EXPLOSION;
            if (roll == Roll::CriticalFailure) {
                delay = 0;
                eventType = EVENT_TYPE_EXPLOSION_FAILURE;
            } else if (roll == Roll::Failure) {
                delay /= 2;
                eventType = EVENT_TYPE_EXPLOSION_FAILURE;
            }
            queueAddEvent(delay, item, NULL, eventType);
            out("arm %s %d s roll %d (0 crit fail, 1 fail)", name_of(item), delay / 10, static_cast<int>(roll));
        }
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "inv") == 0) {
        Object* owner = *arg == '\0' ? gDude : find_obj(arg, MASK_CRITTER | MASK_ITEM | MASK_SCENERY);
        if (owner == NULL) {
            out("not found: %s", arg);
        } else {
            print_inventory(owner);
        }
    } else if (strcmp(cmd, "item") == 0) {
        // item <pid> [count]
        int pid = (int)strtol(arg, NULL, 0);
        int qty = 1;
        sscanf(arg, "%*s %d", &qty);
        Object* item = new_item(pid, qty < 1 ? 1 : qty);
        if (item == NULL) {
            out("item failed: %s", arg);
        } else {
            update_items();
            out("item %s x%d", name_of(item), qty);
        }
    } else if (strcmp(cmd, "sheathe") == 0) {
        // Empty the hands of the player and the party: some people will not talk to an armed group.
        inventoryUnequip(gDude, HAND_LEFT);
        inventoryUnequip(gDude, HAND_RIGHT);
        for (Object* obj = objectFindFirstAtElevation(gElevation); obj != NULL; obj = objectFindNextAtElevation()) {
            if (type_of(obj) == OBJ_TYPE_CRITTER && obj != gDude && objectIsPartyMember(obj)) {
                inventoryUnequip(obj, HAND_LEFT);
                inventoryUnequip(obj, HAND_RIGHT);
            }
        }
        update_items();
        tileWindowRefresh();
        out("sheathe");
        g_wait_until = now + 800;
    } else if (strcmp(cmd, "wear") == 0) {
        // wear <pid>: armor on the body or a weapon in the right hand.
        int pid = (int)strtol(arg, NULL, 0);
        Object* item = carried(pid);
        if (item == NULL) {
            item = new_item(pid, 1);
        }
        if (item == NULL) {
            out("wear failed: %s", arg);
        } else {
            if (itemGetType(item) == ITEM_TYPE_ARMOR) {
                Object* old = critterGetArmor(gDude);
                inventoryEquipFunc(gDude, item, HAND_RIGHT, false);
                adjustCritterStatsOnArmorChange(gDude, old, item);
            } else {
                // The sprite changes only when the hand is the active one.
                if (interfaceGetCurrentHand() != HAND_RIGHT) {
                    interfaceBarSwapHands(false);
                }
                inventoryEquipFunc(gDude, item, HAND_RIGHT, false);
            }
            update_items();
            interfaceRenderArmorClass(false);
            tileWindowRefresh();
            out("wear %s", name_of(item));
        }
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "gvar") == 0) {
        if (a < 0 || a >= gGameGlobalVarsLength) {
            out("gvar out of range: %d", a);
        } else {
            if (n >= 2) {
                gameSetGlobalVar(static_cast<GameGlobalVar>(a), b);
            }
            out("gvar %d %d", a, gGameGlobalVars[a]);
        }
    } else if (strcmp(cmd, "gvars") == 0) {
        std::string s = "gvars";
        for (int i = 0; i < gGameGlobalVarsLength; i++) {
            if (gGameGlobalVars[i] != 0) {
                char buf[32];
                snprintf(buf, sizeof(buf), " %d=%d", i, gGameGlobalVars[i]);
                s += buf;
            }
        }
        g_out += s;
        g_out += "\n";
    } else if (strcmp(cmd, "mvar") == 0) {
        ProgramValue value;
        if (n >= 2) {
            value.opcode = VALUE_TYPE_INT;
            value.integerValue = b;
            mapSetGlobalVar(a, value);
        }
        if (mapGetGlobalVar(a, value) == -1) {
            out("mvar out of range: %d", a);
        } else {
            out("mvar %d %d", a, value.integerValue);
        }
    } else if (strcmp(cmd, "stats") == 0) {
        print_stats();
    } else if (strcmp(cmd, "stat") == 0) {
        critterSetBaseStat(gDude, static_cast<Stat>(a), b);
        critterUpdateDerivedStats(gDude);
        interfaceRenderHitPoints(false);
        interfaceRenderArmorClass(false);
        out("stat %d %d", a, critterGetStat(gDude, static_cast<Stat>(a)));
    } else if (strcmp(cmd, "pcstat") == 0) {
        // pcstat <number> <value>: 0 skill points, 1 level, 2 experience, 3 reputation, 4 karma
        if (n >= 2) {
            pcSetStat(static_cast<PcStat>(a), b);
        }
        out("pcstat %d %d", a, pcGetStat(static_cast<PcStat>(a)));
    } else if (strcmp(cmd, "skill") == 0) {
        // skill <number> <points put into it>
        Proto* proto;
        if (a >= 0 && a < SKILL_COUNT && protoGetProto(ProtoId(gDude), &proto) != -1) {
            proto->critter.data.skills[a] = b;
            out("skill %d %d", a, skillGetValue(gDude, static_cast<Skill>(a)));
        } else {
            out("skill failed: %s", arg);
        }
    } else if (strcmp(cmd, "perk") == 0) {
        Perk perk = static_cast<Perk>(a);
        int rc = perkAddForce(gDude, perk);
        out("perk %d %s rc %d rank %d", a, perkGetName(perk), rc, perkGetRank(gDude, perk));
    } else if (strcmp(cmd, "hp") == 0) {
        critterAdjustHitPoints(gDude, a - critterGetHitPoints(gDude));
        interfaceRenderHitPoints(false);
        out("hp %d", critterGetHitPoints(gDude));
    } else if (strcmp(cmd, "chp") == 0) {
        // chp <number> <critter>: sets the hit points of another critter
        int hpWanted = 0;
        int used = 0;
        if (sscanf(arg, "%d %n", &hpWanted, &used) == 1 && hpWanted > 0) {
            g_find_alive = true;
            Object* target = find_obj(arg + used, MASK_CRITTER);
            g_find_alive = false;
            if (target == NULL) {
                out("critter not found: %s", arg + used);
            } else {
                critterAdjustHitPoints(target, hpWanted - critterGetHitPoints(target));
                out("chp %s %d", name_of(target), critterGetHitPoints(target));
            }
        } else {
            out("usage: chp <number> <critter>");
        }
    } else if (strcmp(cmd, "name") == 0) {
        dudeSetName(arg);
        out("name %s", critterGetName(gDude));
    } else if (strcmp(cmd, "party") == 0) {
        for (Object* obj = objectFindFirstAtElevation(gElevation); obj != NULL; obj = objectFindNextAtElevation()) {
            if (objectIsPartyMember(obj) && obj != gDude) {
                describe(obj);
            }
        }
    } else if (strcmp(cmd, "area") == 0) {
        // area <number>: the place is on the world map, visited. area <number> go: the party is there
        // (then "map WORLD" opens the world map at the place).
        City city = static_cast<City>(a);
        bool ok = wmAreaMarkVisitedState(city, VisitedState::Visited);
        int rc = 0;
        if (strstr(arg, " go") != NULL) {
            rc = wmTeleportToArea(city);
        }
        char name[80];
        name[0] = '\0';
        wmGetAreaIdxName(city, name);
        out("area %d %s ok %d rc %d", a, name, ok ? 1 : 0, rc);
    } else if (strcmp(cmd, "time") == 0) {
        // time <hour> [minute] [day]: the same day unless day is given (day 0 = the first day).
        // time alone only prints the day and the time.
        int day = gameTimeGetTime() / GAME_TIME_TICKS_PER_DAY;
        if (n >= 3) {
            day = c;
        }
        if (n >= 1) {
            gameTimeSetTime(day * GAME_TIME_TICKS_PER_DAY + a * GAME_TIME_TICKS_PER_HOUR + (n >= 2 ? b : 0) * 600);
            if (gDude != NULL && static_cast<int>(mapGetCurrentMap()) >= 0) {
                scriptsExecMapUpdateProc();
            }
        }
        out("time day %d %s light %d", gameTimeGetTime() / GAME_TIME_TICKS_PER_DAY, gameTimeGetTimeString(),
            lightGetAmbientIntensity() * 100 / LIGHT_INTENSITY_MAX);
        g_wait_until = now + 300;
    } else if (strcmp(cmd, "light") == 0) {
        // light <percent of the full daylight>
        lightSetAmbientIntensity(LIGHT_INTENSITY_MAX * a / 100, true);
        out("light %d", lightGetAmbientIntensity() * 100 / LIGHT_INTENSITY_MAX);
        g_wait_until = now + 100;
    } else if (strcmp(cmd, "save") == 0 || strcmp(cmd, "load") == 0) {
        // save <slot 1-999> [description]   load <slot 1-999> [menu]
        // The quick save / load keys, sent to the slot (loadsave.cc).
        if (a < 1 || a > 999) {
            out("slot is 1-999: %s", arg);
        } else {
            shoot_ls_slot = a - 1;
            const char* rest = strchr(arg, ' ');
            while (rest != NULL && *rest == ' ') {
                rest++;
            }
            if (rest == NULL) {
                rest = "";
            }
            if (cmd[0] == 's') {
                snprintf(shoot_ls_desc, sizeof(shoot_ls_desc), "%s", rest);
                enqueueInputEvent(KEY_F6);
            } else if (strcmp(rest, "menu") == 0) {
                enqueueInputEvent(KEY_LOWERCASE_L);
            } else {
                enqueueInputEvent(KEY_F7);
            }
            out("%s slot %d", cmd, a);
            g_wait_until = now + 2500;
        }
    } else if (strcmp(cmd, "dumpmap") == 0) {
        textObjectsReset();
        // dumpmap <file.bmp> [nodude] [lit]
        char file[512];
        file[0] = '\0';
        sscanf(arg, "%511s", file);
        dump_map(file, strstr(arg, "nodude") != NULL, strstr(arg, "lit") != NULL);
    } else if (strcmp(cmd, "tilexy") == 0) {
        print_tile_xy(a);
    } else if (strcmp(cmd, "pip") == 0) {
        // The Pip-Boy is worn once the vault suit movie has been seen.
        gameMovieMarkSeen(MOVIE_VSUIT);
        out("pip");
    } else if (strcmp(cmd, "xp") == 0) {
        // Experience for the player (level up, perks).
        int gained = 0;
        pcAddExperience(atoi(arg), &gained);
        out("xp %d level %d", gained, pcGetStat(PC_STAT_LEVEL));
    } else if (strcmp(cmd, "give") == 0 || strcmp(cmd, "wield") == 0) {
        // give <pid> [count]: an item for the player. wield <pid> [hand]: in a hand (1 = right).
        int pid = atoi(arg);
        const char* rest = strchr(arg, ' ');
        int n = rest != NULL ? atoi(rest + 1) : (cmd[0] == 'g' ? 1 : 1);
        Object* item = NULL;
        if (objectCreateWithProtoId(&item, ProtoId(pid)) == -1 || item == NULL) {
            out("no item %d", pid);
        } else if (cmd[0] == 'g') {
            int rc = itemAdd(gDude, item, n);
            Rect rect;
            _obj_disconnect(item, &rect); // else the map still owns it
            out("give %d x%d rc %d", pid, n, rc);
        } else {
            int rc = itemAdd(gDude, item, 1);
            if (rc == 0) {
                // Only the hand flag: the player's art may lack the weapon's frames.
                item->flags |= n != 0 ? OBJECT_IN_RIGHT_HAND : OBJECT_IN_LEFT_HAND;
            }
            out("wield %d hand %d rc %d", pid, n, rc);
        }
    } else if (strcmp(cmd, "die") == 0) {
        // The player dies: the game over screen follows.
        critterKill(gDude, ANIM_INVALID, true);
        out("die");
        g_wait_until = now + 500;
    } else if (strcmp(cmd, "quit") == 0) {
        out("quit");
        finish();
        exit(0);
    } else {
        out("unknown command: %s", line.c_str());
    }
}

#ifdef _WIN32
// On a crash, write the call stack (function, file, line) to shoot/crash.txt.
static LONG WINAPI crash_filter(EXCEPTION_POINTERS* ep)
{
    std::string p = path_of("crash.txt");
    FILE* f = fopen(p.c_str(), "w");
    if (f == NULL) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    HANDLE proc = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(proc, NULL, TRUE);
    fprintf(f, "exception %08lx at %p\n", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);

    CONTEXT ctx = *ep->ContextRecord;
    STACKFRAME64 sf;
    memset(&sf, 0, sizeof(sf));
    sf.AddrPC.Offset = ctx.Eip;
    sf.AddrPC.Mode = AddrModeFlat;
    sf.AddrFrame.Offset = ctx.Ebp;
    sf.AddrFrame.Mode = AddrModeFlat;
    sf.AddrStack.Offset = ctx.Esp;
    sf.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 40; i++) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_I386, proc, thread, &sf, &ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
            break;
        }
        char buf[sizeof(SYMBOL_INFO) + 256];
        SYMBOL_INFO* sym = (SYMBOL_INFO*)buf;
        memset(buf, 0, sizeof(buf));
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        const char* name = SymFromAddr(proc, sf.AddrPC.Offset, &disp, sym) ? sym->Name : "?";
        IMAGEHLP_LINE64 line;
        memset(&line, 0, sizeof(line));
        line.SizeOfStruct = sizeof(line);
        DWORD disp2 = 0;
        if (SymGetLineFromAddr64(proc, sf.AddrPC.Offset, &disp2, &line)) {
            fprintf(f, "%s  %s:%lu\n", name, line.FileName, line.LineNumber);
        } else {
            fprintf(f, "%s\n", name);
        }
    }
    fclose(f);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

void shoot_tick()
{
    // Commands such as "shot" redraw windows and may come back here.
    if (g_in_tick) {
        return;
    }
    g_in_tick = true;

#ifdef _WIN32
    static bool installed = false;
    if (!installed) {
        installed = true;
        SetUnhandledExceptionFilter(crash_filter);
    }
#endif

    unsigned int now = SDL_GetTicks();

    if (g_release_at != 0 && now >= (unsigned int)g_release_at) {
        g_buttons = 0;
        g_release_at = 0;
    }

    // The simulated mouse replaces the real one.
    _mouse_simulate_input(0, 0, static_cast<MouseButtonEvent>(g_buttons));

    if (!g_busy && now >= g_next_poll) {
        g_next_poll = now + 50;
        if (load_commands()) {
            g_busy = true;
            g_wait_until = 0;
            g_wait_idle = false;
        }
    }

    while (g_busy && now >= g_wait_until && g_release_at == 0) {
        if (g_wait_idle) {
            if (gDude != NULL && animationIsBusy(gDude) && now < g_idle_until) {
                break;
            }
            // Standing still: give the result (a dialog, a window) a moment.
            g_wait_idle = false;
            g_wait_until = now + 500;
            continue;
        }
        if (g_pos >= g_queue.size()) {
            finish();
            break;
        }
        run(g_queue[g_pos++]);
        now = SDL_GetTicks();
    }

    g_in_tick = false;
}

} // namespace fallout

#endif /* NTG_SHOOT */
