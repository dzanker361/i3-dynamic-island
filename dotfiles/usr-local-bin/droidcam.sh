sudo modprobe snd_aloop
sudo modprobe -r v4l2loopback
sudo modprobe v4l2loopback exclusive_caps=1 card_label="DroidCam"
droidcam-cli -v 192.168.98.94 4747
