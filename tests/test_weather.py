"""Offline weather regression tests, including absence of jq and HTTP errors."""
from pathlib import Path
import json
import os
import subprocess
import tempfile
import unittest

BASE = Path(__file__).resolve().parents[1]
OPENMETEO = {
 'current': {'temperature_2m': 13.7, 'weather_code': 3},
 'daily': {
  'time': ['2026-10-17','2026-10-18','2026-10-19'],
  'weather_code': [3,61,2],
  'temperature_2m_max': [17.1,15.4,16.3],
  'temperature_2m_min': [7.2,6.4,8.2],
  'precipitation_probability_max': [10,30,20]
 }
}
WTTR = {
 'current_condition':[{'temp_C':'11','weatherCode':'119'}],
 'weather': [
  {'date': f'2026-10-{day}', 'mintempC': '8', 'maxtempC': '14',
   'hourly': [{'chanceofrain': '20', 'weatherCode':'116'} for _ in range(5)]}
  for day in (17,18,19)
 ]
}
class WeatherTests(unittest.TestCase):
 def run_weather(self,primary=True,secondary=False,cache=None):
  with tempfile.TemporaryDirectory() as d:
   root=Path(d)
   bin_dir=root/'bin';bin_dir.mkdir()
   code='''#!/usr/bin/env python3
import sys,os
if 'api.open-meteo' in ' '.join(sys.argv):
 if os.environ.get('MOCK_PRIMARY')=='1':print(os.environ['MOCK_METEO'])
 else:sys.exit(22)
else:
 if os.environ.get('MOCK_WTTR')=='1':print(os.environ['MOCK_WTTR_DATA'])
 else:sys.exit(22)
'''
   f=bin_dir/'curl';f.write_text(code);f.chmod(0o755)
   env={**os.environ,'PATH':str(bin_dir)+os.pathsep+os.environ['PATH'],
        'XDG_CACHE_HOME':str(root/'cache'),
        'MOCK_PRIMARY':'1' if primary else '0',
        'MOCK_WTTR':'1' if secondary else '0',
        'MOCK_METEO':json.dumps(OPENMETEO),
        'MOCK_WTTR_DATA':json.dumps(WTTR)}
   cache_path=root/'cache'/'i3-island-weather.txt'
   cache_path.parent.mkdir(parents=True)
   if cache:cache_path.write_text(cache+'\n')
   out=subprocess.run(['bash',str(BASE/'island-weather.sh')],env=env,
     text=True,capture_output=True,check=True,timeout=10)
   return out.stdout.strip(),cache_path.read_text().strip() if cache_path.exists() else None
 def test_openmeteo_without_jq(self):
  val,cached=self.run_weather(primary=True)
  self.assertEqual(val,'W|14|3|2026-10-17,7,17,10,3|2026-10-18,6,15,30,61|2026-10-19,8,16,20,2')
  self.assertEqual(val,cached)
 def test_wttr_fallback_without_jq(self):
  val,cached=self.run_weather(primary=False,secondary=True)
  self.assertTrue(val.startswith('W|11|3|2026-10-17,8,14,20,2'),val)
  self.assertEqual(cached,val)
 def test_stale_keeps_valid_cache(self):
  orig='W|8|2|2026-10-17,1,10,40,2|2026-10-18,0,9,60,3|2026-10-19,2,11,10,1'
  val,cached=self.run_weather(primary=False,secondary=False,cache=orig)
  self.assertEqual(val,orig+'|STALE')
  self.assertEqual(cached,orig)
 def test_no_data_clear_failure(self):
  val,cached=self.run_weather(primary=False,secondary=False)
  self.assertIn('W|--|-1|0000-00-00',val)
  self.assertIsNone(cached)
 if __name__=='__main__':unittest.main()
