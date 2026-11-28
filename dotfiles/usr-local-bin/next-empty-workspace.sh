#!/bin/bash
# next-empty-workspace.sh
empty=$(i3-msg -t get_workspaces | python3 -c "
import json,sys
ws=[w['num'] for w in json.load(sys.stdin)]
print(next(i for i in range(1,10) if i not in ws))
")
i3-msg workspace $empty
