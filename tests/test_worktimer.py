"""C-level regression: work cycles, switching, persistence, CSV and midnight."""
import subprocess
import tempfile
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

CODE = r'''
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "island-worktimer.h"
#define SECOND 1000ULL
#define MINUTE (60ULL*SECOND)
#define CHECK(c) do {if(!(c)){fprintf(stderr,"FAIL %s at %d\n",#c,__LINE__);return 1;}}while(0)
static unsigned long long at(int y,int mo,int d,int h,int m,int sec){
 struct tm t={.tm_year=y-1900,.tm_mon=mo-1,.tm_mday=d,.tm_hour=h,.tm_min=m,.tm_sec=sec,.tm_isdst=-1};
 return (unsigned long long)mktime(&t)*1000;
}
int main(int argc,char **argv){
 CHECK(argc==2);setenv("XDG_STATE_HOME",argv[1],1);setenv("TZ","Europe/Prague",1);tzset();
 uint64_t now=100000,wall=at(2026,10,25,10,0,0);wt_load(now,"boot-A",0);
 CHECK(wt.active==0&&!wt.running);
 wt_select(1,now,wall);
 CHECK(wt.active==1&&wt.running&&wt.mode[1].left==50*MINUTE);
 now+=20*MINUTE;wall+=20*MINUTE;CHECK(!wt_tick(now,wall));
 CHECK(wt.mode[1].left==30*MINUTE);
 wt_select(2,now,wall);CHECK(wt.mode[1].left==30*MINUTE);
 now+=7*MINUTE;wall+=7*MINUTE;wt_tick(now,wall);
 CHECK(wt.mode[2].left==43*MINUTE);
 wt_select(1,now,wall);CHECK(wt.mode[2].left==43*MINUTE);
 now+=30*MINUTE;wall+=30*MINUTE;
 CHECK(wt_tick(now,wall)==1);
 CHECK(wt.mode[1].phase==1&&wt.mode[1].left==10*MINUTE);
 now+=5*MINUTE;wall+=5*MINUTE;wt_tick(now,wall);
 CHECK(wt.mode[1].left==5*MINUTE);
 wt_pause(now,wall);now+=100*MINUTE;wall+=100*MINUTE;
 wt_tick(now,wall);CHECK(wt.mode[1].left==5*MINUTE);
 uint64_t work=0,brk=0;wt_totals(1,NULL,&work,&brk);
 CHECK(work==50*MINUTE&&brk==5*MINUTE);
 wt_resume(now);now+=5*MINUTE;wall+=5*MINUTE;
 CHECK(wt_tick(now,wall)==1);
 CHECK(wt.mode[1].phase==0&&wt.mode[1].left==50*MINUTE);
 wt_save();wt_load(now,"boot-B",0);
 CHECK(!wt.running&&wt.active==1&&wt.mode[1].left==50*MINUTE);
 wt_totals(1,NULL,&work,&brk);CHECK(work==50*MINUTE&&brk==10*MINUTE);
 wt_resume(now);wt_custom(12,now,wall);
 CHECK(wt.active==3&&wt.mode[1].left==50*MINUTE);
 now+=12*MINUTE;wall+=12*MINUTE;CHECK(wt_tick(now,wall)==2);
 CHECK(wt.active==0&&!wt.running);
 wt_totals(1,NULL,&work,&brk);CHECK(work==50*MINUTE&&brk==10*MINUTE);
 /* Midnight split is precise, including DST and local date. */
 wt_select(2,now,wall);now+=10*MINUTE;wall=at(2026,10,25,23,55,0);
 wt.last_ms=now;
 now+=10*MINUTE;wall+=10*MINUTE;wt_tick(now,wall);
 char olddate[11]="2026-10-25",newdate[11]="2026-10-26";
 uint64_t oldw=0,oldb=0,neww=0,newb=0;
 wt_totals(2,olddate,&oldw,&oldb);wt_totals(2,newdate,&neww,&newb);
 CHECK(oldw==7*MINUTE+5*MINUTE&&neww==5*MINUTE);
 CHECK(wt_export()==0);
 char path[PATH_MAX];wt_path(path,sizeof path,"timer-report.csv");
 FILE *f=fopen(path,"r");CHECK(f!=NULL);char csv[8192];size_t n=fread(csv,1,sizeof csv-1,f);csv[n]=0;fclose(f);
 CHECK(strstr(csv,"2026-10-26;Poradenská práce;0:05:00")!=NULL);
 CHECK(strstr(csv,"CELKEM;Projekt;0:50:00;0:10:00;1:00:00")!=NULL);
 wt_save();wt_load(now,"boot-C",0);
 wt_totals(2,newdate,&neww,&newb);CHECK(neww==5*MINUTE);
 CHECK(wt.active==2&&!wt.running);
 /* Mode 3 never increases work totals even after stopping manually. */
 wt_custom(4,now,wall);now+=MINUTE;wall+=MINUTE;wt_tick(now,wall);
 wt_stop(now,wall);CHECK(wt.active==0);
 wt_totals(1,NULL,&work,&brk);CHECK(work==50*MINUTE&&brk==10*MINUTE);
 wt_select(1,now,wall);
 now+=50*MINUTE;wall+=50*MINUTE;CHECK(wt_tick(now,wall)==1&&wt.mode[1].phase==1);
 now+=10*MINUTE;wall+=10*MINUTE;CHECK(wt_tick(now,wall)==1&&wt.mode[1].phase==0);
 now+=50*MINUTE;wall+=50*MINUTE;CHECK(wt_tick(now,wall)==1&&wt.mode[1].phase==1);
 now+=10*MINUTE;wall+=10*MINUTE;CHECK(wt_tick(now,wall)==1&&wt.mode[1].phase==0);
 wt_totals(1,NULL,&work,&brk);CHECK(work==150*MINUTE&&brk==30*MINUTE);
 /* Restart resets only the active timer position, not recorded totals. */
 now+=3*MINUTE;wall+=3*MINUTE;wt_tick(now,wall);
 uint64_t w0=0,b0=0,w1=0,b1=0;
 wt_totals(1,NULL,&w0,&b0);
 wt_restart(now);
 CHECK(wt.running&&wt.active==1&&wt.mode[1].phase==0&&wt.mode[1].left==50*MINUTE);
 wt_totals(1,NULL,&w1,&b1);CHECK(w0==w1&&b0==b1);
 now+=MINUTE;wall+=MINUTE;wt_tick(now,wall);
 CHECK(wt.mode[1].left==49*MINUTE);
 /* The custom countdown restarts from its configured length too. */
 wt_custom(12,now,wall);
 now+=4*MINUTE;wall+=4*MINUTE;wt_tick(now,wall);
 CHECK(wt.mode[3].left==8*MINUTE);
 wt_restart(now);
 CHECK(wt.active==3&&wt.running&&wt.mode[3].left==12*MINUTE);
 /* With no active timer, restart is a no-op. */
 wt_stop(now,wall);
 wt_restart(now);
 CHECK(wt.active==0&&!wt.running);
 char legacy[PATH_MAX];snprintf(legacy,sizeof legacy,"%s/legacy",argv[1]);mkdir(legacy,0700);
 setenv("XDG_STATE_HOME",legacy,1);
 char oldpath[PATH_MAX];wt_path(oldpath,sizeof oldpath,"timer.state");
 FILE *old=fopen(oldpath,"w");CHECK(old!=NULL);
 fputs("I3ISLAND2 2 0 780000 0 boot-A 900000\n",old);fclose(old);
 wt_load(now,"boot-A",0);
 CHECK(!wt.running&&wt.active==3&&wt.mode[3].left==780000);
 CHECK(wt.mode[3].custom_total==900000);
 /* A v1.0.18 six-phase snapshot migrates to the 50/10 cycle. */
 char mig[PATH_MAX],migdir[PATH_MAX],migfile[PATH_MAX];
 snprintf(mig,sizeof mig,"%s/migrate",argv[1]);mkdir(mig,0700);
 snprintf(migdir,sizeof migdir,"%s/i3-island",mig);mkdir(migdir,0700);
 snprintf(migfile,sizeof migfile,"%s/timer-v3.state",migdir);
 FILE *mf=fopen(migfile,"w");CHECK(mf!=NULL);
 fputs("I3ISLAND3 boot-A 0 1 0\nM 1 1 5 1200000 0\nM 2 1 0 3000000 0\nM 3 1 0 0 0\n",mf);fclose(mf);
 setenv("XDG_STATE_HOME",mig,1);
 wt_load(now,"boot-A",0);
 CHECK(!wt.running&&wt.active==1);
 CHECK(wt.mode[1].phase==1&&wt.mode[1].left==10*MINUTE);
 puts("worktimer engine OK");return 0;
}
'''

class WorkTimerTests(unittest.TestCase):
    def test_cycles_switch_persistence_export_and_calendar_day(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp, 'test.c')
            target = Path(tmp, 'test')
            source.write_text(CODE)
            compile = subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-I',str(ROOT),str(source),'-o',str(target)], capture_output=True, text=True)
            self.assertEqual(compile.returncode,0,compile.stderr)
            run = subprocess.run([str(target),tmp], capture_output=True, text=True)
            self.assertEqual(run.returncode,0,run.stderr)
            self.assertIn('worktimer engine OK',run.stdout)

if __name__=='__main__': unittest.main()
