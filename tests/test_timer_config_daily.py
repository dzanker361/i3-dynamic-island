"""1.0.22: timer.conf and the automatic daily cycle reset (i3 engine)."""
import subprocess, tempfile, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
CODE = r'''
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>
#include "island-worktimer.h"
#define MIN (60000ULL)
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %s line %d\n",#c,__LINE__);return 1;}}while(0)
static unsigned long long at(int y,int mo,int d,int h,int m){
 struct tm t={.tm_year=y-1900,.tm_mon=mo-1,.tm_mday=d,.tm_hour=h,.tm_min=m,.tm_isdst=-1};
 return (unsigned long long)mktime(&t)*1000;}
int main(int argc,char**argv){
 setenv("XDG_STATE_HOME",argv[1],1);setenv("XDG_CONFIG_HOME",argv[1],1);
 setenv("TZ","Europe/Prague",1);tzset();
 char path[PATH_MAX],dir[PATH_MAX];snprintf(dir,sizeof dir,"%s/i3-island",argv[1]);mkdir(dir,0700);
 wt_config_path(path,sizeof path);
 WTConfig c;int err=-1;
 CHECK(wt_config_parse(path,&c,&err)==0&&err==0);             /* missing file = 1.0.21 */
 CHECK(c.work_ms==50*MIN&&c.break_ms==10*MIN&&c.rounds==1&&c.auto_reset==1&&c.day_start_hour==4);
 FILE *f=fopen(path,"w");fputs("prace_min = 45\npauza_min = 15\nkola = 2\nposledni_pauza_min = 20\nspatne = 1\n",f);fclose(f);
 CHECK(wt_config_parse(path,&c,&err)==0&&err==1);
 CHECK(c.work_ms==45*MIN&&c.break_ms==15*MIN&&c.last_break_ms==20*MIN&&c.rounds==2);
 WTConfig def=WT_CONFIG_DEFAULTS;
 /* 1 round = 50/10 forever */
 uint64_t now=1000,wall=at(2026,11,10,20,0);wt_load(now,"boot",0);
 wt_select(1,now,wall);now+=55*MIN;wall+=55*MIN;wt_tick(now,wall);
 CHECK(wt.mode[1].phase==1&&wt.mode[1].left==5*MIN);
 wt_pause(now,wall);
 CHECK(wt_daily_check(at(2026,11,11,3,59))==0&&wt.mode[1].phase==1);
 CHECK(wt_daily_check(at(2026,11,11,4,1))==1);
 CHECK(wt.mode[1].phase==0&&wt.mode[1].left==50*MIN&&!wt.running);
 CHECK(wt_daily_check(at(2026,11,11,9,0))==0);
 /* resume on a new day starts fresh and runs */
 wall=at(2026,11,11,10,0);wt.last_ms=now;wt_resume_at(now,wall);
 now+=55*MIN;wall+=55*MIN;wt_tick(now,wall);CHECK(wt.mode[1].phase==1);wt_pause(now,wall);
 wt_resume_at(now,at(2026,11,12,8,0));CHECK(wt.running&&wt.mode[1].phase==0&&wt.mode[1].left==50*MIN);
 wt_pause(now,at(2026,11,12,8,0));
 /* running across the day start is not reset after the pause */
 wall=at(2026,11,13,3,0);wt.last_ms=now;wt_restart(now);wt_tick(now,wall);
 now+=75*MIN;wall+=75*MIN;wt_tick(now,wall);CHECK(wt.mode[1].phase==0&&wt.mode[1].left==35*MIN);
 wt_pause(now,wall);CHECK(wt_daily_check(wall+MIN)==0);
 /* day survives save/load; helper restart keeps a running timer */
 wt_resume(now);wt_save();wt_load(now,"boot",0);
 CHECK(wt.running&&!strcmp(wt.mode[1].day,"2026-11-13"));
 /* config change applied to an untouched phase */
 wt_pause(now,wall);wt_restart(now);wt_pause(now,wall);
 WTConfig shorter=def;shorter.work_ms=25*MIN;CHECK(wt_config_apply(&shorter)==1);
 CHECK(wt.mode[1].left==25*MIN);wt_config_apply(&def);
 /* denni_vynulovani = ne */
 WTConfig off=def;off.auto_reset=0;wt_config_apply(&off);
 wt.mode[1].phase=1;wt.mode[1].left=3*MIN;
 CHECK(wt_daily_check(at(2026,12,1,9,0))==0&&wt.mode[1].phase==1);
 /* a 1.0.21 state file (no day field) loads without a surprise reset */
 wt_config_apply(&def);
 wt_path(path,sizeof path,"timer-v3.state");f=fopen(path,"w");
 fputs("I3ISLAND3 boot 0 1 0 5\nM 1 1 1 300000 0\nM 2 0 0 0 0\nM 3 0 0 0 0\n",f);fclose(f);
 wt_load(now,"boot",0);CHECK(wt.mode[1].phase==1&&wt.mode[1].day[0]==0);
 CHECK(wt_daily_check(at(2026,12,2,9,0))==0&&wt.mode[1].phase==1);
 puts("OK");return 0;}
'''
class TimerConfigDaily(unittest.TestCase):
    def test_engine(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp, "t.c"), Path(tmp, "t")
            src.write_text(CODE)
            r = subprocess.run(["cc", "-std=c11", "-Wall", "-I", str(ROOT), str(src), "-o", str(exe)],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = subprocess.run([str(exe), tmp], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
    def test_helper_wiring(self):
        helper = (ROOT / "i3-helper.c").read_text()
        for needle in ('wt_resume_at(now,wall)', 'conf_reload(fd,1)', 'wt_daily_check(realtime_ms())',
                       'conf_error_notice(fd)'):
            self.assertIn(needle, helper)
    def test_example_matches_defaults(self):
        values = {}
        for line in (ROOT / "timer.conf.example").read_text().splitlines():
            line = line.split("#", 1)[0].strip()
            if line:
                k, v = (x.strip() for x in line.split("=", 1)); values[k] = v
        self.assertEqual(values, {"prace_min": "50", "pauza_min": "10", "posledni_pauza_min": "10",
                                  "kola": "1", "denni_vynulovani": "ano", "zacatek_dne": "4"})
if __name__ == "__main__": unittest.main()
