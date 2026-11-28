"""1.0.21: 50/10 cycle + Restart (1.0.18) together with continuity (1.0.19)."""
import subprocess, tempfile, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
CODE = r'''
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include "island-worktimer.h"
#define MIN (60000ULL)
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %s line %d\n",#c,__LINE__);return 1;}}while(0)
int main(int argc,char**argv){
 setenv("XDG_STATE_HOME",argv[1],1);
 uint64_t now=1000,wall=1700000000000ULL;
 wt_load(now,"boot-A",0);
 wt_select(1,now,wall);
 now+=55*MIN;wall+=55*MIN;CHECK(wt_tick(now,wall)==1);
 CHECK(wt.mode[1].phase==1&&wt.mode[1].left==5*MIN);      /* 10 min break */
 now+=5*MIN;wall+=5*MIN;CHECK(wt_tick(now,wall)==1);
 CHECK(wt.mode[1].phase==0&&wt.mode[1].left==50*MIN);     /* 50/10 repeats */
 now+=10*MIN;wall+=10*MIN;wt_tick(now,wall);wt_save();
 /* helper restart in the same boot: keeps running, counts the gap */
 now+=2*MIN;wall+=2*MIN;wt_load(now,"boot-A",0);
 CHECK(wt.running&&wt.active==1);
 wt_tick(now,wall);CHECK(wt.mode[1].left==38*MIN);
 /* Restart button: back to work 50:00, running, records kept */
 uint64_t w0,b0,w1,b1;wt_totals(1,NULL,&w0,&b0);
 wt_restart(now);CHECK(wt.running&&wt.mode[1].phase==0&&wt.mode[1].left==50*MIN);
 wt_totals(1,NULL,&w1,&b1);CHECK(w0==w1&&b0==b1);
 /* manual pause survives a restart; a new boot never auto-runs */
 wt_pause(now,wall);wt_save();wt_load(now,"boot-A",0);CHECK(!wt.running);
 wt_resume(now);wt_save();wt_load(5,"boot-B",0);CHECK(!wt.running);
 puts("merge OK");return 0;}
'''
class MergeV1021(unittest.TestCase):
    def test_cycle_restart_and_continuity(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp, "t.c"), Path(tmp, "t")
            src.write_text(CODE)
            r = subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-I", str(ROOT), str(src), "-o", str(exe)],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = subprocess.run([str(exe), tmp], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
    def test_helper_has_restart_and_no_wake_pause(self):
        helper = (ROOT / "i3-helper.c").read_text()
        self.assertIn('C|RESTART', helper)
        self.assertNotIn('Časovač pozastaven po probuzení', helper)
if __name__ == "__main__": unittest.main()
