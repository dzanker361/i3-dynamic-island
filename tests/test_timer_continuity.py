"""Regression: idle/sleep and helper restarts must not pause a running timer."""
import subprocess
import tempfile
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
CODE = r'''
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "island-worktimer.h"
#define MIN (60000ULL)
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s on line %d\n",#x,__LINE__);return 1;}}while(0)
static uint64_t wall_start(void) {
  struct tm t={.tm_year=126,.tm_mon=9,.tm_mday=26,.tm_hour=8,.tm_isdst=-1};
  return (uint64_t)mktime(&t)*1000;
}
int main(int argc,char **argv) {
  CHECK(argc==2);
  setenv("XDG_STATE_HOME",argv[1],1);
  setenv("TZ","Europe/Prague",1);tzset();
  uint64_t now=1000000, wall=wall_start(),work=0,brk=0;
  wt_load(now,"boot-A",0);
  wt_select(1,now,wall);
  now+=10*MIN; wall+=10*MIN;wt_tick(now,wall);
  CHECK(wt.mode[1].left==40*MIN);
  CHECK(wt_save()==0);
  /* Helper dies/restarts without user touching anything. */
  now+=7*MIN;wall+=7*MIN;
  wt_load(now,"boot-A",0);
  CHECK(wt.running && wt.active==1);
  CHECK(wt.mode[1].left==40*MIN);
  wt_tick(now,wall);
  CHECK(wt.mode[1].left==33*MIN);
  wt_totals(1,NULL,&work,&brk);
  CHECK(work==17*MIN && brk==0);
  /* Idle time changes nothing: the countdown continues unattended. */
  now+=5*MIN;wall+=5*MIN;wt_tick(now,wall);
  CHECK(wt.running && wt.mode[1].left==28*MIN);
  /* A suspended laptop advances wall time, not monotonic time. */
  wall+=180*MIN;wt.offset+=180*MIN;
  CHECK(wt_tick(now,wall)==0);
  CHECK(wt.running && wt.mode[1].left==28*MIN);
  /* Manual pause must remain paused after service restart. */
  wt_pause(now,wall);CHECK(wt_save()==0);
  now+=3*MIN;wall+=3*MIN;
  wt_load(now,"boot-A",wt.offset);
  CHECK(!wt.running && wt.active==1 && wt.mode[1].left==28*MIN);
  /* Manual resume restores continuity, including phase transitions. */
  wt_resume(now); CHECK(wt_save()==0);
  now+=28*MIN;wall+=28*MIN;
  wt_load(now,"boot-A",wt.offset);
  CHECK(wt.running);
  CHECK(wt_tick(now,wall)==1);
  CHECK(wt.mode[1].phase==1 && wt.mode[1].left==10*MIN);
  /* A genuine boot change cannot compare monotonic timestamps. */
  wt_save();wt_load(now,"boot-B",0);
  CHECK(!wt.running && wt.active==1 && wt.mode[1].left==10*MIN);
  /* Legacy I3ISLAND3 checkpoints retain running mode on the same boot. */
  char path[PATH_MAX];wt_path(path,sizeof path,"timer-v3.state");
  FILE *f=fopen(path,"w");CHECK(f!=NULL);
  fputs("I3ISLAND3 boot-C 0 2 1\nM 2 1 0 600000 0\n",f);fclose(f);
  now+=100*MIN;
  wt_load(now,"boot-C",0);
  CHECK(wt.active==2 && wt.running && wt.mode[2].left==10*MIN);
  CHECK(wt.last_ms==now); /* Old files cannot infer elapsed time. */
  wt_tick(now,wall);
  CHECK(wt.mode[2].left==10*MIN);
  wt_stop(now,wall);CHECK(wt_save()==0);
  wt_load(now,"boot-C",0);
  CHECK(!wt.running);
  /* Custom timer should also survive helper restart and finish exactly once. */
  wt_custom(3,now,wall);CHECK(wt_save()==0);
  now+=4*MIN;wall+=4*MIN;
  wt_load(now,"boot-C",0);
  CHECK(wt.running && wt.active==3);
  CHECK(wt_tick(now,wall)==2);
  CHECK(!wt.running && wt.active==0);
  puts("timer continuity OK");
  return 0;
}
'''

class TimerContinuityTests(unittest.TestCase):
    def test_helper_restart_manual_pause_suspend_and_legacy(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'continuity.c'
            exe = Path(tmp) / 'continuity'
            src.write_text(CODE)
            compile = subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra',
                                      '-I',str(ROOT),str(src),'-o',str(exe)],
                                      capture_output=True,text=True)
            self.assertEqual(compile.returncode,0,compile.stderr)
            run = subprocess.run([str(exe),tmp],capture_output=True,text=True)
            self.assertEqual(run.returncode,0,run.stderr)
            self.assertIn('timer continuity OK',run.stdout)

    def test_idle_and_resume_are_never_implicit_pause(self):
        helper = (ROOT/'i3-helper.c').read_text()
        self.assertNotIn('Časovač pozastaven po probuzení',helper)
        self.assertNotIn('offset>wt.offset+2000',helper)
        self.assertIn('wt.offset=suspend_offset()',helper)
        self.assertIn('wt_pause(now,wall)',helper) # manual pause still exists

if __name__=='__main__':
    unittest.main()
