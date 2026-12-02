#!/bin/bash
# Lance ScenoSuite en mode 30 fps (pour machines a capacite limitee).
# Teste et verifie sur le poste de l'utilisateur (Radeon RX 580).
MSYS2_ARG_CONV_EXCL='*' "/c/Program Files/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor.exe" \
  "C:/Users/mateo/Downloads/Major-Project/Majar-freebuff/ScenoSuite.uproject" \
  -game -ScenoProof -log -windowed -resx=1280 -resy=720 \
  -ExecCmds="t.MaxFPS 30"
