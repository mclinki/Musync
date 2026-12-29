#!/usr/bin/env bash
# Banc d'essai. Ce PC mène l'écoute en ligne de commande ; les invités sont l'appli, ou la ligne de commande avec « cli ».
#   essai.sh deploie | lance [secondes] [cli] | dis "ordre" | etat | fin
# Puis : dis "clics 1" et mesure.py 20    ou    dis $'ajoute /chemin.mp3\ttitre', dis "joue 0" et mesure_musique.py /chemin.mp3
cd "$(dirname "$(realpath "$0")")/.."; J=sortie/journaux; mkdir -p $J; A=~/Android/platform-tools/adb
# Adresses dans outils/appareils.env (non suivi par git) : HONOR=ip:port, REDMI=ip:port (adb), WIN=utilisateur@ip (ssh)
[ -f outils/appareils.env ] && . outils/appareils.env
case "$1 $3" in deploie*|*cli) : "${HONOR:?à définir dans outils/appareils.env}" "${REDMI:?à définir dans outils/appareils.env}" "${WIN:?à définir dans outils/appareils.env}" ;; esac
SSH="-o ControlPath=${WIN_SOCK:-/run/user/1000/musync/win.sock} -o BatchMode=yes"
case "$1" in
  deploie) for d in $HONOR $REDMI; do $A -s $d push sortie/musync2-arm64 /data/local/tmp/musync2 | tail -1 & done
    scp -q $SSH sortie/musync2.exe $WIN:musync2/musync2.exe 2>&1 | grep -v '^\*\*' & wait ;;
  lance) D=${2:-900}; rm -f $J/cmd; mkfifo $J/cmd; (exec sleep $((D+30)) >$J/cmd) & echo $! >$J/pid_fifo
    setsid nohup ./sortie/musync2 hote --nom linux --etat sortie/hote.json --duree $((D+5)) <$J/cmd >$J/hote.log 2>&1 &
    if [ "$3" = cli ]; then
      setsid nohup $A -s $HONOR shell /data/local/tmp/musync2 invite --nom honor --retard 46.2 --duree $D >$J/honor.log 2>&1 </dev/null &
      setsid nohup $A -s $REDMI shell /data/local/tmp/musync2 invite --nom redmi --retard 24.95 --duree $D >$J/redmi.log 2>&1 </dev/null &
      setsid nohup ssh $SSH $WIN "musync2\\musync2.exe invite --nom windows --retard 73.4 --duree $D" >$J/windows.log 2>&1 </dev/null &
    fi; echo "Lancé pour $D s." ;;
  dis) echo "$2" >$J/cmd ;;
  etat) python3 -c "
import json; e=json.load(open('sortie/hote.json')); print(e['groupe'], '|', e['titre'], round(e['position'],1), 'lecture' if e['lecture'] else 'arrêt', '|', e['message'])
for a in e['appareils']: print('  {nom:16} absent={absent} etat={etat} ecart={ecart} rtt={rtt} sauts={sauts} recu={recu} retard={retard} creneau={creneau}'.format(**a))" ;;
  fin) echo fin >$J/cmd; sleep 1; kill "$(cat $J/pid_fifo)" 2>/dev/null; echo arrêté ;;
esac
