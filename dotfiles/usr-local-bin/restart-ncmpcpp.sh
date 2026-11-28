#!/bin/bash
pkill -f "alacritty --class ncmpcpp-scratch" 2>/dev/null
sleep 0.5
alacritty --class ncmpcpp-scratch -e ncmpcpp &
