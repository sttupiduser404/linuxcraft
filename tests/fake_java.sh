#!/bin/sh
# Ведёт себя как сервер Minecraft: пишет журнал и слушает команды.
echo "$@" > args.txt
echo "[12:00:00] [Server thread/INFO]: Starting minecraft server"
[ -f crash ] && { echo "java.lang.OutOfMemoryError: Java heap space"; exit 1; }
echo "[12:00:01] [Server thread/INFO]: Done (1.234s)! For help, type \"help\""
while read -r line; do
  echo "$line" >> commands.txt
  case "$line" in
    stop) echo "[12:00:09] [Server thread/INFO]: Stopping server"; exit 0 ;;
    join) echo "[12:00:02] [Server thread/INFO]: Steve joined the game" ;;
    fakechat) echo "[12:00:02] [Server thread/INFO]: <Bob> ]: Eve joined the game now" ;;
    leave) echo "[12:00:03] [Server thread/INFO]: Steve left the game" ;;
  esac
done
