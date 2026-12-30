//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//    无头测试。用虚拟时钟驱动真正的游戏循环，由脚本代替玩家：把玩家移到人物、
//    物品和机关旁边，调用与正常游戏相同的函数，直到各个结局。
//    -hl talk <图>   该图所有对话的所有选项
//    -hl play <结局> 从第一关连续走到结局：good、blah、bad
//    -hl menu        菜单、帮助、弹窗
//    -hl signs       走到每种中文招牌前截图（只有 OpenGL 渲染会换贴图），另截一张地图
//

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cn_text.h"
#include "d_event.h"
#include "d_loop.h"
#include "d_player.h"
#include "doomstat.h"
#include "f_finale.h"
#include "fe_frontend.h"
#include "fe_gamepad.h"
#include "fe_menuengine.h"
#include "fe_menus.h"
#include "g_game.h"
#include "hu_stuff.h"
#include "i_sound.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_argv.h"
#include "m_controls.h"
#include "m_menu.h"
#include "m_saves.h"
#include "p_dialog.h"
#include "p_inter.h"
#include "p_local.h"
#include "p_saveg.h"
#include "p_spec.h"
#include "r_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "w_wad.h"

extern boolean singletics, menuactive, menuindialog;
extern gameaction_t gameaction;
extern char savegamestrings[10][SAVESTRINGSIZE];
extern mapdialog_t *leveldialogs, *currentdialog;
extern int numleveldialogs;
extern menu_t dialogmenu;
extern int use3drenderer, using_opengl, screen_width, screen_height;
extern char mission_objective[];
extern void D_Display(void);
extern void HL_ReadGL(unsigned char *, int, int);
extern void HL_NoCrashDialog(void);
extern boolean P_UseSpecialLine(mobj_t *thing, line_t *line, int side);

int hl_tic;

static FILE *hl_log;
static char  hl_shot[64];
static int   hl_numshots;
static boolean hl_shotall;

static void Log(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfprintf(hl_log, fmt, ap);
    va_end(ap);
    fputc('\n', hl_log);
    fflush(hl_log);
}

static void OneLine(char *out, const char *s, int size)
{
    int i;

    for(i = 0; s[i] && i < size - 1; i++)
        out[i] = s[i] == '\n' || s[i] == '\t' ? ' ' : s[i];
    out[i] = '\0';
}

// 同样的内容只记一次
static boolean Seen(const char *kind, const char *s)
{
    static unsigned int seen[16384];
    unsigned int h = 2166136261u;

    for(; *kind; kind++) h = (h ^ (byte)*kind) * 16777619u;
    for(; *s; s++)       h = (h ^ (byte)*s) * 16777619u;
    if(!h) h = 1;
    {
        unsigned int i = h % 16384;
        while(seen[i])
        {
            if(seen[i] == h) return true;
            i = (i + 1) % 16384;
        }
        seen[i] = h;
    }
    return false;
}

//=============================================================================
//
// 引擎里的钩子
//

// CN_T 查不到译文
void HL_Miss(const char *s)
{
    char buf[400];
    const char *p;
    int letters = 0;

    for(p = s; *p; p++)
        if((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))
            letters++;
    OneLine(buf, s, sizeof(buf));
    if(letters > 1 && !Seen("MISS", buf))
        Log("MISS\t%d\t%s", gamemap, buf);
}

const char *hl_text; // 最近一次排版的文字

void HL_NoGlyph(unsigned int code)
{
    char buf[16], line[400];

    sprintf(buf, "U+%04X", code);
    if(Seen("GLYPH", buf))
        return;
    OneLine(line, hl_text ? hl_text : "", sizeof(line));
    Log("GLYPH\t%d\t%s %s", gamemap, buf, line);
}

typedef struct { int x1, y1, x2, y2; char s[96]; } span_t;
static span_t spans[256];
static int    numspans;

void HL_Span(int x, int y, int w, int h, const char *s, int len)
{
    span_t *sp;

    if(w <= 0 || numspans == 256)
        return;
    sp = &spans[numspans++];
    sp->x1 = x; sp->y1 = y; sp->x2 = x + w; sp->y2 = y + h;
    if(len > 95) len = 95;
    memcpy(sp->s, s, len);
    sp->s[len] = '\0';
    if((x < 0 || y < -5 || x + w > 1600 || y + h > 1005) && !Seen("OVER", sp->s))
        Log("OVER\t%d\t%d,%d-%d,%d\t%s", gamemap, x, y, x + w, y + h, sp->s);
}

static void CheckOverlap(void)
{
    int i, j;

    // 有人物画的对话，正文和选项不能碰到画的边框（框内为 14-307, 13-187）。
    // 人名（x=12）和黑鸟提示（y=181）沿用原版位置，原版就压着边框，不检查
    if(menuactive && menuindialog && W_CheckNumForName(currentdialog->backpic) != -1)
        for(i = 0; i < numspans; i++)
        {
            span_t *a = &spans[i];

            if(a->x2 > 55 && a->x1 < 1550 && a->y2 > 55 && a->y1 < 945
            && (a->x1 < 70 || a->x2 > 1535 || a->y1 < 65 || a->y2 > 935) 
            && a->x1 != 60 && a->y1 < 890 && !Seen("FAIL", a->s))
                Log("FAIL\t%d\t对话压住边框 %d,%d-%d,%d %s", gamemap, a->x1, a->y1, a->x2, a->y2, a->s);
        }

    for(i = 0; i < numspans; i++)
        for(j = i + 1; j < numspans; j++)
        {
            span_t *a = &spans[i], *b = &spans[j];
            int w = MIN(a->x2, b->x2) - MAX(a->x1, b->x1);
            int h = MIN(a->y2, b->y2) - MAX(a->y1, b->y1);
            char buf[200];

            if(w < 12 || h < 12 || !strcmp(a->s, b->s))
                continue;
            sprintf(buf, "%s ## %s", a->s, b->s);
            if(!Seen("OVERLAP", buf))
                Log("OVERLAP\t%d\t%s", gamemap, buf);
        }
    numspans = 0;
}

static void WriteBMP(const char *name, const byte *rgb, int w, int h, boolean bottomup)
{
    char path[128];
    FILE *f;
    byte head[54] = { 'B', 'M' };
    int  x, y, stride = (w * 3 + 3) & ~3;
    byte *row = calloc(1, stride);

    *(int *)(head + 2)  = 54 + stride * h;
    *(int *)(head + 10) = 54;
    *(int *)(head + 14) = 40;
    *(int *)(head + 18) = w;
    *(int *)(head + 22) = h;
    *(short *)(head + 26) = 1;
    *(short *)(head + 28) = 24;
    sprintf(path, "shots/%s.bmp", name);
    if((f = fopen(path, "wb")))
    {
        fwrite(head, 1, 54, f);
        for(y = 0; y < h; y++)
        {
            const byte *src = rgb + (bottomup ? y : h - 1 - y) * w * 3;
            for(x = 0; x < w; x++)
            {
                row[x * 3] = src[x * 3 + 2];
                row[x * 3 + 1] = src[x * 3 + 1];
                row[x * 3 + 2] = src[x * 3];
            }
            fwrite(row, 1, stride, f);
        }
        fclose(f);
        hl_numshots++;
    }
    free(row);
}

// 每帧画完、交换缓冲区之前调用
void HL_Frame(void)
{
    byte *rgb;

    CheckOverlap();
    if(!hl_shot[0])
        return;
    rgb = malloc(screen_width * screen_height * 3);
    HL_ReadGL(rgb, screen_width, screen_height);
    WriteBMP(hl_shot, rgb, screen_width, screen_height, true);
    free(rgb);
    hl_shot[0] = '\0';
}

//=============================================================================
//
// 驱动
//

// 推进 n 帧，只画最后一帧；提示文字在逻辑帧里就会查译文，不受影响
static void Pump(int n)
{
    while(n-- > 0)
    {
        hl_tic++;
        I_StartFrame();
        TryRunTics();
        S_UpdateSounds(players[consoleplayer].mo);
        if(!n || n % 40 == 0)
            D_Display();
    }
}

static void Shot(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsprintf(hl_shot, fmt, ap);
    va_end(ap);
    Pump(1);
}

static void Key(int key)
{
    event_t ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = ev_keydown;
    ev.data1 = ev.data2 = key;
    D_PostEvent(&ev);
    Pump(1);
    ev.type = ev_keyup;
    D_PostEvent(&ev);
    Pump(1);
}

static player_t *plr = &players[0];

static void God(void)
{
    plr->cheats |= CF_GODMODE;
    if(plr->mo && plr->health > 0)
        plr->health = plr->mo->health = 100;
}

static void MoveTo(mobj_t *mo, int dx, int dy)
{
    mobj_t *me = plr->mo;

    P_UnsetThingPosition(me);
    me->x = mo->x + dx * FRACUNIT;
    me->y = mo->y + dy * FRACUNIT;
    P_SetThingPosition(me);
    me->floorz = me->subsector->sector->floorheight;
    me->ceilingz = me->subsector->sector->ceilingheight;
    me->z = mo->z;
    me->momx = me->momy = me->momz = 0;
    me->angle = R_PointToAngle2(me->x, me->y, mo->x, mo->y);
    plr->viewz = me->z + plr->viewheight;
}

// 过场、死亡等都会改变状态，等回到关卡
static boolean Settle(void)
{
    int i;
    static int slide;

    for(i = 0; i < 6000 && (gamestate != GS_LEVEL || gameaction != ga_nothing); i += 10)
    {
        Pump(10);
        if(gamestate == GS_FINALE && i % 100 == 60)
            Shot("finale_m%02d_%04d", gamemap, slide++);
    }
    if(i >= 6000)
        Log("STUCK\t%d\tgamestate=%d", gamemap, gamestate);
    if(i > 50)
        Log("SLIDES\t%d\t%d 帧", gamemap, i);
    return i < 6000;
}

// 捡东西、按机关次数很多，只走逻辑帧，隔一段才画一次
static void Messages(void)
{
    static int count;

    hl_tic++;
    TryRunTics();
    S_UpdateSounds(players[consoleplayer].mo);
    if(++count % 15 == 0)
        Pump(1);
    Settle();
    God();
}

static mobj_t *NextMobj(thinker_t **th)
{
    for(*th = *th ? (*th)->next : thinkercap.next; *th != &thinkercap; *th = (*th)->next)
        if((*th)->function.acp1 == (actionf_p1)P_MobjThinker)
            return (mobj_t *)*th;
    return NULL;
}

static boolean StartTalk(mobj_t *npc)
{
    static const int dir[8][2] = {{48,0},{-48,0},{0,48},{0,-48},{34,34},{-34,34},{34,-34},{-34,-34}};
    int i;

    for(i = 0; i < 8; i++)
    {
        MoveTo(npc, dir[i][0], dir[i][1]);
        P_DialogStart(plr);
        if(menuactive && menuindialog)
            return true;
    }
    return false;
}

static void CloseMenu(void)
{
    if(menuactive)
        M_ClearMenus(0);
    menuindialog = false;
}

//
// 逐条检查一张地图的对话
//
static int TalkMap(int map)
{
    int d, c, done = 0;

    G_InitNew(sk_baby, map);
    Pump(5);
    God();

    for(d = 0; d < numleveldialogs; d++)
    {
        mapdialog_t *dlg = &leveldialogs[d];
        mobjtype_t type = dlg->speakerid;
        int state = 1, k, jump = dlg->jumptoconv;

        for(k = 0; k < d; k++)
            if(leveldialogs[k].speakerid == type)
                state++;

        for(c = -1; c < MDLG_MAXCHOICES * 2; c++)
        {
            mapdlgchoice_t *ch = c >= 0 ? &dlg->choices[c / 2] : NULL;
            mobj_t *npc;
            int n;

            if(ch && !ch->giveitem)
                break;
            if(gamemap != map || !plr->mo || plr->health <= 0)
            {
                G_InitNew(sk_baby, map);
                Pump(3);
                dlg = &leveldialogs[d];
                ch = c >= 0 ? &dlg->choices[c / 2] : NULL;
            }
            God();
            CloseMenu();
            // 在出生点前面放一个临时的说话人
            npc = P_SpawnMobj(plr->mo->x, plr->mo->y, plr->mo->floorz, type);
            npc->miscdata = state;
            npc->flags &= ~MF_NODIALOG;
            npc->flags |= MF_SHOOTABLE;
            dlg->jumptoconv = 0;
            if(!StartTalk(npc))
            {
                Log("NOTALK\t%d\t对话 %d（类型 %d）打不开", map, d, type);
                dlg->jumptoconv = jump;
                P_RemoveMobj(npc);
                break;
            }
            if(currentdialog != dlg)
                Log("WRONG\t%d\t对话 %d", map, d);
            dlg->jumptoconv = jump;

            if(c < 0)
            {
                Pump(18);
                Shot("talk_m%02d_%02d", map, d);
                CloseMenu();
                done++;
            }
            else
            {
                if(c & 1)
                    for(n = 0; n < MDLG_MAXITEMS; n++)
                        if(ch->needitems[n] > 0 && ch->needamounts[n] > 0)
                        {
                            int a;
                            for(a = 0; a < ch->needamounts[n] && P_PlayerHasItem(plr, ch->needitems[n]) < ch->needamounts[n]; a++)
                                P_GiveItemToPlayer(plr, states[mobjinfo[ch->needitems[n]].spawnstate].sprite, ch->needitems[n]);
                        }
                P_DialogDoChoice(c / 2);
                Pump(2);
                Settle();
                CloseMenu();
                Pump(1);
                if(mission_objective[0] && gamestate == GS_LEVEL)
                    HL_Miss(CN_T(mission_objective) == mission_objective ? mission_objective : "");
            }
            if(gamemap == map && !(npc->thinker.function.acv == (actionf_v)(-1)))
                P_RemoveMobj(npc);
            Pump(1);
        }
    }
    Log("TALK\t%d\t%d/%d 段对话", map, done, numleveldialogs);
    return done;
}

//
// 正常流程
//
static void TalkAll(void)
{
    thinker_t *th = NULL;
    mobj_t *mo;
    int map = gamemap, talks = 0, round;

    while((mo = NextMobj(&th)) != NULL)
    {
        int i;
        boolean has = false;

        for(i = 0; i < numleveldialogs; i++)
            if(leveldialogs[i].speakerid == (int)mo->type)
                has = true;
        if(!has || mo->health <= 0 || (mo->flags & MF_NODIALOG) || mo == plr->mo)
            continue;

        for(round = 0; round < 12 && gamemap == map && mo->health > 0 && !(mo->flags & MF_NODIALOG); round++)
        {
            int choice = 0, before = mo->miscdata;

            CloseMenu();
            if(!StartTalk(mo))
                break;
            talks++;
            Pump(19);
            if(talks == 1)
                Shot("talk_m%02d", map);
            // 用键盘选择第一项能满足的选项
            for(i = 0; i < dialogmenu.numitems - 1; i++)
            {
                mapdlgchoice_t *ch = &currentdialog->choices[i];
                if(P_PlayerHasItem(plr, ch->needitems[0]) >= ch->needamounts[0]
                && P_PlayerHasItem(plr, ch->needitems[1]) >= ch->needamounts[1]
                && P_PlayerHasItem(plr, ch->needitems[2]) >= ch->needamounts[2]
                && (i + round) % 2 == 0)
                    break;
            }
            choice = i;
            Key('1' + choice);
            if(menuactive && menuindialog)
                P_DialogDoChoice(choice);
            Pump(2);
            Settle();
            God();
            if(before == mo->miscdata && round > dialogmenu.numitems)
                break;
        }
        CloseMenu();
        if(gamemap != map)
            return;
    }
    Log("  对话 %d 次", talks);
}

static void PickupAll(void)
{
    thinker_t *th = NULL;
    mobj_t *mo, *list[4096];
    int n = 0, i;

    while((mo = NextMobj(&th)) != NULL && n < 4096)
        if(mo->flags & MF_SPECIAL)
            list[n++] = mo;
    for(i = 0; i < n; i++)
    {
        if(list[i]->thinker.function.acv == (actionf_v)(-1) || !(list[i]->flags & MF_SPECIAL))
            continue;
        MoveTo(list[i], 0, 0);
        P_TouchSpecialThing(list[i], plr->mo);
        Messages();
    }
    Log("  拾取 %d 件", n);
}

static void UseLines(void)
{
    int i, map = gamemap, n = 0;

    for(i = 0; i < numlines && gamemap == map; i++)
    {
        line_t *ld = &lines[i];
        mobj_t at;

        if(!ld->special)
            continue;
        memset(&at, 0, sizeof(at));
        at.x = (ld->v1->x + ld->v2->x) / 2;
        at.y = (ld->v1->y + ld->v2->y) / 2;
        at.z = ld->frontsector ? ld->frontsector->floorheight : 0;
        MoveTo(&at, 0, 0);
        P_UseSpecialLine(plr->mo, ld, 0);
        P_CrossSpecialLine(i, 0, plr->mo);
        P_ShootSpecialLine(plr->mo, ld);
        n++;
        if(gameaction == ga_completed)
        {
            gameaction = ga_nothing; // 出口另行处理
            continue;
        }
        Messages();
    }
    Log("  机关 %d 处", n);
}

static void KillAll(void)
{
    thinker_t *th;
    mobj_t *mo;
    int n = 0, pass, map = gamemap;

    for(pass = 0; pass < 6 && gamemap == map; pass++)
    {
        int now = 0;

        th = NULL;
        while((mo = NextMobj(&th)) != NULL)
        {
            if(mo == plr->mo || mo->player || mo->health <= 0 || !(mo->flags & MF_SHOOTABLE))
                continue;
            mo->health = 0; // 头目死亡时会检查同类的血量
            P_KillMobj(plr->mo, mo);
            now++;
            if(now % 8 == 0)
                Pump(1);
        }
        n += now;
        Pump(pass < 2 ? 120 : 40);
        if(gamestate == GS_FINALE && gamemap >= 27)
            return;
        Settle();
        God();
        if(!now)
            break;
    }
    Log("  消灭 %d 个", n);
}

static void Popups(void)
{
    static const char *names[3] = { "objective", "keys", "weapons" };
    int keys[3], i;

    keys[0] = key_invpop; keys[1] = key_invkey; keys[2] = key_mission;
    for(i = 0; i < 3; i++)
    {
        event_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = ev_keydown;
        ev.data1 = keys[i];
        D_PostEvent(&ev);
        Pump(3);
        Shot("pop_m%02d_%s", gamemap, names[i]);
        ev.type = ev_keyup;
        D_PostEvent(&ev);
        Pump(60);
    }
}

static void SaveLoad(void)
{
    int map = gamemap, items = plr->numinventory, frags = plr->killcount;

    strcpy(savegamestrings[5], "无头测试");
    M_DoSave(5);
    Pump(5);
    M_LoadSelect(5);
    Pump(5);
    Settle();
    if(gamemap != map || plr->numinventory != items || plr->killcount != frags)
        Log("SAVE\t%d\t读档后不一致：图 %d，物品 %d/%d", map, gamemap, items, plr->numinventory);
    God();
}

static void End(const char *ending)
{
    int i;

    // 结局。好坏由任务标记和玩家生死决定
    Log("END\t%d\t%s，任务 %08x", gamemap, ending, plr->questflags);
    if(!strcmp(ending, "blah"))
        plr->questflags &= ~(QF_QUEST25 | QF_QUEST27);
    else if(!strcmp(ending, "good") && (plr->questflags & (QF_QUEST25 | QF_QUEST27)) != (QF_QUEST25 | QF_QUEST27))
    {
        Log("END\t%d\t流程没有取得好结局的标记，手动补上", gamemap);
        plr->questflags |= QF_QUEST25 | QF_QUEST27;
    }
    if(!strcmp(ending, "bad"))
    {
        plr->cheats &= ~CF_GODMODE;
        P_DamageMobj(plr->mo, NULL, NULL, 10000);
    }
    // 唯一真神死后会分裂，要等分身出现再继续
    for(i = 0; i < 40 && gamestate != GS_FINALE; i++)
    {
        if(strcmp(ending, "bad"))
        {
            thinker_t *th = NULL;
            mobj_t    *mo;

            // 唯一真神藏在荚里，这里直接让它出来
            while((mo = NextMobj(&th)) != NULL)
                if(mo->type == MT_POD && mo->state == &states[mo->info->spawnstate])
                {
                    P_SetTarget(&mo->target, plr->mo);
                    P_SetMobjState(mo, mo->info->seestate);
                    break;
                }
            KillAll();
        }
        Pump(100);
    }
    Log("END\t%d\t%s", gamemap, gamestate == GS_FINALE ? "进入结局" : "没有进入结局");
    for(i = 0; i < 40; i++)
    {
        Shot("end_%s_%02d", ending, i);
        Pump(79);
    }
}

static void Play(const char *ending)
{
    // 按剧情先后排列。拿到魔符后引擎会把 3 换成 30、7 换成 10
    static const int route[] = { 2, 3, 2, 4, 2, 5, 3, 2, 6, 3, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
                                 11, 12, 10, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29 };
    int i;

    G_InitNew(sk_baby, 2);
    for(i = 0; i < (int)arrlen(route); i++)
    {
        boolean last = i == arrlen(route) - 1;

        if(i > 0)
        {
            int want = route[i];
            G_RiftExitLevel(want, 0, 0);
            Pump(5);
            Settle();
            if(gamemap != want && !(want == 3 && gamemap == 30) && !(want == 7 && gamemap == 10))
                Log("MAP\t%d\t没有到达 %d", gamemap, want);
        }
        Pump(5);
        God();
        Log("MAP\t%d\t到达，任务 %08x，魔符 %d", gamemap, plr->questflags,
            plr->weaponowned[wp_sigil] ? plr->sigiltype + 1 : 0);
        Shot("map_%02d_m%02d", i, gamemap);
        if(!last)
        {
            Popups();
            UseLines();
            TalkAll();
            PickupAll();
            UseLines();
            TalkAll();
            if(gamemap != 2 || plr->weaponowned[wp_sigil])
                KillAll();
            PickupAll();
            if(i % 4 == 0)
                SaveLoad();
        }
    }
    End(ending);
}

//
// 菜单
//
static void MenuTour(void)
{
    static void (*const cmds[])(void) =
    {
        FE_CmdOptions, FE_CmdGameplay, FE_CmdKeyboard, FE_CmdKeyboardFuncs, FE_CmdKeyboardInv,
        FE_CmdKeyboardMap, FE_CmdKeyboardMenu, FE_CmdKeyboardMove, FE_CmdKeyboardWeapons,
        FE_CmdMouse, FE_CmdMouseButtons, FE_CmdGraphics, FE_CmdGfxBasic, FE_CmdGfxLights,
        FE_CmdGfxSprites, FE_CmdGfxAdvanced, FE_CmdAudio, FE_CmdAbout, FE_CmdAbout2,
        FE_CmdMPOptions, FE_CmdMulti, FE_CmdGamepad, FE_CmdSelGamepad, FE_CmdGPAxes, FE_CmdGPAutomap,
        FE_CmdGPMenus, FE_CmdGPMovement, FE_CmdGPInv, FE_CmdGPGyro
    };
    extern menu_t *currentMenu;
    extern short itemOn;
    extern femenu_t *currentFEMenu;
    int i, k, n;

    G_InitNew(sk_baby, 2);
    Pump(10);
    God();
    Popups();

    M_StartControlPanel();
    Shot("menu_main");
    for(i = 0; i < 6; i++)
    {
        CloseMenu();
        M_StartControlPanel();
        itemOn = i;
        Key(key_menu_forward);
        Shot("menu_%d", i);
        Key(key_menu_right);
        for(k = 0; k < 9 && menuactive; k++)
        {
            Key(key_menu_right);
            if(i == 4)
                Shot("menu_%d_p%d", i, k);
        }
        Key(key_menu_abort);
        Key(key_menu_abort);
        Pump(2);
        if(FE_InOptionsMenu())
            break;
    }
    CloseMenu();
    Pump(5);

    // 选项菜单每一项的说明
    FE_StartInGameOptionsMenu();
    for(i = 0; i < (int)arrlen(cmds); i++)
    {
        cmds[i]();
        for(n = 0; currentFEMenu && n < currentFEMenu->numitems; n++)
        {
            if(!FE_IsSelectable(&currentFEMenu->items[n]))
                continue;
            currentFEMenu->itemon = n;
            Shot("fe_%02d_%02d", i, n);
        }
    }
    currentFEMenu = &mainMenu;
    Shot("fe_main");
    Log("FE\t0\t选项菜单完成");
}

// 高级选项直接读 SDL 事件，按键要从 SDL 送进去
static void SdlKey(SDL_Scancode code, SDL_Keycode sym)
{
    SDL_Event ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_KEYDOWN;
    ev.key.state = SDL_PRESSED;
    ev.key.keysym.scancode = code;
    ev.key.keysym.sym = sym;
    SDL_PushEvent(&ev);
    Pump(80); // 切换页面的过渡结束后才接受下一个键
}

// 没有输入时菜单不能自己动，按一次键只走一步
static void IdleMenu(void)
{
    extern femenu_t *currentFEMenu;
    femenu_t *menu;
    int item, i, moved = 0;

    G_InitNew(sk_baby, 2);
    Pump(10);
    FE_StartInGameOptionsMenu();
    menu = currentFEMenu;
    item = menu->itemon;
    for(i = 0; i < 350; i++)
    {
        Pump(1);
        if(!FE_InOptionsMenu() || currentFEMenu != menu || menu->itemon != item)
            moved++;
    }
    Log("%s\t0\t没有输入时，%d 帧里有 %d 帧自己动了", moved ? "FAIL" : "IDLE", i, moved);
    Shot("idle");
    SdlKey(SDL_SCANCODE_DOWN, SDLK_DOWN);
    Log("%s\t0\t按下方向键：第 %d 项到第 %d 项", currentFEMenu->itemon == item + 1 ? "IDLE" : "FAIL", item, currentFEMenu->itemon);
    SdlKey(SDL_SCANCODE_RETURN, SDLK_RETURN);
    Log("%s\t0\t按回车进入子菜单", currentFEMenu != menu ? "IDLE" : "FAIL");
    SdlKey(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
    Log("%s\t0\t按 Esc 返回上级", currentFEMenu == menu ? "IDLE" : "FAIL");
    SdlKey(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
    Pump(5);
    Log("%s\t0\t再按 Esc 回到游戏", FE_InOptionsMenu() ? "FAIL" : "IDLE");
}

//
// 场景贴图
//

// 从墙面 (x1,y1) 到 (x2,y2) 之间有没有挡住视线的线
static boolean Blocked(line_t *skip, fixed_t x1, fixed_t y1, fixed_t x2, fixed_t y2, fixed_t z)
{
    divline_t a = { x1, y1, x2 - x1, y2 - y1 }, b;
    int i;

    for(i = 0; i < numlines; i++)
    {
        line_t *li = &lines[i];

        if(li == skip || P_PointOnDivlineSide(li->v1->x, li->v1->y, &a) == P_PointOnDivlineSide(li->v2->x, li->v2->y, &a))
            continue;
        P_MakeDivline(li, &b);
        if(P_PointOnDivlineSide(x1, y1, &b) == P_PointOnDivlineSide(x2, y2, &b))
            continue;
        if(!li->backsector || li->frontsector->floorheight >= z || li->backsector->floorheight >= z ||
           li->frontsector->ceilingheight <= z || li->backsector->ceilingheight <= z)
            return true;
    }

    return false;
}

static void SignTour(void)
{
    static const struct { int map; const char *name, *swap; int dy; } signs[] =
    {
        { 2, "SIGN02" }, { 2, "SIGN03" }, { 2, "SIGN04" }, { 2, "SIGN05" }, { 2, "SIGN06" }, { 2, "SIGN07" },
        { 2, "SIGN18" }, { 2, "BANR10", NULL, 78 },
        { 3, "SIGN09" }, { 3, "SIGN10" }, { 3, "SIGN11" }, { 3, "SIGN20" },
        { 4, "SIGN08" }, { 4, "SIGN16" }, { 4, "SWSIGN01", "SWSIGN02", 30 },
        { 5, "SIGN17" }, { 6, "SIGN01" }, { 9, "GODSCRN1", "GODSCRN2", 108 },
        { 11, "SIGN14" }, { 11, "SIGN24" }, { 17, "SIGN19" }, { 20, "SIGN21" }, { 23, "SIGN23" },
        { 27, "SWIRON05", "SWIRON06", 68 },
        // 出口牌和“有效”在关卡里看不到正面，借这面墙检查
        { 27, "SWIRON06", "SWFORC04", 56 }, { 27, "SWFORC04", "SWEXIT02", 24 }, { 27, "SWEXIT02", "SWEXIT01", 24 }, { 31, "SIGN15" }, { 33, "SIGN22" },
    };
    int i, j, pass, map = 0;

    for(i = 0; i < (int)arrlen(signs); i++)
    {
        int  tex = R_CheckTextureNumForName((char *)signs[i].name);
        boolean found = false;

        if(signs[i].map != map)
        {
            G_InitNew(sk_baby, map = signs[i].map);
            Pump(5);
            God();
            Pump(200);  // 等提示文字消失
        }
        for(j = 0; j < numlines * 2 && !found; j++)
        {
            line_t   *li = &lines[j / 2];
            side_t   *side;
            sector_t *front, *back;
            mobj_t   *me = plr->mo;
            fixed_t   len, nx, ny, mx, my, bottom, top, z;
            int       slot, d, flip = j & 1 ? -1 : 1;

            if((j & 1) && !li->backsector)
                continue;
            side = &sides[li->sidenum[j & 1]];
            slot = side->midtexture == tex ? 1 : side->toptexture == tex ? 2 : side->bottomtexture == tex ? 3 : 0;
            if(!slot)
                continue;
            front = flip == 1 ? li->frontsector : li->backsector;
            back = flip == 1 ? li->backsector : li->frontsector;
            if(slot > 1 && !back)
                continue;
            len = (fixed_t)(sqrt((double)li->dx * li->dx + (double)li->dy * li->dy));
            nx = FixedDiv(li->dy, len) * flip;
            ny = -FixedDiv(li->dx, len) * flip;
            mx = li->v1->x + li->dx / 2 + nx;
            my = li->v1->y + li->dy / 2 + ny;
            bottom = slot == 2 ? back->ceilingheight : front->floorheight;
            top = slot == 3 ? back->floorheight : front->ceilingheight;
            if(top <= bottom)
                continue;
            // 一面墙可能比贴图高，只看贴图所在的一头
            if(top - bottom > textureheight[tex])
            {
                if(slot == 2 && !(li->flags & ML_DONTPEGTOP))
                    top = bottom + textureheight[tex];
                else
                    bottom = top - textureheight[tex];
            }
            z = bottom + (top - bottom) / 2;
            // 开关上的字不在贴图正中
            if(signs[i].dy)
                z = top - signs[i].dy * FRACUNIT;
            for(d = signs[i].dy ? 48 : 72; d >= 32; d -= 8)
                if(!Blocked(li, mx, my, mx + nx * d, my + ny * d, z))
                    break;
            if(d < 32)
                continue;
            found = true;

            P_UnsetThingPosition(me);
            me->x = mx + nx * d;
            me->y = my + ny * d;
            P_SetThingPosition(me);
            me->flags |= MF_NOGRAVITY | MF_NOCLIP;
            me->momx = me->momy = me->momz = 0;
            me->angle = R_PointToAngle2(0, 0, -nx, -ny);
            plr->pitch = 0;
            for(pass = 0; pass < (signs[i].swap ? 2 : 1); pass++)
            {
                if(pass)
                {
                    int t2 = R_CheckTextureNumForName((char *)signs[i].swap);
                    if(slot == 1) side->midtexture = t2;
                    if(slot == 2) side->toptexture = t2;
                    if(slot == 3) side->bottomtexture = t2;
                }
                else if(i && signs[i - 1].swap && !strcmp(signs[i - 1].swap, signs[i].name))
                    continue;   // 上一项已经截过
                Pump(1);
                me->floorz = z - 200 * FRACUNIT;
                me->ceilingz = z + 200 * FRACUNIT;
                me->z = z - plr->viewheight;
                Shot("sign_%s", pass ? signs[i].swap : signs[i].name);
            }
        }
        if(!found)
            Log("SIGN\t%d\t没找到 %s", map, signs[i].name);
    }
    G_InitNew(sk_baby, 2);
    Pump(5);
    God();
    Pump(200);
    // 箱子上的字
    for(i = 0; i < NUMMOBJTYPES; i++)
    {
        const char *spr = sprnames[states[mobjinfo[i].spawnstate].sprite];
        mobj_t *me = plr->mo, *box;

        if(strcmp(spr, "ROKT") && strcmp(spr, "BBOX"))
            continue;
        box = P_SpawnMobj(me->x + FixedMul(48 * FRACUNIT, finecosine[me->angle >> ANGLETOFINESHIFT]),
                          me->y + FixedMul(48 * FRACUNIT, finesine[me->angle >> ANGLETOFINESHIFT]),
                          me->z + 30 * FRACUNIT, i);
        box->flags |= MF_NOGRAVITY;
        Pump(2);
        Shot("item_%s", spr);
        P_RemoveMobj(box);
    }
    Key(key_map_toggle);
    Pump(5);
    Shot("automap");
}

void HL_Run(void)
{
    int p = M_CheckParmWithArgs("-hl", 1);
    int i;

    if(!p)
        return;
    HL_NoCrashDialog();
    hl_log = fopen("hl.log", "wb");
    singletics = true;
    hl_tic = I_GetTime() + 1;
    Log("START\t0\t渲染：%s，中文：%s", use3drenderer ? "OpenGL" : "软件", CN_Enabled() ? "是" : "否");

    if(!strcmp(myargv[p + 1], "talk"))
        for(i = p + 2; i < myargc && myargv[i][0] != '-'; i++)
        {
            G_InitNew(sk_baby, atoi(myargv[i]));
            TalkMap(atoi(myargv[i]));
        }
    else if(!strcmp(myargv[p + 1], "signs"))
        SignTour();
    else if(!strcmp(myargv[p + 1], "idle"))
        IdleMenu();
    else if(!strcmp(myargv[p + 1], "end"))
    {
        G_InitNew(sk_baby, 29);
        Pump(5);
        God();
        End(myargv[p + 2]);
    }
    else if(!strcmp(myargv[p + 1], "play"))
        Play(myargv[p + 2]);
    else
        MenuTour();

    Log("DONE\t0\t%d 张截图", hl_numshots);
    fclose(hl_log);
    exit(0);
}
