@echo off
gcc -std=c11 -O2 main.c udp.c peer.c chat.c file_sharing.c dht.c security.c -o peerconnect.exe -lws2_32 -liphlpapi -lbcrypt
if errorlevel 1 pause
