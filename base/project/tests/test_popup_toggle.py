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
#define CHECK(q) do {if(!(q)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#q);return 1;}}while(0)
typedef struct {int tag_w[10],tag_x[10],clock_x,timer_x,notes_x,notes_w,weather_x,caffeine_x,caffeine_w,layout_x,layout_w,active_tag,meter_x[3],meter_w[3];char layout[24];} Monitor;
static Monitor mon[2];
static int panel=0, chosen_mon=0, timer_state=0, caffeine_state=0, closes=0;
static char last_command[120];
static void close_panel(void){panel=0;closes++;}
static void open_panel(int x){panel=x;}
static void start_calendar(void){panel=1;}
static void helper_command(const char *s){snprintf(last_command,sizeof last_command,"%s",s);}
static void ipc_command(const char *s){snprintf(last_command,sizeof last_command,"%s",s);}
static int ipc_command_checked(const char *s){snprintf(last_command,sizeof last_command,"%s",s);return 1;}
static int ipc_change_layout(const char *s){snprintf(last_command,sizeof last_command,"%s",s);return 1;}
static void refresh_workspaces(void){}
static void render_bars(void){}
static int launched=0;
static void launch_quick_notes(Monitor *m){(void)m;launched++;}'''
        tail = r'''int main(void){
 for(int i=0;i<2;i++){mon[i].tag_w[1]=16;mon[i].tag_x[1]=12;mon[i].clock_x=800;mon[i].timer_x=300;mon[i].notes_x=324;mon[i].notes_w=33;mon[i].weather_x=500;mon[i].caffeine_x=590;mon[i].caffeine_w=28;mon[i].layout_x=200;mon[i].layout_w=34;mon[i].active_tag=1;strcpy(mon[i].layout,"splith");}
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
 for(int i=0;i<2;i++)for(int k=0;k<3;k++){mon[i].meter_x[k]=740+k*20;mon[i].meter_w[k]=20;}
 bar_click(&mon[0],745,1);CHECK(panel==11); // network
 bar_click(&mon[0],745,1);CHECK(panel==0);
 bar_click(&mon[0],765,1);CHECK(panel==10); // CPU
 bar_click(&mon[0],785,1);CHECK(panel==9);  // RAM replaces CPU
 bar_click(&mon[0],785,1);CHECK(panel==0);
 bar_click(&mon[0],810,1);CHECK(panel==1);  // battery/date/time still = calendar
 bar_click(&mon[0],765,1);CHECK(panel==10);
 bar_click(&mon[0],810,1);CHECK(panel==1);
 puts("OK 27 popup-toggle behavior assertions");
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
            self.assertIn('OK 27', result.stdout)


if __name__ == '__main__':
    unittest.main()
