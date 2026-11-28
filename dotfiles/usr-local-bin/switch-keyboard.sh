#!/bin/bash

current=$(setxkbmap -query | grep layout | awk '{print $2}')

if [[ $current == *"cz"* ]]; then
    setxkbmap us -option caps:escape_shifted_capslock
else
    setxkbmap cz -option caps:escape_shifted_capslock
fi
