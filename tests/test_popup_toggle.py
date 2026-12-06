"""Regression test for the exact i3-island popup click handler (no X11 runtime)."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class PopupToggleTests(unittest.TestCase):
    def test_click_to_open_and_close_all_popup_families(self):
        source = Path(__file__).resolve().parents[1].joinpath('i3-island.c').read_text()
        begin = source.index('static int popup_family(int p){')
        end = source.index('static void key_event(XKeyEvent *ke){', begin)
        funcs = source[begin:end]
        head = r'''
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#include "island-ui-model.h"
#include "island-conf.h"
#define CHECK(q) do {if(!(q)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#q);return 1;}}while(0)
typedef struct {int tag_w[10],tag_x[10],active_tag,work[10],height;char layout[24];
 int cap_x[ISLAND_CAPS],cap_w[ISLAND_CAPS];short item_x[ISLAND_CAPS][ISLAND_CAP_ITEMS],item_w[ISLAND_CAPS][ISLAND_CAP_ITEMS];
 unsigned char lay[ISLAND_CAPS][ISLAND_CAP_ITEMS];int nlay[ISLAND_CAPS];} Monitor;
static IslandConf conf;
#define ID_DOTS 98
#define ID_WDAY 97
#define ID_BATSEG 96
#define ID_CLOCK 95
#define ID_NUMS 94
#define ID_LIVE 93
static int cycled=0,spawned=0;
static void bar_cycle_ws(Monitor *m,int dir){(void)m;cycled+=dir;}
static void spawn_sh(const char *cmd){(void)cmd;spawned++;}
/* Click targets as paint_capsule() would store them, by module id. */
static void target(Monitor *m,int c,int id,int x,int w){
 memcpy(m->lay,conf.item,sizeof m->lay);memcpy(m->nlay,conf.n,sizeof m->nlay); /* classic: as painted */
 for(int k=0;k<conf.n[c];k++)if(conf.item[c][k]==id){m->item_x[c][k]=(short)x;m->item_w[c][k]=(short)w;}}
static void layout_default(Monitor *m){
 memset(m->item_x,0,sizeof m->item_x);memset(m->item_w,0,sizeof m->item_w);
 m->cap_x[0]=4;m->cap_w[0]=56;target(m,0,IM_TAGS,4,56);
 m->cap_x[1]=200;m->cap_w[1]=430;
 target(m,1,IM_LAYOUT,200,90);target(m,1,IM_TIMER,290,34);target(m,1,IM_NOTES,324,33);
 target(m,1,IM_TITLE,357,143);target(m,1,IM_WEATHER,500,90);target(m,1,IM_CAFFEINE,590,40);
 m->cap_x[2]=740;m->cap_w[2]=160;
 target(m,2,IM_NET,740,20);target(m,2,IM_CPU,760,20);target(m,2,IM_RAM,780,20);
 target(m,2,IM_BATTERY,800,40);target(m,2,IM_DATE,840,30);target(m,2,IM_TIME,870,30);}
static Monitor mon[2];
static int panel=0, chosen_mon=0, timer_state=0, caffeine_state=0, closes=0;
static char last_command[120];
static void close_panel(void){panel=0;closes++;}
static void open_panel(int x){panel=x;}
static void start_calendar(void){panel=1;}
static void live_click(void){}
static void helper_command(const char *s){snprintf(last_command,sizeof last_command,"%s",s);}
static void ipc_command(const char *s){snprintf(last_command,sizeof last_command,"%s",s);}
static int ipc_command_checked(const char *s){snprintf(last_command,sizeof last_command,"%s",s);return 1;}
static int ipc_change_layout(const char *s){snprintf(last_command,sizeof last_command,"%s",s);return 1;}
static void refresh_workspaces(void){}
static void render_bars(void){}
static int launched=0;
static void launch_quick_notes(Monitor *m){(void)m;launched++;}'''
        tail = r'''int main(void){
 island_conf_defaults(&conf,70,85,60,85,100);
 conf.single=0; /* the classic three capsules first */
 for(int i=0;i<2;i++){mon[i].tag_w[1]=16;mon[i].tag_x[1]=12;mon[i].active_tag=1;strcpy(mon[i].layout,"splith");layout_default(&mon[i]);}
 bar_click(&mon[0],810,1);CHECK(panel==1);
 bar_click(&mon[0],810,1);CHECK(panel==0);
 panel=6;bar_click(&mon[0],810,1);CHECK(panel==0);
 panel=7;bar_click(&mon[0],810,1);CHECK(panel==0);
 bar_click(&mon[0],550,1);CHECK(panel==2);
 bar_click(&mon[0],550,1);CHECK(panel==0);
 bar_click(&mon[0],600,1);CHECK(!strcmp(last_command,"C|CAFFEINE|TOGGLE"));
 bar_click(&mon[0],304,1);CHECK(panel==3);
 bar_click(&mon[0],304,1);CHECK(panel==0);
 timer_state=1;bar_click(&mon[0],304,1);CHECK(panel==4);
 bar_click(&mon[0],304,1);CHECK(panel==0);
 panel=5;bar_click(&mon[0],304,1);CHECK(panel==0);
 bar_click(&mon[0],810,1);CHECK(panel==1);
 bar_click(&mon[0],340,1);CHECK(panel==0&&launched==1);
 bar_click(&mon[0],550,1);CHECK(panel==2);
 bar_click(&mon[0],304,1);CHECK(panel==4);
 bar_click(&mon[0],125,1);CHECK(panel==0); // empty
 bar_click(&mon[0],810,1);CHECK(panel==1);
 bar_click(&mon[0],15,1);CHECK(panel==0);CHECK(!strcmp(last_command,"workspace number 1"));
 bar_click(&mon[0],810,1);CHECK(panel==1);
 bar_click(&mon[1],810,1);CHECK(panel==1&&chosen_mon==1); // other monitor opens same group
 bar_click(&mon[1],810,1);CHECK(panel==0);
 bar_click(&mon[1],810,3);CHECK(panel==0); // ignore non-layout right click
 bar_click(&mon[1],210,1);CHECK(panel==0&&!strcmp(last_command,"layout toggle splith splitv stacking"));
 bar_click(&mon[1],210,3);CHECK(panel==0&&!strcmp(last_command,"layout toggle split"));
 /* 1.0.24: NET | CPU | RAM rings left of the battery, each toggles its panel. */
 chosen_mon=0;panel=0;
 bar_click(&mon[0],745,1);CHECK(panel==11); // network
 bar_click(&mon[0],745,1);CHECK(panel==0);
 bar_click(&mon[0],765,1);CHECK(panel==10); // CPU
 bar_click(&mon[0],785,1);CHECK(panel==9);  // RAM replaces CPU
 bar_click(&mon[0],785,1);CHECK(panel==0);
 bar_click(&mon[0],810,1);CHECK(panel==1);  // battery/date/time still = calendar
 bar_click(&mon[0],765,1);CHECK(panel==10);
 bar_click(&mon[0],810,1);CHECK(panel==1);
 bar_click(&mon[0],400,1);CHECK(panel==0); // title: no action, closes
 /* 1.0.25: island.conf moves CPU into the left capsule and drops the timer. */
 conf.n[0]=2;conf.item[0][1]=IM_CPU;
 conf.n[1]=0;conf.item[1][conf.n[1]++]=IM_LAYOUT;conf.item[1][conf.n[1]++]=IM_TITLE;
 conf.n[2]=1;conf.item[2][0]=IM_TIME;
 memset(mon[0].item_x,0,sizeof mon[0].item_x);memset(mon[0].item_w,0,sizeof mon[0].item_w);
 mon[0].cap_w[0]=90;target(&mon[0],0,IM_TAGS,4,50);target(&mon[0],0,IM_CPU,54,40);
 mon[0].cap_x[1]=200;mon[0].cap_w[1]=300;target(&mon[0],1,IM_LAYOUT,200,90);target(&mon[0],1,IM_TITLE,290,210);
 mon[0].cap_x[2]=860;mon[0].cap_w[2]=40;target(&mon[0],2,IM_TIME,860,40);
 bar_click(&mon[0],70,1);CHECK(panel==10);   // CPU now on the left
 bar_click(&mon[0],70,1);CHECK(panel==0);
 bar_click(&mon[0],304,1);CHECK(panel==0);   // old timer spot is the title now
 bar_click(&mon[0],880,1);CHECK(panel==1);   // time alone still opens the calendar
 bar_click(&mon[0],745,1);CHECK(panel==0);   // nothing there any more: closes
 /* 1.1 single: wheel walks the workspaces, middle = play/pause, a click on
  * a page dot opens its workspace. */
 conf.single=1;panel=0;
 bar_click(&mon[0],500,5);CHECK(cycled==1&&panel==0);
 bar_click(&mon[0],500,4);CHECK(cycled==0);
 bar_click(&mon[0],500,2);CHECK(spawned==1);
 mon[0].nlay[1]=1;mon[0].lay[1][0]=ID_NUMS;mon[0].cap_x[1]=200;mon[0].cap_w[1]=300;
 mon[0].item_x[1][0]=210;mon[0].item_w[1][0]=40;mon[0].tag_x[2]=220;mon[0].tag_w[2]=10;mon[0].tag_w[1]=0;
 bar_click(&mon[0],224,1);CHECK(!strcmp(last_command,"workspace number 2"));
 /* 1.4: a click on a cat opens its workspace */
 mon[0].lay[1][0]=ID_DOTS;strcpy(last_command,"");bar_click(&mon[0],224,1);CHECK(!strcmp(last_command,"workspace number 2"));
 puts("OK 38 popup-toggle behavior assertions");
 return 0;
}'''
        with tempfile.TemporaryDirectory() as tmp:
            cfile = Path(tmp, 'click-test.c')
            executable = Path(tmp, 'click-test')
            cfile.write_text(head + funcs + tail)
            r = subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-I', str(Path(__file__).resolve().parents[1]), str(cfile), '-o', str(executable)],
                           capture_output=True, text=True)
            self.assertEqual(r.returncode,0,r.stderr)
            result = subprocess.run([str(executable)], capture_output=True,
                                    text=True, check=True)
            self.assertIn('OK 38', result.stdout)


if __name__ == '__main__':
    unittest.main()
